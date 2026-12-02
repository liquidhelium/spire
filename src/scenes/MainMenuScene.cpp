#include "scenes/MainMenuScene.hpp"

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

Vec2 cursorPosition(Event* event) {
    const auto* mouse = static_cast<EventMouse*>(event);
    // The desktop GL view already dispatches the cursor in bottom-left coordinates.
    return {mouse->getCursorX(), mouse->getCursorY()};
}

} // namespace

bool MainMenuScene::init() {
    using namespace cocos2d;
    if (!Scene::init()) {
        return false;
    }

    background_ = LayerGradient::create({0, 0, 0, 255}, {61, 1, 70, 255});
    decor_ = Sprite::create("main-menu/decor.png");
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
                clicked_ = pressed_; // Visual acknowledgment only; no menu actions yet.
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
    // GLFW can resize the window before scene-graph listeners become active.
    layout();
}

void MainMenuScene::layout() {
    using namespace cocos2d;
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float widthScale = canvas.width / designWidth;
    const float heightScale = canvas.height / designHeight;
    const float uiScale = std::min(widthScale, heightScale);
    background_->setContentSize(canvas);
    decor_->setPosition(canvas.width * 0.5f, canvas.height * 0.5f);
    // Crop only decorative artwork; keep the title and menu anchored to the window.
    decor_->setScale(assetScale * std::max(widthScale, heightScale));
    title_->setPosition(titleLeftInset * uiScale, canvas.height - titleTopInset * uiScale);
    title_->setScale(assetScale * uiScale); // Logo and shadow share the same sprite.
    menu_->setPosition(canvas.width - menuRightInset * uiScale, 0.0f);
    menu_->setScale(uiScale);
    clearPointerState();
}

int MainMenuScene::itemAt(cocos2d::Vec2 position) const {
    const auto local = menu_->convertToNodeSpace(position);
    for (std::size_t i = 0; i < items_.size(); ++i) {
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
