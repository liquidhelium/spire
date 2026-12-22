#import "AppController.h"
#import "RootViewController.h"

#include "app/Application.hpp"
#include "platform/Viewport.hpp"

#include "base/CCDirector.h"
#include "platform/ios/CCGLViewImpl-ios.h"
#include "renderer/CCTextureCache.h"

namespace {
class IosApplication final : public spire::Application {
    void applicationScreenSizeChanged(int width, int height) override {
        spire::platform::resizeView(static_cast<float>(width), static_cast<float>(height));
    }
};

IosApplication s_sharedApplication;
} // namespace

@implementation AppController

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    (void)launchOptions;

    cocos2d::Application *app = cocos2d::Application::getInstance();
    app->initGLContextAttrs();
    cocos2d::GLViewImpl::convertAttrs();

    application.idleTimerDisabled = YES;

    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.viewController = [[RootViewController alloc] init];
    self.window.rootViewController = self.viewController;
    [self.window makeKeyAndVisible];
    [self.viewController syncViewportAndSafeArea];

    [[NSUserDefaults standardUserDefaults] setBool:NO forKey:@"NSAllowsDefaultLineBreakStrategy"];

    cocos2d::GLView *glview = cocos2d::GLViewImpl::createWithEAGLView((__bridge void *)self.viewController.view);
    cocos2d::Director::getInstance()->setOpenGLView(glview);

    app->run();
    return YES;
}

- (void)applicationDidEnterBackground:(UIApplication *)application {
    (void)application;
    cocos2d::Application::getInstance()->applicationDidEnterBackground();
}

- (void)applicationWillEnterForeground:(UIApplication *)application {
    (void)application;
    cocos2d::Application::getInstance()->applicationWillEnterForeground();
}

- (void)applicationDidReceiveMemoryWarning:(UIApplication *)application {
    (void)application;
    if (auto *director = cocos2d::Director::getInstance()) {
        director->getTextureCache()->removeUnusedTextures();
    }
}

@end
