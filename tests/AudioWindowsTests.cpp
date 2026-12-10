#include "Platform.Windows/WindowsAudio.h"
#include "Core/Audio.h"
#include "Core/Script.h"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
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

void writeTempWav(const std::filesystem::path& path, const pie::AudioPcmBuffer& pcm) {
    const uint32_t dataSize = uint32_t(pcm.samples.size() * 2);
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
    putU16(20, 1);
    putU16(22, uint16_t(pcm.channels));
    putU32(24, uint32_t(pcm.sampleRate));
    putU32(28, uint32_t(pcm.sampleRate * pcm.channels * 2));
    putU16(32, uint16_t(pcm.channels * 2));
    putU16(34, 16);
    std::memcpy(out.data() + 36, "data", 4);
    putU32(40, dataSize);
    for (size_t i = 0; i < pcm.samples.size(); ++i) {
        putU16(44 + i * 2, uint16_t(pcm.samples[i]));
    }
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
}

} // namespace

int main() {
    auto mgr = std::make_shared<pie::WindowsAudioManager>();
    const auto snap = mgr->snapshot();
    std::cout << "INFO: Audio output available=" << (snap.available ? "true" : "false")
              << " name=\"" << snap.deviceName << "\" vol=" << snap.volume
              << " muted=" << (snap.muted ? "true" : "false")
              << " | mic available=" << (snap.micAvailable ? "true" : "false")
              << " name=\"" << snap.micDeviceName << "\"" << std::endl;

    require(snap.volume >= 0.0 && snap.volume <= 100.0, "volume in range");
    require(snap.peak >= 0.0 && snap.peak <= 1.0, "peak in range");
    require(snap.micPeak >= 0.0 && snap.micPeak <= 1.0, "micPeak in range");
    require(mgr->appVolume("nonexistent_scriptpie_audio_test.exe", 0) < 0.0, "missing app volume returns -1");
    require(!mgr->setAppVolume("nonexistent_scriptpie_audio_test.exe", 0, 50.0), "missing app set returns false");

    // Generate a tiny silent WAV (volume=0 so test stays quiet on the workstation) and test Sound lifecycle
    pie::AudioPcmBuffer silentTone;
    std::string err;
    require(pie::synthesizeTonePcm(440.0, 250.0, 0.0, pie::AudioWave::Sine, 44100, silentTone, err), "synth silent tone");
    const auto tmpWav = std::filesystem::temp_directory_path() / "scriptpie_audio_test.wav";
    writeTempWav(tmpWav, silentTone);

    auto sound = mgr->createSound();
    require(sound != nullptr, "createSound returns handle");
    require(sound->loadFile(tmpWav.u8string()), "Sound.Load temp WAV");
    auto s = sound->snapshot();
    require(s.loaded && s.sampleRate == 44100 && s.channels == 1, "Sound metadata");
    require(s.duration > 0.20 && s.duration < 0.30, "Sound duration ~0.25s");

    sound->setVolume(0.0);
    sound->setPan(-50.0);
    sound->setSpeed(1.25);
    require(sound->play(true), "Sound.Play(True)");
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    s = sound->snapshot();
    require(s.playing && !s.paused && s.looping, "Sound is playing in loop");
    require(mgr->snapshot().activeVoices >= 1, "Audio.ActiveVoices >= 1");

    sound->pause();
    s = sound->snapshot();
    require(!s.playing && s.paused, "Sound paused");
    sound->resume();
    s = sound->snapshot();
    require(s.playing && !s.paused, "Sound resumed");

    mgr->stopAll();
    s = sound->snapshot();
    require(!s.playing && !s.paused && s.position == 0.0, "stopAll resets Sound");
    require(mgr->snapshot().activeVoices == 0, "Audio.ActiveVoices == 0 after stopAll");

    sound->close();
    require(!sound->snapshot().loaded, "Sound unloaded after close");
    std::error_code ec;
    std::filesystem::remove(tmpWav, ec);

    std::cout << "PASS: " << checks << " audio Windows checks\n";
    return 0;
}
