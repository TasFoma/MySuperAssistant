#include "msa/core/EventService.h"

#include "msa/core/detail/Utf8Text.h"

#include <algorithm>

namespace msa::core {
namespace {

bool originExists(const Event& event, std::chrono::year_month_day original)
{
    if (std::ranges::any_of(event.exceptions, [original](const EventException& item) { return item.originalDate == original; })) { return true; }
    auto schedule = eventSchedule(event);
    bool cancelled{false};
    for (const auto& segment : event.segments) {
        if (segment.from > original) { break; }
        schedule = segment.schedule;
        cancelled = segment.cancelled;
    }

    return !cancelled && eventOccursOn(schedule, original);
}

constexpr auto kDayDuration = std::chrono::hours{24};

[[nodiscard]] std::optional<EventRejection> validate(const std::string& title,
    std::chrono::year_month_day date, std::optional<std::chrono::minutes> time,
    EventRepeat repeat)
{
    if (text::charCount(title) < 1) {
        return EventRejection{"Введите название события."};
    }
    if (!date.ok()) {
        return EventRejection{"Укажите корректную дату события."};
    }
    if (time && (*time < std::chrono::minutes::zero() || *time >= kDayDuration)) {
        return EventRejection{"Укажите время от 00:00 до 23:59."};
    }
    if (repeat != EventRepeat::None && repeat != EventRepeat::Daily
        && repeat != EventRepeat::Weekly && repeat != EventRepeat::Monthly) {
        return EventRejection{"Выберите допустимый повтор события."};
    }

    return std::nullopt;
}

}  // namespace

EventService::EventService(EventRepository& repository) : m_repository{repository}
{
}

EventWriteResult EventService::addEvent(const std::string& title,
    std::chrono::year_month_day date, std::optional<std::chrono::minutes> time,
    const std::string& description, EventRepeat repeat)
{
    if (const auto rejection = validate(title, date, time, repeat)) {
        return *rejection;
    }

    return m_repository.add(Event{.title = title, .date = date, .time = time,
                                  .description = description, .repeat = repeat});
}

EventChangeResult EventService::updateEvent(std::int64_t identifier, const std::string& title,
    std::chrono::year_month_day date, std::optional<std::chrono::minutes> time,
    const std::string& description, EventRepeat repeat)
{
    if (const auto rejection = validate(title, date, time, repeat)) {
        return *rejection;
    }
    auto existing = m_repository.find(identifier);
    if (!existing) { return EventRejection{"Событие не найдено."}; }
    if ((!existing->exceptions.empty() || !existing->segments.empty())
        && (date != existing->date || repeat != existing->repeat)) {
        return EventRejection{"У серии есть индивидуальные изменения. Для изменения даты или повтора откройте календарь и выберите область действия."};
    }
    auto schedule = eventSchedule(*existing);
    schedule.title = title;
    schedule.date = date;
    schedule.time = time;
    schedule.description = description;
    schedule.repeat = repeat;
    if (const auto error = validateEventSchedule(schedule)) { return EventRejection{*error}; }
    setEventSchedule(*existing, schedule);
    // Прежняя форма обещает изменение основных полей всей серии; участки не должны его скрывать.
    for (auto& segment : existing->segments) {
        segment.schedule.title = title;
        segment.schedule.time = time;
        segment.schedule.description = description;
        segment.schedule.repeat = repeat;
    }
    if (!m_repository.update(*existing)) {
        return EventRejection{"Событие не найдено."};
    }

    return std::monostate{};
}

EventWriteResult EventService::saveEvent(std::optional<std::int64_t> identifier,
    const EventSchedule& schedule, EventEditScope scope, std::optional<std::chrono::year_month_day> originalDate)
{
    if (const auto error = validateEventSchedule(schedule)) { return EventRejection{*error}; }
    if (!identifier) {
        Event event;
        setEventSchedule(event, schedule);

        return m_repository.add(event);
    }
    auto event = m_repository.find(*identifier);
    if (!event) { return EventRejection{"Событие не найдено."}; }
    if (scope != EventEditScope::All && (!originalDate || !originalDate->ok())) {
        return EventRejection{"Укажите исходную дату вхождения."};
    }
    if (scope != EventEditScope::All && !originExists(*event, *originalDate)) {
        return EventRejection{"На исходную дату нет вхождения этой серии."};
    }
    if (scope == EventEditScope::One) {
        auto replacement = schedule;
        replacement.repeat = EventRepeat::None;
        replacement.timing.until.reset();
        std::erase_if(event->exceptions, [originalDate](const EventException& item) {
            return item.originalDate == *originalDate;
        });
        event->exceptions.push_back({*originalDate, false, replacement});
    } else if (scope == EventEditScope::Following) {
        // Новое правило действует на всё будущее; индивидуальные исключения остаются.
        std::erase_if(event->segments, [originalDate](const EventSegment& item) { return item.from >= *originalDate; });
        event->segments.push_back({*originalDate, false, schedule});
        std::ranges::sort(event->segments, {}, &EventSegment::from);
    } else if (scope == EventEditScope::All) {
        setEventSchedule(*event, schedule);
        // Область All явно заменяет правила всех участков, сохраняя индивидуальные исключения.
        event->segments.clear();
    } else { return EventRejection{"Неизвестная область изменения."}; }
    if (!m_repository.update(*event)) { return EventRejection{"Событие не найдено."}; }

    return *identifier;
}

EventChangeResult EventService::cancelEvent(std::int64_t identifier, EventEditScope scope,
    std::chrono::year_month_day originalDate)
{
    auto event = m_repository.find(identifier);
    if (!event) { return EventRejection{"Событие не найдено."}; }
    if (scope == EventEditScope::All) {
        if (!m_repository.remove(identifier)) { return EventRejection{"Событие не найдено."}; }

        return std::monostate{};
    }
    if (!originalDate.ok()) { return EventRejection{"Укажите исходную дату вхождения."}; }
    if (!originExists(*event, originalDate)) { return EventRejection{"На исходную дату нет вхождения этой серии."}; }
    if (scope == EventEditScope::One) {
        std::erase_if(event->exceptions, [originalDate](const EventException& item) { return item.originalDate == originalDate; });
        event->exceptions.push_back({originalDate, true, {}});
    } else if (scope == EventEditScope::Following) {
        std::erase_if(event->segments, [originalDate](const EventSegment& item) { return item.from >= originalDate; });
        event->segments.push_back({originalDate, true, eventSchedule(*event)});
        // Явная отмена будущих вхождений включает и их индивидуальные замены.
        for (auto& item : event->exceptions) {
            if (item.originalDate >= originalDate) { item.cancelled = true; }
        }
    } else { return EventRejection{"Неизвестная область изменения."}; }
    if (!m_repository.update(*event)) { return EventRejection{"Событие не найдено."}; }

    return std::monostate{};
}

}  // namespace msa::core

