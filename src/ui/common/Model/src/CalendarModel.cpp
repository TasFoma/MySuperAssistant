#include "msa/ui/CalendarModel.h"

#include <QLocale>
#include <QTimeZone>

#include <algorithm>
#include <format>
#include <map>
#include <tuple>

namespace msa::ui {
namespace {
using namespace std::chrono;
constexpr int kDayMinutes{1440};
constexpr int kMinutesPerHour{60};
constexpr int kSlotMinutes{30};
constexpr int kWeekDays{7};
constexpr int kMonthCells{42};
constexpr int kAgendaDays{30};
constexpr int kClockRefreshMs{30000};

QDate qdate(year_month_day value)
{
    return {static_cast<int>(value.year()), static_cast<int>(static_cast<unsigned>(value.month())),
        static_cast<int>(static_cast<unsigned>(value.day()))};
}
year_month_day date(QDate value)
{
    return year{value.year()} / static_cast<unsigned>(value.month()) / static_cast<unsigned>(value.day());
}
QString iso(year_month_day value) { return qdate(value).toString(Qt::ISODate); }
local_seconds midnight(QDate value) { return local_seconds{sys_days{date(value)}.time_since_epoch()}; }
QDateTime datetime(local_seconds value)
{
    return QDateTime::fromSecsSinceEpoch(duration_cast<seconds>(value.time_since_epoch()).count(), QTimeZone::UTC);
}
}

CalendarModel::CalendarModel(QObject* parent) : QObject{parent}
{
    m_timer.setInterval(kClockRefreshMs);
    connect(&m_timer, &QTimer::timeout, this, &CalendarModel::changed);
    m_timer.start();
}
int CalendarModel::mode() const { return m_mode; }
int CalendarModel::filter() const { return m_filter; }
QString CalendarModel::selectedDate() const { return m_selected.toString(Qt::ISODate); }
QString CalendarModel::timeZone() const { return m_zone; }
bool CalendarModel::stale() const { return m_stale; }
bool CalendarModel::loaded() const { return m_loaded; }
bool CalendarModel::empty() const
{
    const auto visibleDays = days();

    return std::ranges::none_of(visibleDays, [](const QVariant& day) { return day.toMap()["count"].toInt() > 0; });
}
QDateTime CalendarModel::now() const
{
    return m_baseline.isValid() ? m_baseline.addMSecs(m_elapsed.elapsed()) : QDateTime::currentDateTime();
}
int CalendarModel::currentMinute() const { return now().time().hour() * kMinutesPerHour + now().time().minute(); }
QDate CalendarModel::rangeStart() const
{
    if (m_mode == 1) { return m_selected.addDays(1 - m_selected.dayOfWeek()); }
    if (m_mode == 2) {
        const QDate first{m_selected.year(), m_selected.month(), 1};
        return first.addDays(1 - first.dayOfWeek());
    }

    return m_selected;
}
QDate CalendarModel::rangeEnd() const
{
    return rangeStart().addDays(m_mode == 0 ? 1 : m_mode == 1 ? kWeekDays : m_mode == 2 ? kMonthCells : kAgendaDays);
}
QString CalendarModel::title() const
{
    const QLocale russian{QLocale::Russian};
    if (m_mode == 2) { return russian.standaloneMonthName(m_selected.month(), QLocale::LongFormat) + " " + QString::number(m_selected.year()); }
    if (m_mode == 0) { return russian.toString(m_selected, "d MMMM yyyy, ddd"); }

    return russian.toString(rangeStart(), "d MMM") + " — " + russian.toString(rangeEnd().addDays(-1), "d MMM yyyy");
}
void CalendarModel::setMode(int mode)
{
    if (mode < 0 || mode > 3 || m_mode == mode) { return; }
    m_mode = mode;
    refresh();
}
void CalendarModel::setFilter(int filter)
{
    if (filter < 0 || filter > 3 || m_filter == filter) { return; }
    m_filter = filter;
    emit changed();
}
void CalendarModel::shift(int direction)
{
    if (direction != -1 && direction != 1) { return; }
    const auto next = m_mode == 2 ? m_selected.addMonths(direction)
        : m_selected.addDays(direction * (m_mode == 0 ? 1 : m_mode == 1 ? kWeekDays : kAgendaDays));
    if (next.year() < 2 || next.year() > 9998) { return; }
    m_selected = next;
    refresh();
}
void CalendarModel::today()
{
    m_selected = now().date();
    refresh();
}
bool CalendarModel::selectDate(const QString& text)
{
    const auto value = QDate::fromString(text, Qt::ISODate);
    if (!value.isValid() || value.year() < 2 || value.year() > 9998 || value.toString(Qt::ISODate) != text) { return false; }
    m_selected = value;
    refresh();

    return true;
}
QString CalendarModel::slotTime(double fraction) const
{
    const auto minute = std::clamp(static_cast<int>(fraction * kDayMinutes / kSlotMinutes) * kSlotMinutes, 0, kDayMinutes - kSlotMinutes);

    return QTime{minute / kMinutesPerHour, minute % kMinutesPerHour}.toString("HH:mm");
}
void CalendarModel::activate()
{
    m_activated = true;
    refresh();
}
void CalendarModel::refresh()
{
    m_stale = true;
    emit changed();
    if (!m_activated) { return; }
    emit rangeRequested({.kind = core::ClientReadKind::CalendarRange, .date = date(rangeStart()), .endDate = date(rangeEnd())});
}
bool CalendarModel::apply(const core::ClientCalendarRange& range)
{
    if (range.from != date(rangeStart()) || range.to != date(rangeEnd())) { return false; }
    m_range = range;
    std::ranges::sort(m_range.occurrences, [](const core::CalendarOccurrence& left, const core::CalendarOccurrence& right) {
        if (left.utcStart && right.utcStart && left.utcStart != right.utcStart) { return left.utcStart < right.utcStart; }

        return std::tie(left.start, left.event.identifier, left.originalDate) < std::tie(right.start, right.event.identifier, right.originalDate);
    });
    m_stale = false;
    m_loaded = true;
    emit changed();

    return true;
}
void CalendarModel::restore(const core::ClientCalendarRange& range)
{
    m_range = range;
    m_loaded = true;
    m_stale = true;
    emit changed();
}
void CalendarModel::setMetadata(const std::string& zone, local_seconds serverTime)
{
    m_zone = QString::fromStdString(zone);
    m_baseline = QDateTime::fromSecsSinceEpoch(serverTime.time_since_epoch().count(), QTimeZone::UTC);
    m_elapsed.restart();
    if (!m_initialized) { m_selected = m_baseline.date(); m_initialized = true; }
    emit changed();
}
void CalendarModel::setTasks(const std::vector<core::Task>& tasks) { m_tasks = tasks; emit changed(); }
void CalendarModel::setStale(bool stale) { m_stale = stale; emit changed(); }
void CalendarModel::clear()
{
    m_range = {};
    m_tasks.clear();
    m_zone.clear();
    m_baseline = {};
    m_initialized = false;
    m_stale = true;
    m_loaded = false;
    emit changed();
}

QVariantMap CalendarModel::eventRow(const core::CalendarOccurrence& item, QDate day) const
{
    const auto start = datetime(item.start);
    const auto end = datetime(item.end);
    const auto allDay = !item.event.time;
    const auto from = std::clamp<int>(static_cast<int>(duration_cast<minutes>(item.start - midnight(day)).count()), 0, kDayMinutes);
    const auto until = std::clamp<int>(static_cast<int>(duration_cast<minutes>(item.end - midnight(day)).count()), 0, kDayMinutes);

    const auto repeatedHour = until <= from && item.utcStart && item.utcEnd;
    const auto visibleMinutes = repeatedHour ? static_cast<int>(duration_cast<minutes>(*item.utcEnd - *item.utcStart).count()) : until - from;

    return {{"identifier", QString::number(item.event.identifier)}, {"originalDate", iso(item.originalDate)},
        {"date", day.toString(Qt::ISODate)}, {"dateText", day.toString("dd.MM.yyyy")},
        {"originalDateText", qdate(item.originalDate).toString("dd.MM.yyyy")}, {"title", QString::fromStdString(item.event.title)},
        {"description", QString::fromStdString(item.event.description)}, {"kind", "event"}, {"done", false},
        {"allDay", allDay}, {"category", item.event.timing.category}, {"exception", item.exception},
        {"timeLabel", allDay ? QString{"Весь день"} : start.toString("HH:mm") + "–" + end.toString("HH:mm")
            + (start.date() != end.date() ? " · до " + end.toString("dd.MM") : QString{})
            + (repeatedHour ? " · перевод часов" : QString{})},
        {"zone", QString::fromStdString(item.event.timing.timeZone)}, {"minute", from}, {"minutes", visibleMinutes},
        {"lane", 0}, {"lanes", 1}};
}
QVariantList CalendarModel::days() const
{
    QVariantList result;
    const QLocale russian{QLocale::Russian};
    for (auto day = rangeStart(); day < rangeEnd(); day = day.addDays(1)) {
        QVariantList entries;
        if (m_filter < 2) {
            for (const auto& item : m_range.occurrences) {
                if (item.start < midnight(day.addDays(1)) && item.end > midnight(day)) { entries.append(eventRow(item, day)); }
            }
        }
        if (m_filter != 1) {
            for (const auto& task : m_tasks) {
                if (!task.dueDate || qdate(*task.dueDate) != day || (m_filter == 3 && task.done)) { continue; }
                entries.append(QVariantMap{{"identifier", QString::number(task.identifier)}, {"originalDate", ""},
                    {"date", day.toString(Qt::ISODate)}, {"dateText", day.toString("dd.MM.yyyy")}, {"title", QString::fromStdString(task.title)},
                    {"description", task.done ? "Выполнена" : "Без назначенного времени"}, {"kind", "task"},
                    {"done", task.done}, {"allDay", true}, {"category", 2}, {"exception", false}, {"timeLabel", "Задача"}});
            }
        }
        std::stable_partition(entries.begin(), entries.end(), [](const QVariant& entry) { return entry.toMap()["allDay"].toBool(); });
        QVariantList untimed;
        for (const auto& entry : entries) { if (entry.toMap()["allDay"].toBool()) { untimed.append(entry); } }
        result.append(QVariantMap{{"date", day.toString(Qt::ISODate)}, {"label", QString::number(day.day())},
            {"weekday", russian.toString(day, "ddd")}, {"heading", russian.toString(day, "dddd, d MMMM")},
            {"today", day == now().date()}, {"selected", day == m_selected}, {"inMonth", day.month() == m_selected.month()},
            {"entries", entries}, {"untimed", untimed}, {"count", entries.size()}});
    }

    return result;
}
QVariantList CalendarModel::blocks() const
{
    QVariantList result;
    const auto visibleDays = days();
    for (qsizetype dayIndex = 0; dayIndex < visibleDays.size(); ++dayIndex) {
        std::vector<QVariantMap> entries;
        for (const auto& item : visibleDays[dayIndex].toMap()["entries"].toList()) {
            if (!item.toMap()["allDay"].toBool()) { entries.push_back(item.toMap()); }
        }
        std::ranges::sort(entries, [](const QVariantMap& left, const QVariantMap& right) {
            return left["minute"].toInt() < right["minute"].toInt();
        });
        // В каждом связанном пересечениями участке делим ширину на максимальное число дорожек.
        std::vector<int> laneEnds;
        std::size_t clusterStart{0};
        int clusterEnd{-1};
        const auto finishCluster = [&entries, &laneEnds, &clusterStart](std::size_t end) {
            for (auto index = clusterStart; index < end; ++index) { entries[index]["lanes"] = static_cast<int>(laneEnds.size()); }
            clusterStart = end;
            laneEnds.clear();
        };
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto start = entries[index]["minute"].toInt();
            const auto end = start + entries[index]["minutes"].toInt();
            if (start >= clusterEnd) { finishCluster(index); clusterEnd = end; }
            auto lane = std::ranges::find_if(laneEnds, [start](int previous) { return previous <= start; });
            const auto number = static_cast<int>(lane - laneEnds.begin());
            if (lane == laneEnds.end()) { laneEnds.push_back(end); } else { *lane = end; }
            entries[index]["lane"] = number;
            entries[index]["dayIndex"] = static_cast<int>(dayIndex);
            clusterEnd = std::max(clusterEnd, end);
        }
        finishCluster(entries.size());
        for (const auto& item : entries) { result.append(item); }
    }

