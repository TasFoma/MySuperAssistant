#pragma once

#include "msa/core/CalendarService.h"

#include <QJsonObject>
#include <QString>

namespace msa::infra {
/// @brief Строгий формат расширенных серий и Qt-преобразование гражданского времени.
class CalendarCodec final {
public:
    /// @brief Полный снимок расписания без ID.
    [[nodiscard]] static QJsonObject schedule(const core::EventSchedule& value);
    [[nodiscard]] static core::EventSchedule readSchedule(const QJsonObject& value);
    /// @brief Одна серия с исключениями и участками; используется в SQLite и новом протоколе.
    [[nodiscard]] static QJsonObject event(const core::Event& value);
    [[nodiscard]] static core::Event readEvent(const QJsonObject& value);
    /// @brief Вхождение с границами в зоне сервера и первоначальным ключом.
    [[nodiscard]] static QJsonObject occurrence(const core::CalendarOccurrence& value);
    [[nodiscard]] static core::CalendarOccurrence readOccurrence(const QJsonObject& value);
    /// @brief Проектор в IANA-зону просмотра. Повтор DST: ранний момент; пропуск: сдвиг вперёд.
    [[nodiscard]] static core::CalendarProjection projection(const QString& displayZone);
    /// @brief Проверка зоны и существования явно введённого начала/окончания.
    [[nodiscard]] static std::optional<std::string> validateTime(const core::EventSchedule& schedule,
        const QString& serverZone);
};
} // namespace msa::infra
