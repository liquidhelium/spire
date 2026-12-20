#include "platform/Viewport.hpp"

#include "platform/desktop/CCGLViewImpl-desktop.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include <Windows.h>

namespace spire::platform {

bool initializeView() {
    auto attrs = cocos2d::GLView::getGLContextAttrs();
    attrs.multisamplingCount = 4;
    cocos2d::GLView::setGLContextAttrs(attrs);
    auto* view = cocos2d::GLViewImpl::createWithRect("Spire", {0, 0, 1152, 819}, 1.f, true);
    if (!view) return false;
    glEnable(GL_MULTISAMPLE);
    cocos2d::Director::getInstance()->setOpenGLView(view);
    auto* window = view->getWindow();
    auto resize = [](GLFWwindow*, int w, int h) { resizeView(static_cast<float>(w), static_cast<float>(h)); };
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    resize(window, width, height);
    glfwSetWindowSizeCallback(window, resize);
    glfwSetCursorEnterCallback(window, [](GLFWwindow*, int entered) {
        if (!entered) cocos2d::Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(inputCancelled);
    });
    return true;
}

const char* fontName(bool monospace) { return monospace ? "Consolas" : "Microsoft YaHei"; }
bool touchFirst() { return false; }

bool prefersReducedMotion() {
    static const bool reduced = [] {
        BOOL animate = TRUE;
        return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
    }();
    return reduced;
}
} // namespace spire::platform
