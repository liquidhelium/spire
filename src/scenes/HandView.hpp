#pragma once

#include "scenes/PointerInput.hpp"
#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"
#include <functional>
#include <optional>
#include <unordered_set>
#include <vector>

namespace cocos2d { class DrawNode; }
namespace spire {
class BattleStage;

class HandView final : public cocos2d::Node {
public:
    using ResolveTarget = std::function<std::optional<game::ActorId>(cocos2d::Vec2, game::TargetType)>;
    using TargetPosition = std::function<cocos2d::Vec2(std::optional<game::ActorId>)>;
    using PlayCard = std::function<void(const session::CardView&, std::optional<game::ActorId>)>;

    static HandView* create(BattleStage& stage);
    bool init() override;
    void update(float) override;
    void setHandlers(ResolveTarget, TargetPosition, PlayCard);
    void setCards(std::vector<session::CardView>, bool interactive);
    void setImmediateSubmit(bool value) { immediateSubmit_ = value; }
    void reset();
    void hideForModal();
    void exhaustSelected(game::CardInstanceId uid, cocos2d::Vec2 center);
    void setResolving(bool value) {
        resolving_ = value;
        if (value) cancelGesture();
    }
    void cancelGesture() { input_.cancel(); }
    [[nodiscard]] bool isPlaying() const { return playing_; }
    [[nodiscard]] std::optional<game::ActorId> selectedTarget() const {
        if (!selectedCardId_ || selectedTargetId_ == game::kInvalidActorId) return std::nullopt;
        return selectedTargetId_;
    }

private:
    explicit HandView(BattleStage& stage) : stage_(stage) {}
    BattleStage& stage_;

    struct CardSlot {
        cocos2d::Node* node = nullptr;
        cocos2d::DrawNode* glow = nullptr;
        cocos2d::Node* face = nullptr;
        session::CardView card;
        cocos2d::Vec2 restPosition;
        float restRotation = 0.0f;
        float dealElapsed = 0.0f;
        bool hovered = false;
        bool playable = false;
        bool dealing = false;
        bool returning = false;
    };

    void setupInput();
    CardSlot* hoverAt(cocos2d::Vec2);
    void layoutHand();
    void updateCards(float);
    void updateTargetLine();
    void beginPlay(CardSlot&, std::optional<game::ActorId>);
    [[nodiscard]] CardSlot* cardAt(cocos2d::Vec2);
    [[nodiscard]] CardSlot* findCard(game::CardInstanceId);
    [[nodiscard]] static bool needsTarget(game::TargetType);

    std::vector<CardSlot> cards_;
    std::unordered_set<game::CardInstanceId> knownCards_;
    bool resolving_ = false;
    cocos2d::DrawNode* targetLine_ = nullptr;
    ResolveTarget resolveTarget_;
    TargetPosition targetPosition_;
    PlayCard playCard_;
    game::CardInstanceId selectedCardId_ = 0;
    game::ActorId selectedTargetId_ = game::kInvalidActorId;
    game::CardInstanceId pressedCardId_ = 0;
    cocos2d::Vec2 pointer_;
    PointerInput input_;
    cocos2d::Vec2 grabOffset_;
    bool dragging_ = false;
    bool playing_ = false;
    bool immediateSubmit_ = false;
};
} // namespace spire
