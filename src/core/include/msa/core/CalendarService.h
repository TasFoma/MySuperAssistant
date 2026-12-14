#pragma once

#include "msa/core/EventRepository.h"

#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace msa::core {

/// @brief Реальное вхождение с неизменным ключом исходной даты и границами в зоне просмотра.
struct CalendarOccurrence {
    Event event{};
    std::chrono::year_month_day originalDate{};
    std::chrono::local_seconds start{};
    std::chrono::local_seconds end{};
    bool exception{false};
    /// @brief Абсолютные границы для различения повторяющегося часа при DST; у всего дня отсутствуют.
    std::optional<std::chrono::sys_seconds> utcStart{};
    std::optional<std::chrono::sys_seconds> utcEnd{};
};

/// @brief Гражданские границы и соответствующие абсолютные моменты.
struct CalendarProjectedTime {
    std::chrono::local_seconds first{};
    std::chrono::local_seconds second{};
    std::optional<std::chrono::sys_seconds> utcStart{};
    std::optional<std::chrono::sys_seconds> utcEnd{};
};

/// @brief Преобразование настенных границ из IANA-зоны события в зону просмотра.
using CalendarProjection = std::function<CalendarProjectedTime(
    std::chrono::local_seconds, std::chrono::minutes, const std::string&)>;

/// @brief Чтение календаря с учётом повторений, без изменения хранилища.
class CalendarService {
public:
    /// @brief Принимает невладеющую ссылку на репозиторий, живущий дольше сервиса.
    explicit CalendarService(const EventRepository& repository, CalendarProjection projection = {});
    /// @brief Вхождения пересекающие [from, to), максимум 62 дня; серия не материализуется в БД.
    [[nodiscard]] std::vector<CalendarOccurrence> occurrences(std::chrono::year_month_day from,
        std::chrono::year_month_day to) const;
    /// @brief События дня: без времени первыми, затем по времени; равные — по ID.
    /// Возвращает копии с исходной датой начала повторения. Неверная дата — пустой список.
    [[nodiscard]] std::vector<Event> eventsForDate(std::chrono::year_month_day date) const;
    /// @brief Уникальные дни месяца с событиями по возрастанию; неверный месяц — пустой список.
    [[nodiscard]] std::vector<std::chrono::day> eventDaysInMonth(std::chrono::year_month month) const;

private:
    const EventRepository& m_repository;
    CalendarProjection m_projection;
};

}  // namespace msa::core
