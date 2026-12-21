#include "platform/Viewport.hpp"

#include "platform/desktop/CCGLViewImpl-desktop.h"
#include "platform/CCFileUtils.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include <Windows.h>
#include <string>

namespace spire::platform {
namespace {
struct DesktopFonts {
    bool initialized = false;
    bool displayLoaded = false;
    bool bodyLoaded = false;
    bool codeLoaded = false;
};

DesktopFonts& desktopFonts() {
    static DesktopFonts state;
    return state;
}

bool registerPrivateFont(const char* relativePath) {
    auto* fu = cocos2d::FileUtils::getInstance();
    if (!fu || !fu->isFileExist(relativePath)) return false;
    const std::string utf8 = fu->fullPathForFilename(relativePath);
    if (utf8.empty()) return false;
    const int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), wlen);
    return AddFontResourceExW(wide.c_str(), FR_PRIVATE, nullptr) > 0;
}

void ensureFontsRegistered() {
    auto& state = desktopFonts();
    if (state.initialized) return;
    state.initialized = true;
    state.displayLoaded = registerPrivateFont("fonts/SmileySans-Oblique.ttf");
    state.bodyLoaded = registerPrivateFont("fonts/MiSans-Demibold.ttf");
    state.codeLoaded = registerPrivateFont("fonts/ChakraPetch-SemiBold.ttf");
}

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
    // GLFW sends synthetic button releases immediately after the focus callback.
    auto* events = cocos2d::Director::getInstance()->getEventDispatcher();
    const auto& unfocused = cocos2d::GLViewImpl::EVENT_WINDOW_UNFOCUSED;
    if (!events->hasEventListener(unfocused)) {
        events->addCustomEventListener(unfocused, [](cocos2d::EventCustom*) {
            cocos2d::Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(inputCancelled);
        });
    }
    ensureFontsRegistered();
    return true;
}

const char* fontName(FontRole role) {
    ensureFontsRegistered();
    const auto& state = desktopFonts();
    switch (role) {
    case FontRole::Display: return state.displayLoaded ? "Smiley Sans Oblique" : "Microsoft YaHei";
    case FontRole::Code: return state.codeLoaded ? "Chakra Petch SemiBold" : "Consolas";
    case FontRole::Body: return state.bodyLoaded ? "MiSans Demibold" : "Microsoft YaHei";
    }
    return "Microsoft YaHei";
}
bool touchFirst() { return false; }

bool prefersReducedMotion() {
    static const bool reduced = [] {
        BOOL animate = TRUE;
        return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
    }();
    return reduced;
}
} // namespace spire::platform
