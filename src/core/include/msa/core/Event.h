#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace msa::core {

/// @brief Период повторения календарного события.
enum class EventRepeat : std::uint8_t {
    None,
    Daily,
    Weekly,
    Monthly,
};

/// @brief Параметры расписания в гражданском времени указанной зоны.
struct EventTiming {
    /// @brief Длительность по настенным часам; ноль — прежняя запись без окончания.
    std::chrono::minutes duration{};
    /// @brief IANA-зона; пустая строка означает зону сервера для старых записей.
    std::string timeZone{};
    /// @brief Категория: 0 — личное, 1 — работа, 2 — здоровье, 3 — другое.
    int category{0};
    /// @brief Число дней/недель/месяцев между повторениями.
    int interval{1};
    /// @brief Биты Пн…Вс; ноль для Weekly означает день исходной даты.
    unsigned weekdays{0};
    /// @brief Последняя включённая дата повторения.
    std::optional<std::chrono::year_month_day> until{};
    bool operator==(const EventTiming&) const = default;
};

/// @brief Полный снимок правил одного участка серии или замены вхождения.
struct EventSchedule {
    std::string title{};
    std::chrono::year_month_day date{};
    std::optional<std::chrono::minutes> time{};
    std::string description{};
    EventRepeat repeat{EventRepeat::None};
    EventTiming timing{};
    bool operator==(const EventSchedule&) const = default;
};

/// @brief Исключение связано с первоначальной датой, даже после переноса.
struct EventException {
    std::chrono::year_month_day originalDate{};
    bool cancelled{false};
    EventSchedule replacement{};
    bool operator==(const EventException&) const = default;
};

/// @brief Новые правила с границы; предыдущие даты остаются в прежнем участке.
struct EventSegment {
    std::chrono::year_month_day from{};
    bool cancelled{false};
    EventSchedule schedule{};
    bool operator==(const EventSegment&) const = default;
};

/// @brief Область изменения/отмены повторяющегося события.
enum class EventEditScope { One, Following, All };

/// @brief Календарное событие по местному календарю сервера.
struct Event {
    /// @brief Идентификатор записи; ноль — ещё не сохранена.
    std::int64_t identifier{0};
    /// @brief Название в UTF-8.
    std::string title{};
    /// @brief Дата первого события, в том числе для повторений.
    std::chrono::year_month_day date{};
    /// @brief Минуты от полуночи; отсутствие значения — событие без времени.
    std::optional<std::chrono::minutes> time{};
    /// @brief Описание в UTF-8.
    std::string description{};
    /// @brief Правило повторения.
    EventRepeat repeat{EventRepeat::None};
    /// @brief Дополнительные правила; значения по умолчанию сохраняют прежнее поведение.
    EventTiming timing{};
    /// @brief Исключения не удаляются при изменении правил серии.
    std::vector<EventException> exceptions{};
    /// @brief Упорядоченные границы изменений выбранного и последующих вхождений.
    std::vector<EventSegment> segments{};
};

/// @brief Возвращает исходные поля серии без исключений и участков.
[[nodiscard]] EventSchedule eventSchedule(const Event& event);
/// @brief Заменяет только исходные поля; ID, исключения и участки сохраняются.
void setEventSchedule(Event& event, const EventSchedule& schedule);
/// @brief Проверяет поля, интервалы и ограничения расписания, возвращает причину отказа.
[[nodiscard]] std::optional<std::string> validateEventSchedule(const EventSchedule& schedule);
/// @brief Проверяет попадание исходной даты в правило повторения.
[[nodiscard]] bool eventOccursOn(const EventSchedule& schedule, std::chrono::year_month_day date);

}  // namespace msa::core

