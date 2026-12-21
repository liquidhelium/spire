#include "platform/Audio.hpp"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "base/CCScheduler.h"
#include "platform/CCFileUtils.h"
#include "AL/al.h"
#include "AL/alc.h"
#include "mpg123.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <utility>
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

constexpr std::size_t kBlockBytes = 96 * 1024;
constexpr std::size_t kQueueDepth = 4; // About 2.23 seconds at 44.1 kHz stereo, signed 16-bit.
constexpr float kFadeSeconds = 0.30f;
constexpr char kMusicTimer[] = "spire.audio.music";

ALuint loadWavBuffer(const std::string& file) {
    const auto raw = cocos2d::FileUtils::getInstance()->getDataFromFile(file);
    DecodedPcm pcm;
    if (raw.isNull() || raw.getSize() <= 0 ||
        !decodeWavBytes(raw.getBytes(), static_cast<std::size_t>(raw.getSize()), pcm)) return 0;

    (void)alGetError();
    ALuint buffer = 0;
    alGenBuffers(1, &buffer);
    if (alGetError() != AL_NO_ERROR) return 0;
    alBufferData(buffer, pcm.format, pcm.data.data(), static_cast<ALsizei>(pcm.data.size()), pcm.sampleRate);
    if (alGetError() == AL_NO_ERROR) return buffer;
    alDeleteBuffers(1, &buffer);
    return 0;
}

class Mp3Stream {
public:
    Mp3Stream() = default;
    Mp3Stream(const Mp3Stream&) = delete;
    Mp3Stream& operator=(const Mp3Stream&) = delete;

    ~Mp3Stream() {
        if (decoder_) {
            mpg123_close(decoder_);
            mpg123_delete(decoder_);
        }
    }

    bool open(const std::string& file) {
        // FileUtils handles UTF-8 Windows paths. Keep only the compressed track and one scratch block.
        bytes_ = cocos2d::FileUtils::getInstance()->getDataFromFile(file);
        if (bytes_.isNull() || bytes_.getSize() <= 0) return false;
        int error = 0;
        decoder_ = mpg123_new(nullptr, &error);
        if (!decoder_ || mpg123_format_none(decoder_) != MPG123_OK) return false;
        // Album art can be larger than the whole prebuffer. Only audio is needed here.
        mpg123_param(decoder_, MPG123_ADD_FLAGS, MPG123_SKIP_ID3V2, 0.0);
        for (long rate : {44100L, 48000L, 32000L, 24000L, 22050L, 16000L, 12000L, 11025L, 8000L}) {
            mpg123_format(decoder_, rate, MPG123_MONO | MPG123_STEREO, MPG123_ENC_SIGNED_16);
        }
        return mpg123_open_feed(decoder_) == MPG123_OK && feed();
    }

    bool fill(ALuint buffer) {
        std::size_t filled = 0;
        while (filled < pcm_.size()) {
            std::size_t done = 0;
            const int result = mpg123_read(decoder_, pcm_.data() + filled, pcm_.size() - filled, &done);
            filled += done;
            if (done != 0) producedAudio_ = true;
            if (result == MPG123_NEW_FORMAT) {
                if (!checkFormat()) return false;
            } else if (result == MPG123_NEED_MORE && offset_ < static_cast<std::size_t>(bytes_.getSize())) {
                if (!feed()) return false;
            } else if (result == MPG123_DONE || result == MPG123_NEED_MORE) {
                // Continue in the same block, but never loop a file that yielded no samples.
                if (!producedAudio_) return false;
                mpg123_close(decoder_);
                offset_ = 0;
                producedAudio_ = false;
                if (mpg123_open_feed(decoder_) != MPG123_OK || !feed()) return false;
            } else if (result != MPG123_OK || done == 0) {
                return false;
            }
        }
        if (!rate_) return false;
        alBufferData(buffer, format_, pcm_.data(), static_cast<ALsizei>(filled), rate_);
        return alGetError() == AL_NO_ERROR;
    }

private:
    bool feed() {
        constexpr std::size_t kFeedBytes = 32 * 1024;
        const auto count = std::min(kFeedBytes, static_cast<std::size_t>(bytes_.getSize()) - offset_);
        if (mpg123_feed(decoder_, bytes_.getBytes() + offset_, count) != MPG123_OK) return false;
        offset_ += count;
        return true;
    }

