#include "spire/platform/DesktopView.hpp"

#include "platform/desktop/CCGLViewImpl-desktop.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include <utility>

namespace spire::platform {

class DesktopView final : public IDesktopView {
public:
    explicit DesktopView(cocos2d::GLViewImpl* view):view_(view){}
    ViewSize size()const override {int w=0,h=0;glfwGetWindowSize(view_->getWindow(),&w,&h);return{w,h};}
    void setResizeHandler(std::function<void(ViewSize)> handler)override{
        resize_ = std::move(handler);
        glfwSetWindowUserPointer(view_->getWindow(),this);
        glfwSetWindowSizeCallback(view_->getWindow(),[](GLFWwindow* window,int w,int h){if(auto* self=static_cast<DesktopView*>(glfwGetWindowUserPointer(window));self&&self->resize_)self->resize_({w,h});});
    }
    void setCursorLeaveHandler(std::function<void()> handler)override{
        leave_ = std::move(handler);
        glfwSetCursorEnterCallback(view_->getWindow(),[](GLFWwindow* window,int entered){if(auto* self=static_cast<DesktopView*>(glfwGetWindowUserPointer(window));self&&!entered&&self->leave_)self->leave_();});
    }
    void close()override {glfwSetWindowShouldClose(view_->getWindow(),GLFW_TRUE);}
private:
    cocos2d::GLViewImpl* view_;
    std::function<void(ViewSize)> resize_;
    std::function<void()> leave_;
};

std::unique_ptr<IDesktopView> createDesktopView(cocos2d::GLViewImpl* view){return std::make_unique<DesktopView>(view);}
} // namespace spire::platform
