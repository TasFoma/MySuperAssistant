#pragma once

#include "msa/core/ReminderScheduler.h"

#include <string>
#include <vector>

namespace msa::infra
{
/// @brief Системные задачи Windows запускают существующий desktop в режиме без окна.
class WindowsReminderScheduler final : public core::ReminderScheduler
{
public:
    [[nodiscard]] std::string replace(const std::string& databasePath, const std::string& timeZone,
        const std::vector<core::ScheduledReminder>& reminders) override;
};
}
