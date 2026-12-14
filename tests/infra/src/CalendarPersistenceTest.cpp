#include "msa/core/EventService.h"
#include "msa/infra/CalendarCodec.h"
#include "msa/infra/ClientProtocol.h"
#include "msa/infra/SqliteEventRepository.h"
#include "msa/infra/SqliteSchema.h"
#include "msa/infra/SqliteTaskRepository.h"
#include "msa/ui/PlannerEditor.h"

#include <gtest/gtest.h>

#include <QJsonArray>
#include <QTemporaryDir>
#include <vector>

namespace msa::infra {
namespace {
using namespace std::chrono;
constexpr int kLegacySchemaVersion{13};
constexpr auto kTuesday = year{2030}/1/29;
constexpr auto kThursday = year{2030}/1/31;
core::EventSchedule meeting()
{
    return {.title = "Синтетическая встреча", .date = kTuesday, .time = hours{10}, .repeat = core::EventRepeat::Weekly,
        .timing = {.duration = minutes{30}, .timeZone = "Etc/UTC", .weekdays = (1U << 1) | (1U << 3)}};
}

TEST(CalendarPersistenceTest, MigratesCopyOfVersionThirteenAndRetainsTasksLegacyEventsAndExceptionsOnReopen)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("test.sqlite");
    auto oldMigrations = sqliteMigrations();
    std::erase_if(oldMigrations, [](const auto& migration) { return migration.version > kLegacySchemaVersion; });
    {
        SqliteDatabase database{path, oldMigrations};
        SqliteTaskRepository tasks{database};
        ASSERT_GT(tasks.add({.title = "Прежняя тестовая задача", .dueDate = kTuesday}), 0);
        database.execute("INSERT INTO events(title, year, month, day, description, repeat) VALUES ('legacy', 2030, 1, 29, '', 2)");
    }
    // Обычный запуск сервера не получает права автоматически менять существующий файл.
    EXPECT_THROW((SqliteDatabase{path, sqliteMigrations(), false}), std::runtime_error);
    { SqliteDatabase unchanged{path, oldMigrations}; EXPECT_EQ(unchanged.schemaVersion(), 13); }
    std::int64_t identifier{};
    {
        SqliteDatabase database{path, sqliteMigrations(), true};
        SqliteEventRepository events{database};
        SqliteTaskRepository tasks{database};
        EXPECT_EQ(tasks.all().size(), 1U);
        EXPECT_EQ(events.find(1)->title, "legacy");
        core::EventService service{events};
        identifier = std::get<std::int64_t>(service.saveEvent({}, meeting()));
        auto sprint = meeting();
        sprint.title = "Синтетический спринт";
        sprint.date = kThursday;
        sprint.time = hours{15};
        ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, sprint, core::EventEditScope::One, kThursday)));
        ASSERT_TRUE(std::holds_alternative<std::monostate>(service.cancelEvent(identifier, core::EventEditScope::One, year{2030}/2/7)));
        auto following = meeting();
        following.date = year{2030}/2/5;
        following.time = hours{11};
        ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, following, core::EventEditScope::Following, following.date)));
    }
    SqliteDatabase database{path, sqliteMigrations(), false};
    SqliteEventRepository events{database};
    const auto series = events.find(identifier);
    ASSERT_TRUE(series);
    EXPECT_EQ(series->exceptions.size(), 2U);
    EXPECT_EQ(series->segments.size(), 1U);
    const core::CalendarService calendar{events};
    const auto thursday = calendar.eventsForDate(kThursday);
    ASSERT_EQ(thursday.size(), 1U);
    EXPECT_EQ(thursday.front().title, "Синтетический спринт");
    EXPECT_EQ(thursday.front().time, hours{15});
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/7).size(), 0U);
    EXPECT_EQ(events.all().size(), 2U);
}

