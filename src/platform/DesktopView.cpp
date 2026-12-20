#include "platform/Viewport.hpp"

#include "platform/desktop/CCGLViewImpl-desktop.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include <Windows.h>

namespace spire::platform {
namespace {
GLFWwindow* mainWindow() {
    auto* view = static_cast<cocos2d::GLViewImpl*>(cocos2d::Director::getInstance()->getOpenGLView());
    return view ? view->getWindow() : nullptr;
}
} // namespace

std::string clipboardText() {
    auto* window = mainWindow();
    const char* text = window ? glfwGetClipboardString(window) : nullptr;
    return text ? text : "";
}

bool setClipboardText(const std::string& text) {
    auto* window = mainWindow();
    if (!window || text.empty()) return false;
    glfwSetClipboardString(window, text.c_str());
    // GLFW's setter has no return value. Verify before reporting success.
    return clipboardText() == text;
}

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
