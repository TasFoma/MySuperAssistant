#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <stdexcept>

namespace msa::infra::detail
{
QSqlQuery plannerQuery(const SqliteDatabase& database, const QString& sql, const QVariantList& values)
{
    QSqlQuery query{database.connection()};
    if (!query.prepare(sql)) { throw std::runtime_error{"Не удалось подготовить запись планировщика."}; }
    for (const auto& value : values) { query.addBindValue(value); }
    if (!query.exec()) { throw std::runtime_error{"Ошибка локального хранилища планировщика."}; }

    return query;
}
bool plannerNext(QSqlQuery& query)
{
    if (query.next()) { return true; }
    if (query.lastError().isValid()) { throw std::runtime_error{"Не удалось прочитать планировщик."}; }

    return false;
}
QByteArray plannerJson(const QJsonValue& value)
{
    return QJsonDocument{QJsonArray{value}}.toJson(QJsonDocument::Compact);
}
qlonglong plannerVersion(const QJsonValue& value)
{
    bool valid{false};
    const auto number = value.toString().toLongLong(&valid);
    if (!valid || number < 0 || QString::number(number) != value.toString())
    { throw std::invalid_argument{"Неверная версия планировщика."}; }

    return number;
}
}
