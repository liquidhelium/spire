#include "scenes/HandView.hpp"

#include "scenes/BattleSkin.hpp"

#include "2d/CCAction.h"
#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventMouse.h"

#include <algorithm>
#include <cmath>
#include <new>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;

constexpr float kHandLeft = 145.f;
constexpr float kHandRight = 1007.f;
constexpr float kHandCenterX = (kHandLeft + kHandRight) * .5f;
constexpr float kHandCenterY = 166.f;
constexpr float kFanRise = 34.f;
constexpr float kFanAngle = 11.f;
constexpr float kCornerCut = 12.f;
const Size cardSize{166, 236};
const Vec2 dealOrigin{76, 105};
const Color4F cyan{0.f, 1.f, 238.f / 255.f, 1.f};
const Color4F lime{200.f / 255.f, 1.f, 0.f, 1.f};

bool overBattlefield(Vec2 point) {
    return point.x >= 0 && point.x <= 1152 && point.y >= battleui::kDropY && point.y <= 819;
}

void chamferedBounds(float expand, Vec2 (&points)[8]) {
    const float cut = kCornerCut;
    const float x = cardSize.width * .5f + expand;
    const float y = cardSize.height * .5f + expand;
    points[0] = {-x + cut, y};
    points[1] = {x - cut, y};
    points[2] = {x, y - cut};
    points[3] = {x, -y + cut};
    points[4] = {x - cut, -y};
    points[5] = {-x + cut, -y};
    points[6] = {-x, -y + cut};
    points[7] = {-x, y - cut};
}

void drawCardGlow(DrawNode* glow) {
    constexpr std::pair<float, float> layers[]{{10.f, .08f}, {6.f, .16f}, {3.f, .30f}};
    for (const auto& [expand, alpha] : layers) {
        Vec2 points[8];
        chamferedBounds(expand, points);
        glow->drawSolidPoly(points, 8, {cyan.r, cyan.g, cyan.b, alpha});
    }

    Vec2 border[8];
    chamferedBounds(0.f, border);
    for (int i = 0; i < 8; ++i) {
        const Vec2& from = border[i];
        const Vec2& to = border[(i + 1) % 8];
        glow->drawSegment(from, to, 5.f, {cyan.r, cyan.g, cyan.b, .24f});
        glow->drawSegment(from, to, 2.f, lime);
    }
}

void drawTargetPath(DrawNode* draw, Vec2 start, Vec2 center) {
    constexpr float lineRadius = 2.2f;
    constexpr float circleRadius = 7.f;
    const Vec2 delta = center - start;
    // Keep the 45-degree elbow inside the path even when the card is near its target.
    const float run = std::min({lineRadius * 8.f / std::sqrt(2.f), std::abs(delta.x), std::abs(delta.y)});
    const Vec2 vertical{start.x, center.y - std::copysign(run, delta.y)};
    const Vec2 diagonal{start.x + std::copysign(run, delta.x), center.y};
    if (vertical != start) draw->drawSegment(start, vertical, lineRadius, cyan);
    if (diagonal != vertical) draw->drawSegment(vertical, diagonal, lineRadius, cyan);
    if (diagonal != center) draw->drawSegment(diagonal, center, lineRadius, cyan);
    draw->drawSolidCircle(center, circleRadius + lineRadius, 0, 32, lime);
    draw->drawSolidCircle(center, circleRadius - lineRadius, 0, 32, {.02f, .07f, .1f, 1.f});
}
} // namespace

HandView* HandView::create() {
    auto* view = new (std::nothrow) HandView();
    if (view && view->init()) {
        view->autorelease();
        return view;
    }
    delete view;
    return nullptr;
}

bool HandView::init() {
    if (!Node::init()) return false;
    targetLine_ = DrawNode::create();
    addChild(targetLine_, 1001);
    setupInput();
    scheduleUpdate();
    return true;
}

void HandView::setHandlers(ResolveTarget resolve, TargetPosition position, PlayCard play) {
    resolveTarget_ = std::move(resolve);
    targetPosition_ = std::move(position);
    playCard_ = std::move(play);
}

void HandView::reset() {
    targetLine_->stopAllActions();
    pendingPlay_ = false;
    playing_ = false;
    setCards({}, false);
    knownCards_.clear();
    resolving_ = false;
}

