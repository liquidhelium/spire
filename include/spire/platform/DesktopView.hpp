#pragma once

#include <functional>
#include <memory>

namespace cocos2d { class GLViewImpl; }

namespace spire::platform {

struct ViewSize { int width=0; int height=0; };

class IDesktopView {
public:
    virtual ~IDesktopView()=default;
    [[nodiscard]] virtual ViewSize size() const = 0;
    virtual void setResizeHandler(std::function<void(ViewSize)>) = 0;
    virtual void setCursorLeaveHandler(std::function<void()>) = 0;
    virtual void close() = 0;
};

std::unique_ptr<IDesktopView> createDesktopView(cocos2d::GLViewImpl* view);
} // namespace spire::platform
