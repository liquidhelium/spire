#include "app/Application.hpp"

#include "scenes/MainMenuScene.hpp"
#include "spire/net/LanRoomController.hpp"
#include "spire/net/Transport.hpp"
#include "spire/session/LocalGameSession.hpp"

#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <memory>
#include <utility>

namespace spire {
namespace {

void syncViewSize(cocos2d::GLView* view, int width, int height) {
    if (!view || width <= 0 || height <= 0) return;
    const float w=static_cast<float>(width), h=static_cast<float>(height);
    view->cocos2d::GLView::setFrameSize(w,h);
    view->setDesignResolutionSize(w,h,ResolutionPolicy::SHOW_ALL);
}

} // namespace

bool Application::applicationDidFinishLaunching() {
    auto* director=cocos2d::Director::getInstance();
    auto contextAttrs=cocos2d::GLView::getGLContextAttrs();
    contextAttrs.multisamplingCount=4;
    cocos2d::GLView::setGLContextAttrs(contextAttrs);
    auto* view=cocos2d::GLViewImpl::createWithRect("Spire",{0,0,1152,819},1.0f,true);
    if(!view) return false;
    glEnable(GL_MULTISAMPLE);
    director->setOpenGLView(view);
    director->setProjection(cocos2d::Director::Projection::_2D);
    view_=platform::createDesktopView(view);
    const auto size=view_->size();
    syncViewSize(view,size.width,size.height);
    view_->setResizeHandler([director](platform::ViewSize size){
        syncViewSize(director->getOpenGLView(),size.width,size.height);
        director->getEventDispatcher()->dispatchCustomEvent(cocos2d::GLViewImpl::EVENT_WINDOW_RESIZED);
    });
    view_->setCursorLeaveHandler([director]{director->getEventDispatcher()->dispatchCustomEvent(MainMenuScene::cursorLeftWindow);});
    director->setAnimationInterval(1.0f/60.0f);
    net::setDefaultLanControllerFactory([] {
        return std::make_shared<net::LanRoomController>(net::createTcpTransport);
    });
    session::SessionFactory sessions=[] { return std::make_shared<session::LocalGameSession>(); };
    if(auto* scene=MainMenuScene::create(std::move(sessions))) director->runWithScene(scene);
    return true;
}

void Application::applicationDidEnterBackground(){cocos2d::Director::getInstance()->stopAnimation();}
void Application::applicationWillEnterForeground(){cocos2d::Director::getInstance()->startAnimation();}
} // namespace spire