void HandView::setCards(std::vector<session::CardView> cards, bool interactive) {
    for (auto& slot : cards_) {
        if (slot.node) slot.node->removeFromParent();
    }
    cards_.clear();
    selectedCardId_ = 0;
    selectedTargetId_ = game::kInvalidActorId;
    pressedCardId_ = 0;
    dragging_ = false;
    if (!pendingPlay_) playing_ = false;
    targetLine_->clear();

    const std::size_t count = cards.size();
    cards_.reserve(count);
    const float half = (static_cast<float>(count) - 1.f) * .5f;
    // Reserve 111 px per side for the rotated corners. Small hands occupy the inner arc.
    const float radius = std::max(2.f, half);
    const float spread = (kHandRight - kHandLeft) * .5f - 111.f;
    const bool animate = !battleui::reducedMotion();
    float dealDelay = 0.f;
    for (std::size_t i = 0; i < count; ++i) {
        auto& card = cards[i];
        const float t = (static_cast<float>(i) - half) / radius;
        const Vec2 rest{kHandCenterX + t * spread, kHandCenterY - t * t * kFanRise};
        const float rotation = t * kFanAngle;
        const bool playable = interactive && card.affordable;

        auto* node = Node::create();
        node->setContentSize(cardSize);
        node->setAnchorPoint(Vec2::ZERO);
        auto* glow = DrawNode::create();
        drawCardGlow(glow);
        glow->setVisible(false);
        node->addChild(glow, -2);

        node->addChild(battleui::cardFace(card, cardSize, playable));
        node->setCascadeOpacityEnabled(true);
        addChild(node, static_cast<int>(i));
        const bool dealing = knownCards_.insert(card.uid).second && animate;
        node->setPosition(dealing ? dealOrigin : rest);
        node->setRotation(dealing ? -18.f : rotation);
        if (dealing) {
            node->setScale(.65f);
            node->setOpacity(0);
        }
        cards_.push_back({node, glow, std::move(card), rest, rotation, -dealDelay, false, playable, dealing});
        if (dealing) dealDelay += .045f;
    }
}

HandView::CardSlot* HandView::hoverAt(Vec2 point) {
    auto* hit = cardAt(point);
    for (auto& card : cards_) card.hovered = &card == hit;
    return hit;
}

void HandView::cancelGesture() {
    if (playing_) return;
    dragging_ = false;
    pressedCardId_ = selectedCardId_ = 0;
    selectedTargetId_ = game::kInvalidActorId;
    targetLine_->clear();
    for (auto& card : cards_) card.hovered = false;
}

void HandView::setupInput() {
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](Event* event) {
        if (playing_ || !isVisible() || resolving_) return;
        pointer_ = pointerPosition(event);
        if (!dragging_ && pressedCardId_ && pointer_.distanceSquared(pointerDown_) > 36.f) {
            if (auto* card = findCard(pressedCardId_)) {
                dragging_ = true;
                card->node->setLocalZOrder(1200);
                card->glow->setVisible(true);
                if (needsTarget(card->card.target)) selectedCardId_ = pressedCardId_;
                for (auto& slot : cards_) slot.hovered = false;
            }
        }
        if (!dragging_) hoverAt(pointer_);
    };
    mouse->onMouseDown = [this](Event* event) {
        if (playing_ || !isVisible() || resolving_) return;
        const auto button = static_cast<EventMouse*>(event)->getMouseButton();
        if (button == EventMouse::MouseButton::BUTTON_RIGHT) { cancelGesture(); return; }
        if (button != EventMouse::MouseButton::BUTTON_LEFT) return;
        cancelGesture();
        pointer_ = pointerDown_ = pointerPosition(event);
        if (auto* card = hoverAt(pointer_); card && card->playable) {
            pressedCardId_ = card->card.uid;
            grabOffset_ = card->node->getPosition() - pointer_;
        }
    };
    mouse->onMouseUp = [this](Event* event) {
        if (playing_ || !isVisible() || resolving_ ||
            static_cast<EventMouse*>(event)->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerPosition(event);
        auto* card = findCard(pressedCardId_);
        if (card && dragging_ && overBattlefield(pointer_)) {
            const auto type = card->card.target;
            const auto target = needsTarget(type) && resolveTarget_ ? resolveTarget_(pointer_, type) : std::nullopt;
            if (!needsTarget(type) || target) {
                beginPlay(card->card.uid, target);
                return;
            }
        }
        const bool wasDragging = dragging_;
        cancelGesture();
        if (!wasDragging) hoverAt(pointer_);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
}

Vec2 HandView::pointerPosition(Event* event) const {
    const auto* mouse = static_cast<EventMouse*>(event);
    return convertToNodeSpace({mouse->getCursorX(), mouse->getCursorY()});
}

HandView::CardSlot* HandView::findCard(game::CardInstanceId uid) {
    const auto it = std::find_if(cards_.begin(), cards_.end(),
        [uid](const auto& card) { return card.card.uid == uid; });
    return it == cards_.end() ? nullptr : &*it;
}

HandView::CardSlot* HandView::cardAt(Vec2 point) {
    if (point.x < kHandLeft || point.x > kHandRight || point.y < 0) return nullptr;
    // Test the visible face, including hover scale, rotation and return motion, in draw order.
    const Vec2 world = convertToWorldSpace(point);
    CardSlot* hit = nullptr;
    for (auto it = cards_.rbegin(); it != cards_.rend(); ++it) {
        auto* node = it->node;
        if (it->dealing || !node->isVisible()) continue;
        if (hit && node->getLocalZOrder() <= hit->node->getLocalZOrder()) continue;
        const Vec2 local = node->convertToNodeSpace(world);
        const float dx = cardSize.width * .5f - std::abs(local.x);
        const float dy = cardSize.height * .5f - std::abs(local.y);
        if (dx >= 0.f && dy >= 0.f && dx + dy >= kCornerCut) hit = &*it;
    }
    return hit;
}

bool HandView::needsTarget(game::TargetType type) {
    return game::requiresExplicitTarget(type) || type == game::TargetType::Self;
}

void HandView::update(float dt) {
    updateCards(dt);
    updateTargetLine();
}

void HandView::updateCards(float dt) {
    if (playing_) return;
    const bool reducedMotion = battleui::reducedMotion();
    const float blend = reducedMotion ? 1.f : 1.f - std::exp(-dt * 18.f);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        auto& card = cards_[i];
        if (card.dealing) {
            card.dealElapsed += dt;
            if (card.dealElapsed < 0.f && !reducedMotion) continue;
            const float t = reducedMotion ? 1.f : std::min(card.dealElapsed / .30f, 1.f);
            const float remain = 1.f - t;
            const float eased = 1.f - remain * remain * remain;
            card.node->setPosition(dealOrigin + (card.restPosition - dealOrigin) * eased);
            card.node->setRotation(-18.f + (card.restRotation + 18.f) * eased);
            card.node->setScale(.65f + .35f * eased);
            card.node->setOpacity(static_cast<std::uint8_t>(255*eased));
            if (t >= 1) card.dealing = false;
            continue;
        }
        const bool selected = dragging_ && card.card.uid == pressedCardId_;
        if (selected) {
            // The pointer stays on the same part of the card, including during quick drags.
            const Vec2 target = pointer_ + grabOffset_;
            card.node->setPosition({std::clamp(target.x, 110.f, 1042.f), std::clamp(target.y, 147.f, 672.f)});
            card.node->setScale(1.16f);
            card.node->setRotation(reducedMotion ? 0.f : std::clamp((target.x-card.restPosition.x)*.018f,-6.f,6.f));
            const bool coversTarget = selectedTargetId_ != game::kInvalidActorId && targetPosition_
                && target.distanceSquared(targetPosition_(selectedTargetId_)) < 145.f*145.f;
            card.node->setOpacity(coversTarget ? 170 : 255);
            continue;
        }
        Vec2 target = card.restPosition;
        const float scale = card.hovered ? 1.14f : 1.f;
        const float rotation = card.hovered ? 0.f : card.restRotation;
        if (card.hovered) target.y += 32.f;
        card.node->setPosition(card.node->getPosition() + (target - card.node->getPosition()) * blend);
        card.node->setScale(card.node->getScale() + (scale - card.node->getScale()) * blend);
        card.node->setRotation(card.node->getRotation() + (rotation - card.node->getRotation()) * blend);
        card.node->setOpacity(255);
        card.node->setLocalZOrder(card.hovered ? 1000 : static_cast<int>(i));

        const bool glowVisible = card.playable && card.hovered;
        card.glow->setVisible(glowVisible);
    }
}

