#include "scenes/MainMenuScene.hpp"

#include "platform/Viewport.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/MainMenuDecorations.hpp"
#include "scenes/ModeSelectScene.hpp"

#include "2d/CCLayer.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"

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
        .move = hover,
        .release = [this](Vec2) {
            const bool confirmed = hovered_ == pressed_;
            if (confirmed) clicked_ = pressed_;
            clearPointerState();
            if (!confirmed) return;
            audio::AudioManager::instance().playSfx("confirm");
            if (clicked_ == 0) {
                if (auto* next = ModeSelectScene::create(sessions_)) Director::getInstance()->replaceScene(next);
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
    entranceTime_ = 0.0f;
    decor_->beginEntrance();
    input_.cancel();
    // The viewport can change before scene-graph listeners become active.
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
                         : index == clicked_ ? Color3B{144, 255, 0}
                         : index == hovered_ ? Color3B{242, 242, 242}
                         : Color3B{158, 158, 158};
        items_[i]->setColor(color);
    }
}

} // namespace spire
