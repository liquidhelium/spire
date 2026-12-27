#include "scenes/MainMenuScene.hpp"

#include "platform/Viewport.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/AudioSettings.hpp"
#include "scenes/MainMenuDecorations.hpp"
#include "scenes/ModeSelectScene.hpp"
#include "scenes/ScreenSkin.hpp"

#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "base/CCEventListenerKeyboard.h"

#include <algorithm>
#include <new>
#include <utility>

namespace spire {
namespace {

using namespace cocos2d;

constexpr float designWidth = 1440.0f;
constexpr float designHeight = 1024.0f;
constexpr float assetScale = 0.5f; // Artwork exported at 2×.
constexpr float menuRightInset = 81.0f;
constexpr float titleLeftInset = 93.0f;
constexpr float titleTopInset = 91.0f;
constexpr const char* itemTextures[] = {
    "main-menu/start.png", "main-menu/settings.png", "main-menu/about.png",
};
constexpr float rowBottoms[] = {260.0f, 173.0f, 85.0f};
constexpr float titleSlideDuration = 0.56f;
constexpr float menuSlideDelay = 0.15f;
constexpr float menuStagger = 0.085f;
constexpr float menuSlideDuration = 0.46f;

void addCredits(Node& page) {
    skin::heading(page, "SPIRE  //  ABOUT", "关于 Spire");
    skin::body(page, "同济大学 · 程序设计范式课程项目     /     联机卡组构筑冒险",
               {52,635}, 23, {1048,44}, skin::white);

    const auto credit = [&page](const char* account, float y, const char* work) {
        skin::code(page, account, {52,y}, 23, skin::lime);
        skin::body(page, work, {292,y}, 21, {808,44}, skin::white);
    };
    credit("liquidhelium", 562, "游戏会话、交互与动画、随机地图、Android 适配与跨端联机");
    credit("bobzrzr-gif", 506, "美术与视听资源、第一章场景、局域网合作与 iOS 适配");
    credit("box-66", 450, "战斗规则、角色卡池、遗物、冒险数值与联机同步");
    skin::body(page, "本组自行完成美术作品、艺术设计与游戏代码，开发过程中使用了 AI 辅助。",
               {52,390}, 18, {1048,42});
    skin::layer(page)->drawSolidRect({52,351}, {1100,352}, skin::line);

    const auto source = [&page](const char* label, float y, const char* text) {
        skin::code(page, label, {52,y}, 17);
        skin::body(page, text, {215,y}, 18, {885,56}, skin::white);
    };
    source("ENGINE", 304, "Cocos2d-x 4.0、libuv（MIT）。其余开源组件依各自许可使用。");
    source("TYPE", 245, "本软件使用小米 MiSans 字体；得意黑与 Chakra Petch 采用 SIL OFL 1.1。");
    source("SOUND", 186, "音效由团队制作或基于 CC0 Sounds 素材加工，含 Kenney 音效。");
    source("MUSIC", 119, "《战地 1》《超越光速》《深海迷航》《战争雷霆》《哈迪斯》原声。");
    skin::body(page, "配乐仅供课程作业与课堂演示，版权归原权利人所有，不用于公开发行。",
               {215,77}, 18, {885,42});
}

void openPage(void (*render)(Node&)) {
    auto* scene = Scene::create();
    auto* background = skin::backdrop();
    auto* page = Node::create();
    page->setContentSize({1152,819});
    page->setAnchorPoint({.5f,.5f});
    scene->addChild(background);
    scene->addChild(page);
    skin::traces(*page);
    render(*page);

    const auto close = [] {
        audio::AudioManager::instance().playSfx("back");
        Director::getInstance()->popScene();
    };
    auto* back = skin::key(platform::touchFirst() ? "返回" : "返回  /  ESC",
                           {148,46}, [close](Ref*) { close(); });
    back->setPosition(1026,779);
    auto* menu = tapMenu({back});
    menu->setPosition(Vec2::ZERO);
    page->addChild(menu, 2);
    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyReleased = [close](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_ESCAPE) close();
    };
    auto* events = scene->getEventDispatcher();
    events->addEventListenerWithSceneGraphPriority(keyboard, scene);
    events->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [page, background](EventCustom*) {
            platform::layout(*page, *background);
        }), scene);
    platform::layout(*page, *background);
    Director::getInstance()->pushScene(scene);
}

float itemDelay(std::size_t index) {
    return menuSlideDelay + static_cast<float>(index) * menuStagger;
}

float distanceRemaining(float elapsed, float duration) {
    const float remaining = 1.0f - std::clamp(elapsed / duration, 0.0f, 1.0f);
    return remaining * remaining * remaining;
}

} // namespace

MainMenuScene* MainMenuScene::create(session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) MainMenuScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->init()) { scene->autorelease(); return scene; }
    delete scene;
    return nullptr;
}

