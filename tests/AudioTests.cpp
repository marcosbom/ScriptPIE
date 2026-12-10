#include "Core/Audio.h"
#include "Core/Script.h"
#include "Core/Temporal.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int checks = 0;

void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) {
        std::cerr << "FAIL after " << checks << " checks: " << message << "\n";
        std::exit(1);
    }
}

std::vector<uint8_t> makeTestWav16Mono(const std::vector<int16_t>& samples, uint32_t sampleRate) {
    const uint32_t dataSize = uint32_t(samples.size() * 2);
    const uint32_t riffSize = 36 + dataSize;
    std::vector<uint8_t> out(44 + dataSize, 0);
    auto putU16 = [&](size_t off, uint16_t v) {
        out[off] = uint8_t(v & 0xFF);
        out[off + 1] = uint8_t((v >> 8) & 0xFF);
    };
    auto putU32 = [&](size_t off, uint32_t v) {
        out[off] = uint8_t(v & 0xFF);
        out[off + 1] = uint8_t((v >> 8) & 0xFF);
        out[off + 2] = uint8_t((v >> 16) & 0xFF);
        out[off + 3] = uint8_t((v >> 24) & 0xFF);
    };
    std::memcpy(out.data(), "RIFF", 4);
    putU32(4, riffSize);
    std::memcpy(out.data() + 8, "WAVE", 4);
    std::memcpy(out.data() + 12, "fmt ", 4);
    putU32(16, 16);
    putU16(20, 1); // PCM
    putU16(22, 1); // mono
    putU32(24, sampleRate);
    putU32(28, sampleRate * 2);
    putU16(32, 2);
    putU16(34, 16);
    std::memcpy(out.data() + 36, "data", 4);
    putU32(40, dataSize);
    for (size_t i = 0; i < samples.size(); ++i) {
        putU16(44 + i * 2, uint16_t(samples[i]));
    }
    return out;
}

class MockSoundHandle final : public pie::SoundHandle {
public:
    int* closedCounter = nullptr;
    pie::SoundSnapshot state;

    bool loadFile(const std::string& utf8Path) override {
        if (utf8Path.find("missing") != std::string::npos) {
            state.loaded = false;
            state.lastError = "Arquivo nao encontrado";
            return false;
        }
        state.loaded = true;
        state.sampleRate = 44100;
        state.channels = 2;
        state.duration = 2.5;
        state.position = 0.0;
        state.lastError.clear();
        return true;
    }

    bool loadPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels) override {
        if (!samples || sampleCount == 0) return false;
        state.loaded = true;
        state.sampleRate = sampleRate;
        state.channels = channels;
        state.duration = double(sampleCount / size_t(channels)) / double(sampleRate);
        state.position = 0.0;
        state.lastError.clear();
        return true;
    }

    bool play(bool looping) override {
        if (!state.loaded) return false;
        state.playing = true;
        state.paused = false;
        state.looping = looping;
        return true;
    }

    void pause() override {
        if (state.playing) {
            state.playing = false;
            state.paused = true;
        }
    }

    void resume() override {
        if (state.paused) {
            state.paused = false;
            state.playing = true;
        }
    }

    void stop() override {
        state.playing = false;
        state.paused = false;
        state.position = 0.0;
    }

    void close() noexcept override {
        if (closedCounter) ++(*closedCounter);
        state.loaded = false;
        state.playing = false;
        state.paused = false;
        state.position = 0.0;
    }

    void setVolume(double v) override { state.volume = v; }
    void setPan(double p) override { state.pan = p; }
    void setSpeed(double s) override { state.speed = s; }
    void setLooping(bool l) override { state.looping = l; }
    void setPosition(double pos) override { state.position = pos; }
    pie::SoundSnapshot snapshot() const override { return state; }
};

class MockAudioService final : public pie::AudioService {
public:
    pie::AudioSystemSnapshot state;
    std::map<std::string, double> appVols;
    std::map<std::string, bool> appMutes;
    std::map<int64_t, double> pidVols;
    std::map<int64_t, bool> pidMutes;
    int playFileCount = 0;
    int playPcmCount = 0;
    size_t lastPcmSamples = 0;
    int stopAllCount = 0;
    int soundsClosed = 0;

    MockAudioService() {
        state.available = true;
        state.volume = 65.0;
        state.muted = false;
        state.peak = 0.42;
        state.deviceName = "Mock Speakers";
        state.micAvailable = true;
        state.micVolume = 80.0;
        state.micMuted = false;
        state.micPeak = 0.15;
        state.micDeviceName = "Mock Mic";
        appVols["spotify.exe"] = 75.0;
        appMutes["spotify.exe"] = false;
        pidVols[4321] = 50.0;
        pidMutes[4321] = true;
    }