    bool checkFormat() {
        long rate = 0;
        int channels = 0;
        int encoding = 0;
        if (mpg123_getformat(decoder_, &rate, &channels, &encoding) != MPG123_OK || rate <= 0 ||
            (channels != 1 && channels != 2) || encoding != MPG123_ENC_SIGNED_16) return false;
        const ALenum format = channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
        // All buffers queued on an OpenAL source must use the same format.
        if (rate_ && (rate_ != rate || format_ != format)) return false;
        rate_ = static_cast<ALsizei>(rate);
        format_ = format;
        return true;
    }

    cocos2d::Data bytes_;
    std::size_t offset_ = 0;
    mpg123_handle* decoder_ = nullptr;
    bool producedAudio_ = false;
    ALsizei rate_ = 0;
    ALenum format_ = 0;
    std::array<std::uint8_t, kBlockBytes> pcm_;
};

struct MusicTrack {
    ALuint source = 0;
    std::array<ALuint, kQueueDepth> buffers{};
    std::unique_ptr<Mp3Stream> stream;
    float gain = 0.0f;

    ~MusicTrack() {
        if (source) {
            alSourceStop(source);
            alSourcei(source, AL_BUFFER, 0);
            alDeleteSources(1, &source);
        }
        for (ALuint buffer : buffers) {
            if (buffer) alDeleteBuffers(1, &buffer);
        }
    }

    bool start(const std::string& file, float initialGain, bool suspended) {
        (void)alGetError();
        alGenSources(1, &source);
        if (alGetError() != AL_NO_ERROR) return false;
        if (file.ends_with(".mp3")) {
            stream = std::make_unique<Mp3Stream>();
            if (!stream->open(file)) return false;
            const auto count = static_cast<ALsizei>(buffers.size());
            alGenBuffers(count, buffers.data());
            if (alGetError() != AL_NO_ERROR) return false;
            for (ALuint buffer : buffers) {
                if (!stream->fill(buffer)) return false;
            }
            alSourceQueueBuffers(source, count, buffers.data());
        } else {
            buffers[0] = loadWavBuffer(file);
            if (!buffers[0]) return false;
            alSourcei(source, AL_BUFFER, static_cast<ALint>(buffers[0]));
            alSourcei(source, AL_LOOPING, AL_TRUE);
        }
        alSourcef(source, AL_GAIN, suspended ? 0.0f : initialGain);
        if (alGetError() != AL_NO_ERROR) return false;
        alSourcePlay(source);
        if (suspended) alSourcePause(source);
        return alGetError() == AL_NO_ERROR;
    }

    ALint state() const {
        ALint value = AL_STOPPED;
        alGetSourcei(source, AL_SOURCE_STATE, &value);
        return value;
    }

    bool pump() {
        (void)alGetError();
        const ALint status = state();
        if (stream) {
            ALint processed = 0;
            alGetSourcei(source, AL_BUFFERS_PROCESSED, &processed);
            for (ALint i = 0; i < processed; ++i) {
                ALuint buffer = 0;
                alSourceUnqueueBuffers(source, 1, &buffer);
                if (alGetError() != AL_NO_ERROR || !stream->fill(buffer)) return false;
                alSourceQueueBuffers(source, 1, &buffer);
                if (alGetError() != AL_NO_ERROR) return false;
            }
        }
        // Only pumped while active. A long frame can drain the entire queue.
        if (status == AL_STOPPED || status == AL_PAUSED) alSourcePlay(source);
        return alGetError() == AL_NO_ERROR;
    }
};

