#pragma once

#include "msa/client/OfflinePlanner.h"
#include "msa/core/ClientData.h"
#include "msa/infra/TcpClient.h"
#include "msa/ui/ClientModels.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <cstdint>
#include <map>
#include <optional>

namespace msa::client
{
/// @brief Связывает типизированные модели и транспорт; формат JSON остаётся в infra.
class ClientController final : public QObject
{
public:
    /// @brief Объекты невладеющие, должны жить дольше связки в том же потоке Qt.
    ClientController(infra::TcpClient& client, ui::ClientModels& models, QObject* parent = nullptr, OfflinePlanner* planner = nullptr);
    /// @brief Завершает сессию перед уничтожением связки, сохраняя unknown ожидавших записей.
    void stop();

private:
    struct Context
    {
        std::optional<core::ClientReadRequest> read{};
        std::optional<core::ClientAction> action{};
        std::uint64_t session{};
        std::uint64_t view{};
        std::uint64_t sequence{};
        QString key{};
        bool syncPush{false};
        bool syncPull{false};
    };
    void read(core::ClientReadRequest request, std::uint64_t session, std::uint64_t view);
    void act(const core::ClientAction& action);
    void response(const infra::ProtocolSuccess& response);
    void queueRefresh();
    void updateState();
    void syncPlanner();
    void cachePlanner(const core::ClientReadRequest& request, const QJsonObject& result);

private:
    infra::TcpClient& m_client;
    ui::ClientModels& m_models;
    std::map<QString, Context> m_pending{};
    std::map<QString, std::uint64_t> m_sequences{};
    OfflinePlanner* m_planner{};
    QTimer m_syncTimer{this};
    bool m_syncBlocked{false};
    int m_attempt{0};
    int m_delay{0};
    bool m_refreshQueued{false};
};
} // namespace msa::client