TEST(CalendarPersistenceTest, TransactionRollbackRestoresWholeSeriesAndException)
{
    QTemporaryDir directory;
    SqliteDatabase database{directory.filePath("test.sqlite"), sqliteMigrations()};
    SqliteEventRepository events{database};
    core::EventService service{events};
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, meeting()));
    const auto before = CalendarCodec::event(*events.find(identifier));
    EXPECT_THROW(database.transaction([&service, identifier]() {
        static_cast<void>(service.cancelEvent(identifier, core::EventEditScope::One, kThursday));
        throw std::runtime_error{"Тестовый отказ"};
    }), std::runtime_error);
    EXPECT_EQ(CalendarCodec::event(*events.find(identifier)), before);
}

TEST(CalendarPersistenceTest, CorruptExtendedJsonIsReportedWithoutReplacingOrClearingTheSeries)
{
    QTemporaryDir directory;
    SqliteDatabase database{directory.filePath("test.sqlite"), sqliteMigrations()};
    SqliteEventRepository events{database};
    core::EventService service{events};
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, meeting()));
    database.execute("UPDATE events SET calendar_json = '{broken' WHERE identifier = 1");
    EXPECT_THROW(events.find(identifier), std::runtime_error);
    EXPECT_THROW(events.all(), std::runtime_error);
    database.execute("UPDATE events SET calendar_json = '{}' WHERE identifier = 1");
    EXPECT_THROW(events.find(identifier), std::runtime_error);
}

TEST(CalendarTimeTest, ProjectionUsesOccurrenceZoneAcrossMidnightAndDstKeepsLocalWeeklyHour)
{
    const auto utc = CalendarCodec::projection("Etc/UTC");
    const auto converted = utc(local_days{year{2030}/1/1} + hours{1}, hours{1}, "Asia/Novosibirsk");
    EXPECT_EQ(converted.first, local_days{year{2029}/12/31} + hours{18});
    const auto before = utc(local_days{year{2030}/3/24} + hours{10}, minutes{30}, "Europe/Berlin");
    const auto after = utc(local_days{year{2030}/3/31} + hours{10}, minutes{30}, "Europe/Berlin");
    EXPECT_EQ(before.first, local_days{year{2030}/3/24} + hours{9});
    EXPECT_EQ(after.first, local_days{year{2030}/3/31} + hours{8});
    auto schedule = meeting();
    schedule.date = year{2030}/3/31;
    schedule.time = hours{2} + minutes{30};
    schedule.timing.timeZone = "Europe/Berlin";
    EXPECT_TRUE(CalendarCodec::validateTime(schedule, "Etc/UTC"));
    const auto gap = utc(local_days{schedule.date} + *schedule.time, minutes{30}, schedule.timing.timeZone);
    EXPECT_EQ(gap.first, local_days{schedule.date} + hours{1} + minutes{30});
    schedule.date = year{2030}/10/27;
    EXPECT_FALSE(CalendarCodec::validateTime(schedule, "Etc/UTC"));
    const auto fold = utc(local_days{schedule.date} + *schedule.time, minutes{30}, schedule.timing.timeZone);
    EXPECT_EQ(fold.first, local_days{schedule.date} + minutes{30});
    EXPECT_THROW(CalendarCodec::projection("Invalid/Test"), std::invalid_argument);
}

