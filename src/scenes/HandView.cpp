#include "scenes/HandView.hpp"

#include "scenes/BattleSkin.hpp"

#include "2d/CCAction.h"
#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCClippingRectangleNode.h"
#include "2d/CCLabel.h"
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

constexpr float kHandLeft = 256.0f;
constexpr float kHandRight = 982.0f;
constexpr float kHandCenterX = 619.0f;
constexpr float kHandCenterY = 217.f;
constexpr int kVisible = 4;
constexpr float kPitch = 178.f;
constexpr float kTrackStart = 300.f, kTrackEnd = 850.f, kSliderY = 71.f;
constexpr float kTrackWidth = kTrackEnd - kTrackStart;
const Size cardSize{160, 242};
constexpr float kPlayLineY = 360.0f;
constexpr float kTargetSideOffset = 110.0f;

bool overBattlefield(Vec2 point) {
    return point.x >= 0 && point.x <= 1152 && point.y >= kPlayLineY && point.y <= 819;
}

void chamferedBounds(Size size, float expand, Vec2 (&points)[8]) {
    const float halfWidth = size.width * 0.5f;
    const float halfHeight = size.height * 0.5f;
    const float cut = std::min({12.0f, halfWidth * 0.25f, halfHeight * 0.25f});
    const float x = halfWidth + expand;
    const float y = halfHeight + expand;
    points[0] = {-x + cut, y};
    points[1] = {x - cut, y};
    points[2] = {x, y - cut};
    points[3] = {x, -y + cut};
    points[4] = {x - cut, -y};
    points[5] = {-x + cut, -y};
    points[6] = {-x, -y + cut};
    points[7] = {-x, y - cut};
}

void drawCardGlow(DrawNode* glow, Size size) {
    glow->clear();
    const std::pair<float, Color4F> layers[]{
        {10.0f, {1.0f, 0.42f, 0.02f, 0.08f}},
        {6.0f, {1.0f, 0.58f, 0.05f, 0.16f}},
        {3.0f, {1.0f, 0.76f, 0.14f, 0.30f}},
    };
    for (const auto& [expand, color] : layers) {
        Vec2 points[8];
        chamferedBounds(size, expand, points);
        glow->drawSolidPoly(points, 8, color);
    }

    Vec2 border[8];
    chamferedBounds(size, 0.0f, border);
    for (int i = 0; i < 8; ++i) {
        const Vec2& from = border[i];
        const Vec2& to = border[(i + 1) % 8];
        glow->drawSegment(from, to, 5.0f, {1.0f, 0.50f, 0.03f, 0.24f});
        glow->drawSegment(from, to, 2.0f, {1.0f, 0.76f, 0.14f, 1.0f});
    }
}

Vec2 cubicPoint(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, float t) {
    const float u = 1.0f - t;
    return p0 * (u * u * u) + p1 * (3.0f * u * u * t)
        + p2 * (3.0f * u * t * t) + p3 * (t * t * t);
}

float approximateCurveLength(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3) {
    Vec2 previous = p0;
    float length = 0.0f;
    for (int i = 1; i <= 64; ++i) {
        const Vec2 current = cubicPoint(p0, p1, p2, p3, static_cast<float>(i) / 64.0f);
        length += current.distance(previous);
        previous = current;
    }
    return length;
}

