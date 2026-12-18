#include "scenes/HandView.hpp"

#include "2d/CCAction.h"
#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCSprite.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventMouse.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
constexpr float kWidth = 1152.0f;

void fit(Sprite* sprite, Size size) {
    const auto original = sprite->getContentSize();
    if (original.width > 0 && original.height > 0)
        sprite->setScale(std::min(size.width / original.width, size.height / original.height));
}
Node* cardNode(const session::CardView& card, Size size, bool playable) {
    auto* node = Node::create(); node->setContentSize(size);
    if (auto* sprite = Sprite::create(card.artPath)) {
        sprite->getTexture()->setAntiAliasTexParameters();
        fit(sprite, size); sprite->setPosition(Vec2::ZERO); sprite->setOpacity(playable ? 255 : 110); node->addChild(sprite);
    }
    return node;
}
}

HandView* HandView::create() {
    auto* view = new (std::nothrow) HandView();
    if (view && view->init()) { view->autorelease(); return view; }
    delete view; return nullptr;
}
bool HandView::init() {
    if (!Node::init()) return false;
    targetLine_ = DrawNode::create(); addChild(targetLine_, -100);
    preview_ = DrawNode::create(); addChild(preview_, 1600);
    preview_->drawSolidRect({-206, -52}, {206, 52}, {0.05f, 0.09f, 0.16f, 0.94f});
    preview_->drawRect({-206, -52}, {206, 52}, {0.42f, 0.65f, 0.96f, 1});
    preview_->setVisible(false);
    previewTitle_ = Label::createWithSystemFont("", "Microsoft YaHei", 18);
    previewText_ = Label::createWithSystemFont("", "Microsoft YaHei", 16);
    previewTitle_->setPosition({0, 31}); previewTitle_->setTextColor({175, 220, 255, 255});
    previewText_->setPosition({0, -14}); previewText_->setDimensions(388, 64);
    previewText_->setOverflow(Label::Overflow::SHRINK);
    previewText_->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    preview_->addChild(previewTitle_); preview_->addChild(previewText_);
    setupInput(); scheduleUpdate(); return true;
}
void HandView::setHandlers(ResolveTarget resolve, TargetPosition position, PlayCard play) {
    resolveTarget_ = std::move(resolve); targetPosition_ = std::move(position); playCard_ = std::move(play);
}
void HandView::setDefaults(game::ActorId enemy, game::ActorId player) { defaultEnemy_ = enemy; defaultPlayer_ = player; }
void HandView::reset() { setCards({}, false); knownCards_.clear(); }

void HandView::setCards(std::vector<session::CardView> cards, bool interactive) {
    preview_->setVisible(false);
    for (auto& slot : cards_) if (slot.node) slot.node->removeFromParent();
    cards_.clear(); selectedCardId_ = 0; selectedTargetId_ = game::kInvalidActorId; pressedCardId_ = 0;
    pointerHeld_ = false; dragging_ = false; playing_ = false; targetLine_->clear();
    const std::size_t count = cards.size();
    const float width = count > 7 ? 150.0f : 170.0f;
    const float spacing = count > 1 ? std::min(width * 0.82f, 720.0f / static_cast<float>(count - 1)) : 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const auto card = cards[i];
        const float offset = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f;
        const float normalized = count > 1 ? offset / (static_cast<float>(count - 1) * 0.5f) : 0.0f;
        const Vec2 rest{kWidth / 2 + offset * spacing, 110.0f + (1.0f - normalized * normalized) * 34.0f};
        const bool playable = interactive && card.affordable;
        auto* node = cardNode(card, {width, width * 1.5f}, playable);
        node->setLocalZOrder(static_cast<int>(i)); addChild(node);
        const bool isNew = knownCards_.insert(card.uid).second;
        if (isNew) { node->setPosition({85, 320}); node->setScale(0.65f); node->setRotation(-18.0f); }
        else { node->setPosition(rest); node->setRotation(normalized * 11.0f); }
        cards_.push_back({node, card, rest, normalized * 11.0f, -static_cast<float>(i) * 0.045f, false, playable, isNew, false});
    }
}

void HandView::setInputEnabled(bool enabled) {
    inputEnabled_ = enabled;
    if (!enabled) cancelPendingPlay();
}

void HandView::cancelPendingPlay() {
    playing_ = pointerHeld_ = dragging_ = false;
    pressedCardId_ = selectedCardId_ = 0;
    selectedTargetId_ = game::kInvalidActorId;
    targetLine_->clear(); preview_->setVisible(false);
    for (auto& slot : cards_) {
        slot.hovered = false;
        if (!slot.playing) continue;
        slot.playing = false;
        slot.node->stopAllActions();
        slot.node->setPosition(slot.restPosition);
        slot.node->setScale(1.0f); slot.node->setRotation(slot.restRotation);
        for (auto* child : slot.node->getChildren()) {
            child->stopAllActions(); child->setOpacity(slot.playable ? 255 : 110);
        }
    }
}

