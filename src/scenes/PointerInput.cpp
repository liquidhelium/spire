#include "scenes/PointerInput.hpp"

#include "platform/Viewport.hpp"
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
        constexpr float slop = 10.f;
        if (!dragged_ && point.distanceSquared(start_) > slop * slop) dragged_ = true;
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
