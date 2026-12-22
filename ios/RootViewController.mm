#import "RootViewController.h"

#import "platform/ios/CCEAGLView-ios.h"
#include "base/CCDirector.h"
#include "platform/ios/CCGLViewImpl-ios.h"
#include "renderer/CCTextureCache.h"

namespace spire::platform::ios {
void updateMetrics(float width, float height, float left, float bottom, float right, float top);
} // namespace spire::platform::ios

@implementation RootViewController

- (void)loadView {
    CCEAGLView *eaglView = [CCEAGLView viewWithFrame:[UIScreen mainScreen].bounds
                                         pixelFormat:(__bridge NSString *)cocos2d::GLViewImpl::_pixelFormat
                                         depthFormat:cocos2d::GLViewImpl::_depthFormat
                                  preserveBackbuffer:NO
                                          sharegroup:nil
                                       multiSampling:(cocos2d::GLViewImpl::_multisamplingCount > 0)
                                     numberOfSamples:static_cast<unsigned int>(cocos2d::GLViewImpl::_multisamplingCount)];
    [eaglView setMultipleTouchEnabled:NO];
    self.view = eaglView;
}

- (void)syncViewportAndSafeArea {
    if (![self isViewLoaded] || ![self.view isKindOfClass:[CCEAGLView class]]) {
        return;
    }

    CCEAGLView *eaglView = (CCEAGLView *)self.view;
    const float width = static_cast<float>([eaglView getWidth]);
    const float height = static_cast<float>([eaglView getHeight]);
    const CGFloat scale = self.view.contentScaleFactor > 0.0 ? self.view.contentScaleFactor : [UIScreen mainScreen].scale;
    const UIEdgeInsets insets = self.view.safeAreaInsets;

    spire::platform::ios::updateMetrics(
        width,
        height,
        static_cast<float>(insets.left * scale),
        static_cast<float>(insets.bottom * scale),
        static_cast<float>(insets.right * scale),
        static_cast<float>(insets.top * scale));
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    [self syncViewportAndSafeArea];
}

- (void)viewSafeAreaInsetsDidChange {
    [super viewSafeAreaInsetsDidChange];
    [self syncViewportAndSafeArea];
}

- (void)viewWillTransitionToSize:(CGSize)size withTransitionCoordinator:(id<UIViewControllerTransitionCoordinator>)coordinator {
    [super viewWillTransitionToSize:size withTransitionCoordinator:coordinator];
    __weak RootViewController *weakSelf = self;
    [coordinator animateAlongsideTransition:nil completion:^(id<UIViewControllerTransitionCoordinatorContext> context) {
        (void)context;
        [weakSelf syncViewportAndSafeArea];
    }];
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskLandscape;
}

- (BOOL)shouldAutorotate {
    return YES;
}

- (BOOL)prefersStatusBarHidden {
    return YES;
}

- (BOOL)prefersHomeIndicatorAutoHidden {
    return YES;
}

- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures {
    return UIRectEdgeAll;
}

- (void)didReceiveMemoryWarning {
    [super didReceiveMemoryWarning];
    if (auto *director = cocos2d::Director::getInstance()) {
        director->getTextureCache()->removeUnusedTextures();
    }
}

@end
