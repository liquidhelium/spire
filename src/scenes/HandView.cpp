#include "scenes/HandView.hpp"

#include "scenes/BattleSkin.hpp"
#include "scenes/BattleStage.hpp"
#include "spire/game/battle/Card.hpp"

#include "2d/CCAction.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"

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
using battleui::drawPileCenter;
const Color4F cyan{0.f, 1.f, 238.f / 255.f, 1.f};
const Color4F lime{200.f / 255.f, 1.f, 0.f, 1.f};

bool overHand(Vec2 point) {
    return point.x >= kHandLeft && point.x <= kHandRight && point.y >= 0 && point.y < battleui::kDropY;
}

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

HandView* HandView::create(BattleStage& stage) {
    auto* view = new (std::nothrow) HandView(stage);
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

void HandView::hideForModal() {
    if (playing_) reset();
    else stage_.cancelCardMotion();
    setVisible(false);
}

void HandView::reset() {
    stage_.cancelCardMotion();
    setCards({}, false);
    knownCards_.clear();
    resolving_ = false;
}

void HandView::setCards(std::vector<session::CardView> cards, bool interactive) {
    cancelGesture();
    // Only replacing the hand invalidates a released play. Pointer cancellation
    // (e.g. leaving the window during the flight) ends an active drag only.
    if (playing_) {
        targetLine_->stopAllActions();
        stage_.cancelCardMotion();
        playing_ = false;
    }
    const bool animate = !battleui::reducedMotion();
    if (animate && !cards.empty()) stage_.prepare(cardSize);
    // Match by instance, not definition: identical cards can be moving independently.
    // Keep the current pose and deal clock even if the snapshot changes the face.
    cards_.reserve(cards.size());
    float dealDelay = cards_.empty() ? 0.f : .065f;
    for (std::size_t i = 0; i < cards.size(); ++i) {
        auto& card = cards[i];
        const auto it = std::find_if(cards_.begin() + i, cards_.end(),
            [&](const CardSlot& slot) { return slot.card.uid == card.uid; });
        const auto index = static_cast<std::size_t>(it - cards_.begin());
        if (it == cards_.end()) cards_.emplace_back();
        if (index != i) std::swap(cards_[i], cards_[index]);
        auto& slot = cards_[i];
        if (!slot.node) {
            slot.node = Node::create();
            slot.node->setContentSize(cardSize);
            slot.node->setAnchorPoint(Vec2::ZERO);
            slot.node->setCascadeOpacityEnabled(true);
            slot.glow = DrawNode::create();
            drawCardGlow(slot.glow);
            slot.glow->setVisible(false);
            slot.node->addChild(slot.glow, -2);
            slot.dealing = knownCards_.insert(card.uid).second && animate;
            if (slot.dealing) {
                slot.dealElapsed = -dealDelay;
                dealDelay += .045f;
                slot.node->setPosition(drawPileCenter);
                slot.node->setRotation(-18.f);
                slot.node->setScale(.65f);
                slot.node->setOpacity(0);
            }
        }

        const bool playable = interactive && card.affordable;
        if (!slot.face || slot.playable != playable || slot.card.definitionId != card.definitionId
            || slot.card.cost != card.cost || slot.card.description != card.description) {
            if (slot.face) slot.face->removeFromParent();
            slot.face = battleui::cardFace(card, cardSize, playable);
            slot.node->addChild(slot.face);
        }
        slot.card = std::move(card);
        slot.playable = playable;
    }
    while (cards_.size() > cards.size()) {
        cards_.back().node->removeFromParent();
        cards_.pop_back();
    }
    layoutHand();
}

void HandView::layoutHand() {
    // Removing a slot is visual only: the snapshot's order is never changed by a drag.
    const bool detached = dragging_ && !overHand(pointer_);
    const float half = (static_cast<float>(cards_.size()) - (detached ? 2.f : 1.f)) * .5f;
    const float radius = std::max(2.f, half);
    constexpr float spread = (kHandRight - kHandLeft) * .5f - 111.f;
    int index = 0;
    for (auto& slot : cards_) {
        if (detached && slot.card.uid == pressedCardId_) continue;
        const float t = (index - half) / radius;
        slot.restPosition = {kHandCenterX + t * spread, kHandCenterY - t * t * kFanRise};
        slot.restRotation = t * kFanAngle;
        if (!slot.node->getParent()) {
            if (!slot.dealing) {
                slot.node->setPosition(slot.restPosition);
                slot.node->setRotation(slot.restRotation);
            }
            addChild(slot.node, index);
        }
        ++index;
    }
}

HandView::CardSlot* HandView::hoverAt(Vec2 point) {
    auto* hit = cardAt(point);
    for (auto& card : cards_) card.hovered = &card == hit;
    return hit;
}

void HandView::setupInput() {
    input_.bind(*this, {
        .press = [this](Vec2 point) {
            if (playing_ || resolving_) return false;
            auto* card = hoverAt(point);
            if (!card) return false;
            pressedCardId_ = card->card.uid;
            card->returning = false;
            pointer_ = point;
            return true;
        },
        .move = [this](Vec2 point) {
            const bool wasInHand = overHand(pointer_);
            pointer_ = point;
            if (dragging_) {
                if (wasInHand != overHand(point)) layoutHand();
                return;
            }
            if (!input_.dragged()) return;
            auto* card = findCard(pressedCardId_);
            if (!card || !card->playable) return;
            // Hover may still be settling when the pointer crosses the drag threshold.
            grabOffset_ = card->node->getPosition() - input_.start();
            dragging_ = true;
            if (!overHand(point)) layoutHand();
            card->node->setLocalZOrder(1200);
            card->glow->setVisible(true);
            if (needsTarget(card->card.target)) selectedCardId_ = pressedCardId_;
            card->hovered = false;
        },
        .release = [this](Vec2 point) {
            if (dragging_ && overBattlefield(point)) {
                auto& card = *findCard(pressedCardId_);
                const auto type = card.card.target;
                const bool targeted = needsTarget(type);
                const auto target = targeted && resolveTarget_ ? resolveTarget_(point, type) : std::nullopt;
                if (!targeted || target) {
                    beginPlay(card, target);
                    return;
                }
            }
            cancelGesture();
        },
        .cancel = [this] {
            if (dragging_) {
                dragging_ = false;
                if (auto* card = findCard(pressedCardId_)) card->returning = true;
                layoutHand();
            }
            pressedCardId_ = selectedCardId_ = 0;
            selectedTargetId_ = game::kInvalidActorId;
            targetLine_->clear();
            for (auto& card : cards_) card.hovered = false;
        },
        .hover = [this](Vec2 point) {
            if (!playing_ && !resolving_) hoverAt(point);
        },
    });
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
    const bool reducedMotion = battleui::reducedMotion();
    const float blend = reducedMotion ? 1.f : 1.f - std::exp(-dt * 18.f);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        auto& card = cards_[i];
        if (card.dealing) {
            constexpr float dealTime = .30f;
            const float previous = std::max(0.f, card.dealElapsed);
            card.dealElapsed += dt;
            if (card.dealElapsed < 0.f && !reducedMotion) continue;
            const float t = reducedMotion ? 1.f : std::min(card.dealElapsed / dealTime, 1.f);
            const float remain = 1.f - t;
            const float eased = 1.f - remain * remain * remain;
            // Ease from the current pose if a drag changes the destination mid-deal.
            const float ratio = remain / (1.f - previous / dealTime);
            const float step = 1.f - ratio * ratio * ratio;
            card.node->setPosition(card.node->getPosition() + (card.restPosition - card.node->getPosition()) * step);
            card.node->setRotation(card.node->getRotation() + (card.restRotation - card.node->getRotation()) * step);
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
            const float tilt = reducedMotion ? 0.f : std::clamp((target.x-card.restPosition.x)*.018f,-6.f,6.f);
            card.node->setScale(card.node->getScale() + (1.16f - card.node->getScale()) * blend);
            card.node->setRotation(card.node->getRotation() + (tilt - card.node->getRotation()) * blend);
            const bool coversTarget = selectedTargetId_ != game::kInvalidActorId && targetPosition_
                && target.distanceSquared(targetPosition_(selectedTargetId_)) < 145.f*145.f;
            card.node->setOpacity(coversTarget ? 170 : 255);
            continue;
        }
        Vec2 target = card.restPosition;
        if (!dragging_) {
            constexpr float nudge = 18.f;
            if (i > 0 && cards_[i - 1].hovered) target.x += nudge;
            if (i + 1 < cards_.size() && cards_[i + 1].hovered) target.x -= nudge;
            target.x = std::clamp(target.x, kHandLeft + 106.f, kHandRight - 106.f);
        }
        const float scale = card.hovered ? 1.14f : 1.f;
        const float rotation = card.hovered ? 0.f : card.restRotation;
        if (card.hovered) target.y += 32.f;
        card.node->setPosition(card.node->getPosition() + (target - card.node->getPosition()) * blend);
        card.node->setScale(card.node->getScale() + (scale - card.node->getScale()) * blend);
        card.node->setRotation(card.node->getRotation() + (rotation - card.node->getRotation()) * blend);
        card.node->setOpacity(255);
        if (card.returning && card.node->getPosition().distanceSquared(target) < 4.f) card.returning = false;
        card.node->setLocalZOrder(card.returning ? 1100 : card.hovered ? 1000 : static_cast<int>(i));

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

void HandView::exhaustSelected(game::CardInstanceId uid, Vec2 center) {
    if (battleui::reducedMotion()) return;
    // The selection modal hides the old hand until its accepted update is rendered.
    if (auto* slot = findCard(uid)) {
        auto& node = *slot->node;
        slot->glow->setVisible(false);
        node.setPosition(center);
        node.setScale(1.f);
        node.setRotation(0.f);
        node.setOpacity(255);
        stage_.animateCard(node, BattleStage::Motion::Exhaust, center);
    }
}

void HandView::beginPlay(CardSlot& card, std::optional<game::ActorId> target) {
    cancelGesture();
    auto* node = card.node;
    card.glow->setVisible(false);
    if (!battleui::reducedMotion()) {
        // The animation starts before submission, including when the play opens a selection.
        static const auto registry = game::CardRegistry::createOfficialRegistry();
        const auto* def = registry.find(card.card.definitionId);
        using Motion = BattleStage::Motion;
        const auto motion = card.card.type == game::CardType::Power ? Motion::Power
                          : def && def->exhausts ? Motion::Exhaust : Motion::Discard;
        const Vec2 destination = motion == Motion::Discard ? battleui::discardPileCenter
                               : targetPosition_ ? targetPosition_(target) : card.restPosition + Vec2{0, 110};
        stage_.animateCard(*node, motion, destination);
    }
    // A synchronous LAN reply can replace the hand before the effect finishes.
    auto view = std::move(card.card);
    node->removeFromParent();
    std::erase_if(cards_, [node](const CardSlot& slot) { return slot.node == node; });
    knownCards_.erase(view.uid);
    layoutHand();
    if (immediateSubmit_) {
        const auto play = playCard_;
        if (play) play(view, target);
        return;
    }

    playing_ = true;
    targetLine_->runAction(Sequence::create(DelayTime::create(0.18f),
        CallFunc::create([this, view = std::move(view), target] {
            playing_ = false;
            const auto play = playCard_;
            if (play) play(view, target);
        }), nullptr));
}
} // namespace spire
