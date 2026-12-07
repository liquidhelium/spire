#include "app/Application.hpp"

#include "scenes/MainMenuScene.hpp"

#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

namespace spire {
namespace {

void syncViewSize(cocos2d::GLView* view, int width, int height) {
    if (!view || width <= 0 || height <= 0) {
        return;
    }
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    // GLViewImpl::setFrameSize would resize the native window again.
    view->cocos2d::GLView::setFrameSize(w, h);
    view->setDesignResolutionSize(w, h, ResolutionPolicy::SHOW_ALL);
}

} // namespace

bool Application::applicationDidFinishLaunching() {
    auto* director = cocos2d::Director::getInstance();
    auto* view = cocos2d::GLViewImpl::createWithRect(
        "Spire", {0, 0, 1152, 819}, 1.0f, true);
    if (!view) {
        return false;
    }

    director->setOpenGLView(view);
    director->setProjection(cocos2d::Director::Projection::_2D);
    int initialWidth = 0;
    int initialHeight = 0;
    glfwGetWindowSize(view->getWindow(), &initialWidth, &initialHeight);
    if (initialWidth <= 0 || initialHeight <= 0) {
        const auto frameSize = view->getFrameSize();
        initialWidth = static_cast<int>(frameSize.width);
        initialHeight = static_cast<int>(frameSize.height);
    }
    // Populate GLView::_viewPortRect before the first window resize so desktop
    // EventMouse converts cursor Y into valid bottom-left coordinates on launch.
    syncViewSize(view, initialWidth, initialHeight);
    glfwSetWindowSizeCallback(view->getWindow(), [](GLFWwindow*, int width, int height) {
        if (width <= 0 || height <= 0) {
            return;
        }
        auto* director = cocos2d::Director::getInstance();
        syncViewSize(director->getOpenGLView(), width, height);
        director->getEventDispatcher()->dispatchCustomEvent(cocos2d::GLViewImpl::EVENT_WINDOW_RESIZED);
    });
    glfwSetCursorEnterCallback(view->getWindow(), [](GLFWwindow*, int entered) {
        if (!entered) {
            cocos2d::Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(MainMenuScene::cursorLeftWindow);
        }
    });
    director->setAnimationInterval(1.0f / 60.0f);

    auto* scene = MainMenuScene::create();
    if (!scene) {
        return false;
    }
    director->runWithScene(scene);
    return true;
}

void Application::applicationDidEnterBackground() {
    cocos2d::Director::getInstance()->stopAnimation();
}

void Application::applicationWillEnterForeground() {
    cocos2d::Director::getInstance()->startAnimation();
}

} // namespace spire