TEST(CalendarTimeTest, UtcBoundsDisambiguateAnEventCrossingTheRepeatedHour)
{
    const auto projection = CalendarCodec::projection("Europe/Berlin");
    const auto result = projection(local_days{year{2030}/10/27} + minutes{45}, minutes{30}, "Etc/UTC");
    EXPECT_EQ(result.first, local_days{year{2030}/10/27} + hours{2} + minutes{45});
    EXPECT_EQ(result.second, local_days{year{2030}/10/27} + hours{2} + minutes{15});
    ASSERT_TRUE(result.utcStart);
    ASSERT_TRUE(result.utcEnd);
    EXPECT_EQ(*result.utcEnd - *result.utcStart, minutes{30});
    core::Event event{.identifier = 1};
    core::setEventSchedule(event, meeting());
    const core::CalendarOccurrence entry{event, year{2030}/10/27, result.first, result.second, false,
        result.utcStart, result.utcEnd};
    const auto roundTrip = CalendarCodec::readOccurrence(CalendarCodec::occurrence(entry));
    EXPECT_EQ(roundTrip.utcStart, result.utcStart);
    EXPECT_EQ(roundTrip.end, result.second);
    ui::CalendarModel model;
    model.setMetadata("Europe/Berlin", local_days{year{2030}/10/27} + hours{2});
    model.setMode(0);
    ASSERT_TRUE(model.selectDate("2030-10-27"));
    ASSERT_TRUE(model.apply({year{2030}/10/27, year{2030}/10/28, {event}, {roundTrip}}));
    const auto blocks = model.blocks();
    ASSERT_EQ(blocks.size(), 1);
    EXPECT_EQ(blocks.front().toMap()["minutes"].toInt(), 30);
    EXPECT_TRUE(blocks.front().toMap()["timeLabel"].toString().contains("перевод часов"));
    const auto distant = projection(local_days{year{9998}/1/1}, minutes{30}, "Etc/UTC");
    EXPECT_EQ(distant.utcStart, sys_days{year{9998}/1/1});
}

TEST(CalendarTimeTest, OverlapUsesCivilEndAcrossSpringDstAndDoesNotWarnAgainstWholeSeriesItself)
{
    ui::CalendarModel model;
    constexpr auto day = year{2030}/3/31;
    model.setMetadata("Europe/Berlin", local_days{day});
    model.setMode(0);
    ASSERT_TRUE(model.selectDate("2030-03-31"));
    core::Event existing{.identifier = 1, .title = "Встреча после перевода", .date = day, .time = hours{4},
        .timing = {.duration = minutes{30}, .timeZone = "Europe/Berlin"}};
    const core::CalendarOccurrence occurrence{existing, day, local_days{day} + hours{4}, local_days{day} + hours{4} + minutes{30}, false,
        sys_days{day} + hours{2}, sys_days{day} + hours{2} + minutes{30}};
    ASSERT_TRUE(model.apply({day, year{2030}/4/1, {existing}, {occurrence}}));
    auto schedule = core::eventSchedule(existing);
    schedule.time = hours{1} + minutes{30};
    schedule.timing.duration = hours{2};
    EXPECT_FALSE(model.overlaps(schedule, {}, {}));
    schedule.time = hours{3} + minutes{45};
    schedule.timing.duration = hours{1};
    EXPECT_TRUE(model.overlaps(schedule, {}, {}));
    EXPECT_FALSE(model.overlaps(schedule, "1", {}));
}

TEST(CalendarProtocolTest, RoundTripsCompositeOccurrenceKeysAndRejectsMalformedRules)
{
    core::Event event{.identifier = 1};
    core::setEventSchedule(event, meeting());
    const core::CalendarOccurrence first{event, kTuesday, local_days{kTuesday} + hours{10}, local_days{kTuesday} + hours{11}, false};
    const core::CalendarOccurrence second{event, kThursday, local_days{kThursday} + hours{10}, local_days{kThursday} + hours{11}, false};
    const core::ClientReadRequest request{.kind = core::ClientReadKind::CalendarRange, .date = kTuesday, .endDate = year{2030}/2/1};
    QJsonObject response{{"from", "2030-01-29"}, {"to", "2030-02-01"}, {"series", QJsonArray{CalendarCodec::event(event)}},
        {"occurrences", QJsonArray{CalendarCodec::occurrence(first), CalendarCodec::occurrence(second)}}};
    EXPECT_EQ(std::get<core::ClientCalendarRange>(ClientProtocol::decode(request, response)).occurrences.size(), 2U);
    response["occurrences"] = QJsonArray{CalendarCodec::occurrence(first), CalendarCodec::occurrence(first)};
    EXPECT_THROW(ClientProtocol::decode(request, response), std::invalid_argument);
    auto invalid = CalendarCodec::schedule(meeting());
    invalid["interval"] = 1.5;
    EXPECT_THROW(CalendarCodec::readSchedule(invalid), std::invalid_argument);
    invalid = CalendarCodec::schedule(meeting());
    invalid["weekdays"] = 128;
    EXPECT_THROW(CalendarCodec::readSchedule(invalid), std::invalid_argument);
}

