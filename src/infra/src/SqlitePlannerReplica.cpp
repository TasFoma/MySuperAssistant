#include "msa/infra/SqlitePlannerReplica.h"

#include "msa/infra/SqliteOperationLedger.h"
#include "msa/infra/SqliteSchema.h"
#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QJsonDocument>
#include <QUuid>
#include <algorithm>
#include <set>
#include <stdexcept>

namespace msa::infra
{
using detail::plannerJson;
using detail::plannerNext;
using detail::plannerQuery;
using detail::plannerVersion;
namespace
{
constexpr int kSyncPageSize{16};
QString newUuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QJsonValue jsonValue(const QByteArray& bytes) { return QJsonDocument::fromJson(bytes).array().at(0); }
bool validUuid(const QJsonValue& value)
{
    return value.isString() && !QUuid{value.toString()}.isNull()
        && QUuid{value.toString()}.toString(QUuid::WithoutBraces) == value.toString();
}
}
QStringList plannerReplicaStatements()
{
    return {"CREATE TABLE replica_records(uuid TEXT PRIMARY KEY, kind TEXT NOT NULL, local_id INTEGER NOT NULL, version INTEGER NOT NULL DEFAULT 0, payload BLOB NOT NULL, dirty INTEGER NOT NULL DEFAULT 0, conflict BLOB NOT NULL DEFAULT '', UNIQUE(kind, local_id))",
        "CREATE TABLE replica_transfer(operation_id TEXT PRIMARY KEY, uuid TEXT NOT NULL UNIQUE, request BLOB NOT NULL)",
        "CREATE TABLE replica_state(singleton INTEGER PRIMARY KEY CHECK(singleton=1), database_id TEXT NOT NULL, remote_id TEXT NOT NULL DEFAULT '', cursor INTEGER NOT NULL DEFAULT 0, sequence INTEGER NOT NULL DEFAULT 0, time_zone TEXT NOT NULL DEFAULT 'Etc/UTC')",
        "INSERT INTO replica_state(singleton, database_id) VALUES (1, lower(hex(randomblob(16))))",
        "CREATE TABLE replica_migration(operation_id TEXT PRIMARY KEY, uuid TEXT NOT NULL DEFAULT '', legacy_id TEXT NOT NULL DEFAULT '', legacy_operation TEXT NOT NULL DEFAULT '', initial_payload BLOB NOT NULL DEFAULT '[null]')",
        "CREATE TABLE replica_notification(uuid TEXT PRIMARY KEY, enabled INTEGER NOT NULL DEFAULT 0)",
        "CREATE TABLE replica_delivery(uuid TEXT NOT NULL, due INTEGER NOT NULL, title TEXT NOT NULL, shown INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(uuid, due))"};
}
std::vector<SqliteMigration> localPlannerMigrations()
{
    QStringList statements;
    for (const auto& migration : sqliteMigrations())
    {
        if ((migration.version >= 8 && migration.version <= 11) || migration.version == 14)
        { statements.append(migration.statements); }
    }
    statements.append(plannerReplicaStatements());
    statements.append("CREATE TABLE planner_operations(operation_id TEXT PRIMARY KEY, payload BLOB NOT NULL, result BLOB NOT NULL)");

    return {{2, statements}};
}
SqlitePlannerReplica::SqlitePlannerReplica(SqliteDatabase& database, const core::Clock& clock, bool server, std::string timeZone) :
    m_database{database}, m_clock{clock}, m_server{server}, m_zone{std::move(timeZone)}, m_tasks{database}, m_events{database}, m_habits{database},
    m_reminders{database}, m_taskService{clock, m_tasks}, m_eventService{m_events}, m_habitService{clock, m_habits},
    m_reminderService{clock, m_reminders}, m_calendar{m_events}
{
}
qlonglong SqlitePlannerReplica::advance()
{
    static_cast<void>(plannerQuery(m_database, "UPDATE replica_state SET sequence = sequence + 1 WHERE singleton = 1"));
    auto query = plannerQuery(m_database, "SELECT sequence FROM replica_state WHERE singleton = 1");
    if (!plannerNext(query)) { throw std::runtime_error{"Не найдена версия реплики."}; }

    return query.value(0).toLongLong();
}
QString SqlitePlannerReplica::uuid(const QString& kind, std::int64_t localId) const
{
    auto query = plannerQuery(m_database, "SELECT uuid FROM replica_records WHERE kind = ? AND local_id = ?", {kind, QVariant::fromValue<qlonglong>(localId)});

    return plannerNext(query) ? query.value(0).toString() : QString{};
}
void SqlitePlannerReplica::capture()
{
    m_database.transaction([this]()
    {
        std::set<std::pair<QString, std::int64_t>> current;
        const auto captureOne = [this, &current](const QString& kind, std::int64_t localId)
        {
            current.emplace(kind, localId);
            const auto body = plannerJson(payload(kind, localId));
            auto query = plannerQuery(m_database, "SELECT uuid, payload FROM replica_records WHERE kind = ? AND local_id = ?", {kind, QVariant::fromValue<qlonglong>(localId)});
            if (!plannerNext(query))
            {
                static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_records(uuid, kind, local_id, version, payload, dirty) VALUES (?, ?, ?, ?, ?, ?)",
                    {newUuid(), kind, QVariant::fromValue<qlonglong>(localId), m_server ? advance() : 0, body, !m_server}));
            }
            else if (query.value(1).toByteArray() != body)
            {
                static_cast<void>(plannerQuery(m_database, m_server
                    ? "UPDATE replica_records SET payload = ?, version = ?, dirty = 0 WHERE uuid = ?"
                    : "UPDATE replica_records SET payload = ?, dirty = 1 WHERE uuid = ?",
                    m_server ? QVariantList{body, advance(), query.value(0)} : QVariantList{body, query.value(0)}));
            }
        };
        for (const auto& item : m_tasks.all()) { captureOne("task", item.identifier); }
        for (const auto& item : m_events.all()) { captureOne("event", item.identifier); }
        for (const auto& item : m_reminders.all()) { captureOne("reminder", std::visit([](const auto& reminder) { return reminder.identifier; }, item)); }
        for (const auto& item : m_habits.all()) { captureOne("habit", item.identifier); }
        for (const auto& item : m_habits.all()) { for (const auto& entry : m_habits.logs(item.identifier)) { captureOne("log", entry.identifier); } }
        auto query = plannerQuery(m_database, "SELECT uuid, kind, local_id, payload FROM replica_records");
        while (plannerNext(query))
        {
            if (query.value(2).toLongLong() < 0 && !jsonValue(query.value(3).toByteArray()).isNull()) { continue; }
            if (!current.contains({query.value(1).toString(), query.value(2).toLongLong()}) && !jsonValue(query.value(3).toByteArray()).isNull())
            {
                static_cast<void>(plannerQuery(m_database, m_server
                    ? "UPDATE replica_records SET payload = ?, version = ?, dirty = 0 WHERE uuid = ?"
                    : "UPDATE replica_records SET payload = ?, dirty = 1 WHERE uuid = ?",
                    m_server ? QVariantList{plannerJson(QJsonValue::Null), advance(), query.value(0)} : QVariantList{plannerJson(QJsonValue::Null), query.value(0)}));
            }
        }
    });
}
QJsonObject SqlitePlannerReplica::record(const QString& uuid) const
{
    auto query = plannerQuery(m_database, "SELECT kind, version, payload FROM replica_records WHERE uuid = ?", {uuid});
    if (!plannerNext(query)) { return {}; }

    return {{"uuid", uuid}, {"kind", query.value(0).toString()}, {"version", QString::number(query.value(1).toLongLong())}, {"payload", jsonValue(query.value(2).toByteArray())}};
}
QJsonObject SqlitePlannerReplica::pending()
{
    capture();
    auto transfer = plannerQuery(m_database, "SELECT request FROM replica_transfer ORDER BY rowid LIMIT 1");
    if (plannerNext(transfer)) { return jsonValue(transfer.value(0).toByteArray()).toObject(); }
    auto query = plannerQuery(m_database, "SELECT uuid FROM replica_records WHERE dirty = 1 AND conflict = '' ORDER BY CASE kind WHEN 'log' THEN 1 ELSE 0 END, rowid LIMIT 1");
    if (!plannerNext(query)) { return {}; }
    auto value = record(query.value(0).toString());
    value["base_version"] = value.take("version");
    auto legacy = plannerQuery(m_database, "SELECT legacy_id, legacy_operation, initial_payload FROM replica_migration WHERE uuid = ? LIMIT 1", {value["uuid"].toString()});
    const auto migrated = plannerNext(legacy);
    auto delivery = plannerQuery(m_database, "SELECT enabled FROM replica_notification WHERE uuid = ?", {value["uuid"].toString()});
    const auto deliversHere = plannerNext(delivery) && delivery.value(0).toBool();
    const QJsonObject request{{"operation_id", newUuid()}, {"record", value},
        {"database_id", pullRequest()["database_id"]},
        {"legacy_id", migrated ? legacy.value(0).toString() : QString{""}},
        {"legacy_operation", migrated ? legacy.value(1).toString() : QString{""}}, {"deliver_here", deliversHere}, {"legacy_base", migrated ? jsonValue(legacy.value(2).toByteArray()) : QJsonValue{QJsonValue::Null}}};
    static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_transfer(operation_id, uuid, request) VALUES (?, ?, ?)",
        {request["operation_id"].toString(), value["uuid"].toString(), plannerJson(request)}));

    return request;
}
QJsonObject SqlitePlannerReplica::push(const QJsonObject& request)
{
    if (!m_server || !validUuid(request["operation_id"]) || request.size() != 7 || !request["record"].isObject())
    { throw std::invalid_argument{"Неверная операция обмена."}; }
    auto value = request["record"].toObject();
    if (value.size() != 4 || !validUuid(value["uuid"]) || !value["kind"].isString()
        || (!value["payload"].isNull() && !value["payload"].isObject())) { throw std::invalid_argument{"Неверная запись обмена."}; }
    const auto base = plannerVersion(value["base_version"]);
    auto identity = plannerQuery(m_database, "SELECT database_id FROM replica_state WHERE singleton = 1");
    if (!plannerNext(identity)) { throw std::runtime_error{"Не найдена реплика."}; }
    const auto databaseId = identity.value(0).toString();
    if (!request["database_id"].toString().isEmpty() && request["database_id"].toString() != databaseId)
    { throw std::invalid_argument{"База сервера заменена."}; }
    SqliteOperationLedger ledger{m_database};

    return ledger.apply(request["operation_id"].toString(), request, [this, &value, &request, &databaseId, base]()
    {
        capture();
        const auto requestedUuid = value["uuid"].toString();
        auto expectedBase = base;
        auto legacyId = request["legacy_id"].toString();
        if (!request["legacy_operation"].toString().isEmpty())
        {
            auto legacy = plannerQuery(m_database, "SELECT result FROM planner_operations WHERE operation_id = ?", {request["legacy_operation"].toString()});
            if (plannerNext(legacy))
            {
                const auto saved = QJsonDocument::fromJson(legacy.value(0).toByteArray()).object();
                legacyId = saved[value["kind"].toString() + "_id"].toString();
            }
        }
        if (!legacyId.isEmpty())
        {
            auto mapping = plannerQuery(m_database, "SELECT uuid FROM replica_records WHERE kind = ? AND local_id = ?", {value["kind"].toString(), legacyId});
            const auto mapped = plannerNext(mapping);
            if (!mapped)
            {
                const auto version = advance();
                static_cast<void>(plannerQuery(m_database, "INSERT OR IGNORE INTO replica_records(uuid, kind, local_id, version, payload) VALUES (?, ?, ?, ?, ?)",
                    {requestedUuid, value["kind"].toString(), -version, version, plannerJson(QJsonValue::Null)}));
                return QJsonObject{{"database_id", databaseId}, {"requested_uuid", requestedUuid}, {"conflict", true}, {"record", record(requestedUuid)}};
            }
            if (mapping.value(0).toString() != requestedUuid)
            {
                if (value["kind"] == "reminder" && request["deliver_here"].toBool())
                { static_cast<void>(plannerQuery(m_database, "INSERT OR IGNORE INTO replica_notification(uuid, enabled) VALUES (?, 0)", {mapping.value(0)})); }
                const auto canonical = record(mapping.value(0).toString());
                auto baseline = request["legacy_base"].toObject();
                auto remote = canonical["payload"].toObject();
                if (value["kind"] == "task" && !request["legacy_operation"].toString().isEmpty())
                {
                    baseline.remove("created_at"); remote.remove("created_at");
                }
                if (canonical["payload"] != value["payload"] && (baseline.isEmpty() || baseline != remote))
                {
                    return QJsonObject{{"database_id", databaseId}, {"requested_uuid", requestedUuid},
                        {"conflict", true}, {"record", canonical}};
                }
                value["uuid"] = canonical["uuid"];
                expectedBase = plannerVersion(canonical["version"]);
                if (value["kind"] == "task" && value["payload"].isObject())
                {
                    auto body = value["payload"].toObject();
                    body["created_at"] = canonical["payload"].toObject()["created_at"];
                    value["payload"] = body;
                }
            }
        }
        const auto previous = record(value["uuid"].toString());
        if (!previous.isEmpty() && value["kind"] == "reminder" && request["deliver_here"].toBool())
        { static_cast<void>(plannerQuery(m_database, "INSERT OR IGNORE INTO replica_notification(uuid, enabled) VALUES (?, 0)", {value["uuid"].toString()})); }
        if (!previous.isEmpty() && previous["kind"] == value["kind"] && previous["payload"] == value["payload"])
        { return QJsonObject{{"database_id", databaseId}, {"requested_uuid", requestedUuid}, {"conflict", false}, {"record", previous}}; }
        if (!previous.isEmpty() && (previous["kind"] != value["kind"] || plannerVersion(previous["version"]) != expectedBase))
        { return QJsonObject{{"database_id", databaseId}, {"requested_uuid", requestedUuid}, {"conflict", true}, {"record", previous}}; }
        if (previous.isEmpty() && expectedBase != 0) { throw std::invalid_argument{"Неизвестная базовая версия."}; }
        auto query = plannerQuery(m_database, "SELECT local_id FROM replica_records WHERE uuid = ?", {value["uuid"].toString()});
        const auto localId = install(value["kind"].toString(), plannerNext(query) ? query.value(0).toLongLong() : 0, value["payload"]);
        if (value["kind"] == "log" && !value["payload"].isNull() && localId == 0) { throw std::invalid_argument{"Привычка ещё не получена сервером."}; }
        static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_records(uuid, kind, local_id, version, payload) VALUES (?, ?, ?, ?, ?) ON CONFLICT(uuid) DO UPDATE SET local_id = excluded.local_id, version = excluded.version, payload = excluded.payload",
            {value["uuid"].toString(), value["kind"].toString(), QVariant::fromValue<qlonglong>(localId == 0 ? -advance() : localId), advance(), plannerJson(value["payload"])}));
        capture();

        if (value["kind"] == "reminder" && request["deliver_here"].toBool())
        { static_cast<void>(plannerQuery(m_database, "INSERT OR IGNORE INTO replica_notification(uuid, enabled) VALUES (?, 0)", {value["uuid"].toString()})); }
        return QJsonObject{{"database_id", databaseId}, {"requested_uuid", requestedUuid}, {"conflict", false}, {"record", record(value["uuid"].toString())}};
    });
}
QJsonObject SqlitePlannerReplica::pull(const QJsonObject& request)
{
    capture();
    auto state = plannerQuery(m_database, "SELECT database_id FROM replica_state WHERE singleton = 1");
    if (!plannerNext(state)) { throw std::runtime_error{"Не найдена реплика."}; }
    const auto databaseId = state.value(0).toString();
    if (!request["database_id"].toString().isEmpty() && request["database_id"].toString() != databaseId)
    { throw std::invalid_argument{"База сервера заменена. Требуется явное подключение новой базы."}; }
    auto cursor = plannerVersion(request["cursor"]);
    auto query = plannerQuery(m_database, "SELECT uuid, version FROM replica_records WHERE version > ? ORDER BY version LIMIT ?", {cursor, kSyncPageSize + 1});
    QJsonArray records;
    QJsonArray parents;
    std::set<QString> parentKeys;
    bool more{false};
    while (plannerNext(query))
    {
        if (records.size() == kSyncPageSize) { more = true; break; }
        const auto value = record(query.value(0).toString());
        if (value["kind"] == "log" && value["payload"].isObject())
        {
            const auto key = value["payload"].toObject()["habit_uuid"].toString();
            if (parentKeys.insert(key).second) { parents.append(record(key)); }
        }
        records.append(value);
        cursor = query.value(1).toLongLong();
    }

    return {{"database_id", databaseId}, {"cursor", QString::number(cursor)}, {"has_more", more}, {"records", records}, {"parents", parents}};
}
QJsonObject SqlitePlannerReplica::pullRequest() const
{
    auto query = plannerQuery(m_database, "SELECT remote_id, cursor FROM replica_state WHERE singleton = 1");
    if (!plannerNext(query)) { throw std::runtime_error{"Не найдена реплика."}; }

    return {{"database_id", query.value(0).toString()}, {"cursor", QString::number(query.value(1).toLongLong())}};
}
void SqlitePlannerReplica::applyRecord(const QJsonObject& value)
{
    if (value.size() != 4 || !validUuid(value["uuid"]) || !value["kind"].isString()
        || (!value["payload"].isNull() && !value["payload"].isObject())) { throw std::invalid_argument{"Неверная запись сервера."}; }
    const auto version = plannerVersion(value["version"]);
    auto query = plannerQuery(m_database, "SELECT local_id, dirty, version, payload FROM replica_records WHERE uuid = ?", {value["uuid"].toString()});
    const auto exists = plannerNext(query);
    if (exists && query.value(2).toLongLong() >= version) { return; }
    if (exists && query.value(1).toBool())
    {
        static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET conflict = ? WHERE uuid = ?", {plannerJson(value), value["uuid"].toString()}));
        return;
    }
    const auto localId = install(value["kind"].toString(), exists ? query.value(0).toLongLong() : 0, value["payload"]);
    static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_records(uuid, kind, local_id, version, payload) VALUES (?, ?, ?, ?, ?) ON CONFLICT(uuid) DO UPDATE SET local_id = excluded.local_id, version = excluded.version, payload = excluded.payload, dirty = 0, conflict = ''",
        {value["uuid"].toString(), value["kind"].toString(), QVariant::fromValue<qlonglong>(localId == 0 ? -version : localId), version, plannerJson(value["payload"])}));
}
void SqlitePlannerReplica::accept(const QJsonObject& result)
{
    m_database.transaction([this, &result]()
    {
        if (result.size() != 4 || !result["conflict"].isBool() || !result["record"].isObject()) { throw std::invalid_argument{"Неверное подтверждение обмена."}; }
        capture();
        const auto value = result["record"].toObject();
        if (value.size() != 4 || !validUuid(value["uuid"]) || !value["kind"].isString()
            || result["database_id"].toString().isEmpty()) { throw std::invalid_argument{"Неверное подтверждение записи."}; }
        static_cast<void>(plannerVersion(value["version"]));
        auto identifier = result["requested_uuid"].toString();
        const auto current = pullRequest();
        if (!current["database_id"].toString().isEmpty() && current["database_id"] != result["database_id"]) { throw std::invalid_argument{"База сервера изменилась."}; }
        static_cast<void>(plannerQuery(m_database, "UPDATE replica_state SET remote_id = ? WHERE singleton = 1", {result["database_id"].toString()}));
        auto transfer = plannerQuery(m_database, "SELECT request FROM replica_transfer WHERE uuid = ?", {identifier});
        if (!plannerNext(transfer)) { throw std::invalid_argument{"Подтверждена чужая операция."}; }
        const auto frozenRequest = jsonValue(transfer.value(0).toByteArray()).toObject();
        auto sent = frozenRequest["record"].toObject();
        if (value["kind"] != sent["kind"]) { throw std::invalid_argument{"Подтверждён другой вид записи."}; }
        static_cast<void>(plannerQuery(m_database, "DELETE FROM replica_transfer WHERE uuid = ?", {identifier}));
        if (value["uuid"].toString() != identifier)
        {
            auto collision = plannerQuery(m_database, "SELECT uuid FROM replica_records WHERE uuid = ?", {value["uuid"].toString()});
            if (plannerNext(collision)) { throw std::invalid_argument{"Уже получена другая копия прежней записи."}; }
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET uuid = ? WHERE uuid = ?", {value["uuid"].toString(), identifier}));
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_migration SET uuid = ?, legacy_id = '', legacy_operation = '' WHERE uuid = ?", {value["uuid"].toString(), identifier}));
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_notification SET uuid = ? WHERE uuid = ?", {value["uuid"].toString(), identifier}));
            identifier = value["uuid"].toString();
        }
        if (!result["conflict"].toBool() && value["kind"] == "task" && value["payload"].isObject() && sent["payload"].isObject()
            && (!frozenRequest["legacy_id"].toString().isEmpty() || !frozenRequest["legacy_operation"].toString().isEmpty()))
        {
            auto sentBody = sent["payload"].toObject();
            sentBody["created_at"] = value["payload"].toObject()["created_at"];
            sent["payload"] = sentBody;
            auto currentPayload = record(identifier)["payload"].toObject();
            if (!currentPayload.isEmpty())
            {
                currentPayload["created_at"] = sentBody["created_at"];
                auto mapping = plannerQuery(m_database, "SELECT local_id FROM replica_records WHERE uuid = ?", {identifier});
                if (plannerNext(mapping))
                {
                    const auto localId = install("task", mapping.value(0).toLongLong(), currentPayload);
                    static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET payload = ? WHERE uuid = ?", {plannerJson(payload("task", localId)), identifier}));
                }
            }
        }
        if (result["conflict"].toBool())
        {
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET conflict = ? WHERE uuid = ?", {plannerJson(value), identifier}));
        }
        else
        {
            const auto version = plannerVersion(value["version"]);
            if (value["kind"] != sent["kind"] || value["payload"] != sent["payload"]) { throw std::invalid_argument{"Подтверждение изменило содержание записи."}; }
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET version = ?, dirty = CASE WHEN payload = ? THEN 0 ELSE 1 END WHERE uuid = ?", {version, plannerJson(sent["payload"]), identifier}));
        }
    });
}
void SqlitePlannerReplica::merge(const QJsonObject& result)
{
    m_database.transaction([this, &result]()
    {
        if (result.size() != 5 || !result["records"].isArray() || !result["parents"].isArray() || !result["has_more"].isBool()
            || result["database_id"].toString().isEmpty()) { throw std::invalid_argument{"Неверная страница обмена."}; }
        capture();
        const auto previous = pullRequest();
        if (!previous["database_id"].toString().isEmpty() && previous["database_id"] != result["database_id"])
        { throw std::invalid_argument{"База сервера изменилась."}; }
        auto last = plannerVersion(previous["cursor"]);
        const auto cursor = plannerVersion(result["cursor"]);
        for (const auto& parent : result["parents"].toArray())
        {
            if (parent.toObject()["kind"] != "habit") { throw std::invalid_argument{"Неверная зависимость страницы."}; }
            applyRecord(parent.toObject());
        }
        for (const auto& item : result["records"].toArray())
        {
            const auto value = item.toObject();
            const auto version = plannerVersion(value["version"]);
            if (version <= last || version > cursor) { throw std::invalid_argument{"Нарушен порядок страницы."}; }
            applyRecord(value);
            last = version;
        }
        materializeDeferred();
        if (cursor < last) { throw std::invalid_argument{"Курсор движется назад."}; }
        static_cast<void>(plannerQuery(m_database, "UPDATE replica_state SET remote_id = ?, cursor = ? WHERE singleton = 1", {result["database_id"].toString(), cursor}));
    });
}
std::vector<core::ClientPendingPlannerEntry> SqlitePlannerReplica::status() const
{
    std::vector<core::ClientPendingPlannerEntry> result;
    auto query = plannerQuery(m_database, "SELECT uuid, kind, payload, conflict FROM replica_records WHERE dirty = 1 OR conflict != '' ORDER BY rowid");
    while (plannerNext(query))
    {
        auto value = jsonValue(query.value(2).toByteArray()).toObject();
        if (query.value(1).toString() == "event") { value = value["schedule"].toObject(); }
        const auto title = value.value("title").toString(value.value("name").toString("Изменение планировщика"));
        const auto kind = query.value(1).toString();
        const auto label = kind == "task" ? "Задача" : kind == "event" ? "Событие"
            : kind == "habit" ? "Привычка" : kind == "reminder" ? "Напоминание" : "Отметка привычки";
        result.push_back({false, query.value(0).toString().toStdString(), title.toStdString(), label, {},
            query.value(3).toByteArray().isEmpty() ? "" : "Конфликт: выберите местную или серверную версию."});
    }

    return result;
}
void SqlitePlannerReplica::resolve(const QString& uuid, bool keepLocal)
{
    m_database.transaction([this, &uuid, keepLocal]()
    {
        auto query = plannerQuery(m_database, "SELECT conflict FROM replica_records WHERE uuid = ? AND conflict != ''", {uuid});
        if (!plannerNext(query)) { return; }
        const auto value = jsonValue(query.value(0).toByteArray()).toObject();
        if (keepLocal)
        { static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET version = ?, conflict = '', dirty = 1 WHERE uuid = ?", {plannerVersion(value["version"]), uuid})); }
        else
        {
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET version = 0, dirty = 0, conflict = '' WHERE uuid = ?", {uuid}));
            applyRecord(value);
        }
        materializeDeferred();
    });
}
void SqlitePlannerReplica::adopt(const QString& kind, std::int64_t localId, const QString& identifier)
{
    static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET uuid = ?, dirty = 0 WHERE kind = ? AND local_id = ?", {identifier, kind, QVariant::fromValue<qlonglong>(localId)}));
}
void SqlitePlannerReplica::preserveCreation(const QString& uuid, const QString& operationId)
{
    static_cast<void>(plannerQuery(m_database, "INSERT OR IGNORE INTO replica_migration(operation_id) VALUES (?)", {operationId}));
    static_cast<void>(uuid);
}
void SqlitePlannerReplica::seed(const QString& marker, const QString& kind, const QJsonObject& value,
    const QString& legacyId, const QString& legacyOperation)
{
    m_database.transaction([this, &marker, &kind, &value, &legacyId, &legacyOperation]()
    {
        auto query = plannerQuery(m_database, "SELECT operation_id FROM replica_migration WHERE operation_id = ?", {marker});
        if (plannerNext(query)) { return; }
        if (!legacyId.isEmpty())
        {
            auto existing = plannerQuery(m_database, "SELECT uuid FROM replica_migration WHERE legacy_id = ? AND uuid IN (SELECT uuid FROM replica_records WHERE kind = ?)", {legacyId, kind});
            if (plannerNext(existing))
            {
                static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_migration(operation_id, uuid, legacy_id, legacy_operation, initial_payload) VALUES (?, ?, ?, ?, ?)", {marker, existing.value(0), legacyId.isNull() ? QString{""} : legacyId, legacyOperation.isNull() ? QString{""} : legacyOperation, plannerJson(record(existing.value(0).toString())["payload"])}));
                return;
            }
        }
        const auto localId = install(kind, 0, value);
        capture();
        const auto key = uuid(kind, localId);
        static_cast<void>(plannerQuery(m_database, "INSERT INTO replica_migration(operation_id, uuid, legacy_id, legacy_operation, initial_payload) VALUES (?, ?, ?, ?, ?)", {marker, key, legacyId.isNull() ? QString{""} : legacyId, legacyOperation.isNull() ? QString{""} : legacyOperation, plannerJson(payload(kind, localId))}));
        if (kind == "reminder" && legacyId.isEmpty()) { enableNotification(localId, true); }
    });
}

void SqlitePlannerReplica::materializeDeferred()
{
    auto query = plannerQuery(m_database, "SELECT uuid, payload FROM replica_records WHERE kind = 'log' AND local_id < 0 AND dirty = 0");
    while (plannerNext(query))
    {
        const auto value = jsonValue(query.value(1).toByteArray());
        if (value.isNull()) { continue; }
        const auto identifier = install("log", 0, value);
        if (identifier != 0)
        {
            static_cast<void>(plannerQuery(m_database, "UPDATE replica_records SET local_id = ? WHERE uuid = ?", {QVariant::fromValue<qlonglong>(identifier), query.value(0)}));
        }
    }
}

}