    pie::AudioSystemSnapshot snapshot() const override { return state; }
    bool setVolume(double v) override { state.volume = v; return true; }
    bool setMuted(bool m) override { state.muted = m; return true; }
    bool setMicVolume(double v) override { state.micVolume = v; return true; }
    bool setMicMuted(bool m) override { state.micMuted = m; return true; }

    double appVolume(const std::string& name, int64_t pid) const override {
        if (pid > 0) {
            auto it = pidVols.find(pid);
            return it == pidVols.end() ? -1.0 : it->second;
        }
        auto it = appVols.find(name);
        return it == appVols.end() ? -1.0 : it->second;
    }

    bool setAppVolume(const std::string& name, int64_t pid, double v) override {
        if (pid > 0) {
            if (!pidVols.count(pid)) return false;
            pidVols[pid] = v;
            return true;
        }
        if (!appVols.count(name)) return false;
        appVols[name] = v;
        return true;
    }

    bool appMuted(const std::string& name, int64_t pid) const override {
        if (pid > 0) {
            auto it = pidMutes.find(pid);
            return it != pidMutes.end() && it->second;
        }
        auto it = appMutes.find(name);
        return it != appMutes.end() && it->second;
    }

    bool setAppMuted(const std::string& name, int64_t pid, bool m) override {
        if (pid > 0) {
            if (!pidMutes.count(pid)) return false;
            pidMutes[pid] = m;
            return true;
        }
        if (!appMutes.count(name)) return false;
        appMutes[name] = m;
        return true;
    }

    bool playFile(const std::string& path, double, double) override {
        if (path.empty()) return false;
        ++playFileCount;
        ++state.activeVoices;
        return true;
    }

    bool playPcm(const int16_t* samples, size_t count, int, int, double, double) override {
        if (!samples || count == 0) return false;
        ++playPcmCount;
        lastPcmSamples = count;
        ++state.activeVoices;
        return true;
    }

    void stopAll() noexcept override {
        ++stopAllCount;
        state.activeVoices = 0;
    }

    void setExecutionPaused(bool) noexcept override {}

    std::shared_ptr<pie::SoundHandle> createSound() override {
        auto h = std::make_shared<MockSoundHandle>();
        h->closedCounter = &soundsClosed;
        return h;
    }
};

} // namespace

