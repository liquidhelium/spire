#include "app/Application.hpp"

#include "scenes/MainMenuScene.hpp"
#include "spire/net/LanRoomController.hpp"
#include "spire/net/Transport.hpp"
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
    net::setDefaultLanControllerFactory([] {
        return std::make_shared<net::LanRoomController>(net::createTcpTransport);
    });
    session::SessionFactory sessions=[] { return std::make_shared<session::LocalGameSession>(); };
    if(auto* scene=MainMenuScene::create(std::move(sessions))) director->runWithScene(scene);
    return true;
}

void Application::applicationDidEnterBackground() {
    auto* director = cocos2d::Director::getInstance();
    director->getEventDispatcher()->dispatchCustomEvent(platform::inputCancelled);
    platform::audio::suspend();
    director->stopAnimation();
}

void Application::applicationWillEnterForeground() {
    cocos2d::Director::getInstance()->startAnimation();
    platform::audio::resume();
}
} // namespace spire
