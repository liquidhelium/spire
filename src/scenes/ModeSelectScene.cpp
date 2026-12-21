#include "scenes/ModeSelectScene.hpp"

#include "platform/Viewport.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/CharacterSelectScene.hpp"
#include "scenes/PointerInput.hpp"
#include "scenes/ScreenSkin.hpp"
#include "scenes/MainMenuScene.hpp"
#ifndef SPIRE_ENABLE_LAN
#define SPIRE_ENABLE_LAN 1
#endif
#if SPIRE_ENABLE_LAN
#include "scenes/LanLobbyScene.hpp"
#include "spire/net/LanRoomController.hpp"
#endif

#include "2d/CCMenu.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"

#include <string>

namespace spire {
namespace {

using namespace cocos2d;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

// Each wing is folded about the same diagonal as the menu's fractured strokes.
void wing(DrawNode& art, Vec2 tip, float span, Color4B accent) {
    auto point = [&](float x, float y) { return tip - Vec2{x, y} * span; };
    const auto fold = point(.51f, .55f);
    const Vec2 upper[]{tip, point(1, .37f), fold};
    const Vec2 lower[]{tip, fold, point(.34f, 1)};
    const Vec2 tail[]{fold, point(.71f, .73f), point(.42f, .79f)};
    art.drawSolidPoly(tail, 3, Color4F(skin::ink));
    art.drawSolidPoly(upper, 3, Color4F(skin::white));
    art.drawSolidPoly(lower, 3, Color4F(accent));
    art.drawSegment(point(.65f, .62f), point(.98f, .95f), 1.5f, Color4F(accent));
    art.drawSegment(point(.71f, .62f), point(.86f, .77f), 1, Color4F(skin::white));
}

Node* field(bool coop, bool pressed) {
    auto* art = DrawNode::create();
    art->setContentSize({504, 426});
    const Vec2 base[]{{0, 30}, {30, 0}, {504, 0}, {504, 396}, {474, 426}, {0, 426}};
    art->drawSolidPoly(base, 6, pressed ? Color4F{.06f, .19f, .53f, 1} : skin::panel);
    const Vec2 flash[]{{0, 190}, {273, 190}, {504, 421}, {504, 426}, {0, 426}};
    art->drawSolidPoly(flash, 5, coop ? Color4F{.32f, .07f, .88f, 1} : Color4F{.04f, .12f, .97f, 1});
    return art;
}

MenuItem* modePoster(BattleMode mode, const ccMenuCallback& callback) {
    const bool coop = mode == BattleMode::Coop;
    const auto accent = coop ? skin::cyan : skin::lime;
    auto* item = MenuItemSprite::create(field(coop, false), field(coop, true), callback);
    auto* art = skin::layer(*item);
    for (float dx : {0.f, 12.f, 16.f})
        art->drawSegment({279 + dx, 168}, {504, 393 - dx}, dx == 0 ? 3.f : .8f, {.1f, .28f, 1, 1});
    art->drawSolidRect({256, 216}, {334, 220}, Color4F(skin::ink));
    art->drawSolidRect({265, 222}, {298, 224}, Color4F(accent));
    if (coop) {
        wing(*art, {382, 398}, 120, accent);
        wing(*art, {476, 340}, 139, accent);
    } else {
        wing(*art, {467, 398}, 201, accent);
    }
    skin::code(*item, coop ? "LOCAL CO-OP" : "SOLO", {34, 388}, 20, accent);
    skin::caption(*item, coop ? "2P" : "1P", {27, 283}, 146, 220, skin::white, 177, platform::FontRole::Code)
        ->setAnchorPoint({0, .5f});
    skin::caption(*item, coop ? "双人调试" : "单人冒险", {32, 128}, 44, 300)
        ->setAnchorPoint({0, .5f});
    skin::body(*item, coop ? "本地合作，同步回合战斗测试" : "探索第一章分支路线，战后选牌",
               {35, 62}, 20, {357, 44});
    skin::plate(*art, {441, 89}, {65, 65}, 6, Color4F(accent));
    for (float y : {74.f, 104.f})
        art->drawSegment({435, y}, {450, 89}, 3, Color4F(skin::ink));
    return item;
}

} // namespace

ModeSelectScene* ModeSelectScene::create(session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) ModeSelectScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->init()) { scene->autorelease(); return scene; }
    delete scene;
    return nullptr;
}

bool ModeSelectScene::init() {
    if (!Scene::init()) {
        return false;
    }

    background_ = skin::backdrop();
    root_ = Node::create();
    if (!background_ || !root_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    skin::traces(*root_);
    skin::heading(*root_, "01 // MODE", "模式选择");

    auto choose = [this](BattleMode mode, Vec2 pos) {
        auto* item = modePoster(mode, [this, mode](Ref*) {
            if (auto* next = CharacterSelectScene::create(mode, sessions_))
                Director::getInstance()->replaceScene(next);
        });
        item->setPosition(pos);
        return item;
    };
    auto* soloBtn = choose(BattleMode::Solo, {304, 428});
    auto* coopBtn = choose(BattleMode::Coop, {848, 374});
    auto* backBtn = skin::key("返回主菜单", {188, 54}, [this](Ref*) {
        if (auto* next = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(next);
    });
    backBtn->setPosition({146, 66});

#if SPIRE_ENABLE_LAN
    auto* lanBtn = skin::key("局域网合作 (2P) · TCP 联机", {356, 54}, [this](Ref*) {
        if (auto* next = LanLobbyScene::create(sessions_, net::createDefaultLanController())) {
            Director::getInstance()->replaceScene(next);
        }
    }, true);
    lanBtn->setPosition({922, 66});

    auto* menu = tapMenu({soloBtn, coopBtn, lanBtn, backBtn});
#else
    auto* menu = tapMenu({soloBtn, coopBtn, backBtn});
#endif
    menu->setPosition(Vec2::ZERO);
    root_->addChild(menu);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [this](EventCustom*) { layout(); }),
        this);

    return true;
}

void ModeSelectScene::onEnter() {
    Scene::onEnter();
    layout();
    audio::AudioManager::instance().playSceneBgm(audio::BgmScene::MainMenu);
}

void ModeSelectScene::layout() {
    platform::layout(*root_, *background_);
}

} // namespace spire
