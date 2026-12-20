#include "scenes/Act1MapView.hpp"

#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/AudioManager.hpp"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventListenerTouch.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;

constexpr float kCanvasW = 736.0f;
constexpr float kCanvasH = 1280.0f;
constexpr float kViewportX = 22.0f;
constexpr float kViewportY = 22.0f;
constexpr float kViewportW = 736.0f;
constexpr float kViewportH = 708.0f;
constexpr float kNodeW = 132.0f;
constexpr float kNodeH = 74.0f;

Label* mkLabel(Node& parent, const std::string& text, float fontSize, Vec2 pos,
               Color4B color = {232, 241, 250, 255}, Vec2 anchor = {0.5f, 0.5f},
               TextHAlignment align = TextHAlignment::CENTER, int zOrder = 5) {
    auto* lbl = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    lbl->setAnchorPoint(anchor);
    lbl->setPosition(pos);
    lbl->setTextColor(color);
    lbl->setHorizontalAlignment(align);
    parent.addChild(lbl, zOrder);
    return lbl;
}

void drawChamferRect(DrawNode& draw, Vec2 origin, Size size, float cut, Color4F fill, Color4F border) {
    const float x = origin.x;
    const float y = origin.y;
    const float w = size.width;
    const float h = size.height;
    const float c = std::min({cut, w * 0.4f, h * 0.4f});
    const Vec2 pts[] = {
        {x + c, y}, {x + w - c, y}, {x + w, y + c}, {x + w, y + h - c},
        {x + w - c, y + h}, {x + c, y + h}, {x, y + h - c}, {x, y + c},
    };
    draw.drawSolidPoly(pts, 8, fill);
    for (int i = 0; i < 8; ++i) {
        draw.drawSegment(pts[i], pts[(i + 1) % 8], 1.2f, border);
    }
}

MenuItemSprite* mkButton(Size size, const std::string& text, float fontSize, const ccMenuCallback& cb,
                         bool enabled = true,
                         Color4F fill = {0.06f, 0.16f, 0.25f, 0.96f},
                         Color4F border = {0.22f, 0.80f, 0.96f, 1.0f}) {
    auto makeFace = [&](Color4F bg, Color4F edge) {
        auto* n = Node::create();
        n->setContentSize(size);
        auto* d = DrawNode::create();
        drawChamferRect(*d, Vec2::ZERO, size, 8.0f, bg, edge);
        n->addChild(d);
        auto* l = mkLabel(*n, text, fontSize, {size.width * 0.5f, size.height * 0.5f});
        l->setDimensions(size.width - 14.0f, size.height - 6.0f);
        l->setVerticalAlignment(TextVAlignment::CENTER);
        l->setOverflow(Label::Overflow::SHRINK);
        return n;
    };
    auto* item = MenuItemSprite::create(
        makeFace(fill, border),
        makeFace({fill.r + 0.08f, fill.g + 0.10f, fill.b + 0.12f, 1.0f}, {0.72f, 0.96f, 1.0f, 1.0f}),
        nullptr, cb);
    item->setEnabled(enabled);
    if (!enabled) item->setOpacity(115);
    return item;
}

std::string nodeShortTag(int id) {
    return (id < 10 ? "SRV-0" : "SRV-") + std::to_string(id);
}

std::string kindShortBadge(game::MapNodeKind kind) {
    switch (kind) {
    case game::MapNodeKind::Combat: return "常规";
    case game::MapNodeKind::Elite: return "精英";
    case game::MapNodeKind::Campfire: return "营火";
    case game::MapNodeKind::SupplyVault: return "遗物仓";
    case game::MapNodeKind::Boss: return "首领";
    }
    return "节点";
}

Color4F kindAccent(game::MapNodeKind kind) {
    switch (kind) {
    case game::MapNodeKind::Combat: return {0.26f, 0.78f, 0.96f, 1.0f};
    case game::MapNodeKind::Elite: return {0.98f, 0.76f, 0.18f, 1.0f};
    case game::MapNodeKind::Campfire: return {0.98f, 0.56f, 0.22f, 1.0f};
    case game::MapNodeKind::SupplyVault: return {0.26f, 0.90f, 0.62f, 1.0f};
    case game::MapNodeKind::Boss: return {0.96f, 0.26f, 0.34f, 1.0f};
    }
    return {0.5f, 0.7f, 0.9f, 1.0f};
}

