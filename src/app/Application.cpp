#include "app/Application.hpp"

#include "scenes/DemoScene.hpp"

#include "base/CCDirector.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

namespace spire {

bool Application::applicationDidFinishLaunching() {
    auto* director = cocos2d::Director::getInstance();
    auto* view = cocos2d::GLViewImpl::createWithRect(
        "Spire | Card Demo", {0, 0, 960, 540}, 1.0f, true);
    if (!view) {
        return false;
    }

    director->setOpenGLView(view);
    view->setDesignResolutionSize(960, 540, ResolutionPolicy::SHOW_ALL);
    director->setAnimationInterval(1.0f / 60.0f);

    auto* scene = DemoScene::create();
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
