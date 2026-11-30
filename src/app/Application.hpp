#pragma once

#include "platform/CCApplication.h"

namespace spire {

class Application final : public cocos2d::Application {
public:
    bool applicationDidFinishLaunching() override;
    void applicationDidEnterBackground() override;
    void applicationWillEnterForeground() override;
};

} // namespace spire
