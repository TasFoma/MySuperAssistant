#include "msa/infra/SqliteOperationLedger.h"

#include <QJsonDocument>
#include <QSqlQuery>
#include <QVariant>
#include <stdexcept>

namespace msa::infra
{
SqliteOperationLedger::SqliteOperationLedger(SqliteDatabase& database) : m_database{database}
{
}
QJsonObject SqliteOperationLedger::apply(const QString& operationId, const QJsonObject& payload,
                                       const std::function<QJsonObject()>& operation)
{
    QJsonObject result;
    const auto encoded = QJsonDocument{payload}.toJson(QJsonDocument::Compact);
    m_database.transaction([this, &operationId, &encoded, &operation, &result]()
    {
        QSqlQuery query{m_database.connection()};
        if (!query.prepare("SELECT payload, result FROM planner_operations WHERE operation_id = ?"))
        {
            throw std::runtime_error{"Не удалось прочитать журнал операций."};
        }
        query.addBindValue(operationId);
        if (!query.exec()) { throw std::runtime_error{"Не удалось прочитать журнал операций."}; }
        if (query.next())
        {
            if (query.value(0).toByteArray() != encoded)
            {
                throw std::invalid_argument{"Идентификатор операции уже использован для другой записи."};
            }
            result = QJsonDocument::fromJson(query.value(1).toByteArray()).object();
            return;
        }
        query.finish();
        result = operation();
        if (!query.prepare("INSERT INTO planner_operations(operation_id, payload, result) VALUES (?, ?, ?)"))
        {
            throw std::runtime_error{"Не удалось сохранить результат операции."};
        }
        query.addBindValue(operationId);
        query.addBindValue(encoded);
        query.addBindValue(QJsonDocument{result}.toJson(QJsonDocument::Compact));
        if (!query.exec()) { throw std::runtime_error{"Не удалось сохранить результат операции."}; }
    });

    return result;
}
}
