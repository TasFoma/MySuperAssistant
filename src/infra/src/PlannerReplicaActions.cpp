#include "msa/infra/SqlitePlannerReplica.h"

#include "msa/infra/CalendarCodec.h"
#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QDateTime>
#include <QTimeZone>

#include <stdexcept>
#include <type_traits>

namespace msa::infra
{
namespace
{
template <typename ResultType> void accepted(const ResultType& result)
{
    std::visit([](const auto& value)
    {
        if constexpr (requires { value.reason; }) { throw std::invalid_argument{value.reason}; }
    }, result);
}
}
void SqlitePlannerReplica::execute(const core::ClientPlannerAction& action)
{
    std::visit([this](const auto& value)
    {
        using ActionType = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<ActionType, core::ClientSaveTask>)
        {
            if (value.identifier) { accepted(m_taskService.updateTask(*value.identifier, value.title, value.dueDate, value.priority)); }
            else { accepted(m_taskService.addTask(value.title, value.dueDate, value.priority)); }
        }
        else if constexpr (std::is_same_v<ActionType, core::ClientSaveEvent>)
        {
            if (value.identifier) { accepted(m_eventService.updateEvent(*value.identifier, value.title, value.date, value.time, value.description, value.repeat)); }
            else { accepted(m_eventService.addEvent(value.title, value.date, value.time, value.description, value.repeat)); }
        }
        else if constexpr (std::is_same_v<ActionType, core::ClientCalendarEdit>)
        {
            if (value.cancel) { accepted(m_eventService.cancelEvent(value.identifier.value(), value.scope, value.originalDate.value_or(value.schedule.date))); }
            else
            {
                if (const auto error = CalendarCodec::validateTime(value.schedule, "Etc/UTC")) { throw std::invalid_argument{*error}; }
                accepted(m_eventService.saveEvent(value.identifier, value.schedule, value.scope, value.originalDate));
            }
        }
        else if constexpr (std::is_same_v<ActionType, core::ClientCreateHabit>)
        { accepted(m_habitService.addHabit(value.name, value.target, value.unit, value.period)); }
        else if constexpr (std::is_same_v<ActionType, core::ClientLogHabit>)
        { accepted(m_habitService.logHabit(value.identifier, value.value)); }
        else if constexpr (std::is_same_v<ActionType, core::ClientCreateTimedReminder>)
        { accepted(m_reminderService.addTimed(value.title, value.dueAt)); }
        else if constexpr (std::is_same_v<ActionType, core::ClientCreateRecurringReminder>)
        { accepted(m_reminderService.addRecurring(value.title, value.interval)); }
        else if constexpr (std::is_same_v<ActionType, core::ClientCreatePlaceReminder>)
        { accepted(m_reminderService.addPlace(value.title, value.place)); }
        else
        {
            bool removed{false};
            switch (value.kind)
            {
            case core::ClientItemKind::Task: removed = m_tasks.remove(value.identifier); break;
            case core::ClientItemKind::Event: removed = m_events.remove(value.identifier); break;
            case core::ClientItemKind::Habit: removed = m_habits.remove(value.identifier); break;
            case core::ClientItemKind::Reminder: removed = m_reminders.remove(value.identifier); break;
            }
            if (!removed) { throw std::invalid_argument{"Запись не найдена."}; }
        }
    }, action);
}
void SqlitePlannerReplica::act(const core::ClientAction& action)
{
    m_database.transaction([this, &action]()
    {
        if (const auto* planner = std::get_if<core::ClientPlannerAction>(&action)) { execute(*planner); }
        else if (const auto* done = std::get_if<core::ClientSetTaskDone>(&action)) { accepted(m_taskService.setTaskDone(done->taskIdentifier, done->done)); }
        else { throw std::invalid_argument{"Действие не относится к локальному планировщику."}; }
        capture();
        if (const auto* planner = std::get_if<core::ClientPlannerAction>(&action))
        {
            if (std::holds_alternative<core::ClientCreateTimedReminder>(*planner)
                || std::holds_alternative<core::ClientCreateRecurringReminder>(*planner)
                || std::holds_alternative<core::ClientCreatePlaceReminder>(*planner))
            {
                auto query = detail::plannerQuery(m_database, "SELECT MAX(identifier) FROM reminders");
                if (detail::plannerNext(query)) { enableNotification(query.value(0).toLongLong(), true); }
            }
        }
    });
}
core::ClientSnapshot SqlitePlannerReplica::snapshot(const std::string& zone) const
{
    const auto today = std::chrono::year_month_day{std::chrono::sys_days{std::chrono::floor<std::chrono::days>(m_clock.now()).time_since_epoch()}};
    core::ClientSnapshot result{.serverTime = m_clock.now(), .timeZone = zone, .mainChatIdentifier = 1,
        .tasks = m_taskService.tasks(), .reminders = m_reminderService.activeReminders(), .habits = m_habitService.habits()};
    for (const auto& event : core::CalendarService{m_events, CalendarCodec::projection(QString::fromStdString(zone))}.eventsForDate(today)) { result.eventsToday.push_back({event, today}); }

    return result;
}
core::ClientCalendarRange SqlitePlannerReplica::calendar(const core::ClientReadRequest& request, const std::string& zone) const
{
    return {request.date, request.endDate, m_events.all(), core::CalendarService{m_events, CalendarCodec::projection(QString::fromStdString(zone))}.occurrences(request.date, request.endDate)};
}
std::vector<core::Reminder> SqlitePlannerReplica::reminders() const { return m_reminders.all(); }
std::vector<core::Reminder> SqlitePlannerReplica::checkDue()
{
    std::vector<core::Reminder> due;
    m_database.transaction([this, &due]()
    {
        std::vector<std::int64_t> identifiers;
        auto query = detail::plannerQuery(m_database, "SELECT records.local_id FROM replica_records records JOIN replica_notification notification ON notification.uuid = records.uuid WHERE records.kind = 'reminder' AND notification.enabled = 1");
        while (detail::plannerNext(query)) { identifiers.push_back(query.value(0).toLongLong()); }
        due = m_reminderService.checkDue(identifiers);
        for (const auto& item : due)
        {
            std::visit([this](const auto& value)
            {
                if constexpr (requires { value.dueAt; })
                {
                    const auto key = uuid("reminder", value.identifier);
                    static_cast<void>(detail::plannerQuery(m_database, "INSERT OR IGNORE INTO replica_delivery(uuid, due, title) VALUES (?, ?, ?)",
                        {key, QVariant::fromValue<qlonglong>(value.dueAt.time_since_epoch().count()), QString::fromStdString(value.title)}));
                }
            }, item);
        }
        capture();
    });

    return due;
}
void SqlitePlannerReplica::enableNotification(std::int64_t identifier, bool enabled)
{
    const auto key = uuid("reminder", identifier);
    if (key.isEmpty()) { throw std::invalid_argument{"Напоминание не найдено."}; }
    if (enabled) { static_cast<void>(detail::plannerQuery(m_database, "UPDATE replica_records SET dirty = 1 WHERE uuid = ?", {key})); }
    if (!enabled) { static_cast<void>(detail::plannerQuery(m_database, "DELETE FROM replica_delivery WHERE uuid = ? AND shown = 0", {key})); }
    static_cast<void>(detail::plannerQuery(m_database, "INSERT INTO replica_notification(uuid, enabled) VALUES (?, ?) ON CONFLICT(uuid) DO UPDATE SET enabled = excluded.enabled", {key, enabled}));
}
std::vector<core::ScheduledReminder> SqlitePlannerReplica::scheduled(const std::string& zone) const
{
    std::vector<core::ScheduledReminder> result;
    const QTimeZone timeZone{QByteArray::fromStdString(zone)};
    for (const auto& item : m_reminders.all())
    {
        const auto key = uuid("reminder", std::visit([](const auto& value) { return value.identifier; }, item));
        auto query = detail::plannerQuery(m_database, "SELECT enabled FROM replica_notification WHERE uuid = ?", {key});
        if (!detail::plannerNext(query) || !query.value(0).toBool()) { continue; }
        std::visit([&result, &key, &timeZone](const auto& value)
        {
            using ReminderType = std::decay_t<decltype(value)>;
            if constexpr (!std::is_same_v<ReminderType, core::PlaceReminder>)
            {
                if constexpr (std::is_same_v<ReminderType, core::TimedReminder>)
                { if (value.status != core::ReminderStatus::Pending) { return; } }
                const auto civil = QDateTime::fromSecsSinceEpoch(value.dueAt.time_since_epoch().count(), QTimeZone::UTC);
                const auto absolute = QDateTime{civil.date(), civil.time(), timeZone};
                result.push_back({key.toStdString(), value.title, std::chrono::sys_seconds{std::chrono::seconds{absolute.toSecsSinceEpoch()}}});
            }
        }, item);
    }

    auto tickets = detail::plannerQuery(m_database, "SELECT DISTINCT delivery.uuid, delivery.title FROM replica_delivery delivery JOIN replica_notification notification ON notification.uuid = delivery.uuid JOIN replica_records record ON record.uuid = delivery.uuid JOIN reminders reminder ON record.kind = 'reminder' AND record.local_id = reminder.identifier WHERE delivery.shown = 0 AND notification.enabled = 1");
    while (detail::plannerNext(tickets))
    {
        result.push_back({"delivery-" + tickets.value(0).toString().toStdString(), tickets.value(1).toString().toStdString(),
            std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now()) + std::chrono::minutes{1}});
    }

    return result;
}

std::vector<std::int64_t> SqlitePlannerReplica::serverReminderIdentifiers() const
{
    std::vector<std::int64_t> result;
    auto query = detail::plannerQuery(m_database, "SELECT reminder.identifier FROM reminders reminder WHERE NOT EXISTS (SELECT 1 FROM replica_records record JOIN replica_notification notification ON notification.uuid = record.uuid WHERE record.kind = 'reminder' AND record.local_id = reminder.identifier)");
    while (detail::plannerNext(query)) { result.push_back(query.value(0).toLongLong()); }

    return result;
}

}
