#pragma once

#include <chrono>
#include <string>
#include <vector>

namespace msa::core
{
/// @brief Одна системная постановка; UUID и срок обеспечивают устойчивую замену.
struct ScheduledReminder
{
    std::string uuid;
    std::string title;
    std::chrono::sys_seconds dueAt{};
};
/// @brief Системная доставка без работающего UI; тесты передают управляемую реализацию.
class ReminderScheduler
{
public:
    virtual ~ReminderScheduler();
    /// @brief Заменяет расписание одной локальной базы; возвращает готовность или причину отказа.
    [[nodiscard]] virtual std::string replace(const std::string& databasePath,
        const std::string& timeZone, const std::vector<ScheduledReminder>& reminders) = 0;
};
}
