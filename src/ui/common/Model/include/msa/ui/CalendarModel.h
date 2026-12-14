#pragma once

#include "msa/core/ClientData.h"

#include <QDate>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <optional>

namespace msa::ui {
/// @brief Проекция серверного календаря: навигация, фильтры и геометрия блоков для двух клиентов.
class CalendarModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(int mode READ mode NOTIFY changed)
    Q_PROPERTY(int filter READ filter NOTIFY changed)
    Q_PROPERTY(QString selectedDate READ selectedDate NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString timeZone READ timeZone NOTIFY changed)
    Q_PROPERTY(QVariantList days READ days NOTIFY changed)
    Q_PROPERTY(QVariantList blocks READ blocks NOTIFY changed)
    Q_PROPERTY(bool stale READ stale NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(bool empty READ empty NOTIFY changed)
    Q_PROPERTY(int currentMinute READ currentMinute NOTIFY changed)
public:
    /// @brief Создаёт представление без сетевых действий.
    explicit CalendarModel(QObject* parent = nullptr);
    [[nodiscard]] int mode() const;
    [[nodiscard]] int filter() const;
    [[nodiscard]] QString selectedDate() const;
    [[nodiscard]] QString title() const;
    [[nodiscard]] QString timeZone() const;
    [[nodiscard]] QVariantList days() const;
    [[nodiscard]] QVariantList blocks() const;
    [[nodiscard]] bool stale() const;
    [[nodiscard]] bool loaded() const;
    /// @brief В текущем диапазоне и фильтре нет записей.
    [[nodiscard]] bool empty() const;
    [[nodiscard]] int currentMinute() const;
    /// @brief Режимы: день 0, неделя 1, месяц 2, список 3.
    Q_INVOKABLE void setMode(int mode);
    /// @brief Фильтры: всё 0, встречи 1, задачи 2, незавершённые задачи 3.
    Q_INVOKABLE void setFilter(int filter);
    Q_INVOKABLE void shift(int direction);
    Q_INVOKABLE void today();
    Q_INVOKABLE bool selectDate(const QString& date);
    /// @brief Запрашивает диапазон; форму записи и сетевые повторы не запускает.
    Q_INVOKABLE void refresh();
    /// @brief Включает чтение при первом показе календаря.
    Q_INVOKABLE void activate();
    /// @brief Координата слота в долях суток → местное время с шагом 30 минут.
    Q_INVOKABLE QString slotTime(double fraction) const;
    /// @brief Принимает только ответ текущего диапазона.
    [[nodiscard]] bool apply(const core::ClientCalendarRange& range);
    /// @brief Восстанавливает последний сохранённый диапазон без утверждения его свежести.
    void restore(const core::ClientCalendarRange& range);
    void setMetadata(const std::string& zone, std::chrono::local_seconds serverTime);
    void setTasks(const std::vector<core::Task>& tasks);
    void setStale(bool stale);
    void clear();
    /// @brief Снимок серии/вхождения для редактора с точным ключом.
    [[nodiscard]] std::optional<core::Event> series(const QString& identifier) const;
    [[nodiscard]] std::optional<core::CalendarOccurrence> occurrence(const QString& identifier,
        const QString& originalDate) const;
    /// @brief Предупреждение о пересечении в загруженном диапазоне; не запрещает запись.
    [[nodiscard]] bool overlaps(const core::EventSchedule& schedule, const QString& identifier,
        const QString& originalDate) const;
signals:
    void changed(); ///< @brief Обновились данные, фильтр или навигация.
    void rangeRequested(msa::core::ClientReadRequest request); ///< @brief Чтение выполняет связка ClientModels.
private:
    [[nodiscard]] QDate rangeStart() const;
    [[nodiscard]] QDate rangeEnd() const;
    [[nodiscard]] QVariantMap eventRow(const core::CalendarOccurrence& item, QDate day) const;
    [[nodiscard]] QDateTime now() const;
private:
    int m_mode{1};
    int m_filter{0};
    QDate m_selected{QDate::currentDate()};
    QString m_zone{};
    QDateTime m_baseline{};
    QElapsedTimer m_elapsed{};
    QTimer m_timer{this};
    bool m_initialized{false};
    bool m_activated{false};
    bool m_stale{true};
    bool m_loaded{false};
    core::ClientCalendarRange m_range{};
    std::vector<core::Task> m_tasks{};
};
} // namespace msa::ui