void drawTargetCurve(DrawNode* draw, Vec2 start, Vec2 center) {
    const Vec2 delta = center - start;
    if (delta.lengthSquared() < 155.f * 155.f) return;
    const Vec2 end = center - delta.getNormalized() * kTargetSideOffset;
    const float lift = std::min(96.f, (end - start).length() * .3f);
    const Vec2 control1 = start + (end - start) * .3f + Vec2{0,lift};
    const Vec2 control2 = start + (end - start) * .65f + Vec2{0,lift};

    const float curveLength = approximateCurveLength(start, control1, control2, end);
    const int dashCount = std::clamp(static_cast<int>(curveLength / 20.0f), 3, 34);
    for (int i = 0; i < dashCount; ++i) {
        const float t0 = (static_cast<float>(i) + 0.12f) / static_cast<float>(dashCount) * 0.92f;
        const float t1 = (static_cast<float>(i) + 0.58f) / static_cast<float>(dashCount) * 0.92f;
        const Vec2 from = cubicPoint(start, control1, control2, end, t0);
        const Vec2 to = cubicPoint(start, control1, control2, end, t1);
        draw->drawSegment(from, to, 6.0f, {1.0f, 0.42f, 0.02f, 0.18f});
        draw->drawSegment(from, to, 3.5f, {1.f,.55f,.09f,1.f});
        draw->drawSegment(from, to, 2.5f, {1.f,.98f,.79f,1.f});
    }

    Vec2 tangent = end - cubicPoint(start, control1, control2, end, 0.96f);
    if (tangent.lengthSquared() < 0.001f)
        tangent = end - center;
    if (tangent.lengthSquared() < 0.001f)
        tangent = Vec2{1.0f, 0.0f};
    tangent.normalize();
    const Vec2 normal{-tangent.y, tangent.x};
    const Vec2 base = end - tangent * 21.0f;
    const Vec2 outer[3]{end, base + normal * 12.0f, base - normal * 12.0f};
    const Vec2 inner[3]{end, base + tangent * 2.0f + normal * 8.0f,
        base + tangent * 2.0f - normal * 8.0f};
    draw->drawSolidPoly(outer, 3, {1.0f, 0.46f, 0.02f, 0.38f});
    draw->drawSolidPoly(inner, 3, {1.0f, 0.82f, 0.25f, 1.0f});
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
    viewport_ = ClippingRectangleNode::create({kHandLeft, 83, kHandRight - kHandLeft, 314});
    addChild(viewport_);
    slider_ = DrawNode::create();
    addChild(slider_, 1);
    range_ = Label::createWithSystemFont("", "Microsoft YaHei", 30);
    range_->setScale(.55f);
    range_->setPosition({938, kSliderY});
    addChild(range_, 2);
    addChild(targetLine_, 5);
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
    // A turn or player change starts at the first card. Playing one card preserves the viewport.
    const bool overlap = std::any_of(cards.begin(), cards.end(), [this](const auto& card) {
        const auto* old = findCard(card.uid);
        return old && old->card.ownerId == card.ownerId;
    });
    for (auto& slot : cards_) {
        if (slot.node) slot.node->removeFromParent();
    }
    cards_.clear();
    selectedCardId_ = 0;
    selectedTargetId_ = game::kInvalidActorId;
    pressedCardId_ = 0;
    sliding_ = false;
    dragging_ = false;
    if (!pendingPlay_) playing_ = false;
    targetLine_->clear();

    const std::size_t count = cards.size();
    const int visible = std::min(kVisible, static_cast<int>(count));
    maxOffset_ = static_cast<float>(count - visible);
    offset_ = overlap ? std::min(offset_, maxOffset_) : 0.f;
    const float first = kHandCenterX - (visible-1)*kPitch*.5f;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& card = cards[i];
        const Vec2 rest{first + (static_cast<float>(i) - offset_) * kPitch, kHandCenterY};
        const bool playable = interactive && card.affordable;

        auto* node = Node::create();
        node->setContentSize(cardSize);
        node->setAnchorPoint(Vec2::ZERO);
        auto* glow = DrawNode::create();
        drawCardGlow(glow, cardSize);
        glow->setVisible(false);
        node->addChild(glow, -2);

        node->addChild(battleui::cardFace(card, cardSize, playable));
        node->setCascadeOpacityEnabled(true);
        node->setLocalZOrder(static_cast<int>(i));
        viewport_->addChild(node);
        const bool isNew = knownCards_.insert(card.uid).second && !battleui::reducedMotion() && rest.x > kHandLeft && rest.x < kHandRight;
        node->setPosition(rest);
        if (isNew) node->setOpacity(0);
        cards_.push_back({node, glow, card, rest, -static_cast<float>(i-offset_)*.045f,
            false, playable, isNew});
    }
    drawSlider();
}

