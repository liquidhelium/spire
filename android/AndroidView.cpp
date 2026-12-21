#include "app/Application.hpp"
#include "platform/Viewport.hpp"

#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "platform/CCGLView.h"
#include "platform/android/jni/JniHelper.h"
#include "renderer/CCTextureCache.h"
#include <jni.h>

namespace {
constexpr char activity[] = "org/spire/game/SpireActivity";

class AndroidApplication final : public spire::Application {
    void applicationScreenSizeChanged(int width, int height) override {
        spire::platform::resizeView(static_cast<float>(width), static_cast<float>(height));
    }
};

// GL thread only. Android may deliver the initial insets before nativeInit.
struct Display {
    int left, bottom, right, top;
    bool reducedMotion;
    void apply() const { spire::platform::setInsets(left, bottom, right, top); }
} display{};
bool started = false;
} // namespace

void cocos_android_app_init(JNIEnv*) {
    static AndroidApplication app;
}

extern "C" JNIEXPORT void JNICALL Java_org_spire_game_SpireActivity_displayChanged(
    JNIEnv*, jclass, jint left, jint bottom, jint right, jint top, jboolean reducedMotion) {
    display = {left, bottom, right, top, reducedMotion == JNI_TRUE};
    if (started) display.apply();
}

extern "C" JNIEXPORT void JNICALL Java_org_spire_game_SpireActivity_trimTextures(JNIEnv*, jclass) {
    if (started) cocos2d::Director::getInstance()->getTextureCache()->removeUnusedTextures();
}

namespace spire::platform {
bool initializeView() {
    // Cocos' Android renderer owns the surface and creates GLView before Application::run.
    auto* director = cocos2d::Director::getInstance();
    const auto size = director->getOpenGLView()->getFrameSize();
    resizeView(size.width, size.height);
    display.apply();
    started = true;
    director->getEventDispatcher()->addCustomEventListener(cocos2d::Director::EVENT_AFTER_SET_NEXT_SCENE,
        [director](cocos2d::EventCustom*) { director->getTextureCache()->removeUnusedTextures(); });
    return true;
}

const char* fontName(FontRole role) {
    switch (role) {
    case FontRole::Display: return "fonts/SmileySans-Oblique.ttf";
    case FontRole::Code: return "fonts/ChakraPetch-SemiBold.ttf";
    case FontRole::Body: return "fonts/MiSans-Demibold.ttf";
    }
    return "fonts/MiSans-Demibold.ttf";
}
bool touchFirst() { return true; }
std::string clipboardText() {
    return cocos2d::JniHelper::callStaticStringMethod(activity, "readAddress");
}
bool setClipboardText(const std::string& text) {
    return cocos2d::JniHelper::callStaticBooleanMethod(activity, "copyAddress", text);
}
bool prefersReducedMotion() { return display.reducedMotion; }
} // namespace spire::platform
