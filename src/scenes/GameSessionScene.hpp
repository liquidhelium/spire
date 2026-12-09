#pragma once

#include "spire/session/GameSession.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace cocos2d {
class LayerColor;
class MenuItem;
class Node;
class Sprite;
}
namespace spire {
class HandView;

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
    void completeCardPlay(const session::CardView&, std::optional<game::ActorId>);
    void animateCardEffect(const session::CardView&, const std::unordered_map<game::ActorId, int>& previousHp);
    [[nodiscard]] std::optional<game::ActorId> resolveDropTarget(cocos2d::Vec2, game::TargetType) const;
    [[nodiscard]] cocos2d::Vec2 targetPosition(std::optional<game::ActorId>) const;
    void updateTargetGlow();

    std::shared_ptr<session::IGameSession> session_;
    session::SessionFactory sessions_;
    session::GameSnapshot snapshot_;
    std::uint64_t nextRequestId_ = 1;
    std::uint64_t nextSequence_ = 1;
    game::ActorId activePlayerId_ = game::kInvalidActorId;
    game::ActorId targetId_ = game::kInvalidActorId;
    bool submitting_ = false;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
    HandView* hand_ = nullptr;
    cocos2d::Node* targetGlow_ = nullptr;
    game::ActorId glowTargetId_ = game::kInvalidActorId;
    std::unordered_map<game::ActorId, cocos2d::MenuItem*> enemyItems_;
    std::unordered_map<game::ActorId, cocos2d::Sprite*> actorSprites_;
};
} // namespace spire
