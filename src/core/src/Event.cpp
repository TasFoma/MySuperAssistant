#include "msa/core/Event.h"

#include "msa/core/detail/Utf8Text.h"

#include <algorithm>

namespace msa::core {
namespace {
constexpr int kMaximumInterval{366};
constexpr auto kMaximumDuration = std::chrono::hours{24 * 7};
constexpr unsigned kWeekMask{127};
}

EventSchedule eventSchedule(const Event& event)
{
    return {event.title, event.date, event.time, event.description, event.repeat, event.timing};
}

void setEventSchedule(Event& event, const EventSchedule& schedule)
{
    event.title = schedule.title;
    event.date = schedule.date;
    event.time = schedule.time;
    event.description = schedule.description;
    event.repeat = schedule.repeat;
    event.timing = schedule.timing;
}

std::optional<std::string> validateEventSchedule(const EventSchedule& schedule)
{
    if (text::charCount(schedule.title) < 1) { return "Введите название события."; }
    if (!schedule.date.ok()) { return "Укажите корректную дату события."; }
    if (schedule.time && (*schedule.time < std::chrono::minutes::zero()
        || *schedule.time >= std::chrono::hours{24})) { return "Укажите время от 00:00 до 23:59."; }
    if (schedule.repeat < EventRepeat::None || schedule.repeat > EventRepeat::Monthly) {
        return "Выберите допустимый повтор события.";
    }
    const auto& timing = schedule.timing;
    if (timing.duration < std::chrono::minutes::zero() || timing.duration > kMaximumDuration) {
        return "Продолжительность должна быть от нуля до семи дней.";
    }
    if (timing.interval < 1 || timing.interval > kMaximumInterval || timing.weekdays > kWeekMask
        || timing.category < 0 || timing.category > 3) { return "Проверьте повтор и категорию."; }
    if (timing.until && (!timing.until->ok() || *timing.until < schedule.date)) {
        return "Окончание повторов должно быть не раньше начала.";
    }

    return std::nullopt;
}

bool eventOccursOn(const EventSchedule& schedule, std::chrono::year_month_day date)
{
    using namespace std::chrono;
    if (!schedule.date.ok() || !date.ok() || date < schedule.date || schedule.timing.interval < 1
        || (schedule.timing.until && date > *schedule.timing.until)) { return false; }
    const auto delta = (sys_days{date} - sys_days{schedule.date}).count();
    switch (schedule.repeat) {
    case EventRepeat::None: return date == schedule.date;
    case EventRepeat::Daily: return delta % schedule.timing.interval == 0;
    case EventRepeat::Weekly: {
        const auto firstWeekday = weekday{sys_days{schedule.date}}.iso_encoding() - 1;
        const auto selectedWeekday = weekday{sys_days{date}}.iso_encoding() - 1;
        const auto mask = schedule.timing.weekdays == 0 ? 1U << firstWeekday : schedule.timing.weekdays;

        return ((delta + firstWeekday) / 7) % schedule.timing.interval == 0
            && (mask & (1U << selectedWeekday)) != 0;
    }
    case EventRepeat::Monthly: {
        const auto months = (date.year() / date.month() - schedule.date.year() / schedule.date.month()).count();
        const auto lastDay = year_month_day_last{date.year(), month_day_last{date.month()}}.day();

        return months % schedule.timing.interval == 0 && date.day() == std::min(schedule.date.day(), lastDay);
    }
    }

    return false;
}
} // namespace msa::core