TEST(CalendarEditorTest, ValidatesEndAndSendsOneTypedSeriesWithUserSelectedDaysAndNoGuessedTimes)
{
    ui::ClientModels models;
    models.setConnectionState(core::ClientConnectionState::Ready);
    ASSERT_TRUE(models.applyResult(core::ClientSnapshot{.serverTime = local_days{kTuesday}, .timeZone = "Etc/UTC", .mainChatIdentifier = 1},
        models.sessionRevision(), models.viewRevision()));
    ui::PlannerEditor editor{models};
    std::vector<core::ClientPlannerAction> actions;
    QObject::connect(&models, &ui::ClientModels::actionRequested, &models, [&actions](const core::ClientAction& action) {
        actions.push_back(std::get<core::ClientPlannerAction>(action));
    });
    editor.newCalendarEvent("2030-01-29", "10:00");
    editor.setField("title", "Тестовый дейлик");
    EXPECT_FALSE(editor.submit());
    editor.setField("endTime", "09:00");
    EXPECT_FALSE(editor.submit());
    editor.setField("endTime", "10:30");
    editor.setChoice("repeat", 2);
    editor.toggleWeekday(3);
    ASSERT_TRUE(editor.submit()) << editor.errorText().toStdString();
    ASSERT_EQ(actions.size(), 1U);
    const auto saved = std::get<core::ClientCalendarEdit>(actions.front());
    EXPECT_EQ(saved.schedule.timing.weekdays, (1U << 1) | (1U << 3));
    EXPECT_EQ(saved.schedule.timing.duration, minutes{30});
    const auto wire = ClientProtocol::request(core::ClientAction{actions.front()});
    EXPECT_EQ(wire.method, "calendar.save");
    EXPECT_FALSE(editor.submit());
    models.finishPlannerAction(actions.front(), true);
    EXPECT_FALSE(editor.active());
}
TEST(CalendarEditorTest, ScopeSelectionUsesSourceSeriesAnchorAndKeepsIndividualReplacementSeparate)
{
    ui::ClientModels models;
    models.setConnectionState(core::ClientConnectionState::Ready);
    ASSERT_TRUE(models.applyResult(core::ClientSnapshot{.serverTime = local_days{kThursday}, .timeZone = "Etc/UTC", .mainChatIdentifier = 1},
        models.sessionRevision(), models.viewRevision()));
    auto* calendar = models.calendar();
    calendar->setMode(0);
    ASSERT_TRUE(calendar->selectDate("2030-01-31"));
    core::Event series{.identifier = 1};
    core::setEventSchedule(series, meeting());
    auto replacement = series;
    replacement.title = "Спринт";
    replacement.date = kThursday;
    replacement.time = hours{14};
    ASSERT_TRUE(calendar->apply({kThursday, year{2030}/2/1, {series},
        {{replacement, kThursday, local_days{kThursday} + hours{14}, local_days{kThursday} + hours{15}, true}}}));
    ui::PlannerEditor editor{models};
    std::optional<core::ClientCalendarEdit> action;
    QObject::connect(&models, &ui::ClientModels::actionRequested, &models, [&action](const core::ClientAction& value) {
        action = std::get<core::ClientCalendarEdit>(std::get<core::ClientPlannerAction>(value));
    });
    editor.editOccurrence("1", "2030-01-31");
    editor.setChoice("scope", 2);
    ASSERT_TRUE(editor.submit()) << editor.errorText().toStdString();
    ASSERT_TRUE(action);
    EXPECT_EQ(action->scope, core::EventEditScope::All);
    EXPECT_EQ(action->schedule.date, kTuesday);
    EXPECT_EQ(action->schedule.title, meeting().title);
    EXPECT_EQ(action->schedule.repeat, core::EventRepeat::Weekly);
}

}
} // namespace msa::infra
