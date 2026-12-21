#pragma once

#include <string>

namespace spire::platform::audio {
bool playEffect(const std::string& file, float gain);
void stopEffects();
bool playMusic(const std::string& file, float gain);
// A suspended track is still active and can resume at its current position.
bool playingMusic();
void stopMusic();
void setMusicGain(float gain);
void suspend();
void resume();
} // namespace spire::platform::audio
