#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"
#include <functional>
#include <optional>
#include <unordered_set>
#include <vector>

namespace cocos2d { class DrawNode; class Event; class Label; }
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
    void setCards(std::vector<session::CardView>, bool interactive);
    void reset();
    void setResolving(bool value) { resolving_ = value; }
    void cancelGesture();
    [[nodiscard]] bool isPlaying() const { return playing_; }
    [[nodiscard]] std::optional<game::ActorId> selectedTarget() const {
        if (!selectedCardId_ || selectedTargetId_ == game::kInvalidActorId) return std::nullopt;
        return selectedTargetId_;
    }

private:
    struct CardSlot {
        cocos2d::Node* node = nullptr;
        cocos2d::DrawNode* glow = nullptr;
        session::CardView card;
        cocos2d::Vec2 restPosition;
        float dealElapsed = 0.0f;
        bool hovered = false;
        bool playable = false;
        bool dealing = false;
    };

    void setupInput();
    void scrollTo(float value);
    void drawSlider();
    void lift(CardSlot&);
    void restore(CardSlot&);
    void hoverAt(cocos2d::Vec2);
    void updateCards(float);
    void updateTargetLine();
    void beginPlay(game::CardInstanceId, std::optional<game::ActorId>);
    [[nodiscard]] CardSlot* cardAt(cocos2d::Vec2);
    [[nodiscard]] CardSlot* findCard(game::CardInstanceId);
    [[nodiscard]] cocos2d::Vec2 pointerPosition(cocos2d::Event*) const;
    [[nodiscard]] static bool needsTarget(game::TargetType);

    std::vector<CardSlot> cards_;
    std::unordered_set<game::CardInstanceId> knownCards_;
    cocos2d::Node* viewport_ = nullptr;
    cocos2d::DrawNode* slider_ = nullptr;
    cocos2d::Label* range_ = nullptr;
    float offset_ = 0;
    float maxOffset_ = 0;
    float grab_ = 0;
    bool sliding_ = false;
    bool resolving_ = false;
    cocos2d::DrawNode* targetLine_ = nullptr;
    ResolveTarget resolveTarget_;
    TargetPosition targetPosition_;
    PlayCard playCard_;
    game::CardInstanceId selectedCardId_ = 0;
    game::ActorId selectedTargetId_ = game::kInvalidActorId;
    game::CardInstanceId pressedCardId_ = 0;
    cocos2d::Vec2 pointer_;
    cocos2d::Vec2 pointerDown_;
    cocos2d::Vec2 grabOffset_;
    bool dragging_ = false;
    bool playing_ = false;
    bool pendingPlay_ = false;
};
} // namespace spire