bool MainMenuScene::init() {
    using namespace cocos2d;
    if (!Scene::init()) {
        return false;
    }

    background_ = LayerGradient::create({0, 0, 0, 255}, {61, 1, 70, 255});
    decor_ = MainMenuDecorations::create();
    title_ = Sprite::create("main-menu/title.png");
    root_ = Node::create();
    auto* menu = Node::create();
    if (!background_ || !decor_ || !title_ || !root_ || !menu) {
        return false;
    }

    root_->setContentSize({designWidth, designHeight});
    root_->setAnchorPoint({.5f, .5f});
    menu->setPosition(designWidth - menuRightInset, 0.f);
    title_->setPositionX(titleLeftInset);
    title_->setScale(assetScale);
    title_->setAnchorPoint({0.0f, 1.0f});
    addChild(background_);
    background_->addChild(decor_);
    addChild(root_);
    root_->addChild(title_);
    root_->addChild(menu);

    for (std::size_t i = 0; i < items_.size(); ++i) {
        auto* item = Sprite::create(itemTextures[i]);
        if (!item) {
            return false;
        }
        item->setAnchorPoint({1.0f, 0.0f});
        item->setPosition(0.0f, rowBottoms[i]);
        item->setScale(assetScale);
        menu->addChild(item);
        items_[i] = item;
    }

    const auto hover = [this](Vec2 point) {
        const int item = itemAt(point);
        if (hovered_ != item) {
            hovered_ = item;
            if (hovered_ >= 0) audio::AudioManager::instance().playSfx("hover", 0.7f, 80);
            updateMenuColors();
        }
    };
    input_.bind(*menu, {
        .press = [this](Vec2 point) {
            hovered_ = pressed_ = itemAt(point);
            updateMenuColors();
            return pressed_ >= 0;
        },
        .move = [this](Vec2 point) {
            if (input_.dragged() || itemAt(point) != pressed_) input_.cancel();
        },
        .release = [this](Vec2) {
            const int selected = pressed_;
            hovered_ = -1;
            clearPointerState();
            audio::AudioManager::instance().playSfx("confirm");
            if (selected == 0) {
                if (auto* next = ModeSelectScene::create(sessions_)) Director::getInstance()->replaceScene(next);
            } else {
                openPage(selected == 1 ? addAudioSettings : addCredits);
            }
        },
        .cancel = [this] { clearPointerState(); },
        .hover = hover,
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [this](EventCustom*) { layout(); }), this);

    return true;
}

void MainMenuScene::onEnter() {
    Scene::onEnter();
    audio::AudioManager::instance().playSceneBgm(audio::BgmScene::MainMenu);
    input_.cancel();
    layout();
    if (entranceTime_ == 0.f) {
        decor_->beginEntrance();
        scheduleUpdate();
    }
}

void MainMenuScene::update(float dt) {
    entranceTime_ += dt;
    placeEntranceItems();
    if (entranceTime_ >= itemDelay(items_.size() - 1) + menuSlideDuration) {
        unscheduleUpdate();
    }
}

void MainMenuScene::layout() {
    const float uiScale = platform::layout(*root_, *background_);
    const auto canvas = background_->getContentSize();
    decor_->layout(canvas, uiScale, std::max(canvas.width / designWidth, canvas.height / designHeight));
    // Start the entrance beyond the full backdrop, even with wide safe-area margins.
    const auto topRight = background_->convertToWorldSpace({canvas.width, canvas.height});
    entranceMargin_ = root_->convertToNodeSpace(topRight) - cocos2d::Vec2{designWidth, designHeight};
    placeEntranceItems();
}

void MainMenuScene::placeEntranceItems() {
    const float titleTravel = entranceMargin_.y + titleTopInset + title_->getContentSize().height * assetScale + 2.0f;
    const float titleOffset = titleTravel * distanceRemaining(entranceTime_, titleSlideDuration);
    title_->setPositionY(designHeight + titleOffset - titleTopInset);

    for (std::size_t i = 0; i < items_.size(); ++i) {
        auto* item = items_[i];
        const float travel = entranceMargin_.x + menuRightInset + item->getContentSize().width * assetScale + 2.0f;
        item->setPositionX(travel * distanceRemaining(entranceTime_ - itemDelay(i), menuSlideDuration));
    }
}

int MainMenuScene::itemAt(cocos2d::Vec2 position) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (entranceTime_ < itemDelay(i) + menuSlideDuration) {
            continue;
        }
        auto hit = items_[i]->getBoundingBox();
        hit.origin -= cocos2d::Vec2{12.0f, 10.0f};
        hit.size.width += 24.0f;
        hit.size.height += 20.0f;
        if (hit.containsPoint(position)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void MainMenuScene::clearPointerState() {
    hovered_ = pressed_ = -1;
    updateMenuColors();
}

void MainMenuScene::updateMenuColors() {
    using cocos2d::Color3B;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const auto index = static_cast<int>(i);
        const auto color = index == hovered_ && index == pressed_ ? Color3B{195, 185, 255}
                         : index == hovered_ ? Color3B{242, 242, 242}
                         : Color3B{158, 158, 158};
        items_[i]->setColor(color);
    }
}

} // namespace spire
