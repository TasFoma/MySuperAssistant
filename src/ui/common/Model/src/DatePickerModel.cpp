#include "msa/ui/DatePickerModel.h"

#include <QLocale>

namespace msa::ui {
namespace {
constexpr int kCells{42};
}
DatePickerModel::DatePickerModel(QObject* parent) : QObject{parent} {}
bool DatePickerModel::active() const { return m_active; }
QString DatePickerModel::title() const
{
    const QLocale russian{QLocale::Russian};

    return russian.standaloneMonthName(m_month.month()) + " " + QString::number(m_month.year());
}
QVariantList DatePickerModel::cells() const
{
    QVariantList result;
    if (!m_month.isValid()) { return result; }
    const auto first = m_month.addDays(1 - m_month.dayOfWeek());
    for (int index = 0; index < kCells; ++index) {
        const auto day = first.addDays(index);
        result.append(QVariantMap{{"date", day.toString(Qt::ISODate)}, {"label", QString::number(day.day())},
            {"selected", day == m_selected}, {"today", day == m_today}, {"inMonth", day.month() == m_month.month()}});
    }

    return result;
}
void DatePickerModel::open(QDate selected, QDate today)
{
    m_today = today.isValid() ? today : QDate::currentDate();
    m_selected = selected.isValid() ? selected : m_today;
    m_month = {m_selected.year(), m_selected.month(), 1};
    m_active = true;
    emit changed();
}
void DatePickerModel::shiftMonth(int direction)
{
    if (direction != -1 && direction != 1) { return; }
    const auto month = m_month.addMonths(direction);
    if (month.year() < 1 || month.year() > 9999) { return; }
    m_month = month;
    emit changed();
}
void DatePickerModel::today() { choose(m_today.toString(Qt::ISODate)); }
void DatePickerModel::choose(const QString& isoDate)
{
    const auto day = QDate::fromString(isoDate, Qt::ISODate);
    if (!m_active || !day.isValid() || day.year() < 1 || day.year() > 9999) { return; }
    m_active = false;
    emit chosen(isoDate);
    emit changed();
}
void DatePickerModel::cancel() { m_active = false; emit changed(); }
} // namespace msa::ui
