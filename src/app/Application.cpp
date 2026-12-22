#include "app/Application.hpp"

#include "scenes/MainMenuScene.hpp"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#ifndef SPIRE_ENABLE_LAN
#define SPIRE_ENABLE_LAN 1
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
#define SPIRE_MOBILE_PLATFORM 1
#else
#define SPIRE_MOBILE_PLATFORM 0
#endif
#if SPIRE_ENABLE_LAN
#include "spire/net/LanRoomController.hpp"
#include "spire/net/Transport.hpp"
#endif
#include "spire/session/LocalGameSession.hpp"

#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/Audio.hpp"
#include "platform/Viewport.hpp"

#include <memory>
#include <utility>

namespace spire {
bool Application::applicationDidFinishLaunching() {
    auto* director=cocos2d::Director::getInstance();
    if (!platform::initializeView()) return false;
    director->setProjection(cocos2d::Director::Projection::_2D);
    director->setAnimationInterval(1.0f/60.0f);
#if SPIRE_ENABLE_LAN
    net::setDefaultLanControllerFactory([] {
        return std::make_shared<net::LanRoomController>(net::createTcpTransport);
    });
#endif
    session::SessionFactory sessions=[] { return std::make_shared<session::LocalGameSession>(); };
    if(auto* scene=MainMenuScene::create(std::move(sessions))) director->runWithScene(scene);
    return true;
}

void Application::applicationDidEnterBackground() {
    auto* director = cocos2d::Director::getInstance();
    director->getEventDispatcher()->dispatchCustomEvent(platform::inputCancelled);
    platform::audio::suspend();
#if SPIRE_ENABLE_LAN && !SPIRE_MOBILE_PLATFORM
    if (net::activeLanRoomCount() != 0) {
        platform::backgroundPolling = true;
        return;
    }
#endif
    director->stopAnimation();
}

void Application::applicationWillEnterForeground() {
    auto* director = cocos2d::Director::getInstance();
    director->startAnimation();
#if SPIRE_ENABLE_LAN && !SPIRE_MOBILE_PLATFORM
    platform::backgroundPolling = false;
#endif
    // A LAN scene can change while minimized. Select its track before resuming audio.
    director->getEventDispatcher()->dispatchCustomEvent(platform::foregroundRestored);
    platform::audio::resume();
}
} // namespace spire
