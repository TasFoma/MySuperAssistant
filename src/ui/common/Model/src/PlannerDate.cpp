#include "msa/ui/PlannerDate.h"

#include <QRegularExpression>

namespace msa::ui {
QDate parsePlannerDate(const QString& text, QDate reference)
{
    const auto input = text.trimmed();
    if (!reference.isValid()) { reference = QDate::currentDate(); }
    if (QRegularExpression{"^[0-9]{4}-[0-9]{2}-[0-9]{2}$"}.match(input).hasMatch()) {
        return QDate::fromString(input, Qt::ISODate);
    }
    const auto match = QRegularExpression{"^([0-9]{1,2})(?:[./]([0-9]{1,2}))?(?:[./]([0-9]{4}))?$"}.match(input);
    if (match.hasMatch()) {
        return {match.captured(3).isEmpty() ? reference.year() : match.captured(3).toInt(),
            match.captured(2).isEmpty() ? reference.month() : match.captured(2).toInt(), match.captured(1).toInt()};
    }
    if (!QRegularExpression{"^[0-9]+$"}.match(input).hasMatch()) { return {}; }
    if (input.size() == 4) { return {reference.year(), input.mid(2, 2).toInt(), input.first(2).toInt()}; }
    if (input.size() == 8) {
        const QDate local{input.mid(4, 4).toInt(), input.mid(2, 2).toInt(), input.first(2).toInt()};
        if (local.isValid()) { return local; }
        return QDate::fromString(input, "yyyyMMdd");
    }

    return {};
}
QString plannerDateDisplay(const QString& text, QDate reference)
{
    const auto parsed = parsePlannerDate(text, reference);

    return parsed.isValid() ? parsed.toString("dd.MM.yyyy") : text;
}
} // namespace msa::ui
