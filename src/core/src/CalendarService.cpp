#include "msa/core/CalendarService.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace msa::core {
namespace {
using namespace std::chrono;
constexpr auto kMaximumRange = days{62};
// Продолжительность ограничена неделей, ещё два дня покрывают разницу IANA-зон.
constexpr auto kLookBehind = days{9};
constexpr auto kLookAhead = days{2};

local_seconds midnight(year_month_day date)
{
    return local_seconds{sys_days{date}.time_since_epoch()};
}
}

CalendarService::CalendarService(const EventRepository& repository, CalendarProjection projection)
    : m_repository{repository}, m_projection{std::move(projection)}
{
}

std::vector<CalendarOccurrence> CalendarService::occurrences(year_month_day from, year_month_day to) const
{
    if (!from.ok() || !to.ok() || to <= from || sys_days{to} - sys_days{from} > kMaximumRange) { return {}; }
    const auto rangeStart = midnight(from);
    const auto rangeEnd = midnight(to);
    std::vector<CalendarOccurrence> result;
    const auto append = [this, &result, rangeStart, rangeEnd](const Event& series,
        const EventSchedule& schedule, year_month_day original, year_month_day actual, bool exception) {
        auto start = midnight(actual) + schedule.time.value_or(minutes::zero());
        const auto duration = schedule.timing.duration == minutes::zero()
            ? (schedule.time ? minutes{1} : minutes{hours{24}}) : schedule.timing.duration;
        auto end = start + duration;
        std::optional<sys_seconds> utcStart;
        std::optional<sys_seconds> utcEnd;
        if (schedule.time && m_projection) {
            const auto projected = m_projection(start, duration, schedule.timing.timeZone);
            start = projected.first;
            end = projected.second;
            utcStart = projected.utcStart;
            utcEnd = projected.utcEnd;
        }
        if (end <= rangeStart || start >= rangeEnd) { return; }
        Event resolved{.identifier = series.identifier};
        setEventSchedule(resolved, schedule);
        result.push_back({std::move(resolved), original, start, end, exception, utcStart, utcEnd});
    };
    for (const auto& series : m_repository.all()) {
        for (auto day = sys_days{from} - kLookBehind; day < sys_days{to} + kLookAhead; day += days{1}) {
            const year_month_day original{day};
            const auto overridden = std::ranges::any_of(series.exceptions,
                [original](const EventException& item) { return item.originalDate == original; });
            if (overridden) { continue; }
            auto schedule = eventSchedule(series);
            bool cancelled{false};
            for (const auto& segment : series.segments) {
                if (segment.from > original) { break; }
                schedule = segment.schedule;
                cancelled = segment.cancelled;
            }
            if (!cancelled && eventOccursOn(schedule, original)) {
                append(series, schedule, original, original, false);
            }
        }
        // Перенос может попасть в диапазон из сколь угодно далёкой исходной даты.
        for (const auto& item : series.exceptions) {
            if (!item.cancelled) { append(series, item.replacement, item.originalDate, item.replacement.date, true); }
        }
    }
    std::ranges::sort(result, [](const CalendarOccurrence& left, const CalendarOccurrence& right) {
        return std::tie(left.start, left.event.identifier, left.originalDate)
            < std::tie(right.start, right.event.identifier, right.originalDate);
    });

    return result;
}

std::vector<Event> CalendarService::eventsForDate(year_month_day date) const
{
    if (!date.ok()) { return {}; }
    std::vector<Event> result;
    for (const auto& item : occurrences(date, year_month_day{sys_days{date} + days{1}})) {
        auto event = item.event;
        if (event.time) {
            // Старые потребители ожидают минуты в зоне сервера, а не UTC или зону серии.
            const auto dayStart = midnight(date);
            event.time = duration_cast<minutes>(std::max(seconds::zero(), item.start - dayStart));
        }
        result.push_back(std::move(event));
    }
    std::ranges::sort(result, [](const Event& left, const Event& right) {
        return std::tie(left.time, left.identifier) < std::tie(right.time, right.identifier);
    });

    std::vector<Event> unique;
    for (const auto& event : result) {
        if (!std::ranges::any_of(unique, [&event](const Event& existing) { return existing.identifier == event.identifier; })) {
            unique.push_back(event);
        }
    }

    return unique;
}

std::vector<day> CalendarService::eventDaysInMonth(year_month month) const
{
    if (!month.ok()) { return {}; }
    const auto first = month / day{1};
    const auto next = (month + months{1}) / day{1};
    std::vector<day> result;
    const auto entries = occurrences(first, next);
    const auto lastDay = year_month_day_last{month / last_spec{}}.day();
    for (unsigned number = 1; number <= static_cast<unsigned>(lastDay); ++number) {
        const auto start = midnight(month / day{number});
        if (std::ranges::any_of(entries, [start](const CalendarOccurrence& item) {
            return item.start < start + days{1} && item.end > start;
        })) { result.push_back(day{number}); }
    }

    return result;
}
} // namespace msa::core
