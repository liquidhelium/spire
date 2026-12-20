#include "platform/Viewport.hpp"

#include "2d/CCNode.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/CCGLView.h"
#include <algorithm>

namespace spire::platform {
namespace {
struct Insets { float left, bottom, right, top; } insets{};

void notifyResize() {
    auto* events = cocos2d::Director::getInstance()->getEventDispatcher();
    events->dispatchCustomEvent(inputCancelled);
    events->dispatchCustomEvent(viewportChanged);
}
} // namespace

void resizeView(float width, float height) {
    auto* view = cocos2d::Director::getInstance()->getOpenGLView();
    if (!view || width <= 0 || height <= 0) return;
    // Use framebuffer coordinates for input and rendering; scale the logical root only once.
    view->cocos2d::GLView::setFrameSize(width, height);
    view->setDesignResolutionSize(width, height, ResolutionPolicy::SHOW_ALL);
    notifyResize();
}

void setInsets(float left, float bottom, float right, float top) {
    if (insets.left == left && insets.bottom == bottom && insets.right == right && insets.top == top) return;
    insets = {left, bottom, right, top};
    notifyResize();
}

float layout(cocos2d::Node& root, cocos2d::Node& background) {
    const auto frame = cocos2d::Director::getInstance()->getOpenGLView()->getFrameSize();
    const auto size = root.getContentSize();
    const float width = std::max(1.f, frame.width - insets.left - insets.right);
    const float height = std::max(1.f, frame.height - insets.top - insets.bottom);
    const float scale = std::min(width / size.width, height / size.height);
    background.setContentSize(frame);
    root.setScale(scale);
    root.setPosition(insets.left + width * .5f, insets.bottom + height * .5f);
    return scale;
}
} // namespace spire::platform