int main() {
    // 1. WAV decoder tests
    {
        const std::vector<int16_t> orig{0, 16384, -16384, 32767, -32768};
        const auto wav = makeTestWav16Mono(orig, 22050);
        pie::AudioPcmBuffer decoded;
        std::string err;
        require(pie::decodeWavMemory(wav.data(), wav.size(), decoded, err), "decode valid PCM16 WAV");
        require(decoded.sampleRate == 22050 && decoded.channels == 1, "WAV rate and channels");
        require(decoded.samples.size() == orig.size(), "WAV sample count");
        require(decoded.samples[1] == 16384 && decoded.samples[2] == -16384, "WAV sample values");

        const uint8_t junk[16]{};
        require(!pie::decodeWavMemory(junk, sizeof(junk), decoded, err) && !err.empty(), "reject invalid WAV");
    }

    // 2. Procedural synthesizer tests
    {
        pie::AudioPcmBuffer pcm;
        std::string err;
        require(pie::synthesizeTonePcm(440.0, 100.0, 50.0, pie::AudioWave::Sine, 44100, pcm, err), "synth sine");
        require(pcm.samples.size() == 4410 && pcm.channels == 1, "synth sample count");
        require(pcm.samples.front() == 0 && pcm.samples.back() == 0, "anti-click fade starts/ends at zero");
        require(pie::synthesizeTonePcm(880.0, 50.0, 80.0, pie::AudioWave::Square, 44100, pcm, err), "synth square");
        require(pie::synthesizeTonePcm(220.0, 50.0, 80.0, pie::AudioWave::Saw, 44100, pcm, err), "synth saw");
        require(pie::synthesizeTonePcm(660.0, 50.0, 80.0, pie::AudioWave::Triangle, 44100, pcm, err), "synth triangle");
        require(!pie::synthesizeTonePcm(5.0, 50.0, 50.0, pie::AudioWave::Sine, 44100, pcm, err), "reject low freq");
    }

    // 3. Singleton rejection: New Audio must fail at compile time
    {
        bool rejected = false;
        try {
            (void)pie::compile("Dim A As New Audio\n", "", {}, [](const std::string&, pie::PropertyInfo&) { return false; });
        } catch (const pie::Error&) {
            rejected = true;
        }
        require(rejected, "Audio singleton rejects As New Audio");
    }

    // 4. Full Audio + Sound + AudioWave script execution with mock service
    {
        const std::string init = R"(
Public Som As New Sound
Public OkLoad As Boolean
Public OkPcm As Boolean
Public VolAntes As Double
Public VolSpotify As Double
Public VolPid As Double
Public MutePid As Boolean
Public OkBeep As Boolean
Public OkPlay As Boolean
Public OkAppSet As Boolean
Public EstaPausado As Boolean
Public DuracaoSom As Double
Public VolumeAtual As Double
Public PicoSaida As Double
Public PicoMic As Double

VolAntes = Audio.Volume
Audio.Volume = 42.5
Audio.Muted = True
Audio.MicVolume = 90
Audio.MicMuted = True

VolSpotify = Audio.AppVolume("spotify.exe")
OkAppSet = Audio.SetAppVolume("spotify.exe", 30)
VolPid = Audio.AppVolume(4321)
MutePid = Audio.AppMuted(4321)
Audio.SetAppMuted(4321, False)

OkBeep = Audio.Beep(440, 80, 60, AudioWave.Square)
OkPlay = Audio.Play("demo.wav", 80, -25)

Dim Buf(0 To 99) As Short
Dim I As Long
For I = 0 To 99
    Buf(I) = (Short)(I * 100)
Next I
Audio.PlayPCM(Buf(), 44100, 1, 70, 10)

OkLoad = Som.Load("musica.mp3")
With Som
    .Volume = 55
    .Pan = 25
    .Speed = 1.5
    .Position = 0.75
    .Play(True)
End With
OkPcm = Som.Playing
Som.Pause()
)";
        const std::string loop = R"(
EstaPausado = Som.Paused
DuracaoSom = Som.Duration
VolumeAtual = Audio.Volume
PicoSaida = Audio.Peak
PicoMic = Audio.MicPeak
Som.Resume()
)";

        auto program = pie::compile(loop, "", init, [](const std::string&, pie::PropertyInfo&) { return false; });
        require(program.usesAudio, "program.usesAudio detected");
        auto mock = std::make_shared<MockAudioService>();
        program.audioService = mock;

        {
            pie::Runtime runtime(std::move(program));
            pie::InputFrame frame{};
            runtime.cycleFrame(frame);

            const auto vars = runtime.inspectedVariables(false);
            require(std::abs(std::get<double>(vars.at("volantes")) - 65.0) < 0.01, "initial Audio.Volume");
            require(std::abs(std::get<double>(vars.at("volumeatual")) - 42.5) < 0.01, "updated Audio.Volume");
            require(mock->state.muted == true, "Audio.Muted set");
            require(std::abs(mock->state.micVolume - 90.0) < 0.01 && mock->state.micMuted, "MicVolume/MicMuted set");
            require(std::abs(std::get<double>(vars.at("volspotify")) - 75.0) < 0.01, "AppVolume by exe name");
            require(std::get<bool>(vars.at("okappset")) && std::abs(mock->appVols["spotify.exe"] - 30.0) < 0.01, "SetAppVolume by exe name");
            require(std::abs(std::get<double>(vars.at("volpid")) - 50.0) < 0.01, "AppVolume by PID");
            require(std::get<bool>(vars.at("mutepid")) && !mock->pidMutes[4321], "AppMuted/SetAppMuted by PID");
            require(std::get<bool>(vars.at("okbeep")) && std::get<bool>(vars.at("okplay")), "Beep and Play succeeded");
            require(mock->playFileCount == 1 && mock->playPcmCount == 2 && mock->lastPcmSamples == 100, "PlayFile/Beep/PlayPCM counts");
            require(std::get<bool>(vars.at("okload")) && std::get<bool>(vars.at("okpcm")), "Sound.Load and Play");
            require(std::get<bool>(vars.at("estapausado")), "Sound.Paused after Pause");
            require(std::abs(std::get<double>(vars.at("duracaosom")) - 2.5) < 0.01, "Sound.Duration");
            require(std::abs(std::get<double>(vars.at("picosaida")) - 0.42) < 0.01, "Audio.Peak");
            require(std::abs(std::get<double>(vars.at("picomic")) - 0.15) < 0.01, "Audio.MicPeak");

            // Watch snapshots for Audio and Sound
            require(vars.count("audio.volume") && vars.count("audio.peak") && vars.count("audio.micpeak"), "Watch Audio.*");
            require(vars.count("som.playing") && std::get<bool>(vars.at("som.playing")), "Watch Sound.Playing after Resume");
            require(vars.count("som.speed") && std::abs(std::get<double>(vars.at("som.speed")) - 1.5) < 0.01, "Watch Sound.Speed");
        }
        require(mock->stopAllCount >= 1, "closeAudio called stopAll on Runtime destruction");
        require(mock->soundsClosed >= 1, "Sound handle closed on Runtime destruction");
    }

    std::cout << "PASS: " << checks << " audio Core checks\n";
    return 0;
}
