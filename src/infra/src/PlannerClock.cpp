#include "msa/infra/PlannerClock.h"

#include <QDateTime>
#include <QTimeZone>
#include <stdexcept>

namespace msa::infra
{
PlannerClock::PlannerClock() : m_zone{QString::fromUtf8(QTimeZone::systemTimeZoneId())}
{
}
void PlannerClock::setZone(const QString& zone)
{
    if (!QTimeZone{zone.toUtf8()}.isValid()) { throw std::invalid_argument{"Неизвестный часовой пояс."}; }
    m_zone = zone;
}
QString PlannerClock::zone() const { return m_zone; }
std::chrono::local_seconds PlannerClock::now() const
{
    const auto current = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone{m_zone.toUtf8()});
    const auto day = current.date();
    const auto time = current.time();
    const auto date = std::chrono::year{day.year()}/static_cast<unsigned>(day.month())/static_cast<unsigned>(day.day());

    return std::chrono::local_seconds{std::chrono::sys_days{date}.time_since_epoch()}
        + std::chrono::hours{time.hour()} + std::chrono::minutes{time.minute()} + std::chrono::seconds{time.second()};
}
}