std::string stateText(const session::MapNodeView& node, bool selected) {
    if (node.inProgress) return "进行中";
    if (node.completed) return "已完成";
    if (node.available) return selected ? "已选·可进入" : "可进入";
    if (node.missed) return "已错过";
    return "未解锁";
}

} // namespace

Act1MapView* Act1MapView::create(const session::GameSnapshot& snapshot,
                                 EnterCallback onEnterNode,
                                 SimpleCallback onOpenDeck,
                                 SimpleCallback onOpenRelics,
                                 ModalBlockCheck isBlocked,
                                 float savedScrollY,
                                 std::optional<int> savedSelectedId) {
    auto* view = new (std::nothrow) Act1MapView();
    if (view && view->initWithSnapshot(snapshot, std::move(onEnterNode), std::move(onOpenDeck),
                                       std::move(onOpenRelics), std::move(isBlocked),
                                       savedScrollY, savedSelectedId)) {
        view->autorelease();
        return view;
    }
    delete view;
    return nullptr;
}

const session::MapNodeView* Act1MapView::findNode(int id) const {
    for (const auto& n : snapshot_.mapNodes) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

Vec2 Act1MapView::nodeCanvasPos(const session::MapNodeView& node) const {
    // Match V7 vertical 9-layer layout (Layer 1 at bottom, Layer 9 Boss at top).
    static constexpr float kColSpread[10] = {
        0.0f, 0.0f, 125.0f, 145.0f, 118.0f, 126.0f, 118.0f, 138.0f, 0.0f, 0.0f
    };
    const int layer = std::clamp(node.layer, 1, 9);
    const float x = kCanvasW * 0.5f + static_cast<float>(node.col) * kColSpread[layer];
    const float y = 86.0f + static_cast<float>(layer - 1) * 138.0f;
    return {x, y};
}

bool Act1MapView::initWithSnapshot(const session::GameSnapshot& snapshot,
                                   EnterCallback onEnterNode,
                                   SimpleCallback onOpenDeck,
                                   SimpleCallback onOpenRelics,
                                   ModalBlockCheck isBlocked,
                                   float savedScrollY,
                                   std::optional<int> savedSelectedId) {
    if (!Node::init()) return false;
    snapshot_ = snapshot;
    onEnterNode_ = std::move(onEnterNode);
    onOpenDeck_ = std::move(onOpenDeck);
    onOpenRelics_ = std::move(onOpenRelics);
    isBlocked_ = std::move(isBlocked);
    setContentSize({1152.0f, 819.0f});

    // Pick initial selected node: saved selection if valid, else first available node, else node 0.
    if (savedSelectedId && findNode(*savedSelectedId)) {
        selectedNodeId_ = *savedSelectedId;
    } else {
        for (const auto& n : snapshot_.mapNodes) {
            if (n.available) {
                selectedNodeId_ = n.id;
                break;
            }
        }
        if (!selectedNodeId_ && !snapshot_.mapNodes.empty()) {
            selectedNodeId_ = snapshot_.mapNodes.front().id;
        }
    }

    // 1. Top persistent status bar (y: 740..804)
    auto* topDraw = DrawNode::create();
    drawChamferRect(*topDraw, {22.0f, 740.0f}, {864.0f, 64.0f}, 10.0f,
                    {0.03f, 0.08f, 0.14f, 0.94f}, {0.20f, 0.72f, 0.90f, 0.85f});
    addChild(topDraw, 1);

    mkLabel(*this, snapshot_.heroName, 20.0f, {40.0f, 772.0f}, {226, 246, 255, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    auto& catalog = assets::Act1AssetCatalog::instance();
    if (auto* hpIcon = catalog.createIconSprite("03-resources/hp", 24)) {
        hpIcon->setPosition({150.0f, 772.0f});
        addChild(hpIcon, 2);
    }
    mkLabel(*this, std::to_string(snapshot_.heroHp) + "/" + std::to_string(snapshot_.heroMaxHp),
            18.0f, {168.0f, 772.0f}, {255, 132, 140, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    if (auto* goldIcon = catalog.createIconSprite("03-resources/gold", 24)) {
        goldIcon->setPosition({272.0f, 772.0f});
        addChild(goldIcon, 2);
    }
    mkLabel(*this, std::to_string(snapshot_.gold) + " 金",
            18.0f, {290.0f, 772.0f}, {255, 214, 96, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    mkLabel(*this, "遗物 " + std::to_string(snapshot_.relics.size()) + " · 新增 " +
            std::to_string(snapshot_.newRelicsAcquired) + "/3 · 进度 " +
            std::to_string(snapshot_.completedNodes) + "/9",
            15.0f, {388.0f, 772.0f}, {168, 216, 240, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    auto* topMenu = Menu::create();
    topMenu->setPosition(Vec2::ZERO);
    addChild(topMenu, 4);

    const std::size_t deckCount = snapshot_.players.empty() ? 0 : snapshot_.players.front().deckIds.size();
    auto* deckBtn = mkButton({118.0f, 40.0f}, "牌组 (" + std::to_string(deckCount) + ")", 15.0f,
                             [this](Ref*) {
                                 if (isBlocked_ && isBlocked_()) return;
                                 audio::AudioManager::instance().playSfx("click");
                                 if (onOpenDeck_) onOpenDeck_();
                             });
    deckBtn->setPosition({708.0f, 772.0f});
    topMenu->addChild(deckBtn);

    auto* relicBtn = mkButton({108.0f, 40.0f}, "遗物清单", 15.0f,
                              [this](Ref*) {
                                  if (isBlocked_ && isBlocked_()) return;
                                  audio::AudioManager::instance().playSfx("click");
                                  if (onOpenRelics_) onOpenRelics_();
                              });
    relicBtn->setPosition({826.0f, 772.0f});
    topMenu->addChild(relicBtn);

    // 2. Left Server Rack Map Viewport frame + Clipped scrolling canvas
    auto* frameDraw = DrawNode::create();
    drawChamferRect(*frameDraw, {kViewportX - 2.0f, kViewportY - 2.0f},
                    {kViewportW + 4.0f, kViewportH + 4.0f}, 12.0f,
                    {0.02f, 0.06f, 0.11f, 0.90f}, {0.22f, 0.74f, 0.92f, 0.90f});
    addChild(frameDraw, 1);

    clip_ = ClippingRectangleNode::create({kViewportX, kViewportY, kViewportW, kViewportH});
    addChild(clip_, 2);

    canvas_ = Node::create();
    canvas_->setContentSize({kCanvasW, kCanvasH});
    canvas_->setPosition({kViewportX, kViewportY});
    clip_->addChild(canvas_);

    maxScrollY_ = std::max(0.0f, kCanvasH - kViewportH);
    if (savedScrollY >= 0.0f) {
        scrollY_ = std::clamp(savedScrollY, 0.0f, maxScrollY_);
    } else if (selectedNodeId_) {
        if (const auto* n = findNode(*selectedNodeId_)) {
            const float targetY = nodeCanvasPos(*n).y;
            scrollY_ = std::clamp(targetY - kViewportH * 0.42f, 0.0f, maxScrollY_);
        }
    }

    buildMapCanvas();
    applyScroll(scrollY_);

    // 3. Right Inspector Panel (x: 774..1130, y: 22..730)
    inspectorRoot_ = Node::create();
    addChild(inspectorRoot_, 3);
    rebuildInspector();

    // 4. Mouse wheel scroll listener (works cleanly inside viewport, blocked when modal is open)
    auto* mouseListener = EventListenerMouse::create();
    mouseListener->onMouseScroll = [this](EventMouse* event) {
        if (isBlocked_ && isBlocked_()) return;
        const Vec2 local = convertToNodeSpace(event->getLocationInView());
        const Rect vp{kViewportX, kViewportY, kViewportW, kViewportH};
        if (!vp.containsPoint(local)) return;
        applyScroll(scrollY_ - event->getScrollY() * 64.0f);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouseListener, this);

    // 5. Touch/drag pan + click-to-select listener (drag release NEVER enters a node!)
    auto* touchListener = EventListenerTouchOneByOne::create();
    touchListener->setSwallowTouches(true);
    touchListener->onTouchBegan = [this](Touch* touch, Event*) -> bool {
        if (isBlocked_ && isBlocked_()) return false;
        const Vec2 local = convertToNodeSpace(touch->getLocation());
        const Rect vp{kViewportX, kViewportY, kViewportW, kViewportH};
        if (!vp.containsPoint(local)) return false;
        dragging_ = true;
        movedDuringDrag_ = false;
        dragStartLocal_ = local;
        dragStartScrollY_ = scrollY_;
        return true;
    };
    touchListener->onTouchMoved = [this](Touch* touch, Event*) {
        if (!dragging_) return;
        const Vec2 local = convertToNodeSpace(touch->getLocation());
        const float dy = local.y - dragStartLocal_.y;
        const float dx = local.x - dragStartLocal_.x;
        if (std::abs(dy) > 7.0f || std::abs(dx) > 7.0f) {
            movedDuringDrag_ = true;
        }
        applyScroll(dragStartScrollY_ - dy);
    };
    touchListener->onTouchEnded = [this](Touch* touch, Event*) {
        if (!dragging_) return;
        dragging_ = false;
        if (movedDuringDrag_) return; // Drag release never triggers selection/entry!
        const Vec2 canvasPt = canvas_->convertToNodeSpace(touch->getLocation());
        for (const auto& node : snapshot_.mapNodes) {
            const Vec2 c = nodeCanvasPos(node);
            const Rect box{c.x - kNodeW * 0.5f, c.y - kNodeH * 0.5f, kNodeW, kNodeH};
            if (box.containsPoint(canvasPt)) {
                selectedNodeId_ = node.id;
                audio::AudioManager::instance().playSfx("select");
                buildMapCanvas();
                rebuildInspector();
                break;
            }
        }
    };
    touchListener->onTouchCancelled = [this](Touch*, Event*) { dragging_ = false; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(touchListener, this);

    return true;
}

void Act1MapView::applyScroll(float newScrollY) {
    scrollY_ = std::clamp(newScrollY, 0.0f, maxScrollY_);
    if (canvas_) {
        canvas_->setPosition({kViewportX, kViewportY - scrollY_});
    }
}

void Act1MapView::buildMapCanvas() {
    canvas_->removeAllChildren();

    auto* bgDraw = DrawNode::create();
    canvas_->addChild(bgDraw, 0);

    // Subtle server rack column guidelines & layer dividers (Layer 01..09)
    for (int layer = 1; layer <= 9; ++layer) {
        const float y = 86.0f + static_cast<float>(layer - 1) * 138.0f;
        bgDraw->drawSegment({16.0f, y}, {kCanvasW - 16.0f, y}, 0.8f, {0.14f, 0.34f, 0.48f, 0.25f});
        mkLabel(*canvas_, "L0" + std::to_string(layer), 13.0f, {26.0f, y + 20.0f},
                {116, 178, 212, 190}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    }

    // 1. Orthogonal/angled ethernet cables connecting REAL top/bottom server ports
    auto* cableDraw = DrawNode::create();
    canvas_->addChild(cableDraw, 1);
    for (const auto& from : snapshot_.mapNodes) {
        const Vec2 p0 = nodeCanvasPos(from) + Vec2{0.0f, kNodeH * 0.5f}; // top output port
        for (int nextId : from.nextNodes) {
            const auto* to = findNode(nextId);
            if (!to) continue;
            const Vec2 p1 = nodeCanvasPos(*to) - Vec2{0.0f, kNodeH * 0.5f}; // bottom input port
            const float midY = (p0.y + p1.y) * 0.5f;

            const bool doneEdge = from.completed && (to->completed || to->inProgress);
            const bool activeEdge = (from.completed && to->available) || (selectedNodeId_ == from.id);
            const bool missedEdge = from.missed || to->missed;

            Color4F color = {0.22f, 0.48f, 0.66f, 0.55f};
            float width = 2.0f;
            if (doneEdge) {
                color = {0.26f, 0.90f, 0.62f, 0.95f};
                width = 3.0f;
            } else if (activeEdge) {
                color = {0.24f, 0.90f, 1.0f, 0.96f};
                width = 3.2f;
            } else if (missedEdge) {
                color = {0.26f, 0.30f, 0.36f, 0.36f};
                width = 1.4f;
            }

            const Vec2 m0{p0.x, midY};
            const Vec2 m1{p1.x, midY};
            if (missedEdge) {
                // Dashed style for missed cables
                auto drawDashed = [&](Vec2 a, Vec2 b) {
                    const float len = a.distance(b);
                    const int segs = std::max(1, static_cast<int>(len / 12.0f));
                    for (int s = 0; s < segs; s += 2) {
                        const float t0 = static_cast<float>(s) / static_cast<float>(segs);
                        const float t1 = std::min(1.0f, static_cast<float>(s + 1) / static_cast<float>(segs));
                        cableDraw->drawSegment(a.lerp(b, t0), a.lerp(b, t1), width, color);
                    }
                };
                drawDashed(p0, m0);
                drawDashed(m0, m1);
                drawDashed(m1, p1);
            } else {
                cableDraw->drawSegment(p0, m0, width, color);
                cableDraw->drawSegment(m0, m1, width, color);
                cableDraw->drawSegment(m1, p1, width, color);
            }
            // Port connector pins
            cableDraw->drawSolidCircle(p0, 3.5f, 0.0f, 10, color);
            cableDraw->drawSolidCircle(p1, 3.5f, 0.0f, 10, color);
        }
    }

    // 2. Render each of the 18 server rack nodes
    auto* nodeDraw = DrawNode::create();
    canvas_->addChild(nodeDraw, 2);

    for (const auto& node : snapshot_.mapNodes) {
        const Vec2 center = nodeCanvasPos(node);
        const Vec2 origin{center.x - kNodeW * 0.5f, center.y - kNodeH * 0.5f};
        const bool selected = selectedNodeId_.has_value() && *selectedNodeId_ == node.id;
        const Color4F accent = kindAccent(node.kind);

        Color4F fill{0.05f, 0.11f, 0.19f, 0.94f};
        Color4F border{0.25f, 0.45f, 0.62f, 0.80f};
        if (node.completed) {
            fill = {0.05f, 0.16f, 0.15f, 0.94f};
            border = {0.26f, 0.88f, 0.62f, 0.95f};
        } else if (node.inProgress) {
            fill = {0.10f, 0.18f, 0.28f, 0.98f};
            border = {1.0f, 0.82f, 0.28f, 1.0f};
        } else if (node.available) {
            fill = {0.06f, 0.18f, 0.28f, 0.98f};
            border = {0.24f, 0.92f, 1.0f, 1.0f};
        } else if (node.missed) {
            fill = {0.06f, 0.07f, 0.09f, 0.72f};
            border = {0.30f, 0.34f, 0.40f, 0.55f};
        }

        if (selected) {
            drawChamferRect(*nodeDraw, origin - Vec2{4.0f, 4.0f}, {kNodeW + 8.0f, kNodeH + 8.0f}, 9.0f,
                            {0.20f, 0.88f, 1.0f, 0.18f}, {0.72f, 0.98f, 1.0f, 1.0f});
        }
        drawChamferRect(*nodeDraw, origin, {kNodeW, kNodeH}, 7.0f, fill, border);

        // Top rack header bar (yellow-black hazard feel for Elite, crimson for Boss, amber for Campfire)
        nodeDraw->drawSolidRect({origin.x + 4.0f, origin.y + kNodeH - 18.0f},
                                {origin.x + kNodeW - 4.0f, origin.y + kNodeH - 4.0f},
                                {accent.r, accent.g, accent.b, node.missed ? 0.25f : 0.85f});

        // Status LED dot on top-right
        Color4F led = node.completed ? Color4F{0.25f, 0.95f, 0.55f, 1.0f}
                    : node.available ? Color4F{0.25f, 0.95f, 1.0f, 1.0f}
                    : node.inProgress ? Color4F{1.0f, 0.82f, 0.20f, 1.0f}
                    : Color4F{0.42f, 0.46f, 0.52f, 0.75f};
        nodeDraw->drawSolidCircle({origin.x + kNodeW - 12.0f, origin.y + kNodeH - 11.0f}, 3.5f, 0.0f, 10, led);

        // Rack ethernet ports (top & bottom center indicators)
        nodeDraw->drawSolidRect({center.x - 10.0f, origin.y + kNodeH - 3.0f},
                                {center.x + 10.0f, origin.y + kNodeH + 2.0f}, border);
        nodeDraw->drawSolidRect({center.x - 10.0f, origin.y - 2.0f},
                                {center.x + 10.0f, origin.y + 3.0f}, border);

        const Color4B headerTextColor = (node.kind == game::MapNodeKind::Elite || node.kind == game::MapNodeKind::SupplyVault)
            ? Color4B{14, 22, 30, 255}
            : Color4B{244, 250, 255, 255};
        mkLabel(*canvas_, nodeShortTag(node.id) + " · " + kindShortBadge(node.kind), 11.5f,
                {origin.x + 8.0f, origin.y + kNodeH - 11.0f}, headerTextColor, {0.0f, 0.5f}, TextHAlignment::LEFT);

        // Extract concise short name after UTF-8 "· " (3 bytes: \xC2\xB7 + ' ') if present
        std::string shortTitle = node.title;
        if (const auto dotPos = shortTitle.find("· "); dotPos != std::string::npos) {
            shortTitle = shortTitle.substr(dotPos + 3);
        }
        auto* nameLbl = mkLabel(*canvas_, shortTitle, 14.5f, {center.x, center.y + 5.0f},
                                node.missed ? Color4B{138, 150, 166, 220} : Color4B{238, 246, 255, 255});
        nameLbl->setDimensions(kNodeW - 12.0f, 22.0f);
        nameLbl->setOverflow(Label::Overflow::SHRINK);

        auto* subLbl = mkLabel(*canvas_, stateText(node, selected), 11.5f, {center.x, origin.y + 15.0f},
                               node.available ? Color4B{116, 244, 255, 255}
                               : node.completed ? Color4B{120, 240, 180, 255}
                               : node.missed ? Color4B{128, 136, 150, 200}
                               : Color4B{166, 190, 214, 230});
        subLbl->setDimensions(kNodeW - 12.0f, 18.0f);
        subLbl->setOverflow(Label::Overflow::SHRINK);
    }
}

void Act1MapView::rebuildInspector() {
    inspectorRoot_->removeAllChildren();

    auto* bg = DrawNode::create();
    drawChamferRect(*bg, {774.0f, 22.0f}, {356.0f, 708.0f}, 12.0f,
                    {0.03f, 0.08f, 0.14f, 0.95f}, {0.22f, 0.74f, 0.92f, 0.90f});
    inspectorRoot_->addChild(bg, 0);

    mkLabel(*inspectorRoot_, "第一章 · 深海机房节点详情", 17.0f, {952.0f, 704.0f}, {126, 226, 250, 255});
    bg->drawSegment({792.0f, 684.0f}, {1112.0f, 684.0f}, 1.0f, {0.22f, 0.68f, 0.86f, 0.55f});

    const auto* node = selectedNodeId_ ? findNode(*selectedNodeId_) : nullptr;
    if (!node) {
        mkLabel(*inspectorRoot_, "点击左侧服务器节点\n查看敌人、奖励与下一站路线", 16.0f, {952.0f, 420.0f});
        return;
    }

    const Color4F accent = kindAccent(node->kind);
    drawChamferRect(*bg, {794.0f, 626.0f}, {316.0f, 46.0f}, 6.0f,
                    {accent.r * 0.22f, accent.g * 0.22f, accent.b * 0.22f, 0.92f}, accent);
    mkLabel(*inspectorRoot_, nodeShortTag(node->id) + " · 第 0" + std::to_string(node->layer) + " 层 · " +
            game::toDisplayName(node->kind), 14.0f, {952.0f, 649.0f}, {244, 250, 255, 255});

    auto* titleLbl = mkLabel(*inspectorRoot_, node->title, 21.0f, {952.0f, 594.0f}, {242, 248, 255, 255});
    titleLbl->setDimensions(320.0f, 34.0f);
    titleLbl->setOverflow(Label::Overflow::SHRINK);

    mkLabel(*inspectorRoot_, "当前状态：" + stateText(*node, true), 15.0f, {796.0f, 558.0f},
            node->available ? Color4B{116, 244, 255, 255}
            : node->completed ? Color4B{120, 242, 180, 255}
            : Color4B{200, 214, 228, 255},
            {0.0f, 0.5f}, TextHAlignment::LEFT);

    // Enemies / Merchant section
    mkLabel(*inspectorRoot_, "遭遇 / 站点驻守", 14.0f, {796.0f, 518.0f}, {126, 218, 246, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    std::string body = node->enemiesSummary;
    if (node->merchant != game::MerchantId::None) {
        body += "\n驻站商人：" + std::string(game::toDisplayName(node->merchant));
    }
    auto* enemyLbl = mkLabel(*inspectorRoot_, body, 14.5f, {796.0f, 496.0f}, {232, 240, 248, 255},
                             {0.0f, 1.0f}, TextHAlignment::LEFT);
    enemyLbl->setDimensions(316.0f, 88.0f);
    enemyLbl->setOverflow(Label::Overflow::SHRINK);

    // Rewards section
    mkLabel(*inspectorRoot_, "收益与服务", 14.0f, {796.0f, 396.0f}, {255, 212, 108, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    auto* rewLbl = mkLabel(*inspectorRoot_, node->rewardSummary, 14.5f, {796.0f, 374.0f}, {244, 236, 212, 255},
                           {0.0f, 1.0f}, TextHAlignment::LEFT);
    rewLbl->setDimensions(316.0f, 76.0f);
    rewLbl->setOverflow(Label::Overflow::SHRINK);

    // Next stops
    mkLabel(*inspectorRoot_, "允许的下一站", 14.0f, {796.0f, 286.0f}, {132, 234, 192, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    std::ostringstream nextOss;
    if (node->nextNodes.empty()) {
        nextOss << "通关第一章（无后续站点）";
    } else {
        for (std::size_t i = 0; i < node->nextNodes.size(); ++i) {
            if (i > 0) nextOss << "\n";
            if (const auto* nxt = findNode(node->nextNodes[i])) {
                nextOss << "• " << nodeShortTag(nxt->id) << " " << nxt->title;
            }
        }
    }
    auto* nextLbl = mkLabel(*inspectorRoot_, nextOss.str(), 14.0f, {796.0f, 264.0f}, {214, 236, 244, 255},
                            {0.0f, 1.0f}, TextHAlignment::LEFT);
    nextLbl->setDimensions(316.0f, 78.0f);
    nextLbl->setOverflow(Label::Overflow::SHRINK);

    // Preset / scroll hint
    mkLabel(*inspectorRoot_, "滚轮或拖拽左侧机房图查看上下层\n先点击节点查看详情，再确认进入",
            12.5f, {952.0f, 152.0f}, {148, 182, 206, 225});

    // Confirm Enter button
    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    inspectorRoot_->addChild(menu, 2);

    const std::string btnText = node->available ? "确认进入该站点"
                              : node->completed ? "该站点已完成"
                              : node->missed ? "已错过该分支"
                              : "尚未解锁该站点";
    auto* enterBtn = mkButton({280.0f, 54.0f}, btnText, 18.0f,
                              [this, id = node->id](Ref*) {
                                  if (isBlocked_ && isBlocked_()) return;
                                  audio::AudioManager::instance().playSfx("connect");
                                  if (onEnterNode_) onEnterNode_(id);
                              },
                              node->available,
                              node->available ? Color4F{0.08f, 0.34f, 0.44f, 0.98f} : Color4F{0.10f, 0.13f, 0.18f, 0.85f},
                              node->available ? Color4F{0.32f, 0.96f, 1.0f, 1.0f} : Color4F{0.36f, 0.42f, 0.48f, 0.65f});
    enterBtn->setPosition({952.0f, 76.0f});
    menu->addChild(enterBtn);
}

} // namespace spire