void HandView::drawSlider() {
    slider_->clear();
    range_->setVisible(maxOffset_ > 0);
    if (maxOffset_ == 0) return;
    // The thumb covers the visible fraction of the whole hand, with arrows for single-card steps.
    const float perCard = kTrackWidth / cards_.size();
    const float l = kTrackStart + offset_*perCard, r = l + kVisible*perCard;
    const auto line = [this](float a, float b, float radius, Color4F color, float dy = 0) {
        slider_->drawSegment({a,kSliderY+dy},{b,kSliderY+dy},radius,color);
    };
    line(kTrackStart,kTrackEnd,10,{.36f,.52f,.56f,1});
    line(kTrackStart,kTrackEnd,9,{.025f,.07f,.1f,1});
    for (int i=0; i<=static_cast<int>(maxOffset_); ++i)
        slider_->drawSolidCircle({kTrackStart + (i+2)*perCard,kSliderY},2,0,10,{.56f,.71f,.75f,1});
    line(l,r,8,{.38f,.18f,.045f,1});
    line(l,r,7,sliding_ ? Color4F{1,.86f,.38f,1} : Color4F{1,.64f,.08f,1});
    line(l+1,r-1,2,{1,.92f,.57f,.8f},4);
    for (int i=-1; i<=1; ++i) {
        const float x = (l+r)*.5f + i*6;
        slider_->drawSegment({x-1,kSliderY-4},{x+1,kSliderY+4},1.4f,{.37f,.2f,.075f,1});
    }
    for (int side : {-1,1}) {
        const float x = side < 0 ? kTrackStart-23 : kTrackEnd+23;
        const bool enabled = side < 0 ? offset_ > 0 : offset_ < maxOffset_;
        const Vec2 tip{x+side*4,kSliderY};
        for (float dy : {-6.f,6.f})
            slider_->drawSegment(tip, {x-side*3,kSliderY+dy},2,enabled ? Color4F{1,.83f,.45f,1} : Color4F{.33f,.43f,.46f,1});
    }
    const int start = static_cast<int>(std::round(offset_));
    range_->setString(std::to_string(start+1) + "-" + std::to_string(start+kVisible) + " / " + std::to_string(cards_.size()));
}

void HandView::scrollTo(float value) {
    const float delta = std::clamp(value, 0.f, maxOffset_) - offset_;
    offset_ += delta;
    for (auto& card : cards_) {
        card.restPosition.x -= delta*kPitch;
        card.hovered = card.dealing = false;
        card.node->setPosition(card.restPosition);
        card.node->setScale(1);
        card.node->setOpacity(255);
    }
    drawSlider();
}

void HandView::hoverAt(Vec2 p) {
    auto* hit = dragging_ || sliding_ ? nullptr : cardAt(p);
    for (auto& card : cards_) card.hovered = &card == hit && !card.dealing;
}

void HandView::lift(CardSlot& card) {
    // Hand and viewport have identical coordinate systems. Escape the scissor while dragging.
    card.node->retain();
    card.node->removeFromParentAndCleanup(false);
    addChild(card.node, 10);
    card.node->release();
    card.glow->setVisible(true);
    dragging_ = true;
    if (needsTarget(card.card.target)) selectedCardId_ = card.card.uid;
}

void HandView::restore(CardSlot& card) {
    card.node->retain();
    card.node->removeFromParentAndCleanup(false);
    viewport_->addChild(card.node);
    card.node->release();
}

