#include "msa/infra/SqlitePlannerOutbox.h"

#include "msa/infra/ProtocolCodec.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <stdexcept>

namespace msa::infra
{
namespace
{
void execute(QSqlQuery& query, const QString& sql, const QVariantList& values)
{
    if (!query.prepare(sql)) { throw std::runtime_error{"Не удалось подготовить локальное хранилище."}; }
    for (const auto& value : values) { query.addBindValue(value); }
    if (!query.exec()) { throw std::runtime_error{"Не удалось прочитать или сохранить планировщик на устройстве."}; }
}
QByteArray json(const QJsonObject& object)
{
    return QJsonDocument{object}.toJson(QJsonDocument::Compact);
}
std::chrono::year_month_day date(const QJsonValue& value)
{
    const auto parsed = QDate::fromString(value.toString(), Qt::ISODate);

    return std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) / static_cast<unsigned>(parsed.day());
}
}
SqlitePlannerOutbox::SqlitePlannerOutbox(const QString& path) : m_database{path, {{2, {
    "CREATE TABLE planner_outbox(sequence INTEGER PRIMARY KEY AUTOINCREMENT, account TEXT NOT NULL, operation_id TEXT NOT NULL UNIQUE, method TEXT NOT NULL, params BLOB NOT NULL, error TEXT NOT NULL DEFAULT '', server_id TEXT NOT NULL DEFAULT '')",
    "CREATE TABLE planner_cache(account TEXT NOT NULL, method TEXT NOT NULL, params BLOB NOT NULL, result BLOB NOT NULL, PRIMARY KEY(account, method))"}} , {3, {"CREATE TABLE planner_bindings(account TEXT PRIMARY KEY, filename TEXT NOT NULL UNIQUE)"}}}}
{
}
QString SqlitePlannerOutbox::replicaFile(const QString& account)
{
    QSqlQuery query{m_database.connection()};
    execute(query, "SELECT filename FROM planner_bindings WHERE account = ?", {account});
    if (query.next()) { return query.value(0).toString(); }
    if (account != "unconfigured")
    {
        execute(query, "SELECT filename FROM planner_bindings WHERE account = 'unconfigured'", {});
        if (query.next())
        {
            const auto filename = query.value(0).toString();
            execute(query, "UPDATE planner_bindings SET account = ? WHERE account = 'unconfigured'", {account});
            return filename;
        }
    }
    const auto filename = "planner.replica-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite";
    execute(query, "INSERT INTO planner_bindings(account, filename) VALUES (?, ?)", {account, filename});

    return filename;
}
QString SqlitePlannerOutbox::enqueue(const QString& account, const core::ClientPlannerAction& action)
{
    const auto wire = ClientProtocol::request(core::ClientAction{action});
    // Проверка того же конверта, который примет сервер, запрещает update/delete и неверные поля.
    const auto operationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto encoded = ProtocolCodec::encode(ProtocolRequest{"validate", "planner.create",
        {{"operation_id", operationId}, {"method", wire.method}, {"params", wire.params}}});
    if (!std::holds_alternative<QByteArray>(encoded)) { throw std::invalid_argument{"Неверные поля новой записи."}; }
    QSqlQuery query{m_database.connection()};
    execute(query, "INSERT INTO planner_outbox(account, operation_id, method, params) VALUES (?, ?, ?, ?)",
        {account, operationId, wire.method, json(wire.params)});

    return operationId;
}
void SqlitePlannerOutbox::claimUnassigned(const QString& account)
{
    QSqlQuery query{m_database.connection()};
    execute(query, "UPDATE planner_outbox SET account = ? WHERE account = 'unconfigured'", {account});
}
std::vector<PlannerOutboxEntry> SqlitePlannerOutbox::entries(const QString& account) const
{
    QSqlQuery query{m_database.connection()};
    execute(query, "SELECT operation_id, method, params, error, server_id FROM planner_outbox WHERE account = ? ORDER BY sequence", {account});
    std::vector<PlannerOutboxEntry> result;
    while (query.next())
    {
        result.push_back({query.value(0).toString(), {query.value(1).toString(), QJsonDocument::fromJson(query.value(2).toByteArray()).object()}, query.value(3).toString(), query.value(4).toString()});
    }

    return result;
}
void SqlitePlannerOutbox::acknowledge(const QString& account, const QString& operationId, const QString& serverId)
{
    QSqlQuery query{m_database.connection()};
    execute(query, "UPDATE planner_outbox SET server_id = ?, error = '' WHERE account = ? AND operation_id = ?", {serverId, account, operationId});
}
void SqlitePlannerOutbox::reject(const QString& account, const QString& operationId, const QString& message)
{
    QSqlQuery query{m_database.connection()};
    execute(query, "UPDATE planner_outbox SET error = ? WHERE account = ? AND operation_id = ?", {message, account, operationId});
}
void SqlitePlannerOutbox::retry(const QString& account)
{
    QSqlQuery query{m_database.connection()};
    execute(query, "UPDATE planner_outbox SET error = '' WHERE account = ?", {account});
}
void SqlitePlannerOutbox::cache(const QString& account, const core::ClientReadRequest& request, const QJsonObject& result)
{
    if (request.kind != core::ClientReadKind::Snapshot && request.kind != core::ClientReadKind::CalendarRange) { return; }
    static_cast<void>(ClientProtocol::decode(request, result));
    const auto wire = ClientProtocol::request(request);
    m_database.transaction([this, &account, &wire, &result]()
    {
        QSqlQuery query{m_database.connection()};
        execute(query, "INSERT INTO planner_cache(account, method, params, result) VALUES (?, ?, ?, ?) ON CONFLICT(account, method) DO UPDATE SET params = excluded.params, result = excluded.result",
            {account, wire.method, json(wire.params), json(result)});
        // Ввод исчезает только вместе с надёжным снимком этой записи.
        const auto remove = [this, &account](const QString& method, const QJsonArray& rows, const QString& nested)
        {
            for (const auto& row : rows)
            {
                const auto object = nested.isEmpty() ? row.toObject() : row.toObject()[nested].toObject();
                QSqlQuery deletion{m_database.connection()};
                execute(deletion, "DELETE FROM planner_outbox WHERE account = ? AND method = ? AND server_id = ?",
                    {account, method, object["id"].toString()});
            }
        };
        if (wire.method == "get_all")
        {
            remove("task.create", result["tasks"].toArray(), {});
            remove("habit.create", result["habits"].toArray(), "habit");
            remove("reminder.create", result["reminders"].toArray(), {});
        }
        else
        {
            remove("event.create", result["series"].toArray(), {});
            remove("calendar.save", result["series"].toArray(), {});
        }
    });
}
std::vector<core::ClientReadResult> SqlitePlannerOutbox::cached(const QString& account) const
{
    QSqlQuery query{m_database.connection()};
    execute(query, "SELECT method, params, result FROM planner_cache WHERE account = ? ORDER BY method DESC", {account});
    std::vector<core::ClientReadResult> result;
    while (query.next())
    {
        core::ClientReadRequest request;
        if (query.value(0).toString() == "calendar.range")
        {
            const auto params = QJsonDocument::fromJson(query.value(1).toByteArray()).object();
            request = {.kind = core::ClientReadKind::CalendarRange, .date = date(params["from"]), .endDate = date(params["to"])};
        }
        result.push_back(ClientProtocol::decode(request, QJsonDocument::fromJson(query.value(2).toByteArray()).object()));
    }

    return result;
}
}