    return result;
}
std::optional<core::Event> CalendarModel::series(const QString& identifier) const
{
    const auto found = std::ranges::find_if(m_range.series, [&identifier](const core::Event& item) {
        return QString::number(item.identifier) == identifier;
    });

    return found == m_range.series.end() ? std::nullopt : std::optional{*found};
}
std::optional<core::CalendarOccurrence> CalendarModel::occurrence(const QString& identifier, const QString& originalDate) const
{
    const auto found = std::ranges::find_if(m_range.occurrences, [&identifier, &originalDate](const core::CalendarOccurrence& item) {
        return QString::number(item.event.identifier) == identifier && iso(item.originalDate) == originalDate;
    });

    return found == m_range.occurrences.end() ? std::nullopt : std::optional{*found};
}
bool CalendarModel::overlaps(const core::EventSchedule& schedule, const QString& identifier, const QString& originalDate) const
{
    if (!schedule.time) { return false; }
    const auto source = QTimeZone{schedule.timing.timeZone.empty() ? m_zone.toUtf8() : QByteArray::fromStdString(schedule.timing.timeZone)};
    const QTimeZone target{m_zone.toUtf8()};
    if (!source.isValid() || !target.isValid()) { return false; }
    const auto minutes = schedule.time->count();
    const QDateTime begin{qdate(schedule.date), QTime{static_cast<int>(minutes / kMinutesPerHour), static_cast<int>(minutes % kMinutesPerHour)}, source};
    const auto start = begin.toTimeZone(target);
    const auto civilEnd = datetime(midnight(qdate(schedule.date)) + *schedule.time + schedule.timing.duration);
    auto endInSource = QDateTime{civilEnd.date(), civilEnd.time(), source, QDateTime::TransitionResolution::RelativeToBefore};
    if (endInSource <= begin) { endInSource = begin.addSecs(schedule.timing.duration.count() * kMinutesPerHour); }
    const auto end = endInSource.toTimeZone(target);
    const auto localStart = midnight(start.date()) + hours{start.time().hour()} + std::chrono::minutes{start.time().minute()};
    const auto localEnd = midnight(end.date()) + hours{end.time().hour()} + std::chrono::minutes{end.time().minute()};

    return std::ranges::any_of(m_range.occurrences, [&identifier, &originalDate, localStart, localEnd, &begin, &end](const core::CalendarOccurrence& item) {
        if (!item.event.time || (QString::number(item.event.identifier) == identifier && (originalDate.isEmpty() || iso(item.originalDate) == originalDate))) { return false; }
        if (item.utcStart && item.utcEnd) {
            return item.utcStart->time_since_epoch().count() < end.toSecsSinceEpoch()
                && item.utcEnd->time_since_epoch().count() > begin.toSecsSinceEpoch();
        }

        return item.start < localEnd && item.end > localStart;
    });
}
} // namespace msa::ui
