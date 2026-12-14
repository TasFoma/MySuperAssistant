#include "msa/infra/CalendarCodec.h"

#include "msa/infra/ProtocolPayload.h"

#include <QDateTime>
#include <QJsonArray>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace msa::infra {
namespace {
using namespace std::chrono;
constexpr int kMinutesPerHour{60};
constexpr int kMaximumRecords{10000};

void require(bool condition)
{
    if (!condition) { throw std::invalid_argument{"Некорректные данные календаря."}; }
}
int integer(const QJsonValue& value, int minimum, int maximum)
{
    const auto number = value.toDouble(-1);
    require(value.isDouble() && std::isfinite(number) && std::floor(number) == number
        && number >= minimum && number <= maximum);

    return static_cast<int>(number);
}
year_month_day date(const QJsonValue& value)
{
    const auto parsed = QDate::fromString(value.toString(), Qt::ISODate);
    require(value.isString() && parsed.isValid() && parsed.toString(Qt::ISODate) == value.toString()
        && parsed.year() >= 1 && parsed.year() <= 9999);

    return year{parsed.year()} / static_cast<unsigned>(parsed.month()) / static_cast<unsigned>(parsed.day());
}
QDate qdate(year_month_day value)
{
    return {static_cast<int>(value.year()), static_cast<int>(static_cast<unsigned>(value.month())),
        static_cast<int>(static_cast<unsigned>(value.day()))};
}
QDateTime zoned(local_seconds value, const QTimeZone& zone, QDateTime::TransitionResolution resolution)
{
    const auto day = floor<days>(value);
    const auto minutes = duration_cast<std::chrono::minutes>(value - day).count();

    return {qdate(year_month_day{sys_days{day.time_since_epoch()}}),
        QTime{static_cast<int>(minutes / kMinutesPerHour), static_cast<int>(minutes % kMinutesPerHour)}, zone, resolution};
}
local_seconds local(const QDateTime& value)
{
    const auto day = value.date();

    return local_seconds{sys_days{year{day.year()} / static_cast<unsigned>(day.month())
        / static_cast<unsigned>(day.day())}.time_since_epoch()}
        + hours{value.time().hour()} + minutes{value.time().minute()};
}
}

QJsonObject CalendarCodec::schedule(const core::EventSchedule& value)
{
    core::Event temporary{.identifier = 1};
    core::setEventSchedule(temporary, value);
    auto result = ProtocolPayload::object(temporary);
    result.remove("id");
    result["duration_minutes"] = static_cast<int>(value.timing.duration.count());
    result["time_zone"] = QString::fromStdString(value.timing.timeZone);
    result["category"] = value.timing.category;
    result["interval"] = value.timing.interval;
    result["weekdays"] = static_cast<int>(value.timing.weekdays);
    result["until"] = value.timing.until ? QJsonValue{ProtocolPayload::date(*value.timing.until)} : QJsonValue{QJsonValue::Null};

    return result;
}

core::EventSchedule CalendarCodec::readSchedule(const QJsonObject& value)
{
    require(value["title"].isString() && value["description"].isString() && value["time_zone"].isString());
    const QStringList repeats{"None", "Daily", "Weekly", "Monthly"};
    require(repeats.contains(value["repeat"].toString()));
    core::EventSchedule result{.title = value["title"].toString().toStdString(), .date = date(value["date"]),
        .description = value["description"].toString().toStdString(),
        .repeat = static_cast<core::EventRepeat>(repeats.indexOf(value["repeat"].toString()))};
    if (!value["time"].isNull()) {
        const auto parsed = QTime::fromString(value["time"].toString(), "HH:mm");
        require(value["time"].isString() && parsed.isValid() && parsed.toString("HH:mm") == value["time"].toString());
        result.time = hours{parsed.hour()} + minutes{parsed.minute()};
    }
    result.timing = {.duration = minutes{integer(value["duration_minutes"], 0, 7 * 24 * 60)},
        .timeZone = value["time_zone"].toString().toStdString(), .category = integer(value["category"], 0, 3),
        .interval = integer(value["interval"], 1, 366), .weekdays = static_cast<unsigned>(integer(value["weekdays"], 0, 127))};
    if (!value["until"].isNull()) { result.timing.until = date(value["until"]); }
    require(!core::validateEventSchedule(result) && schedule(result) == value);

    return result;
}

QJsonObject CalendarCodec::event(const core::Event& value)
{
    QJsonArray exceptions;
    for (const auto& item : value.exceptions) {
        exceptions.append(QJsonObject{{"original_date", ProtocolPayload::date(item.originalDate)}, {"cancelled", item.cancelled},
            {"replacement", item.cancelled ? QJsonValue{QJsonValue::Null} : QJsonValue{schedule(item.replacement)}}});
    }
    QJsonArray segments;
    for (const auto& item : value.segments) {
        segments.append(QJsonObject{{"from", ProtocolPayload::date(item.from)}, {"cancelled", item.cancelled},
            {"schedule", schedule(item.schedule)}});
    }

    return {{"id", QString::number(value.identifier)}, {"schedule", schedule(core::eventSchedule(value))},
        {"exceptions", exceptions}, {"segments", segments}};
}

