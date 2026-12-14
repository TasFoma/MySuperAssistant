#pragma once

#include <QDate>
#include <QObject>
#include <QVariantList>

namespace msa::ui {
/// @brief Календарь выбора даты формы; не обращается к сети и не меняет расписание.
class DatePickerModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QVariantList cells READ cells NOTIFY changed)
public:
    explicit DatePickerModel(QObject* parent = nullptr);
    [[nodiscard]] bool active() const;
    [[nodiscard]] QString title() const;
    [[nodiscard]] QVariantList cells() const;
    /// @brief Открывает месяц исходной даты с сегодняшней датой из серверной шкалы.
    void open(QDate selected, QDate today);
    Q_INVOKABLE void shiftMonth(int direction);
    Q_INVOKABLE void today();
    Q_INVOKABLE void choose(const QString& isoDate);
    Q_INVOKABLE void cancel();
signals:
    void changed(); ///< @brief Обновилась сетка или открытое состояние.
    void chosen(QString isoDate); ///< @brief Явно выбрана дата.
private:
    bool m_active{false};
    QDate m_selected{};
    QDate m_month{};
    QDate m_today{};
};
} // namespace msa::ui
