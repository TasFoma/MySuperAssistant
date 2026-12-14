#include "FakeClock.h"
#include "msa/client/OfflinePlanner.h"
#include "msa/infra/SqlitePlannerReplica.h"
#include "msa/infra/SqliteSchema.h"
#include "msa/ui/PlannerEditor.h"

#include <gtest/gtest.h>

#include <QTemporaryDir>
#include <algorithm>
#include <stdexcept>

namespace msa::infra
{
namespace
{
using namespace std::chrono;
constexpr auto kDay = year{2030}/1/29;
constexpr auto kNoon = local_days{kDay} + hours{12};
constexpr int kMaximumOperations{128};
core::ClientAction task(const std::string& title = "Новая задача")
{
    return core::ClientPlannerAction{core::ClientSaveTask{std::nullopt, title}};
}
void pushAll(SqlitePlannerReplica& local, SqlitePlannerReplica& server)
{
    for (int count = 0; count < kMaximumOperations; ++count)
    {
        const auto request = local.pending();
        if (request.empty()) { return; }
        local.accept(server.push(request));
    }
    FAIL() << "Exchange did not settle";
}
void pullAll(SqlitePlannerReplica& local, SqlitePlannerReplica& server)
{
    for (int count = 0; count < kMaximumOperations; ++count)
    {
        const auto result = server.pull(local.pullRequest());
        local.merge(result);
        if (!result["has_more"].toBool()) { return; }
    }
    FAIL() << "Pagination did not settle";
}
class FakeReminderScheduler final : public core::ReminderScheduler
{
public:
    std::vector<core::ScheduledReminder> scheduled;
    std::string path;
    std::string error;
    [[nodiscard]] std::string replace(const std::string& databasePath, const std::string& timeZone,
        const std::vector<core::ScheduledReminder>& reminders) override;
};
std::string FakeReminderScheduler::replace(const std::string& databasePath, [[maybe_unused]] const std::string& timeZone,
    const std::vector<core::ScheduledReminder>& reminders)
{
    path = databasePath;
    scheduled = reminders;

    return error;
}
class OfflinePlannerTest : public ::testing::Test
{
protected:
    QTemporaryDir m_directory;
    core::FakeClock m_clock{kNoon};
};
TEST_F(OfflinePlannerTest, NewTaskWorksBeforeAnyConnectionAndSurvivesRestart)
{
    const auto path = m_directory.filePath("local.sqlite");
    {
        SqliteDatabase database{path, localPlannerMigrations()};
        SqlitePlannerReplica local{database, m_clock};
        local.act(task());
        ASSERT_EQ(local.snapshot("Etc/UTC").tasks.size(), 1);
        const auto identifier = local.snapshot("Etc/UTC").tasks.front().identifier;
        local.act(core::ClientSetTaskDone{identifier, true});
        local.act(core::ClientPlannerAction{core::ClientSaveTask{identifier, "Исправленная задача", kDay}});
        EXPECT_TRUE(local.snapshot("Etc/UTC").tasks.front().done);
    }
    SqliteDatabase database{path, localPlannerMigrations()};
    SqlitePlannerReplica local{database, m_clock};
    const auto items = local.snapshot("Etc/UTC").tasks;
    ASSERT_EQ(items.size(), 1);
    EXPECT_TRUE(items.front().done);
    EXPECT_EQ(items.front().title, "Исправленная задача");
    EXPECT_EQ(items.front().dueDate, kDay);
}
TEST_F(OfflinePlannerTest, CompletedTaskAppearsOnSecondDeviceWithoutDuplicateAndKeepsLocalId)
{
    SqliteDatabase firstDb{m_directory.filePath("first.sqlite"), localPlannerMigrations()};
    SqliteDatabase secondDb{m_directory.filePath("second.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica first{firstDb, m_clock};
    SqlitePlannerReplica second{secondDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    first.act(task());
    const auto identifier = first.snapshot("Etc/UTC").tasks.front().identifier;
    first.act(core::ClientSetTaskDone{identifier, true});
    const auto request = first.pending();
    const auto receipt = server.push(request);
    EXPECT_EQ(server.push(request), receipt);
    first.accept(receipt);
    pullAll(second, server);
    ASSERT_EQ(second.snapshot("Etc/UTC").tasks.size(), 1);
    EXPECT_TRUE(second.snapshot("Etc/UTC").tasks.front().done);
    EXPECT_EQ(first.snapshot("Etc/UTC").tasks.front().identifier, identifier);
    EXPECT_EQ(server.snapshot("Etc/UTC").tasks.size(), 1);
    EXPECT_TRUE(first.pending().empty());
}
TEST_F(OfflinePlannerTest, EditWhileAcknowledgementIsLostDoesNotRewriteFrozenOperation)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    local.act(task());
    const auto frozen = local.pending();
    const auto receipt = server.push(frozen);
    local.act(core::ClientSetTaskDone{local.snapshot("Etc/UTC").tasks.front().identifier, true});
    EXPECT_EQ(local.pending(), frozen);
    local.accept(server.push(frozen));
    EXPECT_TRUE(local.snapshot("Etc/UTC").tasks.front().done);
    const auto following = local.pending();
    EXPECT_NE(following["operation_id"], frozen["operation_id"]);
    local.accept(server.push(following));
    EXPECT_TRUE(server.snapshot("Etc/UTC").tasks.front().done);
    EXPECT_TRUE(local.pending().empty());
    EXPECT_EQ(receipt, server.push(frozen));
}
TEST_F(OfflinePlannerTest, HabitLogsKeepOriginalDayAndDeliveryDoesNotAddProgressTwice)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    local.act(core::ClientPlannerAction{core::ClientCreateHabit{"Чтение", 10, "страниц"}});
    const auto identifier = local.snapshot("Etc/UTC").habits.front().habit.identifier;
    local.act(core::ClientPlannerAction{core::ClientLogHabit{identifier, 3}});
    EXPECT_EQ(local.snapshot("Etc/UTC").habits.front().progress, 3);
    m_clock.set(kNoon + days{1});
    pushAll(local, server);
    EXPECT_EQ(server.snapshot("Etc/UTC").habits.front().progress, 0);
    m_clock.set(kNoon);
    EXPECT_EQ(server.snapshot("Etc/UTC").habits.front().progress, 3);
    pushAll(local, server);
    EXPECT_EQ(server.snapshot("Etc/UTC").habits.front().progress, 3);
}
TEST_F(OfflinePlannerTest, DeletedBeforeSyncDoesNotReappearOnOtherDevice)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase otherDb{m_directory.filePath("other.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock};
    SqlitePlannerReplica other{otherDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    local.act(task());
    local.act(core::ClientPlannerAction{core::ClientDeleteItem{core::ClientItemKind::Task, local.snapshot("Etc/UTC").tasks.front().identifier}});
    pushAll(local, server);
    pullAll(other, server);
    EXPECT_TRUE(other.snapshot("Etc/UTC").tasks.empty());
    EXPECT_TRUE(server.snapshot("Etc/UTC").tasks.empty());
}
TEST_F(OfflinePlannerTest, ConflictingEditsKeepLocalVersionUntilExplicitChoice)
{
    SqliteDatabase firstDb{m_directory.filePath("first.sqlite"), localPlannerMigrations()};
    SqliteDatabase secondDb{m_directory.filePath("second.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica first{firstDb, m_clock};
    SqlitePlannerReplica second{secondDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    first.act(task());
    pushAll(first, server); pullAll(second, server);
    first.act(core::ClientPlannerAction{core::ClientSaveTask{first.snapshot("Etc/UTC").tasks.front().identifier, "Правка ПК"}});
    second.act(core::ClientPlannerAction{core::ClientSaveTask{second.snapshot("Etc/UTC").tasks.front().identifier, "Правка телефона"}});
    pushAll(first, server); pushAll(second, server);
    EXPECT_EQ(second.snapshot("Etc/UTC").tasks.front().title, "Правка телефона");
    ASSERT_EQ(second.status().size(), 1);
    EXPECT_FALSE(second.status().front().error.empty());
    second.resolve(QString::fromStdString(second.status().front().operationId), true);
    pushAll(second, server); pullAll(first, server);
    EXPECT_EQ(first.snapshot("Etc/UTC").tasks.front().title, "Правка телефона");
    EXPECT_TRUE(second.status().empty());
}
TEST_F(OfflinePlannerTest, FiredReminderSynchronizesAsHistoryAndDoesNotFireAgain)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase otherDb{m_directory.filePath("other.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock};
    SqlitePlannerReplica other{otherDb, m_clock};
    SqlitePlannerReplica server{serverDb, m_clock, true};
    local.act(core::ClientPlannerAction{core::ClientCreateTimedReminder{"Выпить воды", kNoon + minutes{1}}});
    ASSERT_EQ(local.scheduled("Etc/UTC").size(), 1);
    pushAll(local, server);
    EXPECT_TRUE(server.serverReminderIdentifiers().empty());
    m_clock.set(kNoon + minutes{1});
    ASSERT_EQ(local.checkDue().size(), 1);
    // Срок уже исполнен, но системная квитанция ждёт подтверждения показа.
    ASSERT_EQ(local.scheduled("Etc/UTC").size(), 1);
    EXPECT_TRUE(local.scheduled("Etc/UTC").front().uuid.starts_with("delivery-"));
    pushAll(local, server); pullAll(other, server);
    EXPECT_EQ(std::get<core::TimedReminder>(server.reminders().front()).status, core::ReminderStatus::Fired);
    EXPECT_TRUE(other.checkDue().empty());
    EXPECT_TRUE(other.scheduled("Etc/UTC").empty());
}
TEST_F(OfflinePlannerTest, CalendarIsCalculatedLocallyAndUnboundWorkspaceSurvivesFirstConfiguration)
{
    ui::ClientModels models;
    client::OfflinePlanner planner{models, m_directory.filePath("planner.sqlite")};
    planner.configure({});
    EXPECT_EQ(models.serverTime().size(), 19);
    ui::PlannerEditor editor{models};
    editor.newCalendarEvent("2030-01-29", "10:00");
    editor.setField("title", "Местная встреча"); editor.setField("endDate", "2030-01-29"); editor.setField("endTime", "11:00");
    ASSERT_TRUE(editor.canSubmit()); ASSERT_TRUE(editor.submit()) << editor.errorText().toStdString();
    const auto operation = planner.pending();
    ASSERT_FALSE(operation.empty());
    EXPECT_EQ(operation["record"].toObject()["kind"], "event");
    planner.configure({"server", 8765, "token", false});
    EXPECT_EQ(planner.pending(), operation);
    EXPECT_FALSE(models.online());
}
TEST_F(OfflinePlannerTest, ServerReplacementCannotSilentlyRebindExistingReplica)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase firstDb{m_directory.filePath("first.sqlite"), sqliteMigrations()};
    SqliteDatabase secondDb{m_directory.filePath("second.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock};
    SqlitePlannerReplica first{firstDb, m_clock, true};
    SqlitePlannerReplica second{secondDb, m_clock, true};
    pullAll(local, first);
    EXPECT_THROW(static_cast<void>(second.pull(local.pullRequest())), std::invalid_argument);
    local.act(task());
    EXPECT_THROW(static_cast<void>(second.push(local.pending())), std::invalid_argument);
    EXPECT_EQ(local.snapshot("Etc/UTC").tasks.size(), 1);
}
TEST_F(OfflinePlannerTest, DifferentDeviceZonesPreserveAbsoluteReminderTimeWithoutSyncLoop)
{
    core::FakeClock sourceClock{kNoon};
    core::FakeClock targetClock{kNoon - hours{7}};
    SqliteDatabase localDb{m_directory.filePath("source.sqlite"), localPlannerMigrations()};
    SqliteDatabase otherDb{m_directory.filePath("other.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, sourceClock, false, "Asia/Novosibirsk"};
    SqlitePlannerReplica other{otherDb, targetClock};
    SqlitePlannerReplica server{serverDb, targetClock, true};
    local.act(core::ClientPlannerAction{core::ClientCreateTimedReminder{"Точное время", kNoon + hours{1}}});
    const auto sourceTime = local.scheduled("Asia/Novosibirsk").front().dueAt;
    pushAll(local, server); pullAll(other, server);
    ASSERT_EQ(other.reminders().size(), 1);
    other.enableNotification(std::get<core::TimedReminder>(other.reminders().front()).identifier, true);
    EXPECT_EQ(other.scheduled("Etc/UTC").front().dueAt, sourceTime);
    pushAll(other, server); pullAll(local, server);
    EXPECT_TRUE(local.pending().empty()); EXPECT_TRUE(other.pending().empty());
}
TEST_F(OfflinePlannerTest, IndependentOfflineHabitLogsFromTwoDevicesAreBothPreserved)
{
    SqliteDatabase firstDb{m_directory.filePath("first.sqlite"), localPlannerMigrations()};
    SqliteDatabase otherDb{m_directory.filePath("other.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica first{firstDb, m_clock}; SqlitePlannerReplica other{otherDb, m_clock}; SqlitePlannerReplica server{serverDb, m_clock, true};
    first.act(core::ClientPlannerAction{core::ClientCreateHabit{"Чтение", 10, "страниц"}});
    pushAll(first, server); pullAll(other, server);
    first.act(core::ClientPlannerAction{core::ClientLogHabit{first.snapshot("Etc/UTC").habits.front().habit.identifier, 3}});
    other.act(core::ClientPlannerAction{core::ClientLogHabit{other.snapshot("Etc/UTC").habits.front().habit.identifier, 3}});
    pushAll(first, server); pushAll(other, server); pullAll(first, server); pullAll(other, server);
    EXPECT_EQ(first.snapshot("Etc/UTC").habits.front().progress, 6);
    EXPECT_EQ(other.snapshot("Etc/UTC").habits.front().progress, 6);
}
TEST_F(OfflinePlannerTest, ServerLegacyWritesAndPaginationReachLocalReplica)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock}; SqlitePlannerReplica server{serverDb, m_clock, true};
    // Вне связки реплики записывает тот же репозиторий, как обычная команда сервера.
    SqliteTaskRepository repository{serverDb};
    for (int count = 0; count < 20; ++count) { ASSERT_GT(repository.add({.title = "Серверная задача"}), 0); }
    pullAll(local, server);
    EXPECT_EQ(local.snapshot("Etc/UTC").tasks.size(), 20);
    EXPECT_TRUE(local.pending().empty());
}
TEST_F(OfflinePlannerTest, InvalidRemotePayloadRollsBackBothEntityAndReceipt)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock}; SqlitePlannerReplica server{serverDb, m_clock, true};
    local.act(task());
    const auto valid = local.pending();
    auto invalid = valid;
    auto record = invalid["record"].toObject(); auto body = record["payload"].toObject();
    body["priority"] = "Invalid"; record["payload"] = body; invalid["record"] = record;
    EXPECT_THROW(static_cast<void>(server.push(invalid)), std::invalid_argument);
    EXPECT_TRUE(server.snapshot("Etc/UTC").tasks.empty());
    local.accept(server.push(valid));
    EXPECT_EQ(server.snapshot("Etc/UTC").tasks.size(), 1);
}

TEST_F(OfflinePlannerTest, DifferentLocalNumericIdsNeverAddressWrongServerTask)
{
    SqliteDatabase firstDb{m_directory.filePath("first.sqlite"), localPlannerMigrations()};
    SqliteDatabase otherDb{m_directory.filePath("other.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica first{firstDb, m_clock}; SqlitePlannerReplica other{otherDb, m_clock}; SqlitePlannerReplica server{serverDb, m_clock, true};
    first.act(task("С компьютера")); other.act(task("С телефона"));
    pushAll(first, server); pushAll(other, server); pullAll(other, server);
    const auto tasks = other.snapshot("Etc/UTC").tasks;
    const auto computer = std::ranges::find(tasks, std::string{"С компьютера"}, &core::Task::title);
    ASSERT_NE(computer, tasks.end()); EXPECT_EQ(computer->identifier, 2);
    other.act(core::ClientSetTaskDone{computer->identifier, true}); pushAll(other, server);
    const auto remote = server.snapshot("Etc/UTC").tasks;
    const auto changed = std::ranges::find(remote, std::string{"С компьютера"}, &core::Task::title);
    ASSERT_NE(changed, remote.end()); EXPECT_TRUE(changed->done); EXPECT_EQ(changed->identifier, 1);
    const auto untouched = std::ranges::find(remote, std::string{"С телефона"}, &core::Task::title);
    ASSERT_NE(untouched, remote.end()); EXPECT_FALSE(untouched->done);
}
TEST_F(OfflinePlannerTest, SystemScheduleIsPersistedWithoutNetworkAndPermissionFailureDoesNotLoseReminder)
{
    FakeReminderScheduler scheduler;
    scheduler.error = "Нет разрешения на уведомления";
    ui::ClientModels models;
    client::OfflinePlanner planner{models, m_directory.filePath("planner.sqlite"), nullptr, false, &scheduler};
    planner.configure({});
    const auto future = local_days{year{2099}/1/1} + hours{10};
    ASSERT_TRUE(models.submitPlannerAction(core::ClientCreateTimedReminder{"Местное напоминание", future}));
    ASSERT_EQ(models.reminders()->count(), 1);
    EXPECT_FALSE(models.online());
    ASSERT_EQ(scheduler.scheduled.size(), 1);
    EXPECT_FALSE(scheduler.path.empty());
    EXPECT_EQ(scheduler.scheduled.front().title, "Местное напоминание");
    EXPECT_EQ(models.reminderDeliveryStatus(), QString::fromStdString(scheduler.error));
    EXPECT_FALSE(planner.pending().empty());
}

TEST_F(OfflinePlannerTest, MissingLegacyEntityRequiresExplicitChoiceInsteadOfResurrection)
{
    SqliteDatabase localDb{m_directory.filePath("local.sqlite"), localPlannerMigrations()};
    SqliteDatabase serverDb{m_directory.filePath("server.sqlite"), sqliteMigrations()};
    SqlitePlannerReplica local{localDb, m_clock}; SqlitePlannerReplica server{serverDb, m_clock, true};
    const QJsonObject body{{"title", "Прежняя задача"}, {"due_date", QJsonValue::Null}, {"priority", "Normal"},
        {"done", false}, {"created_at", "2030-01-29T12:00:00"}};
    local.seed("legacy-task-42", "task", body, "42");
    const auto result = server.push(local.pending());
    EXPECT_TRUE(result["conflict"].toBool());
    local.accept(result);
    EXPECT_TRUE(server.snapshot("Etc/UTC").tasks.empty());
    EXPECT_EQ(local.snapshot("Etc/UTC").tasks.size(), 1);
    local.resolve(QString::fromStdString(local.status().front().operationId), false);
    EXPECT_TRUE(local.snapshot("Etc/UTC").tasks.empty());
}

}
}
