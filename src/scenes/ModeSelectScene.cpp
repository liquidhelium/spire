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

 MenuItem* modePoster(bool coop, const ccMenuCallback& callback) {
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
     skin::code(*item, coop ? "LAN CO-OP" : "SOLO", {34, 388}, 20, accent);
    skin::caption(*item, coop ? "2P" : "1P", {27, 283}, 146, 220, skin::white, 177, platform::FontRole::Code)
        ->setAnchorPoint({0, .5f});
     skin::caption(*item, coop ? "局域网合作" : "单人冒险", {32, 128}, 44, 300)
         ->setAnchorPoint({0, .5f});
     skin::body(*item, coop ? "创建或加入房间，联手完成一场战斗" : "探索第一章分支路线，战后选牌",
               {35, 62}, 20, {357, 44});
    skin::plate(*art, {441, 89}, {65, 65}, 6, Color4F(accent));
    for (float y : {74.f, 104.f})
        art->drawSegment({435, y}, {450, 89}, 3, Color4F(skin::ink));
    return item;
}

} // namespace

 ModeSelectScene* ModeSelectScene::create(session::SessionFactory sessions, bool showDebug) {
     auto* scene = new (std::nothrow) ModeSelectScene();
     if (scene) scene->sessions_ = std::move(sessions);
     if (scene && scene->sessions_ && scene->init()) {
         if (showDebug) scene->showDebugMenu();
         scene->autorelease();
         return scene;
     }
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

     auto* soloBtn = modePoster(false, [this](Ref*) {
         if (auto* next = CharacterSelectScene::create(BattleMode::Solo, sessions_))
             Director::getInstance()->replaceScene(next);
     });
    auto* backBtn = skin::key("返回主菜单", {188, 54}, [this](Ref*) {
        if (auto* next = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(next);
    });
     backBtn->setPosition({146, 66});
     auto* debugBtn = skin::key("调试模式", {164, 54}, [this](Ref*) { showDebugMenu(); });
     debugBtn->setPosition({1018, 66});
 
     modeMenu_ = tapMenu({soloBtn, backBtn, debugBtn});
 #if SPIRE_ENABLE_LAN
     soloBtn->setPosition({304, 428});
     auto* lanBtn = modePoster(true, [this](Ref*) {
         if (auto* next = LanLobbyScene::create(sessions_, net::createDefaultLanController()))
             Director::getInstance()->replaceScene(next);
     });
     lanBtn->setPosition({848, 374});
     modeMenu_->addChild(lanBtn);
 #else
     soloBtn->setPosition({576, 401});
 #endif
     modeMenu_->setPosition(Vec2::ZERO);
     root_->addChild(modeMenu_);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [this](EventCustom*) { layout(); }),
        this);

    return true;
}

 void ModeSelectScene::showDebugMenu() {
     modeMenu_->setEnabled(false);
     if (debugPanel_) {
         debugPanel_->setVisible(true);
         return;
     }
 
     auto* panel = skin::layer(*root_, 1);
     debugPanel_ = panel;
     panel->drawSolidRect({0, 0}, {kLogicalWidth, kLogicalHeight}, {0, 0, .09f, .78f});
     skin::plate(*panel, {576, 410}, {744, 320}, 12, skin::line);
     skin::plate(*panel, {576, 410}, {740, 316}, 11, skin::panel);
     skin::caption(*panel, "调试模式", {576, 516}, 34, 420);
 
     auto choice = [this](const char* title, float x, BattleMode mode) {
         auto* item = skin::key(title, {300, 64}, [this, mode](Ref*) {
             if (auto* next = CharacterSelectScene::create(mode, sessions_))
                 Director::getInstance()->replaceScene(next);
         }, true);
         item->setPosition({x, 428});
         return item;
     };
     auto* solo = choice("单人自由构筑", 410, BattleMode::DebugSolo);
     auto* coop = choice("同机双人", 742, BattleMode::Coop);
     skin::caption(*panel, "自选开局卡牌，进入单人冒险", {410, 367}, 17, 300, skin::muted);
     skin::caption(*panel, "在同一台设备上试玩双人战斗", {742, 367}, 17, 300, skin::muted);
     auto* back = skin::key("返回模式选择", {200, 54}, [this](Ref*) {
         debugPanel_->setVisible(false);
         modeMenu_->setEnabled(true);
     });
     back->setPosition({576, 302});
     auto* menu = tapMenu({solo, coop, back});
     menu->setPosition(Vec2::ZERO);
     panel->addChild(menu);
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
