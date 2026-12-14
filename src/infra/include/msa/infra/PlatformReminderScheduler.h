#pragma once

#include "msa/core/ReminderScheduler.h"

#include <memory>
#include <string>

namespace msa::infra
{
/// @brief Создаёт адаптер текущей платформы; реализацию выбирает CMake.
[[nodiscard]] std::unique_ptr<core::ReminderScheduler> makePlatformReminderScheduler();
/// @brief Windows-запуск без UI; возвращает код завершения, не запускает сеть.
[[nodiscard]] int runPlannerReminderWorker(const std::string& databasePath);
}
