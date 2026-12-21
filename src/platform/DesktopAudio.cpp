#include "platform/Audio.hpp"
#include "platform/CCFileUtils.h"
#include "AL/al.h"
#include "AL/alc.h"
#include "mpg123.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace spire::platform::audio {
namespace {
constexpr std::size_t kMaxSfxOverlap = 3;
constexpr std::size_t kVoicePoolSize = 28;
struct DecodedPcm {
    ALenum format = AL_FORMAT_MONO16;
    ALsizei sampleRate = 44100;
    std::vector<std::uint8_t> data;
};

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0])
         | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16)
         | (static_cast<std::uint32_t>(p[3]) << 24);
}

bool decodeWavBytes(const std::uint8_t* bytes, std::size_t size, DecodedPcm& out) {
    if (!bytes || size < 44) return false;
    if (std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "WAVE", 4) != 0) return false;

    std::uint16_t audioFormat = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    const std::uint8_t* pcmPtr = nullptr;
    std::size_t pcmBytes = 0;

    std::size_t offset = 12;
    while (offset + 8 <= size) {
        const std::uint8_t* hdr = bytes + offset;
        const std::uint32_t chunkSize = readU32(hdr + 4);
        offset += 8;
        if (offset + chunkSize > size) break;

        if (std::memcmp(hdr, "fmt ", 4) == 0 && chunkSize >= 16) {
            audioFormat = readU16(bytes + offset);
            channels = readU16(bytes + offset + 2);
            sampleRate = readU32(bytes + offset + 4);
            bitsPerSample = readU16(bytes + offset + 14);
        } else if (std::memcmp(hdr, "data", 4) == 0) {
            pcmPtr = bytes + offset;
            pcmBytes = chunkSize;
        }
        offset += chunkSize + (chunkSize & 1u);
    }

    if (!pcmPtr || pcmBytes == 0 || sampleRate == 0) return false;
    if (audioFormat == 1) {
        if (channels == 1 && bitsPerSample == 8) out.format = AL_FORMAT_MONO8;
        else if (channels == 1 && bitsPerSample == 16) out.format = AL_FORMAT_MONO16;
        else if (channels == 2 && bitsPerSample == 8) out.format = AL_FORMAT_STEREO8;
        else if (channels == 2 && bitsPerSample == 16) out.format = AL_FORMAT_STEREO16;
        else return false;
        out.sampleRate = static_cast<ALsizei>(sampleRate);
        out.data.assign(pcmPtr, pcmPtr + pcmBytes);
        return true;
    }
    // Support IEEE float 32-bit WAV by converting to 16-bit PCM.
    if (audioFormat == 3 && bitsPerSample == 32 && (channels == 1 || channels == 2)) {
        const std::size_t samples = pcmBytes / 4;
        out.format = channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
        out.sampleRate = static_cast<ALsizei>(sampleRate);
        out.data.resize(samples * 2);
        for (std::size_t i = 0; i < samples; ++i) {
            float sample = 0.0f;
            std::memcpy(&sample, pcmPtr + i * 4, 4);
            sample = std::clamp(sample, -1.0f, 1.0f);
            const auto i16 = static_cast<std::int16_t>(sample * 32767.0f);
            out.data[i * 2] = static_cast<std::uint8_t>(i16 & 0xff);
            out.data[i * 2 + 1] = static_cast<std::uint8_t>((i16 >> 8) & 0xff);
        }
        return true;
    }
    return false;
}

