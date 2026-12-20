#include "scenes/Act1MapView.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/BattleSkin.hpp"
#include "2d/CCClippingRectangleNode.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCMenu.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventListenerTouch.h"
#include "base/CCEventMouse.h"
#include "base/CCTouch.h"

#include <algorithm>
#include <cmath>
#include <new>
#include <string>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;

// The network scrolls independently of the status line, navigation and inspector.
constexpr float kCanvasH = 2314.0f * 1152.0f / 1440.0f;
constexpr float kViewportW = 786.0f;
constexpr float kViewportH = 744.0f;
constexpr float kCenter = 396.0f;
constexpr float kTrackBottom = 54.0f;
constexpr float kTrackH = 650.0f;
constexpr float kThumbH = kTrackH * kViewportH / kCanvasH;
constexpr float kInspectorX = 816.0f;
constexpr float kInspectorW = 306.0f;
const Rect kViewport{0, 0, kViewportW, kViewportH};
const Vec2 kPort{0, 38};
const Vec2 kHost{kCenter, 90};
const Vec2 kHostPort{kCenter, 134};
const Color4B kInk{240, 241, 255, 255};
const Color4B kMuted{180, 182, 212, 255};
const Color4B kCyan{0, 255, 238, 255};
const Color4B kLime{200, 255, 0, 255};

void text(Node& parent, const std::string& value, float size, Vec2 pos,
          Color4B color = kInk, Size wrap = {}) {
    const bool mono = std::all_of(value.begin(), value.end(), [](unsigned char c) { return c < 128; });
    auto* label = Label::createWithSystemFont(value, mono ? "Consolas" : "Microsoft YaHei", size * 2);
    label->setScale(.5f);
    label->setAnchorPoint({0, wrap.width > 0 ? 1.f : .5f});
    label->setPosition(pos);
    label->setTextColor(color);
    label->setHorizontalAlignment(TextHAlignment::LEFT);
    if (wrap.width > 0) {
        // System-font labels can wrap but do not support Overflow::SHRINK.
        label->setOverflow(Label::Overflow::RESIZE_HEIGHT);
        label->setWidth(wrap.width * 2);
        const float height = label->getContentSize().height;
        if (height > wrap.height * 2) label->setScale(wrap.height / height);
    }
    parent.addChild(label, 2);
}

Vec2 nodeCanvasPos(const session::MapNodeView& node) {
    // Alternate the spread to keep single routes and forks visually distinct.
    static constexpr float spread[]{0, 0, 170, 216, 135, 117, 135, 188, 0, 0};
    const int layer = std::clamp(node.layer, 1, 9);
    return {kCenter + node.col * spread[layer], 274.f + (layer - 1) * 184.f};
}

void dottedLink(DrawNode& draw, Vec2 start, Vec2 end, Color4F color, float radius) {
    // Leave both sockets hollow, including where multiple routes share a socket.
    const int steps = static_cast<int>(start.distance(end) / 7.f);
    for (int i = 1; i < steps; ++i) {
        draw.drawDot(start.lerp(end, static_cast<float>(i) / steps), radius, color);
    }
}

void drawLocalHost(Node& canvas, DrawNode& draw) {
    const Color4F green{.62f, 1.f, .42f, 1};
    const auto& host = kHost;
    const Vec2 screen[]{
        host + Vec2{-35,-21}, host + Vec2{35,-21}, host + Vec2{35,27},
        host + Vec2{32,30}, host + Vec2{-32,30}, host + Vec2{-35,27}
    };
    draw.drawSolidPoly(screen, 6, green);
    draw.drawSolidRect(host + Vec2{-41,-32}, host + Vec2{41,-27}, green);
    for (float side : {-1.f, 1.f}) {
        draw.drawSolidRect(host + Vec2{side * 10,-27}, host + Vec2{side * 41,-25}, green);
    }
    text(canvas, "root@localhost\nip:100.12.65.47", 18, host + Vec2{58,0}, kMuted);

    for (float x = 32; x < kViewportW - 30; x += 12) {
        draw.drawSegment({x,176}, {x + 6,176}, .65f, {.73f,.78f,.97f,.58f});
    }
    text(canvas, "// Local Network", 18, {32,151}, kMuted);
    draw.drawCircle(kHostPort, 4, 0, 20, false, Color4F(kCyan));
}

