#pragma once

#include "msa/core/CalendarService.h"
#include "msa/core/ClientData.h"
#include "msa/core/EventService.h"
#include "msa/core/HabitService.h"
#include "msa/core/ReminderService.h"
#include "msa/core/ReminderScheduler.h"
#include "msa/core/TaskService.h"
#include "msa/infra/SqliteDatabase.h"
#include "msa/infra/SqliteEventRepository.h"
#include "msa/infra/SqliteHabitRepository.h"
#include "msa/infra/SqliteReminderRepository.h"
#include "msa/infra/SqliteTaskRepository.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <optional>
#include <vector>

namespace msa::infra
{
/// @brief Дополнительные таблицы версий и обмена, общие для сервера и локальной копии.
[[nodiscard]] QStringList plannerReplicaStatements();
/// @brief Собственная клиентская схема: только планировщик и метаданные обмена.
[[nodiscard]] std::vector<SqliteMigration> localPlannerMigrations();

/// @brief Полноценная локальная копия планировщика со стабильными UUID и версиями.
class SqlitePlannerReplica final
{
public:
    /// @brief База и часы должны жить дольше реплики; server назначает версии изменений.
    SqlitePlannerReplica(SqliteDatabase& database, const core::Clock& clock, bool server = false, std::string timeZone = "Etc/UTC");
    /// @brief Выполняет предметное действие и фиксирует журнал одной транзакцией.
    void act(const core::ClientAction& action);
    /// @brief Снимок для UI с локальными ID и локально вычисленным прогрессом.
    [[nodiscard]] core::ClientSnapshot snapshot(const std::string& zone) const;
    /// @brief Вычисляет календарь без обращения к серверу.
    [[nodiscard]] core::ClientCalendarRange calendar(const core::ClientReadRequest& request, const std::string& zone = "Etc/UTC") const;
    /// @brief Выявляет изменения всех путей записи, включая серверные команды из чата.
    void capture();
    /// @brief Возвращает неизменяемую следующую операцию или пустой объект.
    [[nodiscard]] QJsonObject pending();
    /// @brief Сервер атомарно принимает операцию с проверкой базовой версии.
    [[nodiscard]] QJsonObject push(const QJsonObject& request);
    /// @brief Сервер выдаёт последовательную страницу с курсором и UUID базы.
    [[nodiscard]] QJsonObject pull(const QJsonObject& request);
    /// @brief Клиент применяет подтверждение, не стирая более новую местную правку.
    void accept(const QJsonObject& result);
    /// @brief Клиент сохраняет страницу и курсор одной транзакцией.
    void merge(const QJsonObject& result);
    /// @brief Параметры следующей страницы изменений.
    [[nodiscard]] QJsonObject pullRequest() const;
    /// @brief Список локальных изменений и конфликтов для представления.
    [[nodiscard]] std::vector<core::ClientPendingPlannerEntry> status() const;
    /// @brief Явный выбор версии конфликта, без изменения уже отправленной операции.
    void resolve(const QString& uuid, bool keepLocal);
    /// @brief ID напоминаний, которые по-прежнему исполняет сервер.
    [[nodiscard]] std::vector<std::int64_t> serverReminderIdentifiers() const;
    /// @brief Полные напоминания, включая завершённые; нужны системному адаптеру.
    [[nodiscard]] std::vector<core::Reminder> reminders() const;
    /// @brief Постоянный UUID предметной записи.
    [[nodiscard]] QString uuid(const QString& kind, std::int64_t localId) const;
    /// @brief Обрабатывает доставленные сроки через существующие правила core.
    [[nodiscard]] std::vector<core::Reminder> checkDue();
    /// @brief Импорт старого кэша/очереди ровно один раз с возможностью связать прежний ID.
    void seed(const QString& marker, const QString& kind, const QJsonObject& payload,
        const QString& legacyId = {}, const QString& legacyOperation = {});
    /// @brief Постановки только выбранного устройства; абсолютное время учитывает IANA-зону.
    [[nodiscard]] std::vector<core::ScheduledReminder> scheduled(const std::string& zone) const;
    /// @brief Явно включает или отключает доставку импортированного напоминания на этом устройстве.
    void enableNotification(std::int64_t identifier, bool enabled);
    /// @brief Импорт старого подтверждённого создания без повторного создания на сервере.
    void adopt(const QString& kind, std::int64_t localId, const QString& uuid);
    /// @brief Восстанавливает операцию старой очереди с прежним UUID доставки.
    void preserveCreation(const QString& uuid, const QString& operationId);
private:
    [[nodiscard]] QJsonObject payload(const QString& kind, std::int64_t identifier) const;
    [[nodiscard]] std::int64_t install(const QString& kind, std::int64_t identifier, const QJsonValue& value);
    [[nodiscard]] QJsonObject record(const QString& uuid) const;
    [[nodiscard]] qlonglong advance();
    void applyRecord(const QJsonObject& value);
    void materializeDeferred();
    void execute(const core::ClientPlannerAction& action);
private:
    SqliteDatabase& m_database;
    const core::Clock& m_clock;
    bool m_server;
    std::string m_zone;
    SqliteTaskRepository m_tasks;
    SqliteEventRepository m_events;
    SqliteHabitRepository m_habits;
    SqliteReminderRepository m_reminders;
    core::TaskService m_taskService;
    core::EventService m_eventService;
    core::HabitService m_habitService;
    core::ReminderService m_reminderService;
    core::CalendarService m_calendar;
};
}
