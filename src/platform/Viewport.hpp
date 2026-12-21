#pragma once

#include <string>

namespace cocos2d { class Node; }

namespace spire::platform {
inline constexpr char viewportChanged[] = "spire.viewport.changed";
inline constexpr char inputCancelled[] = "spire.input.cancelled";
inline constexpr char foregroundRestored[] = "spire.foreground.restored";
inline bool backgroundPolling = false;

enum class FontRole {
    Body,
    Display,
    Code,
};

// Each platform provides these without exposing window or JNI types to scenes.
bool initializeView();
const char* fontName(FontRole role = FontRole::Body);
inline const char* fontName(bool monospace) { return fontName(monospace ? FontRole::Code : FontRole::Body); }
bool touchFirst();
bool prefersReducedMotion();
std::string clipboardText();
bool setClipboardText(const std::string& text);

void resizeView(float width, float height);
void setInsets(float left, float bottom, float right, float top);
float layout(cocos2d::Node& root, cocos2d::Node& background);
} // namespace spire::platform