void drawIcon(DrawNode& draw, const session::MapNodeView& node, Vec2 p, Color4F color) {
    const auto rect = [&](Vec2 a, Vec2 b) { draw.drawSolidRect(p + a, p + b, color); };
    const auto line = [&](Vec2 a, Vec2 b) { draw.drawSegment(p + a, p + b, 2, color); };
    const auto tri = [&](Vec2 a, Vec2 b, Vec2 c) { draw.drawTriangle(p + a, p + b, p + c, color); };
    const auto disc = [&](Vec2 center, float radius) {
        draw.drawSolidCircle(p + center, radius, 0, 32, color);
    };
    switch (node.kind) {
    case game::MapNodeKind::Combat:
        if (node.col < 0) {
            // Curved database tiers with open gaps, not painted-out outlines.
            draw.drawSolidCircle(p + Vec2{0,16}, 20, 0, 36, 1, .33f, color);
            const Vec2 rim[]{{-20,11}, {-17,8}, {-10,6}, {0,5}, {10,6}, {17,8}, {20,11}};
            for (float offset : {0.f, -15.f}) {
                const Vec2 top = p + Vec2{0,offset};
                for (int i = 1; i < 7; ++i) {
                    const Vec2 a = top + rim[i-1], b = top + rim[i];
                    const Vec2 band[]{a, b, b - Vec2{0,11}, a - Vec2{0,11}};
                    draw.drawSolidPoly(band, 4, color);
                }
            }
        } else if (node.col > 0) {
            // Body scanner.
            for (float x : {-1.f, 1.f}) {
                for (float y : {-1.f, 1.f}) {
                    rect({x*12,y*18}, {x*22,y*22});
                    rect({x*18,y*12}, {x*22,y*22});
                }
            }
            disc({0,6}, 7);
            draw.drawSolidCircle(p + Vec2{0,-9}, 13, 0, 32, 1, .5f, color);
            rect({-13,-14}, {13,-9});
        } else {
            // Alarm beacon at the access gate and sentinel post.
            disc({0,-2}, 14);
            rect({-14,-12}, {14,-2});
            rect({-20,-20}, {20,-15});
            line({0,17}, {0,22});
            for (float s : {-1.f, 1.f}) {
                line({s*14,12}, {s*18,16});
                line({s*19,0}, {s*23,0});
            }
        }
        break;
    case game::MapNodeKind::Elite:
        rect({-16,-19}, {16,-14});
        rect({-16,-10}, {16,1});
        tri({-16,-10}, {-23,15}, {-3,-1});
        tri({-13,0}, {0,21}, {13,0});
        tri({16,-10}, {23,15}, {3,-1});
        break;
    case game::MapNodeKind::Campfire:
        disc({0,-5}, 17);
        tri({-17,-4}, {-3,24}, {8,-5});
        tri({0,-5}, {13,13}, {17,-5});
        draw.drawSolidCircle(p + Vec2{0,-11}, 7, 0, 24, {.12f,.03f,.36f,1});
        draw.drawTriangle(p + Vec2{-7,-11}, p + Vec2{2,2}, p + Vec2{7,-11}, {.12f,.03f,.36f,1});
        break;
    case game::MapNodeKind::SupplyVault:
        rect({-20,-18}, {-2,4});
        rect({2,-18}, {20,4});
        rect({-23,7}, {-2,15});
        rect({2,7}, {23,15});
        for (float s : {-1.f, 1.f}) {
            line({0,15}, {s*9,22});
            line({s*9,22}, {s*14,15});
        }
        break;
    case game::MapNodeKind::Boss:
        disc({0,4}, 23);
        rect({-14,-20}, {14,-5});
        for (float s : {-1.f, 1.f}) {
            draw.drawSolidCircle(p + Vec2{s*10,1}, 6, 0, 24, {.12f,.03f,.36f,1});
            rect({s*5,-25}, {s*13,-18});
        }
        rect({-2,-25}, {2,-18});
        break;
    }
}

