#include "scenes/PointerInput.hpp"

#include "platform/Viewport.hpp"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCNode.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventListenerTouch.h"
#include "base/CCEventMouse.h"
#include "base/CCTouch.h"

#include <utility>

namespace spire {
using namespace cocos2d;
namespace {
bool exceedsTapSlop(Vec2 start, Vec2 point) {
    constexpr float slop = 10.f; // logical canvas units
    return point.distanceSquared(start) > slop * slop;
}

// Cocos Menu retargets a moving touch and activates the last highlighted item.
// Keep its hit testing and highlight handling, but never transfer a press.
class TapMenu final : public Menu {
public:
    CREATE_FUNC(TapMenu);

    bool init() override {
        if (!Menu::init()) return false;
        _eventDispatcher->addEventListenerWithSceneGraphPriority(
            EventListenerCustom::create(platform::inputCancelled, [this](EventCustom*) {
                if (_state == State::TRACKING_TOUCH) Menu::onTouchCancelled(nullptr, nullptr);
            }), this);
        return true;
    }

    bool onTouchBegan(Touch* touch, Event* event) override {
        if (!Menu::onTouchBegan(touch, event)) return false;
        active_ = touch->getID();
        start_ = convertToNodeSpace(touch->getLocation());
        return true;
    }

    void onTouchMoved(Touch* touch, Event* event) override {
        if (tracking(touch) && !stillTap(touch)) Menu::onTouchCancelled(touch, event);
    }

    void onTouchEnded(Touch* touch, Event* event) override {
        if (!tracking(touch)) return;
        // A fast swipe may deliver no intermediate move.
        if (stillTap(touch)) Menu::onTouchEnded(touch, event);
        else Menu::onTouchCancelled(touch, event);
    }

    void onTouchCancelled(Touch* touch, Event* event) override {
        if (tracking(touch)) Menu::onTouchCancelled(touch, event);
    }

private:
    bool tracking(Touch* touch) const {
        return _state == State::TRACKING_TOUCH && touch->getID() == active_;
    }

    bool stillTap(Touch* touch) {
        return isEnabled() && _selectedItem &&
               !exceedsTapSlop(start_, convertToNodeSpace(touch->getLocation())) &&
               getItemForTouch(touch, _selectedWithCamera) == _selectedItem;
    }

    int active_ = -1;
    Vec2 start_;
};
} // namespace

Menu* tapMenu(std::initializer_list<MenuItem*> items) {
    auto* menu = TapMenu::create();
    int z = 0;
    for (auto* item : items) menu->addChild(item, z++);
    return menu;
}

void PointerInput::bind(Node& node, Handlers handlers) {
    handlers_ = std::move(handlers);
    auto* dispatcher = node.getEventDispatcher();

    // Cocos also sends desktop left-button actions as touches. Only that stream
    // can capture a gesture; mouse events supply hover, wheel and right-click.
    auto* touch = EventListenerTouchOneByOne::create();
    touch->setSwallowTouches(true);
    touch->onTouchBegan = [this, &node](Touch* t, Event*) {
        if (active_ >= 0) return true; // Keep other fingers off controls behind the drag.
        if (!node.isVisible()) return false;
        const auto point = node.convertToNodeSpace(t->getLocation());
        if (!handlers_.press(point)) return false;
        active_ = t->getID();
        start_ = point;
        dragged_ = false;
        return true;
    };
    const auto update = [this, &node](Touch* t, bool ended) {
        if (active_ != t->getID()) return;
        if (!node.isVisible()) { cancel(); return; }
        const auto point = node.convertToNodeSpace(t->getLocation());
        if (!dragged_ && exceedsTapSlop(start_, point)) dragged_ = true;
        handlers_.move(point);
        if (ended && active_ == t->getID()) {
            active_ = -1;
            handlers_.release(point);
        }
    };
    touch->onTouchMoved = [update](Touch* t, Event*) { update(t, false); };
    // A fast swipe can deliver its only displacement in the end event.
    touch->onTouchEnded = [update](Touch* t, Event*) { update(t, true); };
    touch->onTouchCancelled = [this](Touch* t, Event*) {
        if (active_ == t->getID()) cancel();
    };
    dispatcher->addEventListenerWithSceneGraphPriority(touch, &node);

    auto* mouse = EventListenerMouse::create();
    mouse->onMouseDown = [this](EventMouse* event) {
        if (event->getMouseButton() == EventMouse::MouseButton::BUTTON_RIGHT) cancel();
    };
    if (handlers_.hover) {
        mouse->onMouseMove = [this, &node](EventMouse* event) {
            if (active_ < 0 && node.isVisible() && event->getMouseButton() == EventMouse::MouseButton::BUTTON_UNSET)
                handlers_.hover(node.convertToNodeSpace({event->getCursorX(), event->getCursorY()}));
        };
    }
    if (handlers_.scroll) {
        mouse->onMouseScroll = [this, &node](EventMouse* event) {
            if (active_ < 0 && node.isVisible())
                handlers_.scroll(node.convertToNodeSpace({event->getCursorX(), event->getCursorY()}), event->getScrollY());
        };
    }
    dispatcher->addEventListenerWithSceneGraphPriority(mouse, &node);

    dispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::inputCancelled, [this](EventCustom*) { cancel(); }), &node);
}

void PointerInput::cancel() {
    active_ = -1;
    dragged_ = false;
    if (handlers_.cancel) handlers_.cancel();
}

} // namespace spire
