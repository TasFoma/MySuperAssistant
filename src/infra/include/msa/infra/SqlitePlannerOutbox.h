#pragma once

#include "msa/infra/ClientProtocol.h"
#include "msa/infra/SqliteDatabase.h"

#include <QJsonObject>
#include <QString>
#include <vector>

namespace msa::infra
{
/// @brief Неизменяемая локальная операция создания с отдельным ID, без серверного ID сущности.
struct PlannerOutboxEntry
{
    QString operationId;
    ClientWireRequest request;
    QString error;
    QString serverId;
};
/// @brief Постоянная очередь и проверенные снимки планировщика, изолированные по серверу/токену.
class SqlitePlannerOutbox final
{
public:
    /// @brief Открывает отдельный клиентский файл; серверная схема здесь не используется.
    explicit SqlitePlannerOutbox(const QString& path);
    /// @brief Сохраняет новое создание до подтверждения формы; возвращает UUID операции.
    [[nodiscard]] QString enqueue(const QString& account, const core::ClientPlannerAction& action);
    /// @brief Стабильный файл полноценной копии, включая первое привязывание к серверу.
    [[nodiscard]] QString replicaFile(const QString& account);
    /// @brief Привязывает записи до первой настройки подключения к выбранному серверу.
    void claimUnassigned(const QString& account);
    /// @brief Читает очередь в порядке добавления, включая отклонённые записи.
    [[nodiscard]] std::vector<PlannerOutboxEntry> entries(const QString& account) const;
    /// @brief Сохраняет подтверждение; исходный ввод остаётся до получения записи в кэше.
    void acknowledge(const QString& account, const QString& operationId, const QString& serverId);
    /// @brief Сохраняет причину отказа, не теряя пользовательский ввод.
    void reject(const QString& account, const QString& operationId, const QString& message);
    /// @brief Явно разрешает повтор отклонённых операций с прежними UUID.
    void retry(const QString& account);
    /// @brief Сохраняет проверенный результат чтения; поддерживаются Snapshot и CalendarRange.
    void cache(const QString& account, const core::ClientReadRequest& request, const QJsonObject& result);
    /// @brief Последний проверенный снимок и диапазон календаря после перезапуска.
    [[nodiscard]] std::vector<core::ClientReadResult> cached(const QString& account) const;
private:
    SqliteDatabase m_database;
};
}
