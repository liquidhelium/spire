#pragma once

#include "math/Vec2.h"

#include <initializer_list>
#include <functional>

namespace cocos2d { class Node; class Menu; class MenuItem; }

namespace spire {

// A menu gesture can activate only the item it began on, and only if it stayed a tap.
cocos2d::Menu* tapMenu(std::initializer_list<cocos2d::MenuItem*> items = {});

// One binding belongs to one scene-graph node. All positions are local to that node.
class PointerInput {
public:
    struct Handlers {
        std::function<bool(cocos2d::Vec2)> press;
        std::function<void(cocos2d::Vec2)> move;
        std::function<void(cocos2d::Vec2)> release;
        std::function<void()> cancel;
        std::function<void(cocos2d::Vec2)> hover;
        std::function<void(cocos2d::Vec2, float)> scroll;
    };

    void bind(cocos2d::Node&, Handlers);
    void cancel();
    [[nodiscard]] bool dragged() const { return dragged_; }
    [[nodiscard]] cocos2d::Vec2 start() const { return start_; }

private:
    Handlers handlers_;
    int active_ = -1;
    cocos2d::Vec2 start_;
    bool dragged_ = false;
};

} // namespace spire
