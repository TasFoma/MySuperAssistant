#pragma once

#include "msa/infra/SqliteDatabase.h"

#include <QJsonObject>
#include <QString>
#include <functional>

namespace msa::infra
{
/// @brief Атомарно сохраняет результат создания вместе с записью для защиты от повторов.
class SqliteOperationLedger final
{
public:
    /// @brief База с таблицей planner_operations должна жить дольше журнала.
    explicit SqliteOperationLedger(SqliteDatabase& database);
    /// @brief Повтор возвращает прежний результат; другой payload с тем же ID отклоняется.
    [[nodiscard]] QJsonObject apply(const QString& operationId, const QJsonObject& payload,
                                   const std::function<QJsonObject()>& operation);
private:
    SqliteDatabase& m_database;
};
}
