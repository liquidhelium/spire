#include "scenes/MainMenuScene.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/MainMenuDecorations.hpp"
#include "scenes/ModeSelectScene.hpp"

#include "2d/CCLayer.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventMouse.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>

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
    "main-menu/start.png", "main-menu/continue.png", "main-menu/settings.png", "main-menu/about.png",
};
constexpr float rowBottoms[] = {347.0f, 260.0f, 173.0f, 85.0f};
constexpr float titleSlideDuration = 0.56f;
constexpr float menuSlideDelay = 0.15f;
constexpr float menuStagger = 0.085f;
constexpr float menuSlideDuration = 0.46f;

float itemDelay(std::size_t index) {
    return menuSlideDelay + static_cast<float>(index) * menuStagger;
}

float distanceRemaining(float elapsed, float duration) {
    const float remaining = 1.0f - std::clamp(elapsed / duration, 0.0f, 1.0f);
    return remaining * remaining * remaining;
}

Vec2 cursorPosition(Event* event) {
    const auto* mouse = static_cast<EventMouse*>(event);
    // The desktop GL view already dispatches the cursor in bottom-left coordinates.
    return {mouse->getCursorX(), mouse->getCursorY()};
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
    menu_ = Node::create();
    if (!background_ || !decor_ || !title_ || !menu_) {
        return false;
    }

    title_->setAnchorPoint({0.0f, 1.0f});
    addChild(background_);
    addChild(decor_);
    addChild(title_);
    addChild(menu_);

    for (std::size_t i = 0; i < items_.size(); ++i) {
        auto* item = Sprite::create(itemTextures[i]);
        if (!item) {
            return false;
        }
        item->setAnchorPoint({1.0f, 0.0f});
        item->setPosition(0.0f, rowBottoms[i]);
        item->setScale(assetScale);
        menu_->addChild(item);
        items_[i] = item;
    }

    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](Event* event) {
        const int item = itemAt(cursorPosition(event));
        if (hovered_ != item) {
            hovered_ = item;
            if (hovered_ >= 0) audio::AudioManager::instance().playSfx("hover", 0.7f, 80);
            updateMenuColors();
        }
    };
    mouse->onMouseDown = [this](Event* event) {
        if (static_cast<EventMouse*>(event)->getMouseButton() == EventMouse::MouseButton::BUTTON_LEFT) {
            hovered_ = pressed_ = itemAt(cursorPosition(event));
            updateMenuColors();
        }
    };
    mouse->onMouseUp = [this](Event* event) {
        if (static_cast<EventMouse*>(event)->getMouseButton() == EventMouse::MouseButton::BUTTON_LEFT) {
            hovered_ = itemAt(cursorPosition(event));
            if (pressed_ >= 0 && pressed_ == hovered_) {
                clicked_ = pressed_;
                audio::AudioManager::instance().playSfx("confirm");
                if (clicked_ == 0) {
                    if (auto* next = ModeSelectScene::create(sessions_)) {
                        Director::getInstance()->replaceScene(next);
                        return;
                    }
                }
            }
            pressed_ = -1;
            updateMenuColors();
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }), this);
    for (const auto& name : {GLViewImpl::EVENT_WINDOW_UNFOCUSED, std::string(cursorLeftWindow)}) {
        _eventDispatcher->addEventListenerWithSceneGraphPriority(
            EventListenerCustom::create(name, [this](EventCustom*) { clearPointerState(); }), this);
    }

    return true;
}

void MainMenuScene::onEnter() {
    Scene::onEnter();
    audio::AudioManager::instance().playSceneBgm(audio::BgmScene::MainMenu);
    entranceTime_ = 0.0f;
    decor_->beginEntrance();
    // GLFW can resize the window before scene-graph listeners become active.
    layout();
    scheduleUpdate();
}

void MainMenuScene::update(float dt) {
    entranceTime_ += dt;
    placeEntranceItems();
    if (entranceTime_ >= itemDelay(items_.size() - 1) + menuSlideDuration) {
        unscheduleUpdate();
    }
}

void MainMenuScene::layout() {
    using namespace cocos2d;
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float widthScale = canvas.width / designWidth;
    const float heightScale = canvas.height / designHeight;
    const float uiScale = std::min(widthScale, heightScale);
    background_->setContentSize(canvas);
    // Cover the background; keep the title and menu anchored to the window.
    decor_->layout(canvas, uiScale, std::max(widthScale, heightScale));
    title_->setPositionX(titleLeftInset * uiScale);
    title_->setScale(assetScale * uiScale); // Logo and shadow share the same sprite.
    menu_->setPosition(canvas.width - menuRightInset * uiScale, 0.0f);
    menu_->setScale(uiScale);
    placeEntranceItems();
    clearPointerState();
}

void MainMenuScene::placeEntranceItems() {
    const float uiScale = menu_->getScale();
    const float titleTravel = titleTopInset + title_->getContentSize().height * assetScale + 2.0f;
    const float titleOffset = titleTravel * distanceRemaining(entranceTime_, titleSlideDuration);
    title_->setPositionY(background_->getContentSize().height + (titleOffset - titleTopInset) * uiScale);

    for (std::size_t i = 0; i < items_.size(); ++i) {
        auto* item = items_[i];
        const float travel = menuRightInset + item->getContentSize().width * assetScale + 2.0f;
        item->setPositionX(travel * distanceRemaining(entranceTime_ - itemDelay(i), menuSlideDuration));
    }
}

int MainMenuScene::itemAt(cocos2d::Vec2 position) const {
    const auto local = menu_->convertToNodeSpace(position);
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (entranceTime_ < itemDelay(i) + menuSlideDuration) {
            continue;
        }
        auto hit = items_[i]->getBoundingBox();
        hit.origin -= cocos2d::Vec2{12.0f, 10.0f};
        hit.size.width += 24.0f;
        hit.size.height += 20.0f;
        if (hit.containsPoint(local)) {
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
                         : index == clicked_ ? Color3B{144, 255, 0}
                         : index == hovered_ ? Color3B{242, 242, 242}
                         : Color3B{158, 158, 158};
        items_[i]->setColor(color);
    }
}

} // namespace spire
