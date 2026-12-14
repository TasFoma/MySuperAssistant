#include "msa/client/OfflinePlanner.h"

#include "msa/infra/CalendarCodec.h"
#include "msa/infra/PlatformReminderScheduler.h"
#include "msa/infra/ProtocolPayload.h"
#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimeZone>
#include <stdexcept>
#include <utility>

namespace msa::client
{
namespace
{
constexpr int kPollIntervalMilliseconds{2000};

QJsonObject legacyBody(const infra::PlannerOutboxEntry& entry, const infra::PlannerClock& clock)
{
    auto body = entry.request.params;
    if (entry.request.method == "task.create")
    {
        body["done"] = false;
        body["created_at"] = infra::ProtocolPayload::localDateTime(clock.now());
    }
    else if (entry.request.method == "calendar.save")
    {
        body = {{"schedule", body.value("schedule")}, {"exceptions", QJsonArray{}}, {"segments", QJsonArray{}}};
    }
    else if (entry.request.method == "event.create")
    {
        const auto day = QDate::fromString(body.value("date").toString(), Qt::ISODate);
        const auto time = QTime::fromString(body.value("time").toString(), "HH:mm");
        const QStringList repeats{"None", "Daily", "Weekly", "Monthly"};
        core::Event event{.identifier = 1,
                          .title = body.value("title").toString().toStdString(),
                          .date = std::chrono::year{day.year()} / static_cast<unsigned>(day.month()) /
                                  static_cast<unsigned>(day.day()),
                          .description = body.value("description").toString().toStdString(),
                          .repeat = static_cast<core::EventRepeat>(repeats.indexOf(body.value("repeat").toString()))};
        if (time.isValid())
        {
            event.time = std::chrono::minutes{time.hour() * 60 + time.minute()};
        }
        body = infra::CalendarCodec::event(event);
        body.remove("id");
    }
    else if (entry.request.method == "reminder.create")
    {
        if (body.value("kind") == "Recurring")
        {
            body["due_at"] = infra::ProtocolPayload::localDateTime(
                clock.now() + std::chrono::minutes{body.value("interval_minutes").toInt()});
        }
        else
        {
            body["status"] = "Pending";
            if (body.value("kind") == "Place")
            {
                body["coordinates"] = QJsonValue::Null;
            }
        }
    }

    return body;
}
QJsonObject legacyClock(QJsonObject body, const QString& zone)
{
    const auto key = body.contains("created_at") ? QString{"created_at"}
                     : body.contains("due_at")   ? QString{"due_at"}
                                                 : QString{};
    if (!key.isEmpty())
    {
        const auto civil = QDateTime::fromString(body.value(key).toString(), Qt::ISODate);
        body[key] =
            QDateTime{civil.date(), civil.time(), QTimeZone{zone.toUtf8()}}.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss");
        body["clock"] = "UTC";
    }

    return body;
}
QString itemKind(const QString& method)
{
    return method == "task.create"       ? "task"
           : method == "habit.create"    ? "habit"
           : method == "reminder.create" ? "reminder"
                                         : "event";
}
} // namespace
OfflinePlanner::OfflinePlanner(ui::ClientModels& models, QString path, QObject* parent, bool systemDelivery,
                               core::ReminderScheduler* scheduler) :
    QObject{parent}, m_models{models}, m_path{std::move(path)}, m_scheduler{scheduler}
{
    if (systemDelivery && !scheduler)
    {
        m_ownedScheduler = infra::makePlatformReminderScheduler();
        m_scheduler = m_ownedScheduler.get();
    }
    connect(&models, &ui::ClientModels::localPlannerActionRequested, this,
            [this](const core::ClientAction& action) { act(action); });
    connect(&models, &ui::ClientModels::localPlannerReadRequested, this,
            [this](const core::ClientReadRequest& request) { read(request); });
    connect(&models, &ui::ClientModels::plannerRetryRequested, this,
            [this]()
            {
                emit syncRequested();
                refreshSchedule();
            });
    connect(&models, &ui::ClientModels::plannerConflictRequested, this, &OfflinePlanner::onConflictRequested);
    connect(&models, &ui::ClientModels::reminderDeviceRequested, this, &OfflinePlanner::onReminderDeviceRequested);
    m_timer.setInterval(kPollIntervalMilliseconds);
    connect(&m_timer, &QTimer::timeout, this, [this]() { poll(); });
}
void OfflinePlanner::configure(const core::ClientPreferences& preferences)
{
    const auto identity = QJsonDocument{QJsonArray{QString::fromStdString(preferences.host), preferences.port,
                                                   QString::fromStdString(preferences.token)}}
                              .toJson(QJsonDocument::Compact);
    const auto account =
        preferences.host.empty() || preferences.token.empty() || preferences.port == 0
            ? QString{"unconfigured"}
            : QString::fromLatin1(QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex());
    if (m_replica && account == m_account)
    {
        return;
    }
    try
    {
        if (!QDir{}.mkpath(QFileInfo{m_path}.absolutePath()))
        {
            throw std::runtime_error{"Не удалось открыть каталог."};
        }
        if (!m_store)
        {
            m_store = std::make_unique<infra::SqlitePlannerOutbox>(m_path);
        }
        if (m_replica && account != m_account && m_scheduler)
        {
            static_cast<void>(m_scheduler->replace(m_replicaPath.toStdString(), m_clock.zone().toStdString(), {}));
        }
        m_replica.reset();
        m_database.reset();
        if (!m_account.isEmpty() && account != m_account)
        {
            const auto unknown = m_models.errorEffect() == "unknown";
            const auto message = m_models.errorText();
            m_models.resetServerData();
            if (unknown)
            {
                m_models.setError(message, "unknown");
            }
        }
        m_account = account;
        if (account != "unconfigured")
        {
            m_store->claimUnassigned(account);
        }
        m_replicaPath = QFileInfo{m_path}.absoluteDir().filePath(m_store->replicaFile(account));
        const auto existed = QFileInfo::exists(m_replicaPath);
        m_database = std::make_unique<infra::SqliteDatabase>(m_replicaPath, infra::localPlannerMigrations());
        if (existed)
        {
            auto query =
                infra::detail::plannerQuery(*m_database, "SELECT time_zone FROM replica_state WHERE singleton = 1");
            if (infra::detail::plannerNext(query))
            {
                m_clock.setZone(query.value(0).toString());
            }
        }
        else
        {
            static_cast<void>(
                infra::detail::plannerQuery(*m_database, "UPDATE replica_state SET time_zone = ?", {m_clock.zone()}));
        }
        m_replica =
            std::make_unique<infra::SqlitePlannerReplica>(*m_database, m_clock, false, m_clock.zone().toStdString());
        migrate();
        m_replica->capture();
        m_models.setPlannerQueue(true, m_replica->status());
        publish();
        m_models.calendar()->refresh();
        refreshSchedule();
        m_timer.start();
    }
    catch (const std::exception&)
    {
        m_replica.reset();
        m_database.reset();
        m_models.setPlannerQueue(false, {});
        syncError("Не удалось открыть локальный планировщик. Прежние файлы сохранены.");
    }
}
void OfflinePlanner::migrate()
{
    for (const auto& result : m_store->cached(m_account))
    {
        if (const auto* snapshot = std::get_if<core::ClientSnapshot>(&result))
        {
            for (const auto& item : snapshot->tasks)
            {
                auto value = infra::ProtocolPayload::object(item);
                value.remove("id");
                m_replica->seed("cache-task-" + QString::number(item.identifier), "task",
                                legacyClock(value, QString::fromStdString(snapshot->timeZone)),
                                QString::number(item.identifier));
            }
            for (const auto& item : snapshot->habits)
            {
                auto value = infra::ProtocolPayload::object(item.habit);
                value.remove("id");
                m_replica->seed("cache-habit-" + QString::number(item.habit.identifier), "habit", value,
                                QString::number(item.habit.identifier));
            }
            for (const auto& item : snapshot->reminders)
            {
                auto value = infra::ProtocolPayload::object(item);
                const auto identifier = value.take("id").toString();
                m_replica->seed("cache-reminder-" + identifier, "reminder",
                                legacyClock(value, QString::fromStdString(snapshot->timeZone)), identifier);
            }
        }
        if (const auto* range = std::get_if<core::ClientCalendarRange>(&result))
        {
            for (const auto& item : range->series)
            {
                auto value = infra::CalendarCodec::event(item);
                value.remove("id");
                m_replica->seed("cache-event-" + QString::number(item.identifier), "event", value,
                                QString::number(item.identifier));
            }
        }
    }
    for (const auto& entry : m_store->entries(m_account))
    {
        m_replica->seed(entry.operationId, itemKind(entry.request.method), legacyBody(entry, m_clock), entry.serverId,
                        entry.operationId);
    }
}
void OfflinePlanner::act(const core::ClientAction& action)
{
    const auto* planner = std::get_if<core::ClientPlannerAction>(&action);
    try
    {
        if (!m_replica)
        {
            throw std::runtime_error{"Локальное хранилище недоступно."};
        }
        m_replica->act(action);
    }
    catch (const std::exception& error)
    {
        if (planner)
        {
            m_models.finishPlannerAction(*planner, false, QString::fromUtf8(error.what()), "none");
        }
        else
        {
            m_models.setError(QString::fromUtf8(error.what()));
        }
        return;
    }
    if (planner)
    {
        m_models.finishPlannerAction(*planner, true);
    }
    try
    {
        publishChange();
    }
    catch (const std::exception&)
    {
        syncError("Изменение сохранено; не удалось обновить представление.");
    }
}
void OfflinePlanner::read(const core::ClientReadRequest& request)
{
    if (!m_replica)
    {
        return;
    }
    try
    {
        if (request.kind == core::ClientReadKind::CalendarRange)
        {
            m_range = request;
            m_models.applyLocalCalendar(m_replica->calendar(request, m_clock.zone().toStdString()));
        }
        else
        {
            publish();
        }
    }
    catch (const std::exception&)
    {
        syncError("Не удалось прочитать местный календарь.");
    }
}
void OfflinePlanner::publish()
{
    m_models.applyLocalPlanner(m_replica->snapshot(m_clock.zone().toStdString()));
    if (m_range)
    {
        m_models.applyLocalCalendar(m_replica->calendar(*m_range, m_clock.zone().toStdString()));
    }
    m_models.setPlannerQueue(true, m_replica->status());
}
void OfflinePlanner::publishChange()
{
    publish();
    refreshSchedule();
    emit syncRequested();
}
void OfflinePlanner::onConflictRequested(const QString& uuid, bool keepLocal)
{
    if (!m_replica)
    {
        return;
    }
    try
    {
        m_replica->resolve(uuid, keepLocal);
        publishChange();
    }
    catch (const std::exception&)
    {
        syncError("Не удалось сохранить выбор версии.");
    }
}
void OfflinePlanner::onReminderDeviceRequested(qlonglong identifier, bool enabled)
{
    if (!m_replica)
    {
        return;
    }
    try
    {
        m_replica->enableNotification(identifier, enabled);
        refreshSchedule();
    }
    catch (const std::exception&)
    {
        syncError("Не удалось изменить устройство уведомления.");
    }
}
bool OfflinePlanner::available() const
{
    return m_replica != nullptr;
}
QJsonObject OfflinePlanner::pending()
{
    return m_replica ? m_replica->pending() : QJsonObject{};
}
QJsonObject OfflinePlanner::pullRequest() const
{
    return m_replica ? m_replica->pullRequest() : QJsonObject{};
}
void OfflinePlanner::accept(const QJsonObject& result)
{
    m_replica->accept(result);
    publish();
    refreshSchedule();
}
void OfflinePlanner::merge(const QJsonObject& result)
{
    m_replica->merge(result);
    publish();
    refreshSchedule();
}
void OfflinePlanner::syncError(const QString& message)
{
    m_models.setPlannerSyncError(message);
}
void OfflinePlanner::refreshSchedule()
{
    if (!m_replica)
    {
        return;
    }
    const auto entries = m_replica->scheduled(m_clock.zone().toStdString());
    auto history = infra::detail::plannerQuery(*m_database, "SELECT COUNT(*) FROM replica_notification");
    const auto usedDelivery = infra::detail::plannerNext(history) && history.value(0).toInt() > 0;
    if (entries.empty() && !usedDelivery)
    {
        m_scheduleError.clear();
        m_models.setReminderDeliveryStatus({});
        return;
    }
    if (m_scheduler)
    {
        m_scheduleError = QString::fromStdString(
            m_scheduler->replace(m_replicaPath.toStdString(), m_clock.zone().toStdString(), entries));
    }
    else
    {
        m_scheduleError = entries.empty() ? QString{} : QString{"Системный адаптер уведомлений не подключён."};
    }
    m_models.setReminderDeliveryStatus(m_scheduleError);
}
void OfflinePlanner::poll()
{
    if (!m_database)
    {
        return;
    }
    try
    {
        auto query = infra::detail::plannerQuery(*m_database, "PRAGMA data_version");
        const auto version = infra::detail::plannerNext(query) ? query.value(0).toInt() : m_dataVersion;
        const auto day = infra::ProtocolPayload::localDateTime(m_clock.now()).first(10);
        if (version != m_dataVersion || day != m_day)
        {
            m_dataVersion = version;
            m_day = day;
            m_replica->capture();
            publishChange();
        }
        else if (!m_scheduleError.isEmpty())
        {
            refreshSchedule();
        }
    }
    catch (const std::exception&)
    {
        syncError("Не удалось обновить местный планировщик.");
    }
}
} // namespace msa::client