void HandView::updateTargetLine() {
    targetLine_->clear();
    if (playing_) return;
    auto* card = findCard(selectedCardId_);
    if (!card) {
        selectedCardId_ = 0;
        selectedTargetId_ = game::kInvalidActorId;
        return;
    }
    if (!dragging_ || !overBattlefield(pointer_) || !resolveTarget_) {
        selectedTargetId_ = game::kInvalidActorId;
        return;
    }
    const auto target = resolveTarget_(pointer_, card->card.target);
    if (!target) {
        selectedTargetId_ = game::kInvalidActorId;
        return;
    }
    selectedTargetId_ = *target;
    if (!targetPosition_) return;

    drawTargetPath(targetLine_, card->node->getPosition(), targetPosition_(selectedTargetId_));
}

void HandView::beginPlay(game::CardInstanceId uid, std::optional<game::ActorId> target) {
    if (playing_) return;
    auto* card = findCard(uid);
    if (!card || (needsTarget(card->card.target) && !target)) return;

    const session::CardView view = card->card;
    auto* node = card->node;
    playing_ = true;
    pendingPlay_ = true;
    selectedCardId_ = 0;
    selectedTargetId_ = game::kInvalidActorId;
    pressedCardId_ = 0;
    dragging_ = false;
    targetLine_->clear();

    node->setLocalZOrder(1500);
    const Vec2 destination = targetPosition_ ? targetPosition_(target) : card->restPosition + Vec2{0, 110};
    auto* movement = Spawn::create(MoveTo::create(0.18f, destination), RotateTo::create(0.18f, 0.0f),
        ScaleTo::create(0.18f, 0.72f), FadeTo::create(0.18f, 90), nullptr);
    node->runAction(EaseSineOut::create(movement));

    targetLine_->stopAllActions();
    targetLine_->runAction(Sequence::create(DelayTime::create(0.18f),
        CallFunc::create([this, view, target] {
            pendingPlay_ = false;
            playing_ = false;
            if (auto* played = findCard(view.uid)) played->node->setVisible(false);
            const auto play = playCard_;
            if (play) play(view, target);
        }), nullptr));
}
} // namespace spire
