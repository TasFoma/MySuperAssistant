#pragma once

#include <QDate>
#include <QString>

namespace msa::ui {
/// @brief Разбирает русскую дату, цифры без разделителей и прежний ISO-формат.
/// День без месяца/года дополняется из reference; некорректный ввод даёт пустую дату.
[[nodiscard]] QDate parsePlannerDate(const QString& text, QDate reference);
/// @brief Приводит известную дату к ДД.ММ.ГГГГ, сохраняя незавершённый ввод.
[[nodiscard]] QString plannerDateDisplay(const QString& text, QDate reference);
} // namespace msa::ui
