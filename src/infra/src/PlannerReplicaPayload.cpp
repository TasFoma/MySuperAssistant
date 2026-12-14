#include "msa/infra/SqlitePlannerReplica.h"

#include "msa/infra/CalendarCodec.h"
#include "msa/infra/ClientProtocol.h"
#include "msa/infra/ProtocolPayload.h"
#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QDate>
#include <QDateTime>
#include <QTimeZone>
#include <cmath>
#include <stdexcept>

namespace msa::infra
{
using detail::plannerNext;
using detail::plannerQuery;
QJsonObject SqlitePlannerReplica::payload(const QString& kind, std::int64_t identifier) const
{
    QJsonObject result;
    if (kind == "task") { if (const auto item = m_tasks.find(identifier)) { result = ProtocolPayload::object(*item); } }
    else if (kind == "event") { if (const auto item = m_events.find(identifier)) { result = CalendarCodec::event(*item); } }
    else if (kind == "habit") { if (const auto item = m_habits.find(identifier)) { result = ProtocolPayload::object(*item); } }
    else if (kind == "reminder") { if (const auto item = m_reminders.find(identifier)) { result = ProtocolPayload::object(*item); } }
    else if (kind == "log")
    {
        auto query = plannerQuery(m_database, "SELECT habit_identifier, year, month, day, value FROM habit_logs WHERE identifier = ?", {QVariant::fromValue<qlonglong>(identifier)});
        if (plannerNext(query))
        {
            result = {{"habit_uuid", uuid("habit", query.value(0).toLongLong())},
                {"date", QDate{query.value(1).toInt(), query.value(2).toInt(), query.value(3).toInt()}.toString(Qt::ISODate)},
                {"value", query.value(4).toDouble()}};
        }
    }
    else { throw std::invalid_argument{"Неизвестный вид записи."}; }
    result.remove("id");
    const auto clockField = kind == "reminder" && result.contains("due_at") ? QString{"due_at"}
        : kind == "task" ? QString{"created_at"} : QString{};
    if (!result.isEmpty() && !clockField.isEmpty())
    {
        const auto civil = QDateTime::fromString(result[clockField].toString(), Qt::ISODate);
        result[clockField] = QDateTime{civil.date(), civil.time(), QTimeZone{QByteArray::fromStdString(m_zone)}}.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss");
        result["clock"] = "UTC";
    }

    return result;
}
std::int64_t SqlitePlannerReplica::install(const QString& kind, std::int64_t identifier, const QJsonValue& value)
{
    if (value.isNull())
    {
        if (kind == "task") { static_cast<void>(m_tasks.remove(identifier)); }
        else if (kind == "event") { static_cast<void>(m_events.remove(identifier)); }
        else if (kind == "habit") { static_cast<void>(m_habits.remove(identifier)); }
        else if (kind == "reminder") { static_cast<void>(m_reminders.remove(identifier)); }
        else if (kind == "log") { static_cast<void>(plannerQuery(m_database, "DELETE FROM habit_logs WHERE identifier = ?", {QVariant::fromValue<qlonglong>(identifier)})); }
        else { throw std::invalid_argument{"Неизвестный вид записи."}; }

        return identifier;
    }
    if (!value.isObject() || value.toObject().isEmpty()) { throw std::invalid_argument{"Неверная запись планировщика."}; }
    auto object = value.toObject();
    if (object.contains("clock"))
    {
        if (object.take("clock") != "UTC") { throw std::invalid_argument{"Неизвестная шкала времени."}; }
        const auto field = kind == "task" ? QString{"created_at"} : QString{"due_at"};
        const auto absolute = QDateTime::fromString(object[field].toString() + "Z", Qt::ISODate);
        if (!absolute.isValid()) { throw std::invalid_argument{"Неверный абсолютный срок."}; }
        object[field] = absolute.toTimeZone(QTimeZone{QByteArray::fromStdString(m_zone)}).toString("yyyy-MM-dd'T'HH:mm:ss");
    }
    if (kind == "event")
    {
        object["id"] = "1";
        auto item = CalendarCodec::readEvent(object);
        if (const auto error = CalendarCodec::validateTime(core::eventSchedule(item), "Etc/UTC")) { throw std::invalid_argument{*error}; }
        item.identifier = identifier;
        if (identifier != 0 && m_events.find(identifier)) { static_cast<void>(m_events.update(item)); return identifier; }
        item.identifier = 0;

        return m_events.add(item);
    }
    if (kind == "log")
    {
        if (object.size() != 3 || !object["habit_uuid"].isString() || !object["value"].isDouble()
            || !std::isfinite(object["value"].toDouble()) || object["value"].toDouble() <= 0)
        { throw std::invalid_argument{"Неверная отметка привычки."}; }
        const auto day = QDate::fromString(object["date"].toString(), Qt::ISODate);
        if (!day.isValid() || day.toString(Qt::ISODate) != object["date"].toString()) { throw std::invalid_argument{"Неверная дата отметки."}; }
        auto parent = plannerQuery(m_database, "SELECT local_id FROM replica_records WHERE uuid = ? AND kind = 'habit'", {object["habit_uuid"].toString()});
        if (!plannerNext(parent) || !m_habits.find(parent.value(0).toLongLong())) { return 0; }
        if (identifier != 0) { return identifier; }
        const auto created = m_habits.addLog({0, parent.value(0).toLongLong(),
            std::chrono::year{day.year()}/static_cast<unsigned>(day.month())/static_cast<unsigned>(day.day()), object["value"].toDouble()});
        if (!created) { throw std::invalid_argument{"Привычка недоступна."}; }

        return *created;
    }
    object["id"] = "1";
    QJsonObject envelope{{"server_time", "2000-01-01T00:00:00"}, {"time_zone", "Etc/UTC"}, {"main_chat_id", "1"},
        {"tasks", QJsonArray{}}, {"events_today", QJsonArray{}}, {"habits", QJsonArray{}}, {"reminders", QJsonArray{}}};
    if (kind == "task") { envelope["tasks"] = QJsonArray{object}; }
    else if (kind == "reminder") { envelope["reminders"] = QJsonArray{object}; }
    else if (kind == "habit") { envelope["habits"] = QJsonArray{QJsonObject{{"habit", object}, {"progress", 0}}}; }
    else { throw std::invalid_argument{"Неизвестный вид записи."}; }
    const auto decoded = std::get<core::ClientSnapshot>(ClientProtocol::decode({}, envelope));
    if (kind == "task")
    {
        auto item = decoded.tasks.at(0);
        item.identifier = identifier;
        if (identifier != 0 && m_tasks.find(identifier))
        {
            const auto checked = m_taskService.updateTask(identifier, item.title, item.dueDate, item.priority);
            if (const auto* error = std::get_if<core::TaskRejection>(&checked)) { throw std::invalid_argument{error->reason}; }
            static_cast<void>(m_tasks.update(item));
            return identifier;
        }
        const auto created = m_taskService.addTask(item.title, item.dueDate, item.priority);
        if (const auto* error = std::get_if<core::TaskRejection>(&created)) { throw std::invalid_argument{error->reason}; }
        item.identifier = std::get<std::int64_t>(created);
        static_cast<void>(m_tasks.update(item));

        return item.identifier;
    }
    if (kind == "habit")
    {
        auto item = decoded.habits.at(0).habit;
        item.identifier = identifier;
        if (identifier != 0 && m_habits.find(identifier)) { static_cast<void>(m_habits.update(item)); return identifier; }
        item.identifier = 0;

        return m_habits.add(item);
    }
    auto item = decoded.reminders.at(0);
    std::visit([identifier](auto& reminder) { reminder.identifier = identifier; }, item);
    if (identifier != 0 && m_reminders.find(identifier)) { static_cast<void>(m_reminders.update(item)); return identifier; }
    std::visit([](auto& reminder) { reminder.identifier = 0; }, item);

    return m_reminders.add(item);
}
}