void HandView::updatePreview() {
    const auto* slot = dragging_ ? findCard(pressedCardId_) : cardAt(pointer_);
    if (!slot || (!dragging_ && !slot->hovered)) { preview_->setVisible(false); return; }
    const auto& card = slot->card;
    const auto target = dragging_ ? selectedTargetId_ : card.target == game::TargetType::SingleEnemy
        ? defaultEnemy_ : card.target == game::TargetType::Self ? card.ownerId : defaultPlayer_;
    const auto it = std::ranges::find(card.targetPreviews, target, &session::CardTargetPreviewView::targetId);
    previewTitle_->setString(card.name + "  ·  " + (card.isXCost ? "X" : std::to_string(card.cost))
        + " 费  ·  " + game::toDisplayName(card.target));
    previewText_->setString(it == card.targetPreviews.end() ? card.description : it->description);
    preview_->setPosition({dragging_ ? (pointer_.x < kWidth / 2 ? 900.0f : 252.0f) : kWidth / 2, 706});
    preview_->setVisible(true);
}

void HandView::setupInput() {
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](Event* event) {
        if (!inputEnabled_ || !isVisible() || playing_) return;
        pointer_ = pointerPosition(event);
        if (pointerHeld_ && pressedCardId_ && !dragging_ && pointer_.distanceSquared(pointerDown_) > 100.0f) {
            dragging_ = true;
            if (auto* card = findCard(pressedCardId_); card && needsTarget(card->card.target)) {
                selectedCardId_ = pressedCardId_;
                selectedTargetId_ = card->card.target == game::TargetType::SingleEnemy ? defaultEnemy_
                    : card->card.target == game::TargetType::Self ? card->card.ownerId : defaultPlayer_;
            }
        }
        auto* hovered = dragging_ ? nullptr : cardAt(pointer_);
        for (auto& card : cards_) card.hovered = &card == hovered;
        updateTargetLine(); updatePreview();
    };
    mouse->onMouseDown = [this](Event* event) {
        if (!inputEnabled_ || !isVisible() || playing_) return;
        auto* mouseEvent = static_cast<EventMouse*>(event);
        if (mouseEvent->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerDown_ = pointerPosition(event); pointerHeld_ = true; dragging_ = false; pressedCardId_ = 0;
        if (auto* card = cardAt(pointer_); card && card->playable && !card->dealing) pressedCardId_ = card->card.uid;
    };
    mouse->onMouseUp = [this](Event* event) {
        if (!inputEnabled_ || !isVisible() || playing_) return;
        auto* mouseEvent = static_cast<EventMouse*>(event);
        if (mouseEvent->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerPosition(event);
        auto* pressed = findCard(pressedCardId_);
        if (pressed && pressed->playable && dragging_) {
            if (needsTarget(pressed->card.target)) {
                auto target = resolveTarget_ ? resolveTarget_(pointer_, pressed->card.target) : std::nullopt;
                if (target) beginPlay(*pressed, target);
                else { selectedCardId_ = 0; selectedTargetId_ = game::kInvalidActorId; }
            } else if (pointer_.y >= 180.0f) beginPlay(*pressed, std::nullopt);
        }
        if (!playing_) {
            pointerHeld_ = false; dragging_ = false; pressedCardId_ = selectedCardId_ = 0;
            selectedTargetId_ = game::kInvalidActorId;
            auto* hovered = cardAt(pointer_);
            for (auto& card : cards_) card.hovered = &card == hovered;
            updateTargetLine(); updatePreview();
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
}

Vec2 HandView::pointerPosition(Event* event) const {
    const auto* mouse = static_cast<EventMouse*>(event);
    return convertToNodeSpace({mouse->getCursorX(), mouse->getCursorY()});
}
HandView::CardSlot* HandView::findCard(game::CardInstanceId uid) {
    const auto it = std::find_if(cards_.begin(), cards_.end(), [uid](const auto& card) { return card.card.uid == uid; });
    return it == cards_.end() ? nullptr : &*it;
}
HandView::CardSlot* HandView::cardAt(Vec2 point) {
    CardSlot* result = nullptr;
    for (auto& card : cards_) {
        const auto size = card.node->getContentSize();
        const Rect rest(card.restPosition.x - size.width / 2, card.restPosition.y - size.height / 2, size.width, size.height);
        if (rest.containsPoint(point)) result = &card;
    }
    return result;
}
bool HandView::needsTarget(game::TargetType type) {
    return type == game::TargetType::SingleEnemy || type == game::TargetType::Self || type == game::TargetType::SingleAlly;
}

void HandView::update(float dt) { updateCards(dt); updateTargetLine(); }
void HandView::updateCards(float dt) {
    const float blend = std::min(1.0f, dt * 16.0f);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        auto& card = cards_[i];
        if (card.playing) continue;
        if (card.dealing) {
            card.dealElapsed += dt;
            const float t = std::clamp(card.dealElapsed / 0.30f, 0.0f, 1.0f);
            const float eased = 1.0f - std::pow(1.0f - t, 3.0f);
            card.node->setPosition(Vec2{85, 320} + (card.restPosition - Vec2{85, 320}) * eased);
            card.node->setRotation(-18.0f + (card.restRotation + 18.0f) * eased);
            card.node->setScale(0.65f + 0.35f * eased);
            if (t >= 1.0f) card.dealing = false;
            continue;
        }
        Vec2 target = card.restPosition; float rotation = card.restRotation, scale = 1.0f;
        const bool selected = card.card.uid == selectedCardId_;
        if (dragging_ && card.card.uid == pressedCardId_) { target = pointer_; rotation = 0; scale = 1.06f; }
        else if (card.hovered || selected) {
            target.y += card.hovered ? 32.0f : 20.0f; rotation = 0; scale = card.hovered ? 1.12f : 1.06f;
        }
        card.node->setPosition(card.node->getPosition() + (target - card.node->getPosition()) * blend);
        card.node->setRotation(card.node->getRotation() + (rotation - card.node->getRotation()) * blend);
        card.node->setScale(card.node->getScale() + (scale - card.node->getScale()) * blend);
        card.node->setLocalZOrder(card.hovered || selected || (dragging_ && card.card.uid == pressedCardId_) ? 1000 : static_cast<int>(i));
    }
}
void HandView::updateTargetLine() {
    targetLine_->clear();
    if (playing_) return;
    auto* card = findCard(selectedCardId_);
    if (!card) { selectedCardId_ = 0; return; }
    if (dragging_ && resolveTarget_) {
        if (auto target = resolveTarget_(pointer_, card->card.target)) selectedTargetId_ = *target;
        else { selectedTargetId_ = game::kInvalidActorId; return; }
    }
    if (selectedTargetId_ == game::kInvalidActorId || !targetPosition_) return;
    const Vec2 start = card->node->getPosition();
    const Vec2 center = targetPosition_(selectedTargetId_);
    constexpr float lineRadius = 2.2f;
    constexpr float circleRadius = 7.0f;
    const float direction = center.x >= start.x ? 1.0f : -1.0f;
    const Vec2 end{center.x - direction * circleRadius, center.y};
    const float deltaY = end.y - start.y;
    // DrawNode takes a radius; this 45° diagonal is four times the visible line width.
    const float diagonalRun = lineRadius * 8.0f / std::sqrt(2.0f);
    const Vec2 vertical{start.x, end.y - (deltaY >= 0 ? diagonalRun : -diagonalRun)};
    const Vec2 diagonal{start.x + direction * diagonalRun, end.y};
    const Color4F blue{0.10f, 0.72f, 1.0f, 0.96f};
    targetLine_->drawSegment(start, vertical, lineRadius, blue);
    targetLine_->drawSegment(vertical, diagonal, lineRadius, blue);
    targetLine_->drawSegment(diagonal, end, lineRadius, blue);
    for (int segment = 0; segment < 32; ++segment) {
        const float from = static_cast<float>(segment) * 6.2831853f / 32.0f;
        const float to = static_cast<float>(segment + 1) * 6.2831853f / 32.0f;
        targetLine_->drawSegment(center + Vec2{std::cos(from), std::sin(from)} * circleRadius,
            center + Vec2{std::cos(to), std::sin(to)} * circleRadius, lineRadius, blue);
    }
}
void HandView::beginPlay(CardSlot& card, std::optional<game::ActorId> target) {
    if (playing_ || (needsTarget(card.card.target) && !target)) return;
    preview_->setVisible(false);
    playing_ = true; card.playing = true; selectedCardId_ = 0; selectedTargetId_ = game::kInvalidActorId; targetLine_->clear();
    card.node->setLocalZOrder(1500);
    const Vec2 destination = targetPosition_ ? targetPosition_(target) : card.restPosition + Vec2{0, 100};
    auto* movement = Spawn::create(MoveTo::create(0.18f, destination), RotateTo::create(0.18f, 0), ScaleTo::create(0.18f, 0.72f), nullptr);
    for (auto* child : card.node->getChildren()) child->runAction(FadeTo::create(0.18f, 80));
    card.node->runAction(Sequence::create(EaseSineOut::create(movement), CallFunc::create([this, view = card.card, target] {
        if (playCard_) playCard_(view, target);
        if (playing_) cancelPendingPlay();
    }), nullptr));
}
} // namespace spire
