#pragma once

namespace cocos2d { class Node; }

namespace spire {
// The caller owns navigation; both menus adjust the same live mixer.
void addAudioSettings(cocos2d::Node& page);
} // namespace spire