void HandView::cancelGesture() {
    if (playing_) return;
    if (dragging_ && pressedCardId_) {
        if (auto* card = findCard(pressedCardId_)) restore(*card);
    }
    dragging_ = false;
    if (sliding_) {
        sliding_ = false;
        scrollTo(std::round(offset_));
    }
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
        if (sliding_) {
            scrollTo((pointer_.x - kTrackStart - grab_) * cards_.size() / kTrackWidth);
            return;
        }
        if (!dragging_ && pressedCardId_ && pointer_.distanceSquared(pointerDown_) > 36.f) {
            if (auto* card = findCard(pressedCardId_)) lift(*card);
        }
        hoverAt(pointer_);
    };
    mouse->onMouseScroll = [this](Event* event) {
        if (!isVisible() || playing_ || resolving_ || sliding_ || pressedCardId_ || !maxOffset_) return;
        const auto p = pointerPosition(event);
        if (p.x < kHandLeft || p.x > kHandRight || p.y > kPlayLineY || p.y < 40) return;
        const auto* wheel = static_cast<EventMouse*>(event);
        const float delta = wheel->getScrollY() != 0 ? wheel->getScrollY() : wheel->getScrollX();
        if (delta != 0) scrollTo(offset_ + (delta > 0 ? 1.f : -1.f));
    };
    mouse->onMouseDown = [this](Event* event) {
        if (playing_ || !isVisible() || resolving_) return;
        const auto button = static_cast<EventMouse*>(event)->getMouseButton();
        if (button == EventMouse::MouseButton::BUTTON_RIGHT) { cancelGesture(); return; }
        if (button != EventMouse::MouseButton::BUTTON_LEFT) return;
        cancelGesture();
        pointer_ = pointerDown_ = pointerPosition(event);
        if (maxOffset_ && std::abs(pointer_.y - kSliderY) <= 16 &&
            pointer_.x >= kHandLeft && pointer_.x <= kTrackEnd+42) {
            if (pointer_.x < kTrackStart-10 || pointer_.x > kTrackEnd+10) {
                scrollTo(offset_ + (pointer_.x < kTrackStart ? -1.f : 1.f));
                return;
            }
            const float unit = kTrackWidth / cards_.size();
            const float hit = pointer_.x - kTrackStart - offset_*unit;
            grab_ = hit >= -9 && hit <= kVisible*unit+9 ? hit : kVisible*unit/2;
            sliding_ = true;
            scrollTo((pointer_.x - kTrackStart - grab_) / unit);
            return;
        }
        hoverAt(pointer_);
        if (auto* card = cardAt(pointer_); card && card->playable && !card->dealing) {
            pressedCardId_ = card->card.uid;
            grabOffset_ = card->node->getPosition() - pointer_;
        }
    };
    mouse->onMouseUp = [this](Event* event) {
        if (playing_ || !isVisible() ||
            static_cast<EventMouse*>(event)->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerPosition(event);
        if (sliding_) {
            sliding_ = false;
            scrollTo(std::round((pointer_.x - kTrackStart - grab_) * cards_.size() / kTrackWidth));
            return;
        }
        auto* card = findCard(pressedCardId_);
        if (card && dragging_ && overBattlefield(pointer_)) {
            const auto type = card->card.target;
            const auto target = needsTarget(type) && resolveTarget_ ? resolveTarget_(pointer_, type) : std::nullopt;
            if (!needsTarget(type) || target) {
                beginPlay(card->card.uid, target);
                return;
            }
        }
        cancelGesture();
        hoverAt(pointer_);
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
    if (point.x < kHandLeft || point.x > kHandRight) return nullptr;
    const auto contains = [point](const CardSlot& card) -> bool {
        const Size size = card.node->getContentSize();
        const Rect bounds(card.restPosition.x - size.width * 0.5f,
            card.restPosition.y - size.height * 0.5f, size.width, size.height);
        return bounds.containsPoint(point);
    };

    for (auto it = cards_.rbegin(); it != cards_.rend(); ++it) {
        if (contains(*it)) return &*it;
    }
    for (auto& card : cards_) {
        if (!card.hovered) continue;
        const auto center = card.node->getPosition();
        const auto size = cardSize * card.node->getScale();
        if (Rect{center.x-size.width/2,center.y-size.height/2,size.width,size.height}.containsPoint(point)) return &card;
    }
    return nullptr;
}

bool HandView::needsTarget(game::TargetType type) {
    return game::requiresExplicitTarget(type) || type == game::TargetType::Self;
}

void HandView::update(float dt) {
    updateCards(dt);
    updateTargetLine();
}

void HandView::updateCards(float dt) {
    const float blend = battleui::reducedMotion() ? 1.f : 1.0f - std::exp(-dt * 18.0f);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        auto& card = cards_[i];
        if (playing_) continue;
        if (card.dealing) {
            card.dealElapsed += dt;
            const float t = std::clamp(card.dealElapsed / .18f, 0.f, 1.f);
            const float eased = 1.f - std::pow(1.f-t, 3.f);
            card.node->setPosition(card.restPosition - Vec2{0,35.f*(1.f-eased)});
            card.node->setScale(.94f + eased*.06f);
            card.node->setOpacity(static_cast<std::uint8_t>(255*eased));
            if (t >= 1) card.dealing = false;
            continue;
        }
        const bool selected = dragging_ && card.card.uid == pressedCardId_;
        if (selected) {
            // The pointer stays on the same part of the card, including during quick drags.
            const Vec2 target = pointer_ + grabOffset_;
            card.node->setPosition({std::clamp(target.x, 92.f, 1060.f),std::clamp(target.y, 143.f, 676.f)});
            card.node->setScale(1.16f);
            card.node->setRotation(battleui::reducedMotion() ? 0.f : std::clamp((target.x-card.restPosition.x)*.018f,-6.f,6.f));
            const bool coversTarget = selectedTargetId_ != game::kInvalidActorId && targetPosition_
                && target.distanceSquared(targetPosition_(selectedTargetId_)) < 145.f*145.f;
            card.node->setOpacity(coversTarget ? 170 : 255);
            continue;
        }
        Vec2 target = card.restPosition;
        float scale = 1.f;
        if (card.hovered) {
            target.y += 21.f;
            scale = 1.14f;
            const float half = scale * cardSize.width * .5f;
            target.x = std::clamp(target.x, kHandLeft+half+3, kHandRight-half-3);
        }
        card.node->setPosition(card.node->getPosition() + (target - card.node->getPosition()) * blend);
        card.node->setScale(card.node->getScale() + (scale - card.node->getScale()) * blend);
        card.node->setRotation(card.node->getRotation()*(1.f-blend));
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

    drawTargetCurve(targetLine_, card->node->getPosition(), targetPosition_(selectedTargetId_));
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