bool decodeMp3Bytes(const std::uint8_t* bytes, std::size_t size, DecodedPcm& out) {
    if (!bytes || size == 0) return false;
    static bool mpgInit = []() { return mpg123_init() == MPG123_OK; }();
    if (!mpgInit) return false;
    int err = 0;
    mpg123_handle* mh = mpg123_new(nullptr, &err);
    if (!mh) return false;
    mpg123_format_none(mh);
    for (long r : {44100L, 48000L, 32000L, 24000L, 22050L, 16000L, 12000L, 11025L, 8000L}) {
        mpg123_format(mh, r, MPG123_MONO | MPG123_STEREO, MPG123_ENC_SIGNED_16);
    }
    if (mpg123_open_feed(mh) != MPG123_OK) {
        mpg123_delete(mh);
        return false;
    }

    long rate = 0;
    int channels = 0, encoding = 0;
    bool gotFormat = false;
    std::array<std::uint8_t, 32768> chunk{};
    constexpr std::size_t kFeedStep = 65536;
    std::size_t offset = 0;
    bool failed = false;

    while (offset < size && !failed) {
        const std::size_t feedLen = std::min(kFeedStep, size - offset);
        if (mpg123_feed(mh, bytes + offset, feedLen) != MPG123_OK) {
            failed = true;
            break;
        }
        offset += feedLen;
        while (true) {
            std::size_t done = 0;
            const int r = mpg123_read(mh, chunk.data(), chunk.size(), &done);
            if (r == MPG123_NEW_FORMAT) {
                if (mpg123_getformat(mh, &rate, &channels, &encoding) == MPG123_OK && rate > 0) {
                    out.format = (channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
                    out.sampleRate = static_cast<ALsizei>(rate);
                    gotFormat = true;
                }
            }
            if (done > 0) {
                out.data.insert(out.data.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(done));
            }
            if (r == MPG123_NEED_MORE || r == MPG123_DONE) break;
            if (r != MPG123_OK && r != MPG123_NEW_FORMAT) {
                failed = true;
                break;
            }
        }
    }

    if (!gotFormat && !failed && mpg123_getformat(mh, &rate, &channels, &encoding) == MPG123_OK && rate > 0) {
        out.format = (channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
        out.sampleRate = static_cast<ALsizei>(rate);
        gotFormat = true;
    }
    mpg123_close(mh);
    mpg123_delete(mh);
    return !failed && gotFormat && !out.data.empty();
}

struct OpenAlBackend {
    ALCdevice* device = nullptr;
    ALCcontext* context = nullptr;
    ALuint bgmSource = 0;
    ALuint bgmBuffer = 0;
    std::string bgmFile;
    std::vector<ALuint> sfxSources;
    std::unordered_map<std::string, ALuint> buffers;

    bool init() {
        if (context) return true;
        device = alcOpenDevice(nullptr);
        if (!device) return false;
        context = alcCreateContext(device, nullptr);
        if (!context || !alcMakeContextCurrent(context)) {
            if (context) alcDestroyContext(context);
            context = nullptr;
            alcCloseDevice(device);
            device = nullptr;
            return false;
        }
        alGenSources(1, &bgmSource);
        sfxSources.resize(kVoicePoolSize, 0);
        alGenSources(static_cast<ALsizei>(sfxSources.size()), sfxSources.data());
        return true;
    }

    ALuint decodeToBuffer(const std::string& resourcePath) {
        auto* fu = cocos2d::FileUtils::getInstance();
        if (!fu->isFileExist(resourcePath)) return 0;

        // Always read via FileUtils::getDataFromFile so UTF-8 paths (e.g. non-ASCII folders on Windows) work reliably.
        const auto raw = fu->getDataFromFile(resourcePath);
        if (raw.isNull() || raw.getSize() <= 0) return 0;

        DecodedPcm pcm;
        const bool ok = resourcePath.ends_with(".mp3")
            ? decodeMp3Bytes(raw.getBytes(), static_cast<std::size_t>(raw.getSize()), pcm)
            : decodeWavBytes(raw.getBytes(), static_cast<std::size_t>(raw.getSize()), pcm);
        if (!ok || pcm.data.empty()) return 0;

        (void)alGetError();
        ALuint buf = 0;
        alGenBuffers(1, &buf);
        alBufferData(buf, pcm.format, pcm.data.data(), static_cast<ALsizei>(pcm.data.size()), pcm.sampleRate);
        if (alGetError() != AL_NO_ERROR) {
            alDeleteBuffers(1, &buf);
            return 0;
        }
        return buf;
    }

    ALuint loadEffectBuffer(const std::string& resourcePath) {
        if (!init()) return 0;
        if (const auto it = buffers.find(resourcePath); it != buffers.end()) return it->second;
        const ALuint buf = decodeToBuffer(resourcePath);
        if (!buf) return 0;
        buffers[resourcePath] = buf;
        return buf;
    }

    ALuint loadBgmBuffer(const std::string& resourcePath) {
        if (!init()) return 0;
        if (bgmBuffer && bgmFile == resourcePath) return bgmBuffer;
        if (bgmSource) {
            alSourceStop(bgmSource);
            alSourcei(bgmSource, AL_BUFFER, 0);
        }
        if (bgmBuffer) {
            alDeleteBuffers(1, &bgmBuffer);
            bgmBuffer = 0;
            bgmFile.clear();
        }
        const ALuint buf = decodeToBuffer(resourcePath);
        if (!buf) return 0;
        bgmBuffer = buf;
        bgmFile = resourcePath;
        return bgmBuffer;
    }

    ~OpenAlBackend() {
        if (!context) return;
        if (bgmSource) {
            alSourceStop(bgmSource);
            alSourcei(bgmSource, AL_BUFFER, 0);
            alDeleteSources(1, &bgmSource);
        }
        if (bgmBuffer) {
            alDeleteBuffers(1, &bgmBuffer);
        }
        for (ALuint s : sfxSources) {
            if (s) {
                alSourceStop(s);
                alSourcei(s, AL_BUFFER, 0);
            }
        }
        if (!sfxSources.empty()) {
            alDeleteSources(static_cast<ALsizei>(sfxSources.size()), sfxSources.data());
        }
        for (auto& [_, b] : buffers) {
            if (b) alDeleteBuffers(1, &b);
        }
        alcMakeContextCurrent(nullptr);
        alcDestroyContext(context);
        alcCloseDevice(device);
    }
};

OpenAlBackend& backend() {
    static OpenAlBackend instance;
    return instance;
}


} // namespace

bool playEffect(const std::string& file, float gain) {
    auto& al = backend();
    const ALuint buf = al.loadEffectBuffer(file);
    if (!buf) return false;
    std::size_t overlapping = 0;
    ALuint source = 0;
    for (ALuint src : al.sfxSources) {
        ALint state = AL_STOPPED;
        alGetSourcei(src, AL_SOURCE_STATE, &state);
        if (state == AL_PLAYING) {
            ALint playing = 0;
            alGetSourcei(src, AL_BUFFER, &playing);
            if (static_cast<ALuint>(playing) == buf && ++overlapping >= kMaxSfxOverlap) return false;
        } else if (!source) source = src;
    }
    if (!source) return false;
    alSourcei(source, AL_BUFFER, static_cast<ALint>(buf));
    alSourcef(source, AL_GAIN, gain);
    alSourcePlay(source);
    return true;
}

void stopEffects() {
    for (auto source : backend().sfxSources) alSourceStop(source);
}

void playMusic(const std::string& file, float gain) {
    auto& al = backend();
    const auto buffer = al.loadBgmBuffer(file);
    if (!buffer || !al.bgmSource) return;
    alSourcei(al.bgmSource, AL_BUFFER, static_cast<ALint>(buffer));
    alSourcei(al.bgmSource, AL_LOOPING, AL_TRUE);
    alSourcef(al.bgmSource, AL_GAIN, gain);
    alSourcePlay(al.bgmSource);
}

bool playingMusic() {
    ALint state = AL_STOPPED;
    if (auto source = backend().bgmSource) alGetSourcei(source, AL_SOURCE_STATE, &state);
    return state == AL_PLAYING;
}

void stopMusic() {
    if (auto source = backend().bgmSource) alSourceStop(source);
}

void setMusicGain(float gain) {
    if (auto source = backend().bgmSource) alSourcef(source, AL_GAIN, gain);
}

void suspend() {
    stopEffects();
    if (playingMusic()) alSourcePause(backend().bgmSource);
}

void resume() {
    auto source = backend().bgmSource;
    if (!source) return;
    ALint state = AL_STOPPED;
    alGetSourcei(source, AL_SOURCE_STATE, &state);
    if (state == AL_PAUSED) alSourcePlay(source);
}
} // namespace spire::platform::audio
