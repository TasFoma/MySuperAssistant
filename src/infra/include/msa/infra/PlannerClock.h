#pragma once

#include "msa/core/Clock.h"

#include <QString>

namespace msa::infra
{
/// @brief Текущие местные часы выбранной IANA-зоны, без связи с сервером.
class PlannerClock final : public core::Clock
{
public:
    /// @brief По умолчанию использует системную зону устройства.
    PlannerClock();
    /// @brief Меняет зону после загрузки сохранённого планировщика.
    void setZone(const QString& zone);
    [[nodiscard]] QString zone() const;
    [[nodiscard]] std::chrono::local_seconds now() const override;
private:
    QString m_zone;
};
}
