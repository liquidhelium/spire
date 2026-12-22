#include "platform/Viewport.hpp"

#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/CCGLView.h"
#include "renderer/CCTextureCache.h"

#import <UIKit/UIKit.h>

namespace {
struct Insets {
    float left = 0.0f;
    float bottom = 0.0f;
    float right = 0.0f;
    float top = 0.0f;
};

bool started = false;
float lastWidth = 0.0f;
float lastHeight = 0.0f;
Insets cachedInsets{};
} // namespace

namespace spire::platform::ios {
void updateMetrics(float width, float height, float left, float bottom, float right, float top) {
    cachedInsets = {left, bottom, right, top};
    if (!started) {
        return;
    }

    if (width > 0.0f && height > 0.0f && (width != lastWidth || height != lastHeight)) {
        lastWidth = width;
        lastHeight = height;
        spire::platform::resizeView(width, height);
    }
    spire::platform::setInsets(cachedInsets.left, cachedInsets.bottom, cachedInsets.right, cachedInsets.top);
}
} // namespace spire::platform::ios

namespace spire::platform {
bool initializeView() {
    auto *director = cocos2d::Director::getInstance();
    const auto size = director->getOpenGLView()->getFrameSize();
    lastWidth = size.width;
    lastHeight = size.height;
    resizeView(size.width, size.height);
    setInsets(cachedInsets.left, cachedInsets.bottom, cachedInsets.right, cachedInsets.top);
    started = true;
    director->getEventDispatcher()->addCustomEventListener(
        cocos2d::Director::EVENT_AFTER_SET_NEXT_SCENE,
        [director](cocos2d::EventCustom *) {
            director->getTextureCache()->removeUnusedTextures();
        });
    return true;
}

const char *fontName(FontRole role) {
    switch (role) {
    case FontRole::Display: return "SmileySans-Oblique";
    case FontRole::Code: return "ChakraPetch-SemiBold";
    case FontRole::Body: return "MiSans-Demibold";
    }
    return "MiSans-Demibold";
}

bool touchFirst() { return true; }

bool prefersReducedMotion() {
    return UIAccessibilityIsReduceMotionEnabled() == YES;
}

std::string clipboardText() {
    NSString *text = [UIPasteboard generalPasteboard].string;
    if (!text) {
        return {};
    }
    const char *utf8 = text.UTF8String;
    if (!utf8) {
        return {};
    }
    std::string result(utf8);
    if (result.size() > 64) {
        return {};
    }
    return result;
}

bool setClipboardText(const std::string &text) {
    NSString *nsText = [[NSString alloc] initWithBytes:text.data()
                                                length:text.size()
                                              encoding:NSUTF8StringEncoding];
    if (!nsText) {
        return false;
    }
    [UIPasteboard generalPasteboard].string = nsText;
    return true;
}
} // namespace spire::platform
