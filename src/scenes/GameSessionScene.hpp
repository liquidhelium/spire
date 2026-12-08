#pragma once

#include "spire/session/GameSession.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"
#include <memory>
#include <string>

namespace cocos2d { class LayerColor; class Node; }
namespace spire {

class GameSessionScene final : public cocos2d::Scene {
public:
    static GameSessionScene* create(std::shared_ptr<session::IGameSession>, session::SessionFactory);
private:
    bool initWithSession(std::shared_ptr<session::IGameSession>);
    void onEnter() override;
    void update(float) override;
    void layout();
    void refresh();
    void renderMap();
    void renderBattle();
    void renderReward();
    void renderResult();
    void submit(session::Request);
    void selectPlayer(game::ActorId);

    std::shared_ptr<session::IGameSession> session_;
    session::SessionFactory sessions_;
    session::GameSnapshot snapshot_;
    std::uint64_t nextRequestId_=1;
    std::uint64_t nextSequence_=1;
    game::ActorId activePlayerId_=game::kInvalidActorId;
    game::ActorId targetId_=game::kInvalidActorId;
    std::string feedback_="点击可用节点开始冒险。";
    cocos2d::LayerColor* background_=nullptr;
    cocos2d::Node* root_=nullptr;
    cocos2d::Node* content_=nullptr;
};
} // namespace spire
