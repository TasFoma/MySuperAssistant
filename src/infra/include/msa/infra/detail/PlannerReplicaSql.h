#pragma once

#include "msa/infra/SqliteDatabase.h"

#include <QJsonObject>
#include <QSqlQuery>
#include <QVariant>

namespace msa::infra::detail
{
/// @brief Подготавливает запрос с параметрами, SQL-ошибки передаёт исключением.
[[nodiscard]] QSqlQuery plannerQuery(const SqliteDatabase& database, const QString& sql, const QVariantList& values = {});
/// @brief Следующая строка с проверкой отложенной ошибки SQLite.
[[nodiscard]] bool plannerNext(QSqlQuery& query);
/// @brief Каноническое представление одного объекта для сравнения и журнала.
[[nodiscard]] QByteArray plannerJson(const QJsonValue& value);
/// @brief Строгий разбор версии без потери точности JSON-чисел.
[[nodiscard]] qlonglong plannerVersion(const QJsonValue& value);
}
