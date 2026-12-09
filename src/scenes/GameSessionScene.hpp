#pragma once

#include "spire/session/GameSession.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cocos2d {
class DrawNode;
class Label;
class LayerColor;
class MenuItem;
class Node;
class Sprite;
}
namespace spire {

class GameSessionScene final : public cocos2d::Scene {
public:
    static GameSessionScene* create(std::shared_ptr<session::IGameSession>, session::SessionFactory);
private:
    struct HandCard {
        cocos2d::Node* item = nullptr;
        session::CardView card;
        cocos2d::Vec2 restPosition;
        float restRotation = 0.0f;
        bool hovered = false;
    };

    bool initWithSession(std::shared_ptr<session::IGameSession>);
    void onEnter() override;
    void update(float) override;
    void layout();
    void refresh();
    void renderMap();
    void renderBattle();
    void renderReward();
    void renderResult();
    void setupInput();
    void updateCards(float dt);
    void updateTargetLine();
    void selectCard(game::CardInstanceId);
    void submit(session::Request);
    void selectPlayer(game::ActorId);
    void playCard(const session::CardView&);
    void animateCardPlayed(game::ActorId target);
    [[nodiscard]] cocos2d::Vec2 pointerPosition(cocos2d::Event*) const;
    [[nodiscard]] HandCard* cardAt(cocos2d::Vec2);
    [[nodiscard]] game::ActorId enemyAt(cocos2d::Vec2) const;

    std::shared_ptr<session::IGameSession> session_;
    session::SessionFactory sessions_;
    session::GameSnapshot snapshot_;
    std::uint64_t nextRequestId_ = 1;
    std::uint64_t nextSequence_ = 1;
    game::ActorId activePlayerId_ = game::kInvalidActorId;
    game::ActorId targetId_ = game::kInvalidActorId;
    game::CardInstanceId selectedCardId_ = 0;
    game::CardInstanceId pressedCardId_ = 0;
    std::string feedback_ = "点击可用节点开始冒险。";
    cocos2d::Vec2 pointer_;
    cocos2d::Vec2 pointerDown_;
    bool pointerHeld_ = false;
    bool dragging_ = false;
    bool submitting_ = false;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
    cocos2d::Label* feedbackLabel_ = nullptr;
    cocos2d::DrawNode* targetLine_ = nullptr;
    std::vector<HandCard> handCards_;
    std::unordered_map<game::ActorId, cocos2d::MenuItem*> enemyItems_;
    std::unordered_map<game::ActorId, cocos2d::Sprite*> actorSprites_;
};
} // namespace spire
