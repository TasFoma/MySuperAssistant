#pragma once

#include "msa/core/ClientPreferences.h"
#include "msa/core/ReminderScheduler.h"
#include "msa/infra/PlannerClock.h"
#include "msa/infra/SqlitePlannerOutbox.h"
#include "msa/infra/SqlitePlannerReplica.h"
#include "msa/ui/ClientModels.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <memory>
#include <optional>

namespace msa::client
{
/// @brief Полноценный местный планировщик, независимый от времени жизни TCP-сессии.
class OfflinePlanner final : public QObject
{
    Q_OBJECT
public:
    /// @brief Системная доставка включается runtime; тесты могут передать управляемый адаптер.
    OfflinePlanner(ui::ClientModels& models, QString path, QObject* parent = nullptr, bool systemDelivery = false,
                   core::ReminderScheduler* scheduler = nullptr);
    /// @brief Открывает постоянную копию выбранного сервера или ещё не привязанные данные.
    void configure(const core::ClientPreferences& preferences);
    [[nodiscard]] bool available() const;
    /// @brief Неизменяемая операция для отправки; пустой объект означает отсутствие изменений.
    [[nodiscard]] QJsonObject pending();
    /// @brief Параметры чтения следующей страницы изменений.
    [[nodiscard]] QJsonObject pullRequest() const;
    /// @brief Применяет подтверждение или страницу и обновляет обычные списки.
    void accept(const QJsonObject& result);
    void merge(const QJsonObject& result);
    /// @brief Отказ обмена оставляет местные действия доступными.
    void syncError(const QString& message);
    /// @brief Обновляет системное расписание после изменения разрешений или данных.
    void refreshSchedule();
signals:
    void syncRequested(); ///< @brief Новое местное действие требует доставки серверу.
private:
    void publish();
    void publishChange();
    void act(const core::ClientAction& action);
    void migrate();
    void read(const core::ClientReadRequest& request);
    void poll();
private slots:
    void onConflictRequested(const QString& uuid, bool keepLocal);
    void onReminderDeviceRequested(qlonglong identifier, bool enabled);

private:
    ui::ClientModels& m_models;
    QString m_path;
    QString m_account;
    QString m_replicaPath;
    infra::PlannerClock m_clock;
    std::unique_ptr<infra::SqlitePlannerOutbox> m_store{};
    std::unique_ptr<infra::SqliteDatabase> m_database{};
    std::unique_ptr<infra::SqlitePlannerReplica> m_replica{};
    std::unique_ptr<core::ReminderScheduler> m_ownedScheduler{};
    core::ReminderScheduler* m_scheduler{};
    std::optional<core::ClientReadRequest> m_range{};
    QTimer m_timer{this};
    int m_dataVersion{};
    QString m_day;
    QString m_scheduleError;
};
} // namespace msa::client
