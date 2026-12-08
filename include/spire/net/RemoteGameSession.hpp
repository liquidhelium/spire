#pragma once

#include "spire/net/Protocol.hpp"
#include "spire/net/Transport.hpp"
#include "spire/session/GameSession.hpp"
#include "spire/session/LocalGameSession.hpp"

#include <memory>
#include <unordered_map>
#include <vector>

namespace spire::net {

class RemoteGameSession final : public session::IGameSession {
public:
    explicit RemoteGameSession(std::shared_ptr<IConnection> connection);
    [[nodiscard]] session::GameSnapshot snapshot() const override;
    void submit(session::RequestContext, session::Request) override;
    [[nodiscard]] std::vector<session::Update> drainUpdates() override;
    void disconnect() override;
    void receive(std::span<const std::uint8_t> bytes);

private:
    std::shared_ptr<IConnection> connection_;
    session::GameSnapshot snapshot_;
    std::vector<session::Update> pending_;
    std::uint64_t lastSequence_ = 0;
    std::string scopeId_;
};

class HostGameSession {
public:
    HostGameSession();
    void attach(session::ActorId playerId, std::shared_ptr<IConnection> connection);
    void detach(session::ActorId playerId);
    void receive(session::ActorId playerId, std::span<const std::uint8_t> bytes);
    void publish(session::RequestContext context, session::Update update);

private:
    session::LocalGameSession local_;
    std::unordered_map<session::ActorId,std::shared_ptr<IConnection>> connections_;
    std::unordered_map<std::uint64_t,session::Update> responses_;
};

} // namespace spire::net
