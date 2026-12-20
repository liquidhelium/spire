#pragma once

namespace cocos2d { class Node; }

namespace spire::platform {
inline constexpr char viewportChanged[] = "spire.viewport.changed";
inline constexpr char inputCancelled[] = "spire.input.cancelled";

// Each platform provides these without exposing window or JNI types to scenes.
bool initializeView();
const char* fontName(bool monospace = false);
bool touchFirst();
bool prefersReducedMotion();

void resizeView(float width, float height);
void setInsets(float left, float bottom, float right, float top);
float layout(cocos2d::Node& root, cocos2d::Node& background);
} // namespace spire::platform