std::string nodeShortTag(int id) {
    return (id < 10 ? "SRV-0" : "SRV-") + std::to_string(id);
}

const char* stateText(const session::MapNodeView& node) {
    if (node.inProgress) return "进行中";
    if (node.completed) return "已完成";
    if (node.available) return "可进入";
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
    for (const auto& n : nodes_) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

bool Act1MapView::initWithSnapshot(const session::GameSnapshot& snapshot,
                                   EnterCallback onEnterNode,
                                   SimpleCallback onOpenDeck,
                                   SimpleCallback onOpenRelics,
                                   ModalBlockCheck isBlocked,
                                   float savedScrollY,
                                   std::optional<int> savedSelectedId) {
    if (!Node::init()) return false;
    nodes_ = snapshot.mapNodes;
    onEnterNode_ = std::move(onEnterNode);
    isBlocked_ = std::move(isBlocked);
    setContentSize({1152.0f, 819.0f});

    text(*this, snapshot.heroName, 19, {32,785}, kLime);
    text(*this, "HP " + std::to_string(snapshot.heroHp) + "/" + std::to_string(snapshot.heroMaxHp),
         18, {158,785}, {255,159,184,255});
    text(*this, "GOLD " + std::to_string(snapshot.gold), 18, {278,785}, {255,221,124,255});
    text(*this, "新增遗物  " + std::to_string(snapshot.newRelicsAcquired) + "/3", 16, {402,785}, kMuted);

    auto* tools = Menu::create();
    tools->setPosition(Vec2::ZERO);
    addChild(tools, 4);
    const auto tool = [this, tools](float x, const std::string& title, SimpleCallback open) {
        auto* item = battleui::key(title, {106,40}, [this, open = std::move(open)](Ref*) {
            if (isBlocked_ && isBlocked_()) return;
            audio::AudioManager::instance().playSfx("click");
            if (open) open();
        });
        item->setPosition({x,785});
        tools->addChild(item);
    };
    const auto deckSize = snapshot.players.empty() ? 0 : snapshot.players.front().deckIds.size();
    tool(614, "牌组 " + std::to_string(deckSize), std::move(onOpenDeck));
    tool(730, "遗物 " + std::to_string(snapshot.relics.size()), std::move(onOpenRelics));

    auto* clip = ClippingRectangleNode::create(kViewport);
    addChild(clip, 1);
    canvas_ = Node::create();
    canvas_->setContentSize({kViewportW, kCanvasH});
    clip->addChild(canvas_);
    buildMapCanvas();

    auto* guides = DrawNode::create();
    guides->setBlendFunc(BlendFunc::ALPHA_NON_PREMULTIPLIED);
    addChild(guides, 1);
    guides->drawSegment({kViewportW,kTrackBottom}, {kViewportW,kTrackBottom + kTrackH},
                        .7f, {.69f,.77f,1,.22f});
    auto* thumb = DrawNode::create();
    thumb->setBlendFunc(BlendFunc::ALPHA_NON_PREMULTIPLIED);
    thumb->drawSegment({}, {0,kThumbH}, 1.4f, {0,1,.93f,.7f});
    addChild(thumb, 2);
    scrollThumb_ = thumb;
    maxScrollY_ = kCanvasH - kViewportH;

    text(*this, "// ACT 01", 18, {kInspectorX,705}, kCyan);
    text(*this, "深海机房", 17, {918,705});
    text(*this, std::to_string(snapshot.completedNodes) + " / 9", 18, {1066,705}, kMuted);
    guides->drawSegment({kInspectorX,681}, {kInspectorX + kInspectorW,681}, .7f, {.69f,.77f,1,.4f});
    inspectorRoot_ = Node::create();
    inspectorRoot_->setPosition({kInspectorX,0});
    addChild(inspectorRoot_, 3);

    const auto* selected = savedSelectedId ? findNode(*savedSelectedId) : nullptr;
    if (!selected && !nodes_.empty()) {
        const auto it = std::find_if(nodes_.begin(), nodes_.end(), [](const auto& n) { return n.available; });
        selected = it == nodes_.end() ? &nodes_.front() : &*it;
    }
    if (selected) {
        showPreview(*selected);
        applyScroll(savedSelectedId && savedScrollY >= 0 ? savedScrollY
                                                        : nodeCanvasPos(*selected).y - kViewportH * .42f);
    } else {
        applyScroll(0);
        text(*inspectorRoot_, "点击节点查看敌人、奖励与下一站路线", 16, {0,613});
    }

    auto* mouseListener = EventListenerMouse::create();
    mouseListener->onMouseScroll = [this](EventMouse* event) {
        if (dragging_ || (isBlocked_ && isBlocked_())) return;
        const Vec2 local = convertToNodeSpace({event->getCursorX(), event->getCursorY()});
        if (!kViewport.containsPoint(local)) return;
        applyScroll(scrollY_ - event->getScrollY() * 64.0f);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouseListener, this);

    auto* touchListener = EventListenerTouchOneByOne::create();
    touchListener->setSwallowTouches(true);
    touchListener->onTouchBegan = [this](Touch* touch, Event*) -> bool {
        if (dragging_ || (isBlocked_ && isBlocked_())) return false;
        const Vec2 local = convertToNodeSpace(touch->getLocation());
        if (!kViewport.containsPoint(local)) return false;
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
        if (movedDuringDrag_) applyScroll(dragStartScrollY_ - dy);
    };
    touchListener->onTouchEnded = [this](Touch* touch, Event*) {
        if (!dragging_) return;
        dragging_ = false;
        if (movedDuringDrag_ || (isBlocked_ && isBlocked_())) return;
        const Vec2 canvasPt = canvas_->convertToNodeSpace(touch->getLocation());
        for (const auto& node : nodes_) {
            if (canvasPt.distanceSquared(nodeCanvasPos(node)) <= 46.f * 46.f) {
                audio::AudioManager::instance().playSfx("select");
                if (selectedNodeId_ != node.id) showPreview(node);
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
    canvas_->setPosition({0, -scrollY_});
    scrollThumb_->setPosition({kViewportW, kTrackBottom + (kTrackH - kThumbH) * scrollY_ / maxScrollY_});
}

void Act1MapView::buildMapCanvas() {
    auto* draw = DrawNode::create();
    draw->setBlendFunc(BlendFunc::ALPHA_NON_PREMULTIPLIED);
    canvas_->addChild(draw);
    drawLocalHost(*canvas_, *draw);
    const Color4F cyan(kCyan);
    for (const auto& node : nodes_) {
        const Vec2 p = nodeCanvasPos(node);
        if (node.layer == 1) dottedLink(*draw, kHostPort, p - kPort, cyan, 1.6f);
        for (int id : node.nextNodes) {
            const auto* next = findNode(id);
            if (!next) continue;
            const bool missed = node.missed || next->missed;
            const bool traced = node.completed && (next->completed || next->available || next->inProgress);
            auto color = cyan;
            color.a = missed ? .16f : traced || node.available ? 1.f : .72f;
            dottedLink(*draw, p + kPort, nodeCanvasPos(*next) - kPort, color, traced ? 2.f : 1.35f);
        }

        const bool active = node.available || node.inProgress;
        if (active) {
            for (float radius : {50.f, 43.f, 36.f, 29.f}) {
                draw->drawSolidCircle(p, radius, 0, 48, {.78f,1,0,.045f});
            }
            text(*canvas_, node.inProgress ? "ONLINE" : "READY", 15, p + Vec2{56,0}, kLime);
        }
        const auto socket = node.missed ? Color4F{.48f,.54f,.74f,.6f} : cyan;
        draw->drawCircle(p - kPort, 4, 0, 20, false, socket);
        if (!node.nextNodes.empty()) draw->drawCircle(p + kPort, 4, 0, 20, false, socket);
        drawIcon(*draw, node, p, node.completed ? cyan : node.missed ? Color4F{.44f,.4f,.6f,1}
                                                                   : Color4F(kLime));
        if (node.completed) {
            draw->drawSegment(p + Vec2{27,20}, p + Vec2{32,15}, 1.7f, cyan);
            draw->drawSegment(p + Vec2{32,15}, p + Vec2{42,26}, 1.7f, cyan);
        }
    }
    focus_ = DrawNode::create();
    canvas_->addChild(focus_, 1);
}

void Act1MapView::showPreview(const session::MapNodeView& node) {
    selectedNodeId_ = node.id;
    const Vec2 center = nodeCanvasPos(node);
    focus_->clear();
    for (float side : {-1.f, 1.f}) {
        const Vec2 tip = center + Vec2{side * 33,0};
        focus_->drawSegment(tip, tip + Vec2{side * 9,9}, 1.6f, Color4F(kInk));
        focus_->drawSegment(tip, tip + Vec2{side * 9,-9}, 1.6f, Color4F(kInk));
    }
    if (!node.missed) {
        for (int id : node.nextNodes) {
            if (const auto* next = findNode(id); next && !next->missed) {
                dottedLink(*focus_, center + kPort, nodeCanvasPos(*next) - kPort, Color4F(kCyan), 1.8f);
            }
        }
    }

    auto& panel = *inspectorRoot_;
    panel.removeAllChildren();
    text(panel, "$ inspect " + nodeShortTag(node.id), 19, {0,647}, kMuted);
    text(panel, stateText(node), 16, {242,647}, node.available ? kLime : node.completed ? kCyan : kMuted);
    text(panel, node.title, 26, {0,597});
    text(panel, "第 " + std::to_string(node.layer) + " 层  /  " + game::toDisplayName(node.kind),
         16, {0,555}, kMuted);

    text(panel, "// 遭遇与驻守", 16, {0,499}, kCyan);
    std::string encounter = node.enemiesSummary;
    if (node.merchant != game::MerchantId::None) {
        encounter += "\n驻站商人：";
        encounter += game::toDisplayName(node.merchant);
    }
    text(panel, encounter, 17, {0,474}, kInk, {kInspectorW,82});

    text(panel, "// 收益与服务", 16, {0,374}, kCyan);
    text(panel, node.rewardSummary, 17, {0,349}, kInk, {kInspectorW,61});

    text(panel, "// 下一站", 16, {0,274}, kCyan);
    float y = 239;
    if (node.nextNodes.empty()) text(panel, "通关第一章", 17, {0,y});
    for (int id : node.nextNodes) {
        if (const auto* next = findNode(id)) {
            text(panel, nodeShortTag(id), 17, {0,y}, next->missed ? kMuted : kCyan);
            text(panel, next->title, 16, {84,y}, next->missed ? kMuted : kInk);
            y -= 30;
        }
    }

    text(panel, "滚轮或拖拽浏览地图，点击节点预览", 15, {0,145}, kMuted);
    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    panel.addChild(menu, 2);
    const char* title = node.available ? "确认进入该站点" : node.completed ? "该站点已完成"
                      : node.missed ? "已错过该分支" : "尚未解锁该站点";
    auto* enter = battleui::key(title, {kInspectorW,54}, [this, id = node.id](Ref*) {
        if (isBlocked_ && isBlocked_()) return;
        audio::AudioManager::instance().playSfx("connect");
        // Preserve previews across modals, but focus the next open route after travelling.
        selectedNodeId_.reset();
        if (onEnterNode_) onEnterNode_(id);
    }, node.available, node.available);
    enter->setPosition({kInspectorW * .5f,81});
    menu->addChild(enter);
}

} // namespace spire