struct OpenAlBackend {
    ALCdevice* device = nullptr;
    ALCcontext* context = nullptr;
    std::unique_ptr<MusicTrack> current;
    std::unique_ptr<MusicTrack> outgoing;
    cocos2d::Scheduler* scheduler = nullptr;
    cocos2d::EventDispatcher* events = nullptr;
    cocos2d::EventListenerCustom* resetListener = nullptr;
    bool suspended = false;
    bool mpgReady = false;
    float fade = 1.0f;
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
        sfxSources.resize(kVoicePoolSize, 0);
        alGenSources(static_cast<ALsizei>(sfxSources.size()), sfxSources.data());
        return true;
    }

    ALuint loadEffectBuffer(const std::string& resourcePath) {
        if (!init()) return 0;
        if (const auto it = buffers.find(resourcePath); it != buffers.end()) return it->second;
        const ALuint buf = loadWavBuffer(resourcePath);
        if (!buf) return 0;
        buffers[resourcePath] = buf;
        return buf;
    }

    void scheduleMusic() {
        if (scheduler) return;
        auto* director = cocos2d::Director::getInstance();
        // Keep both services alive until callbacks are removed, even on early shutdown.
        events = director->getEventDispatcher();
        events->retain();
        resetListener = events->addCustomEventListener(cocos2d::Director::EVENT_RESET,
            [this](cocos2d::EventCustom*) { stopTracks(); });
        scheduler = director->getScheduler();
        scheduler->retain();
        scheduler->schedule([this](float dt) { updateMusic(dt); }, this, 0.0f, false, kMusicTimer);
    }

    void stopTracks() {
        if (scheduler) {
            scheduler->unschedule(kMusicTimer, this);
            scheduler->release();
            scheduler = nullptr;
            events->removeEventListener(resetListener);
            resetListener = nullptr;
            events->release();
            events = nullptr;
        }
        current.reset();
        outgoing.reset();
        fade = 1.0f;
    }

    void applyGains() const {
        if (current) alSourcef(current->source, AL_GAIN, current->gain * fade);
        if (outgoing) alSourcef(outgoing->source, AL_GAIN, outgoing->gain * (1.0f - fade));
    }

    void updateMusic(float dt) {
        if (suspended || !current) return;
        if (!current->pump()) {
            stopTracks();
            return;
        }
        if (!outgoing) return;
        fade = std::min(1.0f, fade + dt / kFadeSeconds);
        if (fade >= 1.0f || !outgoing->pump()) {
            outgoing.reset();
            fade = 1.0f;
        }
        applyGains();
    }

    bool startMusic(const std::string& file, float gain) {
        if (!init()) return false;
        if (file.ends_with(".mp3") && !mpgReady) {
            mpgReady = mpg123_init() == MPG123_OK;
            if (!mpgReady) return false;
        }
        // Cap playback at two sources, even if another transition is still in progress.
        outgoing.reset();
        const bool crossfade = !suspended && current && current->state() == AL_PLAYING;
        auto next = std::make_unique<MusicTrack>();
        next->gain = gain;
        if (!next->start(file, crossfade ? 0.0f : gain, suspended)) {
            fade = 1.0f;
            applyGains();
            return false;
        }
        if (crossfade) {
            outgoing = std::move(current);
            outgoing->gain *= fade;
        }
        // A scene selected during foreground restoration supersedes the old paused track.
        current = std::move(next);
        fade = crossfade ? 0.0f : 1.0f;
        scheduleMusic();
        return true;
    }

    ~OpenAlBackend() {
        stopTracks();
        if (mpgReady) mpg123_exit();
        if (!context) return;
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

bool playMusic(const std::string& file, float gain) {
    return backend().startMusic(file, gain);
}

bool playingMusic() {
    const auto& current = backend().current;
    if (!current) return false;
    const ALint state = current->state();
    return state == AL_PLAYING || state == AL_PAUSED;
}

void stopMusic() {
    backend().stopTracks();
}

void setMusicGain(float gain) {
    auto& al = backend();
    if (!al.current) return;
    if (al.outgoing && al.current->gain > 0.0f) {
        al.outgoing->gain *= gain / al.current->gain;
    }
    al.current->gain = gain;
    al.applyGains();
}

void suspend() {
    auto& al = backend();
    al.suspended = true;
    stopEffects();
    if (al.current) alSourcePause(al.current->source);
    if (al.outgoing) alSourcePause(al.outgoing->source);
}

void resume() {
    auto& al = backend();
    if (!al.suspended) return;
    al.suspended = false;
    al.applyGains();
    al.updateMusic(0.0f);
}
} // namespace spire::platform::audio
