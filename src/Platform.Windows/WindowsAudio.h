#pragma once
#include "Core/Audio.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pie {

class WindowsAudioManager final : public AudioService, public std::enable_shared_from_this<WindowsAudioManager> {
public:
    WindowsAudioManager();
    ~WindowsAudioManager() override;

    WindowsAudioManager(const WindowsAudioManager&) = delete;
    WindowsAudioManager& operator=(const WindowsAudioManager&) = delete;

    AudioSystemSnapshot snapshot() const override;
    bool setVolume(double volume0to100) override;
    bool setMuted(bool muted) override;
    bool setMicVolume(double volume0to100) override;
    bool setMicMuted(bool muted) override;
    double appVolume(const std::string& targetName, int64_t targetPid) const override;
    bool setAppVolume(const std::string& targetName, int64_t targetPid, double volume0to100) override;
    bool appMuted(const std::string& targetName, int64_t targetPid) const override;
    bool setAppMuted(const std::string& targetName, int64_t targetPid, bool muted) override;
    bool playFile(const std::string& utf8Path, double volume0to100, double panMinus100to100) override;
    bool playPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels,
                 double volume0to100, double panMinus100to100) override;
    void stopAll() noexcept override;
    void setExecutionPaused(bool paused) noexcept override;
    std::shared_ptr<SoundHandle> createSound() override;

    // Decodes WAV (pure C++) or MP3/M4A/WMA/FLAC via Windows Media Foundation (dynamic load).
    bool decodeAudioFile(const std::string& utf8Path, AudioPcmBuffer& out, std::string& error) const;

private:
    struct Voice;
    class WindowsSoundHandle;
    struct ComCommand;

    void ensureComWorkerStarted() const;
    void ensureMixerStarted();
    void stopThreads() noexcept;

    void comThreadMain();
    void mixerThreadMain();
    bool runComSync(std::function<void()> fn) const;

    void pollCoreAudioLocked(AudioSystemSnapshot& out) const;
    bool applyEndpointVolume(bool capture, double volume0to100, std::string& err) const;
    bool applyEndpointMute(bool capture, bool muted, std::string& err) const;
    double queryAppVolumeCom(const std::string& targetName, int64_t targetPid) const;
    bool setAppVolumeCom(const std::string& targetName, int64_t targetPid, double volume0to100, std::string& err) const;
    bool queryAppMutedCom(const std::string& targetName, int64_t targetPid) const;
    bool setAppMutedCom(const std::string& targetName, int64_t targetPid, bool muted, std::string& err) const;

    void registerVoice(const std::shared_ptr<Voice>& voice);
    void unregisterVoice(const Voice* voice) noexcept;
    void mixBlock(int16_t* interleavedStereo, size_t frames);

    mutable std::mutex comInitMutex_;
    mutable bool comStarted_ = false;
    mutable std::atomic<bool> comStop_{false};
    mutable std::mutex comQueueMutex_;
    mutable std::condition_variable comCv_;
    mutable std::deque<std::shared_ptr<ComCommand>> comQueue_;
    mutable std::thread comThread_;

    mutable std::mutex sysMutex_;
    mutable AudioSystemSnapshot sysSnapshot_;
    mutable std::string lastError_;

    std::mutex mixerInitMutex_;
    bool mixerStarted_ = false;
    std::atomic<bool> mixerStop_{false};
    std::atomic<bool> executionPaused_{false};
    std::thread mixerThread_;

    mutable std::mutex voicesMutex_;
    std::vector<std::shared_ptr<Voice>> voices_;
};

} // namespace pie