core::Event CalendarCodec::readEvent(const QJsonObject& value)
{
    bool valid{false};
    const auto identifier = value["id"].toString().toLongLong(&valid);
    require(valid && identifier >= 0 && QString::number(identifier) == value["id"].toString());
    core::Event result{.identifier = identifier};
    core::setEventSchedule(result, readSchedule(value["schedule"].toObject()));
    require(value["exceptions"].isArray() && value["segments"].isArray()
        && value["exceptions"].toArray().size() <= kMaximumRecords && value["segments"].toArray().size() <= kMaximumRecords);
    std::set<year_month_day> keys;
    for (const auto& item : value["exceptions"].toArray()) {
        const auto object = item.toObject();
        require(object["cancelled"].isBool());
        const auto original = date(object["original_date"]);
        require(keys.insert(original).second);
        const auto cancelled = object["cancelled"].toBool();
        require(!cancelled || object["replacement"].isNull());
        result.exceptions.push_back({original, cancelled, cancelled ? core::EventSchedule{} : readSchedule(object["replacement"].toObject())});
    }
    std::optional<year_month_day> previous;
    for (const auto& item : value["segments"].toArray()) {
        const auto object = item.toObject();
        const auto from = date(object["from"]);
        require(object["cancelled"].isBool() && (!previous || from > *previous));
        result.segments.push_back({from, object["cancelled"].toBool(), readSchedule(object["schedule"].toObject())});
        previous = from;
    }
    require(event(result) == value);

    return result;
}

QJsonObject CalendarCodec::occurrence(const core::CalendarOccurrence& value)
{
    return {{"event", event(value.event)}, {"original_date", ProtocolPayload::date(value.originalDate)},
        {"start", ProtocolPayload::localDateTime(time_point_cast<seconds>(value.start))},
        {"end", ProtocolPayload::localDateTime(time_point_cast<seconds>(value.end))}, {"exception", value.exception},
        {"utc_start", value.utcStart ? QJsonValue{QDateTime::fromSecsSinceEpoch(value.utcStart->time_since_epoch().count(), QTimeZone::UTC).toString(Qt::ISODate)} : QJsonValue{QJsonValue::Null}},
        {"utc_end", value.utcEnd ? QJsonValue{QDateTime::fromSecsSinceEpoch(value.utcEnd->time_since_epoch().count(), QTimeZone::UTC).toString(Qt::ISODate)} : QJsonValue{QJsonValue::Null}}};
}

core::CalendarOccurrence CalendarCodec::readOccurrence(const QJsonObject& value)
{
    const auto start = QDateTime::fromString(value["start"].toString() + "Z", Qt::ISODate);
    const auto end = QDateTime::fromString(value["end"].toString() + "Z", Qt::ISODate);
    require(start.isValid() && end.isValid() && value["exception"].isBool());
    core::CalendarOccurrence result{readEvent(value["event"].toObject()), date(value["original_date"]),
        local(start), local(end), value["exception"].toBool()};
    require(value["utc_start"].isNull() == value["utc_end"].isNull());
    if (!value["utc_start"].isNull()) {
        const auto utcStart = QDateTime::fromString(value["utc_start"].toString(), Qt::ISODate);
        const auto utcEnd = QDateTime::fromString(value["utc_end"].toString(), Qt::ISODate);
        require(utcStart.isValid() && utcEnd.isValid() && utcEnd > utcStart);
        result.utcStart = sys_seconds{seconds{utcStart.toSecsSinceEpoch()}};
        result.utcEnd = sys_seconds{seconds{utcEnd.toSecsSinceEpoch()}};
    } else { require(end > start); }
    require(occurrence(result) == value);

    return result;
}

core::CalendarProjection CalendarCodec::projection(const QString& displayZone)
{
    const QTimeZone target{displayZone.toUtf8()};
    require(target.isValid());

    return [target](local_seconds start, minutes duration, const std::string& name) {
        const auto source = name.empty() ? target : QTimeZone{QByteArray::fromStdString(name)};
        require(source.isValid());
        const auto begin = zoned(start, source, QDateTime::TransitionResolution::RelativeToBefore);
        auto end = zoned(start + duration, source, QDateTime::TransitionResolution::RelativeToBefore);
        if (end <= begin) { end = begin.addSecs(duration.count() * kMinutesPerHour); }

        return core::CalendarProjectedTime{local(begin.toTimeZone(target)), local(end.toTimeZone(target)),
            sys_seconds{seconds{begin.toSecsSinceEpoch()}}, sys_seconds{seconds{end.toSecsSinceEpoch()}}};
    };
}

std::optional<std::string> CalendarCodec::validateTime(const core::EventSchedule& schedule, const QString& serverZone)
{
    const QTimeZone zone{schedule.timing.timeZone.empty() ? serverZone.toUtf8() : QByteArray::fromStdString(schedule.timing.timeZone)};
    if (!zone.isValid()) { return "Неизвестный часовой пояс. Укажите IANA-зону, например Asia/Novosibirsk."; }
    if (!schedule.time) { return std::nullopt; }
    const auto start = local_seconds{sys_days{schedule.date}.time_since_epoch()} + *schedule.time;
    // Не существующие при переводе часов явно введённые минуты не нормализуются молча.
    for (const auto value : {start, start + schedule.timing.duration}) {
        const auto resolved = zoned(value, zone, QDateTime::TransitionResolution::RelativeToBefore);
        if (!resolved.isValid() || local(resolved) != value) { return "Это местное время пропущено переводом часов. Выберите другое время."; }
    }

    return std::nullopt;
}
} // namespace msa::infra
