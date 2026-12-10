#pragma once
#include "Script.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pie {

enum class AudioWave : int64_t {
    Sine = 0,
    Square = 1,
    Saw = 2,
    Triangle = 3
};

struct AudioPcmBuffer {
    std::vector<int16_t> samples;
    int sampleRate = 44100;
    int channels = 1;

    size_t frameCount() const noexcept {
        return channels > 0 ? samples.size() / size_t(channels) : 0;
    }

    double durationSeconds() const noexcept {
        if (sampleRate <= 0 || channels <= 0) return 0.0;
        return double(frameCount()) / double(sampleRate);
    }
};

struct AudioSystemSnapshot {
    bool available = false;
    double volume = 0.0;
    bool muted = false;
    double peak = 0.0;
    std::string deviceName;
    bool micAvailable = false;
    double micVolume = 0.0;
    bool micMuted = false;
    double micPeak = 0.0;
    std::string micDeviceName;
    int64_t activeVoices = 0;
    std::string lastError;
};

struct SoundSnapshot {
    bool loaded = false;
    bool playing = false;
    bool paused = false;
    bool looping = false;
    double volume = 100.0;
    double pan = 0.0;
    double speed = 1.0;
    double position = 0.0;
    double duration = 0.0;
    int64_t sampleRate = 0;
    int64_t channels = 0;
    std::string lastError;
};

class SoundHandle {
public:
    virtual ~SoundHandle() = default;
    virtual bool loadFile(const std::string& utf8Path) = 0;
    virtual bool loadPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels) = 0;
    virtual bool play(bool looping) = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual void stop() = 0;
    virtual void close() noexcept = 0;
    virtual void setVolume(double volume0to100) = 0;
    virtual void setPan(double panMinus100to100) = 0;
    virtual void setSpeed(double speed) = 0;
    virtual void setLooping(bool looping) = 0;
    virtual void setPosition(double seconds) = 0;
    virtual SoundSnapshot snapshot() const = 0;
};

class AudioService {
public:
    virtual ~AudioService() = default;
    virtual AudioSystemSnapshot snapshot() const = 0;
    virtual bool setVolume(double volume0to100) = 0;
    virtual bool setMuted(bool muted) = 0;
    virtual bool setMicVolume(double volume0to100) = 0;
    virtual bool setMicMuted(bool muted) = 0;
    virtual double appVolume(const std::string& targetName, int64_t targetPid) const = 0;
    virtual bool setAppVolume(const std::string& targetName, int64_t targetPid, double volume0to100) = 0;
    virtual bool appMuted(const std::string& targetName, int64_t targetPid) const = 0;
    virtual bool setAppMuted(const std::string& targetName, int64_t targetPid, bool muted) = 0;
    virtual bool playFile(const std::string& utf8Path, double volume0to100, double panMinus100to100) = 0;
    virtual bool playPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels,
                         double volume0to100, double panMinus100to100) = 0;
    virtual void stopAll() noexcept = 0;
    virtual void setExecutionPaused(bool paused) noexcept = 0;
    virtual std::shared_ptr<SoundHandle> createSound() = 0;
};

struct SoundBinding {
    std::shared_ptr<SoundHandle> handle;
    std::string lastError;
};

struct AudioRuntimeState {
    AudioSystemSnapshot snapshot;
    std::string lastError;
};

// Pure Core decoders & procedural synthesizer (platform-independent).
bool decodeWavMemory(const uint8_t* bytes, size_t size, AudioPcmBuffer& out, std::string& error);
bool decodeWavFile(const std::string& utf8Path, AudioPcmBuffer& out, std::string& error);
bool synthesizeTonePcm(double frequencyHz, double durationMs, double volume0to100,
                       AudioWave wave, int sampleRate, AudioPcmBuffer& out, std::string& error);

void installAudio(Program& program);

} // namespace pie
