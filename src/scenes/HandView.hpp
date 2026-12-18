#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"
#include <functional>
#include <optional>
#include <unordered_set>
#include <vector>

namespace cocos2d { class Label; class DrawNode; class Event; }
namespace spire {

class HandView final : public cocos2d::Node {
public:
    using ResolveTarget = std::function<std::optional<game::ActorId>(cocos2d::Vec2, game::TargetType)>;
    using TargetPosition = std::function<cocos2d::Vec2(std::optional<game::ActorId>)>;
    using PlayCard = std::function<void(const session::CardView&, std::optional<game::ActorId>)>;

    static HandView* create();
    bool init() override;
    void update(float) override;
    void setHandlers(ResolveTarget, TargetPosition, PlayCard);
    void setDefaults(game::ActorId enemy, game::ActorId player);
    void setCards(std::vector<session::CardView>, bool interactive);
    void reset();
    void setInputEnabled(bool enabled);
    void cancelPendingPlay();
    [[nodiscard]] std::optional<game::ActorId> selectedTarget() const {
        if (!selectedCardId_ || selectedTargetId_ == game::kInvalidActorId) return std::nullopt;
        return selectedTargetId_;
    }

private:
    struct CardSlot {
        cocos2d::Node* node = nullptr;
        session::CardView card;
        cocos2d::Vec2 restPosition;
        float restRotation = 0.0f;
        float dealElapsed = 0.0f;
        bool hovered = false;
        bool playable = false;
        bool dealing = false;
        bool playing = false;
    };

    void setupInput();
    void updateCards(float);
    void updateTargetLine();
    void updatePreview();
    void beginPlay(CardSlot&, std::optional<game::ActorId>);
    [[nodiscard]] CardSlot* cardAt(cocos2d::Vec2);
    [[nodiscard]] CardSlot* findCard(game::CardInstanceId);
    [[nodiscard]] cocos2d::Vec2 pointerPosition(cocos2d::Event*) const;
    [[nodiscard]] static bool needsTarget(game::TargetType);

    std::vector<CardSlot> cards_;
    std::unordered_set<game::CardInstanceId> knownCards_;
    cocos2d::DrawNode* targetLine_ = nullptr;
    cocos2d::DrawNode* preview_ = nullptr;
    cocos2d::Label* previewTitle_ = nullptr;
    cocos2d::Label* previewText_ = nullptr;
    bool inputEnabled_ = false;
    ResolveTarget resolveTarget_;
    TargetPosition targetPosition_;
    PlayCard playCard_;
    game::ActorId defaultEnemy_ = game::kInvalidActorId;
    game::ActorId defaultPlayer_ = game::kInvalidActorId;
    game::CardInstanceId selectedCardId_ = 0;
    game::ActorId selectedTargetId_ = game::kInvalidActorId;
    game::CardInstanceId pressedCardId_ = 0;
    cocos2d::Vec2 pointer_;
    cocos2d::Vec2 pointerDown_;
    bool pointerHeld_ = false;
    bool dragging_ = false;
    bool playing_ = false;
};
} // namespace spire
