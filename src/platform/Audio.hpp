#pragma once

#include <string>

namespace spire::platform::audio {
bool playEffect(const std::string& file, float gain);
void stopEffects();
void playMusic(const std::string& file, float gain);
bool playingMusic();
void stopMusic();
void setMusicGain(float gain);
void suspend();
void resume();
} // namespace spire::platform::audio
