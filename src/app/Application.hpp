#pragma once

#include "platform/CCApplication.h"

#include "spire/platform/DesktopView.hpp"

namespace spire {

class Application final : public cocos2d::Application {
public:
    bool applicationDidFinishLaunching() override;
    void applicationDidEnterBackground() override;
    void applicationWillEnterForeground() override;
private:
    std::unique_ptr<platform::IDesktopView> view_;
};
}
