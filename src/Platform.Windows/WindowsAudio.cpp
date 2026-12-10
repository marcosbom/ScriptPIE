#include "WindowsAudio.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cwctype>

// MinGW-w64 endpointvolume.h only forward-declares IAudioMeterInformation.
// Must have external linkage (NOT anonymous namespace!) so GCC cannot devirtualize calls away.
#ifndef __IAudioMeterInformation_INTERFACE_DEFINED__
#define __IAudioMeterInformation_INTERFACE_DEFINED__
struct IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float* pfPeak) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT* pnChannelCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32 u32ChannelCount, float* afPeakValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* pdwHardwareSupportMask) = 0;
};
#endif

namespace pie {
namespace {

constexpr int MixSampleRate = 44100;
constexpr int MixChannels = 2;
constexpr size_t MixBufferFrames = 1024; // ~23.2 ms per buffer
constexpr size_t MixBufferCount = 4;
constexpr size_t MaxActiveVoices = 64;
constexpr size_t MaxDecodedSamples = 48000 * 2 * 600;

// Local GUID/PROPERTYKEY constants avoid <initguid.h> multiple-definition issues on MinGW-w64.
const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}
};
const IID kIidIMMDeviceEnumerator = {
    0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}
};
const IID kIidIAudioEndpointVolume = {
    0x5CDF2C82, 0x841E, 0x4546, {0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A}
};
const IID kIidIAudioMeterInformation = {
    0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}
};
const IID kIidIAudioSessionManager2 = {
    0x77AA99A0, 0x1BD6, 0x484F, {0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F}
};
const IID kIidIAudioSessionControl2 = {
    0xBFB7FF88, 0x7239, 0x4FC9, {0x8F, 0xA2, 0x07, 0xC9, 0x50, 0xBE, 0x9C, 0x6D}
};
const IID kIidISimpleAudioVolume = {
    0x87CE5498, 0x68D6, 0x44E5, {0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8}
};
const PROPERTYKEY kPkeyDeviceFriendlyName = {
    {0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14
};

// Media Foundation GUIDs (local definitions avoid linking mfuuid/mfplat/mfreadwrite statically).
const GUID kMfMediaTypeAudio = {
    0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
};
const GUID kMfAudioFormatPcm = {
    0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
};
const GUID kMfMtMajorType = {
    0x48EBA18E, 0xF8C9, 0x4687, {0xBF, 0x11, 0x0A, 0x74, 0xC9, 0xF9, 0x6A, 0x8F}
};
const GUID kMfMtSubtype = {
    0xF7E34C9A, 0x42E8, 0x4714, {0xB7, 0x4B, 0xCB, 0x29, 0xD7, 0x2C, 0x35, 0xE5}
};
const GUID kMfMtAudioBitsPerSample = {
    0xF2DEB57F, 0x40FA, 0x4764, {0xAA, 0x33, 0xED, 0x4F, 0x2D, 0x1F, 0xF6, 0x69}
};
const GUID kMfMtAudioNumChannels = {
    0x37E48BF5, 0x645E, 0x4C5B, {0x89, 0xDE, 0xAD, 0xA9, 0xE2, 0x9B, 0x69, 0x6A}
};
const GUID kMfMtAudioSamplesPerSecond = {
    0x5FAEEAE7, 0x0290, 0x4C31, {0x9E, 0x8A, 0xC5, 0x34, 0xF6, 0x8D, 0x9D, 0xBA}
};

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void reset() noexcept {
        if (ptr) {
            ptr->Release();
            ptr = nullptr;
        }
    }
    T** put() noexcept {
        reset();
        return &ptr;
    }
    T* operator->() const noexcept { return ptr; }
    explicit operator bool() const noexcept { return ptr != nullptr; }
};

std::wstring utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), n);
    return out;
}

std::string wideToUtf8(const wchar_t* text) {
    if (!text || !text[0]) return {};
    const int len = int(std::wcslen(text));
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, len, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, len, out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring toLowerWide(std::wstring s) {
    for (wchar_t& c : s) c = wchar_t(std::towlower(c));
    return s;
}

std::wstring baseExeNameLower(DWORD pid) {
    if (pid == 0) return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[1024]{};
    DWORD len = 1024;
    std::wstring result;
    if (QueryFullProcessImageNameW(h, 0, buf, &len) && len > 0) {
        std::wstring full(buf, len);
        const auto slash = full.find_last_of(L"\\/");
        result = toLowerWide(slash == std::wstring::npos ? full : full.substr(slash + 1));
    }
    CloseHandle(h);
    return result;
}

bool matchesProcessTarget(DWORD pid, const std::wstring& wantedLower, int64_t wantedPid) {
    if (wantedPid > 0) return int64_t(pid) == wantedPid;
    if (wantedLower.empty()) return false;
    const auto exe = baseExeNameLower(pid);
    if (exe.empty()) return false;
    if (exe == wantedLower) return true;
    // Also allow matching without ".exe" suffix (e.g., "spotify" matches "spotify.exe").
    if (exe.size() > 4 && exe.substr(exe.size() - 4) == L".exe") {
        if (exe.substr(0, exe.size() - 4) == wantedLower) return true;
    }
    return false;
}

std::string readEndpointName(IMMDevice* device) {
    if (!device) return {};
    ComPtr<IPropertyStore> props;
    if (FAILED(device->OpenPropertyStore(STGM_READ, props.put())) || !props) return {};
    PROPVARIANT pv;
    PropVariantInit(&pv);
    std::string name;
    if (SUCCEEDED(props->GetValue(kPkeyDeviceFriendlyName, &pv))) {
        if (pv.vt == VT_LPWSTR && pv.pwszVal) {
            name = wideToUtf8(pv.pwszVal);
        }
        PropVariantClear(&pv);
    }
    return name;
}

struct MediaFoundationApi {
    HMODULE mfplat = nullptr;
    HMODULE mfreadwrite = nullptr;

    using FnMFStartup = HRESULT(STDAPICALLTYPE*)(ULONG, DWORD);
    using FnMFShutdown = HRESULT(STDAPICALLTYPE*)();
    using FnMFCreateMediaType = HRESULT(STDAPICALLTYPE*)(IMFMediaType**);
    using FnMFCreateSourceReaderFromURL = HRESULT(STDAPICALLTYPE*)(LPCWSTR, IMFAttributes*, IMFSourceReader**);

    FnMFStartup mfStartup = nullptr;
    FnMFShutdown mfShutdown = nullptr;
    FnMFCreateMediaType mfCreateMediaType = nullptr;
    FnMFCreateSourceReaderFromURL mfCreateSourceReaderFromURL = nullptr;

    MediaFoundationApi() {
        mfplat = LoadLibraryW(L"mfplat.dll");
        mfreadwrite = LoadLibraryW(L"mfreadwrite.dll");
        if (!mfplat || !mfreadwrite) return;
        mfStartup = reinterpret_cast<FnMFStartup>(reinterpret_cast<void*>(GetProcAddress(mfplat, "MFStartup")));
        mfShutdown = reinterpret_cast<FnMFShutdown>(reinterpret_cast<void*>(GetProcAddress(mfplat, "MFShutdown")));
        mfCreateMediaType = reinterpret_cast<FnMFCreateMediaType>(reinterpret_cast<void*>(GetProcAddress(mfplat, "MFCreateMediaType")));
        mfCreateSourceReaderFromURL = reinterpret_cast<FnMFCreateSourceReaderFromURL>(
            reinterpret_cast<void*>(GetProcAddress(mfreadwrite, "MFCreateSourceReaderFromURL")));
    }

    ~MediaFoundationApi() {
        if (mfreadwrite) FreeLibrary(mfreadwrite);
        if (mfplat) FreeLibrary(mfplat);
    }

    bool ready() const noexcept {
        return mfStartup && mfShutdown && mfCreateMediaType && mfCreateSourceReaderFromURL;
    }
};

const MediaFoundationApi& mediaFoundationApi() {
    static MediaFoundationApi api;
    return api;
}

bool decodeViaMediaFoundation(const std::string& utf8Path, AudioPcmBuffer& out, std::string& error) {
    out = {};
    error.clear();
    const auto& mf = mediaFoundationApi();
    if (!mf.ready()) {
        error = "Media Foundation indisponivel neste Windows (somente WAV PCM suportado).";
        return false;
    }
    const std::wstring wpath = utf8ToWide(utf8Path);
    if (wpath.empty()) {
        error = "Caminho de audio invalido.";
        return false;
    }

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool didCoInit = SUCCEEDED(coHr);
    struct CoGuard {
        bool active;
        ~CoGuard() { if (active) CoUninitialize(); }
    } coGuard{didCoInit};

    if (FAILED(mf.mfStartup(MF_VERSION, MFSTARTUP_NOSOCKET))) {
        error = "Falha ao inicializar Windows Media Foundation.";
        return false;
    }
    struct MfGuard {
        const MediaFoundationApi& api;
        ~MfGuard() { api.mfShutdown(); }
    } mfGuard{mf};

    ComPtr<IMFSourceReader> reader;
    if (FAILED(mf.mfCreateSourceReaderFromURL(wpath.c_str(), nullptr, reader.put())) || !reader) {
        error = "Nao foi possivel abrir/decodificar o arquivo de audio: " + utf8Path;
        return false;
    }

    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    if (FAILED(reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE))) {
        error = "Nenhuma faixa de audio encontrada no arquivo.";
        return false;
    }

    ComPtr<IMFMediaType> partialType;
    if (FAILED(mf.mfCreateMediaType(partialType.put())) || !partialType) {
        error = "Falha ao criar tipo de midia PCM.";
        return false;
    }
    partialType->SetGUID(kMfMtMajorType, kMfMediaTypeAudio);
    partialType->SetGUID(kMfMtSubtype, kMfAudioFormatPcm);
    partialType->SetUINT32(kMfMtAudioBitsPerSample, 16);

    if (FAILED(reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, partialType.ptr))) {
        error = "Codec nao suporta decodificacao para PCM16.";
        return false;
    }

    ComPtr<IMFMediaType> actualType;
    if (FAILED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), actualType.put())) || !actualType) {
        error = "Falha ao consultar formato decodificado.";
        return false;
    }

    UINT32 channels = 0;
    UINT32 sampleRate = 0;
    UINT32 bits = 0;
    actualType->GetUINT32(kMfMtAudioNumChannels, &channels);
    actualType->GetUINT32(kMfMtAudioSamplesPerSecond, &sampleRate);
    actualType->GetUINT32(kMfMtAudioBitsPerSample, &bits);
    if (channels == 0 || sampleRate < 4000 || sampleRate > 192000 || bits != 16) {
        error = "Formato PCM decodificado invalido.";
        return false;
    }

    const int outChannels = channels == 1 ? 1 : 2;
    out.sampleRate = int(sampleRate);
    out.channels = outChannels;

    for (;;) {
        DWORD streamFlags = 0;
        ComPtr<IMFSample> sample;
        const HRESULT hr = reader->ReadSample(
            DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
            0, nullptr, &streamFlags, nullptr, sample.put());
        if (FAILED(hr)) {
            error = "Erro durante a decodificacao do audio.";
            return false;
        }
        if (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample) continue;

        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(buffer.put())) || !buffer) continue;
        BYTE* raw = nullptr;
        DWORD rawBytes = 0;
        if (SUCCEEDED(buffer->Lock(&raw, nullptr, &rawBytes)) && raw && rawBytes >= 2) {
            const int16_t* pcm = reinterpret_cast<const int16_t*>(raw);
            const size_t inSamples = rawBytes / sizeof(int16_t);
            const size_t frames = inSamples / size_t(channels);
            if (out.samples.size() + frames * size_t(outChannels) > MaxDecodedSamples) {
                buffer->Unlock();
                error = "Arquivo de audio excede o limite maximo suportado (10 minutos).";
                return false;
            }
            if (channels == UINT32(outChannels)) {
                out.samples.insert(out.samples.end(), pcm, pcm + frames * size_t(channels));
            } else {
                const size_t base = out.samples.size();
                out.samples.resize(base + frames * 2);
                for (size_t f = 0; f < frames; ++f) {
                    out.samples[base + f * 2] = pcm[f * channels];
                    out.samples[base + f * 2 + 1] = pcm[f * channels + 1];
                }
            }
            buffer->Unlock();
        }
    }

    if (out.samples.empty()) {
        error = "Arquivo de audio sem amostras decodificadas.";
        return false;
    }
    return true;
}

} // namespace

struct WindowsAudioManager::Voice {
    std::shared_ptr<const AudioPcmBuffer> pcm;
    double framePos = 0.0;
    double volume = 100.0;
    double pan = 0.0;
    double speed = 1.0;
    bool playing = false;
    bool paused = false;
    bool looping = false;
    bool fireAndForget = false;
    std::string lastError;
};

struct WindowsAudioManager::ComCommand {
    std::function<void()> fn;
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
};

class WindowsAudioManager::WindowsSoundHandle final : public SoundHandle {
public:
    explicit WindowsSoundHandle(std::shared_ptr<WindowsAudioManager> owner)
        : owner_(std::move(owner)), voice_(std::make_shared<Voice>()) {
        owner_->registerVoice(voice_);
    }

    ~WindowsSoundHandle() override {
        close();
        if (auto owner = owner_) {
            owner->unregisterVoice(voice_.get());
        }
    }

    bool loadFile(const std::string& utf8Path) override {
        AudioPcmBuffer decoded;
        std::string err;
        if (!owner_->decodeAudioFile(utf8Path, decoded, err)) {
            std::lock_guard lock(owner_->voicesMutex_);
            voice_->lastError = err;
            return false;
        }
        auto sharedPcm = std::make_shared<AudioPcmBuffer>(std::move(decoded));
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->pcm = std::move(sharedPcm);
        voice_->framePos = 0.0;
        voice_->playing = false;
        voice_->paused = false;
        voice_->lastError.clear();
        return true;
    }

    bool loadPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels) override {
        if (!samples || sampleCount == 0 || (channels != 1 && channels != 2) ||
            sampleRate < 4000 || sampleRate > 192000 || sampleCount > MaxDecodedSamples) {
            std::lock_guard lock(owner_->voicesMutex_);
            voice_->lastError = "Parametros PCM invalidos.";
            return false;
        }
        auto sharedPcm = std::make_shared<AudioPcmBuffer>();
        sharedPcm->sampleRate = sampleRate;
        sharedPcm->channels = channels;
        sharedPcm->samples.assign(samples, samples + sampleCount);
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->pcm = std::move(sharedPcm);
        voice_->framePos = 0.0;
        voice_->playing = false;
        voice_->paused = false;
        voice_->lastError.clear();
        return true;
    }

    bool play(bool looping) override {
        owner_->ensureMixerStarted();
        std::lock_guard lock(owner_->voicesMutex_);
        if (!voice_->pcm || voice_->pcm->frameCount() == 0) {
            voice_->lastError = "Nenhum audio carregado nesta instancia Sound.";
            return false;
        }
        voice_->framePos = 0.0;
        voice_->looping = looping;
        voice_->paused = false;
        voice_->playing = true;
        voice_->lastError.clear();
        return true;
    }

    void pause() override {
        std::lock_guard lock(owner_->voicesMutex_);
        if (voice_->playing) voice_->paused = true;
    }

    void resume() override {
        std::lock_guard lock(owner_->voicesMutex_);
        if (voice_->playing && voice_->paused) voice_->paused = false;
    }

    void stop() override {
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->playing = false;
        voice_->paused = false;
        voice_->framePos = 0.0;
    }

    void close() noexcept override {
        if (!owner_) return;
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->playing = false;
        voice_->paused = false;
        voice_->looping = false;
        voice_->framePos = 0.0;
        voice_->pcm.reset();
        voice_->lastError.clear();
    }

    void setVolume(double volume0to100) override {
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->volume = std::clamp(volume0to100, 0.0, 100.0);
    }

    void setPan(double panMinus100to100) override {
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->pan = std::clamp(panMinus100to100, -100.0, 100.0);
    }

    void setSpeed(double speed) override {
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->speed = std::clamp(speed, 0.25, 4.0);
    }

    void setLooping(bool looping) override {
        std::lock_guard lock(owner_->voicesMutex_);
        voice_->looping = looping;
    }

    void setPosition(double seconds) override {
        std::lock_guard lock(owner_->voicesMutex_);
        if (!voice_->pcm || voice_->pcm->sampleRate <= 0) {
            voice_->framePos = 0.0;
            return;
        }
        const double maxFrames = double(voice_->pcm->frameCount());
        const double target = std::clamp(seconds * double(voice_->pcm->sampleRate), 0.0, maxFrames);
        voice_->framePos = target;
    }

    SoundSnapshot snapshot() const override {
        SoundSnapshot s{};
        std::lock_guard lock(owner_->voicesMutex_);
        s.loaded = voice_->pcm && voice_->pcm->frameCount() > 0;
        s.playing = voice_->playing && !voice_->paused;
        s.paused = voice_->playing && voice_->paused;
        s.looping = voice_->looping;
        s.volume = voice_->volume;
        s.pan = voice_->pan;
        s.speed = voice_->speed;
        if (s.loaded && voice_->pcm->sampleRate > 0) {
            s.duration = voice_->pcm->durationSeconds();
            s.position = std::clamp(voice_->framePos / double(voice_->pcm->sampleRate), 0.0, s.duration);
            s.sampleRate = voice_->pcm->sampleRate;
            s.channels = voice_->pcm->channels;
        }
        s.lastError = voice_->lastError;
        return s;
    }

private:
    std::shared_ptr<WindowsAudioManager> owner_;
    std::shared_ptr<Voice> voice_;
};

WindowsAudioManager::WindowsAudioManager() = default;

WindowsAudioManager::~WindowsAudioManager() {
    stopAll();
    stopThreads();
}

void WindowsAudioManager::stopThreads() noexcept {
    mixerStop_.store(true);
    if (mixerThread_.joinable()) {
        mixerThread_.join();
    }
    comStop_.store(true);
    comCv_.notify_all();
    if (comThread_.joinable()) {
        comThread_.join();
    }
}

void WindowsAudioManager::ensureComWorkerStarted() const {
    std::lock_guard lock(comInitMutex_);
    if (comStarted_) return;
    comStop_.store(false);
    auto* self = const_cast<WindowsAudioManager*>(this);
    comThread_ = std::thread([self] { self->comThreadMain(); });
    comStarted_ = true;
    // Perform an initial synchronous poll so the very first snapshot() has live Windows audio state.
    runComSync([self] {
        AudioSystemSnapshot fresh;
        self->pollCoreAudioLocked(fresh);
        std::lock_guard slock(self->sysMutex_);
        fresh.lastError = self->lastError_;
        self->sysSnapshot_ = std::move(fresh);
    });
}

void WindowsAudioManager::ensureMixerStarted() {
    std::lock_guard lock(mixerInitMutex_);
    if (mixerStarted_) return;
    mixerStop_.store(false);
    mixerThread_ = std::thread([this] { mixerThreadMain(); });
    mixerStarted_ = true;
}

bool WindowsAudioManager::runComSync(std::function<void()> fn) const {
    if (comStop_.load()) return false;
    auto cmd = std::make_shared<ComCommand>();
    cmd->fn = std::move(fn);
    {
        std::lock_guard lock(comQueueMutex_);
        comQueue_.push_back(cmd);
    }
    comCv_.notify_one();
    std::unique_lock lock(cmd->m);
    return cmd->cv.wait_for(lock, std::chrono::milliseconds(1500), [&] {
        return cmd->done || comStop_.load();
    });
}

void WindowsAudioManager::comThreadMain() {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool didInit = SUCCEEDED(hr);

    auto lastPoll = std::chrono::steady_clock::now() - std::chrono::milliseconds(100);
    while (!comStop_.load()) {
        std::shared_ptr<ComCommand> cmd;
        {
            std::unique_lock lock(comQueueMutex_);
            comCv_.wait_for(lock, std::chrono::milliseconds(25), [&] {
                return comStop_.load() || !comQueue_.empty();
            });
            if (comStop_.load()) break;
            if (!comQueue_.empty()) {
                cmd = std::move(comQueue_.front());
                comQueue_.pop_front();
            }
        }
        if (cmd) {
            try {
                cmd->fn();
            } catch (...) {
            }
            {
                std::lock_guard doneLock(cmd->m);
                cmd->done = true;
            }
            cmd->cv.notify_all();
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - lastPoll >= std::chrono::milliseconds(25)) {
            lastPoll = now;
            AudioSystemSnapshot fresh;
            pollCoreAudioLocked(fresh);
            std::lock_guard slock(sysMutex_);
            fresh.lastError = lastError_;
            sysSnapshot_ = std::move(fresh);
        }
    }

    if (didInit) CoUninitialize();
}

void WindowsAudioManager::pollCoreAudioLocked(AudioSystemSnapshot& out) const {
    out = {};
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        return;
    }

    // Default Render (speakers / headphones)
    {
        ComPtr<IMMDevice> dev;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.put())) && dev) {
            out.available = true;
            out.deviceName = readEndpointName(dev.ptr);
            ComPtr<IAudioEndpointVolume> vol;
            if (SUCCEEDED(dev->Activate(kIidIAudioEndpointVolume, CLSCTX_ALL, nullptr,
                                        reinterpret_cast<void**>(vol.put()))) && vol) {
                float scalar = 0.0f;
                if (SUCCEEDED(vol->GetMasterVolumeLevelScalar(&scalar))) {
                    out.volume = std::clamp(double(scalar) * 100.0, 0.0, 100.0);
                }
                BOOL muted = FALSE;
                if (SUCCEEDED(vol->GetMute(&muted))) {
                    out.muted = muted != FALSE;
                }
            }
            ComPtr<IAudioMeterInformation> meter;
            if (SUCCEEDED(dev->Activate(kIidIAudioMeterInformation, CLSCTX_ALL, nullptr,
                                        reinterpret_cast<void**>(meter.put()))) && meter) {
                float peak = 0.0f;
                if (SUCCEEDED(meter->GetPeakValue(&peak))) {
                    out.peak = std::clamp(double(peak), 0.0, 1.0);
                }
            }
        }
    }

    // Default Capture (microphone)
    {
        ComPtr<IMMDevice> dev;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eMultimedia, dev.put())) && dev) {
            out.micAvailable = true;
            out.micDeviceName = readEndpointName(dev.ptr);
            ComPtr<IAudioEndpointVolume> vol;
            if (SUCCEEDED(dev->Activate(kIidIAudioEndpointVolume, CLSCTX_ALL, nullptr,
                                        reinterpret_cast<void**>(vol.put()))) && vol) {
                float scalar = 0.0f;
                if (SUCCEEDED(vol->GetMasterVolumeLevelScalar(&scalar))) {
                    out.micVolume = std::clamp(double(scalar) * 100.0, 0.0, 100.0);
                }
                BOOL muted = FALSE;
                if (SUCCEEDED(vol->GetMute(&muted))) {
                    out.micMuted = muted != FALSE;
                }
            }
            ComPtr<IAudioMeterInformation> meter;
            if (SUCCEEDED(dev->Activate(kIidIAudioMeterInformation, CLSCTX_ALL, nullptr,
                                        reinterpret_cast<void**>(meter.put()))) && meter) {
                float peak = 0.0f;
                if (SUCCEEDED(meter->GetPeakValue(&peak))) {
                    out.micPeak = std::clamp(double(peak), 0.0, 1.0);
                }
            }
        }
    }
}

bool WindowsAudioManager::applyEndpointVolume(bool capture, double volume0to100, std::string& err) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        err = "Core Audio indisponivel.";
        return false;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(capture ? eCapture : eRender, eMultimedia, dev.put())) || !dev) {
        err = capture ? "Microfone padrao indisponivel." : "Dispositivo de saida de audio indisponivel.";
        return false;
    }
    ComPtr<IAudioEndpointVolume> vol;
    if (FAILED(dev->Activate(kIidIAudioEndpointVolume, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(vol.put()))) || !vol) {
        err = "Controle de volume do endpoint indisponivel.";
        return false;
    }
    const float scalar = float(std::clamp(volume0to100, 0.0, 100.0) / 100.0);
    if (FAILED(vol->SetMasterVolumeLevelScalar(scalar, nullptr))) {
        err = "Falha ao ajustar volume do Windows.";
        return false;
    }
    return true;
}

bool WindowsAudioManager::applyEndpointMute(bool capture, bool muted, std::string& err) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        err = "Core Audio indisponivel.";
        return false;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(capture ? eCapture : eRender, eMultimedia, dev.put())) || !dev) {
        err = capture ? "Microfone padrao indisponivel." : "Dispositivo de saida de audio indisponivel.";
        return false;
    }
    ComPtr<IAudioEndpointVolume> vol;
    if (FAILED(dev->Activate(kIidIAudioEndpointVolume, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(vol.put()))) || !vol) {
        err = "Controle de mudo do endpoint indisponivel.";
        return false;
    }
    if (FAILED(vol->SetMute(muted ? TRUE : FALSE, nullptr))) {
        err = "Falha ao alterar estado mudo do Windows.";
        return false;
    }
    return true;
}

double WindowsAudioManager::queryAppVolumeCom(const std::string& targetName, int64_t targetPid) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        return -1.0;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.put())) || !dev) return -1.0;
    ComPtr<IAudioSessionManager2> mgr;
    if (FAILED(dev->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(mgr.put()))) || !mgr) return -1.0;
    ComPtr<IAudioSessionEnumerator> list;
    if (FAILED(mgr->GetSessionEnumerator(list.put())) || !list) return -1.0;

    int count = 0;
    if (FAILED(list->GetCount(&count))) return -1.0;
    const std::wstring wanted = toLowerWide(utf8ToWide(targetName));

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(list->GetSession(i, ctrl.put())) || !ctrl) continue;
        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2, reinterpret_cast<void**>(ctrl2.put()))) || !ctrl2) continue;
        DWORD pid = 0;
        if (FAILED(ctrl2->GetProcessId(&pid)) || pid == 0) continue;
        if (!matchesProcessTarget(pid, wanted, targetPid)) continue;

        ComPtr<ISimpleAudioVolume> sav;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume, reinterpret_cast<void**>(sav.put()))) && sav) {
            float scalar = 0.0f;
            if (SUCCEEDED(sav->GetMasterVolume(&scalar))) {
                return std::clamp(double(scalar) * 100.0, 0.0, 100.0);
            }
        }
    }
    return -1.0;
}

bool WindowsAudioManager::setAppVolumeCom(const std::string& targetName, int64_t targetPid,
                                          double volume0to100, std::string& err) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        err = "Core Audio indisponivel.";
        return false;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.put())) || !dev) return false;
    ComPtr<IAudioSessionManager2> mgr;
    if (FAILED(dev->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(mgr.put()))) || !mgr) return false;
    ComPtr<IAudioSessionEnumerator> list;
    if (FAILED(mgr->GetSessionEnumerator(list.put())) || !list) return false;

    int count = 0;
    if (FAILED(list->GetCount(&count))) return false;
    const std::wstring wanted = toLowerWide(utf8ToWide(targetName));
    const float scalar = float(std::clamp(volume0to100, 0.0, 100.0) / 100.0);
    bool matched = false;

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(list->GetSession(i, ctrl.put())) || !ctrl) continue;
        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2, reinterpret_cast<void**>(ctrl2.put()))) || !ctrl2) continue;
        DWORD pid = 0;
        if (FAILED(ctrl2->GetProcessId(&pid)) || pid == 0) continue;
        if (!matchesProcessTarget(pid, wanted, targetPid)) continue;

        ComPtr<ISimpleAudioVolume> sav;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume, reinterpret_cast<void**>(sav.put()))) && sav) {
            if (SUCCEEDED(sav->SetMasterVolume(scalar, nullptr))) {
                matched = true;
            }
        }
    }
    return matched;
}

bool WindowsAudioManager::queryAppMutedCom(const std::string& targetName, int64_t targetPid) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        return false;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.put())) || !dev) return false;
    ComPtr<IAudioSessionManager2> mgr;
    if (FAILED(dev->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(mgr.put()))) || !mgr) return false;
    ComPtr<IAudioSessionEnumerator> list;
    if (FAILED(mgr->GetSessionEnumerator(list.put())) || !list) return false;

    int count = 0;
    if (FAILED(list->GetCount(&count))) return false;
    const std::wstring wanted = toLowerWide(utf8ToWide(targetName));

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(list->GetSession(i, ctrl.put())) || !ctrl) continue;
        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2, reinterpret_cast<void**>(ctrl2.put()))) || !ctrl2) continue;
        DWORD pid = 0;
        if (FAILED(ctrl2->GetProcessId(&pid)) || pid == 0) continue;
        if (!matchesProcessTarget(pid, wanted, targetPid)) continue;

        ComPtr<ISimpleAudioVolume> sav;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume, reinterpret_cast<void**>(sav.put()))) && sav) {
            BOOL muted = FALSE;
            if (SUCCEEDED(sav->GetMute(&muted))) {
                return muted != FALSE;
            }
        }
    }
    return false;
}

bool WindowsAudioManager::setAppMutedCom(const std::string& targetName, int64_t targetPid,
                                         bool muted, std::string& err) const {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator, reinterpret_cast<void**>(enumerator.put()))) || !enumerator) {
        err = "Core Audio indisponivel.";
        return false;
    }
    ComPtr<IMMDevice> dev;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.put())) || !dev) return false;
    ComPtr<IAudioSessionManager2> mgr;
    if (FAILED(dev->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(mgr.put()))) || !mgr) return false;
    ComPtr<IAudioSessionEnumerator> list;
    if (FAILED(mgr->GetSessionEnumerator(list.put())) || !list) return false;

    int count = 0;
    if (FAILED(list->GetCount(&count))) return false;
    const std::wstring wanted = toLowerWide(utf8ToWide(targetName));
    bool matched = false;

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(list->GetSession(i, ctrl.put())) || !ctrl) continue;
        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2, reinterpret_cast<void**>(ctrl2.put()))) || !ctrl2) continue;
        DWORD pid = 0;
        if (FAILED(ctrl2->GetProcessId(&pid)) || pid == 0) continue;
        if (!matchesProcessTarget(pid, wanted, targetPid)) continue;

        ComPtr<ISimpleAudioVolume> sav;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume, reinterpret_cast<void**>(sav.put()))) && sav) {
            if (SUCCEEDED(sav->SetMute(muted ? TRUE : FALSE, nullptr))) {
                matched = true;
            }
        }
    }
    return matched;
}

AudioSystemSnapshot WindowsAudioManager::snapshot() const {
    ensureComWorkerStarted();
    AudioSystemSnapshot out;
    {
        std::lock_guard lock(sysMutex_);
        out = sysSnapshot_;
        if (!lastError_.empty()) out.lastError = lastError_;
    }
    int64_t active = 0;
    {
        std::lock_guard vlock(voicesMutex_);
        for (const auto& v : voices_) {
            if (v && v->playing && !v->paused) ++active;
        }
    }
    out.activeVoices = active;
    return out;
}

bool WindowsAudioManager::setVolume(double volume0to100) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = applyEndpointVolume(false, volume0to100, err);
    });
    std::lock_guard lock(sysMutex_);
    if (ok) {
        sysSnapshot_.volume = std::clamp(volume0to100, 0.0, 100.0);
        lastError_.clear();
    } else {
        lastError_ = err;
    }
    return ok;
}

bool WindowsAudioManager::setMuted(bool muted) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = applyEndpointMute(false, muted, err);
    });
    std::lock_guard lock(sysMutex_);
    if (ok) {
        sysSnapshot_.muted = muted;
        lastError_.clear();
    } else {
        lastError_ = err;
    }
    return ok;
}

bool WindowsAudioManager::setMicVolume(double volume0to100) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = applyEndpointVolume(true, volume0to100, err);
    });
    std::lock_guard lock(sysMutex_);
    if (ok) {
        sysSnapshot_.micVolume = std::clamp(volume0to100, 0.0, 100.0);
        lastError_.clear();
    } else {
        lastError_ = err;
    }
    return ok;
}

bool WindowsAudioManager::setMicMuted(bool muted) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = applyEndpointMute(true, muted, err);
    });
    std::lock_guard lock(sysMutex_);
    if (ok) {
        sysSnapshot_.micMuted = muted;
        lastError_.clear();
    } else {
        lastError_ = err;
    }
    return ok;
}

double WindowsAudioManager::appVolume(const std::string& targetName, int64_t targetPid) const {
    ensureComWorkerStarted();
    double result = -1.0;
    runComSync([&] {
        result = queryAppVolumeCom(targetName, targetPid);
    });
    return result;
}

bool WindowsAudioManager::setAppVolume(const std::string& targetName, int64_t targetPid, double volume0to100) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = setAppVolumeCom(targetName, targetPid, volume0to100, err);
    });
    if (!err.empty()) {
        std::lock_guard lock(sysMutex_);
        lastError_ = err;
    }
    return ok;
}

bool WindowsAudioManager::appMuted(const std::string& targetName, int64_t targetPid) const {
    ensureComWorkerStarted();
    bool result = false;
    runComSync([&] {
        result = queryAppMutedCom(targetName, targetPid);
    });
    return result;
}

bool WindowsAudioManager::setAppMuted(const std::string& targetName, int64_t targetPid, bool muted) {
    ensureComWorkerStarted();
    bool ok = false;
    std::string err;
    runComSync([&] {
        ok = setAppMutedCom(targetName, targetPid, muted, err);
    });
    if (!err.empty()) {
        std::lock_guard lock(sysMutex_);
        lastError_ = err;
    }
    return ok;
}

bool WindowsAudioManager::decodeAudioFile(const std::string& utf8Path, AudioPcmBuffer& out, std::string& error) const {
    std::string wavErr;
    if (decodeWavFile(utf8Path, out, wavErr)) {
        error.clear();
        return true;
    }
    // Check if the file exists before trying Media Foundation so missing files report clearly.
    const std::wstring wpath = utf8ToWide(utf8Path);
    if (wpath.empty() || GetFileAttributesW(wpath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = "Arquivo de audio nao encontrado: " + utf8Path;
        return false;
    }
    std::string mfErr;
    if (decodeViaMediaFoundation(utf8Path, out, mfErr)) {
        error.clear();
        return true;
    }
    error = !mfErr.empty() ? mfErr : wavErr;
    return false;
}

bool WindowsAudioManager::playFile(const std::string& utf8Path, double volume0to100, double panMinus100to100) {
    AudioPcmBuffer decoded;
    std::string err;
    if (!decodeAudioFile(utf8Path, decoded, err)) {
        std::lock_guard lock(sysMutex_);
        lastError_ = err;
        return false;
    }
    return playPcm(decoded.samples.data(), decoded.samples.size(),
                   decoded.sampleRate, decoded.channels, volume0to100, panMinus100to100);
}

bool WindowsAudioManager::playPcm(const int16_t* samples, size_t sampleCount, int sampleRate, int channels,
                                  double volume0to100, double panMinus100to100) {
    if (!samples || sampleCount == 0 || (channels != 1 && channels != 2) ||
        sampleRate < 4000 || sampleRate > 192000 || sampleCount > MaxDecodedSamples) {
        std::lock_guard lock(sysMutex_);
        lastError_ = "Buffer PCM invalido.";
        return false;
    }
    ensureMixerStarted();
    auto pcm = std::make_shared<AudioPcmBuffer>();
    pcm->sampleRate = sampleRate;
    pcm->channels = channels;
    pcm->samples.assign(samples, samples + sampleCount);

    auto voice = std::make_shared<Voice>();
    voice->pcm = std::move(pcm);
    voice->volume = std::clamp(volume0to100, 0.0, 100.0);
    voice->pan = std::clamp(panMinus100to100, -100.0, 100.0);
    voice->speed = 1.0;
    voice->playing = true;
    voice->paused = false;
    voice->looping = false;
    voice->fireAndForget = true;

    registerVoice(voice);
    std::lock_guard lock(sysMutex_);
    lastError_.clear();
    return true;
}

void WindowsAudioManager::stopAll() noexcept {
    std::lock_guard lock(voicesMutex_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const std::shared_ptr<Voice>& v) {
        if (!v) return true;
        if (v->fireAndForget) return true;
        v->playing = false;
        v->paused = false;
        v->framePos = 0.0;
        return false;
    }), voices_.end());
}

void WindowsAudioManager::setExecutionPaused(bool paused) noexcept {
    executionPaused_.store(paused);
}

std::shared_ptr<SoundHandle> WindowsAudioManager::createSound() {
    return std::make_shared<WindowsSoundHandle>(shared_from_this());
}

void WindowsAudioManager::registerVoice(const std::shared_ptr<Voice>& voice) {
    std::lock_guard lock(voicesMutex_);
    if (voices_.size() >= MaxActiveVoices) {
        // Evict the oldest fire-and-forget voice if mixer reaches voice cap.
        auto it = std::find_if(voices_.begin(), voices_.end(), [](const std::shared_ptr<Voice>& v) {
            return !v || v->fireAndForget;
        });
        if (it != voices_.end()) voices_.erase(it);
    }
    voices_.push_back(voice);
}

void WindowsAudioManager::unregisterVoice(const Voice* voice) noexcept {
    std::lock_guard lock(voicesMutex_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [voice](const std::shared_ptr<Voice>& v) {
        return !v || v.get() == voice;
    }), voices_.end());
}

void WindowsAudioManager::mixBlock(int16_t* interleavedStereo, size_t frames) {
    std::array<double, MixBufferFrames * MixChannels> accum{};
    const size_t nFrames = std::min(frames, MixBufferFrames);

    if (!executionPaused_.load()) {
        std::lock_guard lock(voicesMutex_);
        for (auto it = voices_.begin(); it != voices_.end();) {
            auto& v = *it;
            if (!v) {
                it = voices_.erase(it);
                continue;
            }
            if (!v->playing || v->paused || !v->pcm || v->pcm->frameCount() == 0) {
                if (v->fireAndForget && !v->playing) {
                    it = voices_.erase(it);
                } else {
                    ++it;
                }
                continue;
            }

            const auto& pcm = *v->pcm;
            const size_t totalFrames = pcm.frameCount();
            const double totalFramesD = double(totalFrames);
            const double step = (double(pcm.sampleRate) / double(MixSampleRate)) * std::clamp(v->speed, 0.25, 4.0);
            const double gain = std::clamp(v->volume, 0.0, 100.0) / 100.0;
            const double panNorm = std::clamp(v->pan, -100.0, 100.0) / 100.0;
            const double leftGain = gain * (panNorm <= 0.0 ? 1.0 : (1.0 - panNorm));
            const double rightGain = gain * (panNorm >= 0.0 ? 1.0 : (1.0 + panNorm));

            for (size_t i = 0; i < nFrames; ++i) {
                if (v->framePos >= totalFramesD) {
                    if (v->looping && totalFrames > 0) {
                        v->framePos = std::fmod(v->framePos, totalFramesD);
                    } else {
                        v->playing = false;
                        v->framePos = 0.0;
                        break;
                    }
                }
                const size_t idx0 = std::min<size_t>(size_t(v->framePos), totalFrames - 1);
                size_t idx1 = idx0 + 1;
                if (idx1 >= totalFrames) {
                    idx1 = v->looping ? 0 : (totalFrames - 1);
                }
                const double frac = v->framePos - std::floor(v->framePos);

                double sL = 0.0;
                double sR = 0.0;
                if (pcm.channels == 1) {
                    const double a = double(pcm.samples[idx0]);
                    const double b = double(pcm.samples[idx1]);
                    const double s = a + (b - a) * frac;
                    sL = s;
                    sR = s;
                } else {
                    const double aL = double(pcm.samples[idx0 * 2]);
                    const double bL = double(pcm.samples[idx1 * 2]);
                    const double aR = double(pcm.samples[idx0 * 2 + 1]);
                    const double bR = double(pcm.samples[idx1 * 2 + 1]);
                    sL = aL + (bL - aL) * frac;
                    sR = aR + (bR - aR) * frac;
                }

                accum[i * 2] += sL * leftGain;
                accum[i * 2 + 1] += sR * rightGain;
                v->framePos += step;
            }

            if (v->fireAndForget && !v->playing) {
                it = voices_.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (size_t i = 0; i < nFrames * MixChannels; ++i) {
        const long sample = std::lround(accum[i]);
        interleavedStereo[i] = int16_t(std::clamp<long>(sample, -32768, 32767));
    }
}

void WindowsAudioManager::mixerThreadMain() {
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = MixChannels;
    wf.nSamplesPerSec = MixSampleRate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = WORD(wf.nChannels * (wf.wBitsPerSample / 8));
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

    HANDLE doneEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT waveOut = nullptr;
    const MMRESULT openRes = doneEvent
        ? waveOutOpen(&waveOut, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(doneEvent), 0, CALLBACK_EVENT)
        : MMSYSERR_ERROR;

    if (openRes != MMSYSERR_NOERROR || !waveOut) {
        if (doneEvent) CloseHandle(doneEvent);
        // Silent virtual-clock fallback when no audio output hardware is present (e.g., headless CI/VM).
        std::array<int16_t, MixBufferFrames * MixChannels> scratch{};
        while (!mixerStop_.load()) {
            mixBlock(scratch.data(), MixBufferFrames);
            std::this_thread::sleep_for(std::chrono::milliseconds(23));
        }
        return;
    }

    std::array<std::array<int16_t, MixBufferFrames * MixChannels>, MixBufferCount> buffers{};
    std::array<WAVEHDR, MixBufferCount> headers{};

    for (size_t i = 0; i < MixBufferCount; ++i) {
        headers[i].lpData = reinterpret_cast<LPSTR>(buffers[i].data());
        headers[i].dwBufferLength = DWORD(buffers[i].size() * sizeof(int16_t));
        waveOutPrepareHeader(waveOut, &headers[i], sizeof(WAVEHDR));
        mixBlock(buffers[i].data(), MixBufferFrames);
        waveOutWrite(waveOut, &headers[i], sizeof(WAVEHDR));
    }

    while (!mixerStop_.load()) {
        WaitForSingleObject(doneEvent, 30);
        if (mixerStop_.load()) break;
        for (size_t i = 0; i < MixBufferCount; ++i) {
            if (headers[i].dwFlags & WHDR_DONE) {
                mixBlock(buffers[i].data(), MixBufferFrames);
                waveOutWrite(waveOut, &headers[i], sizeof(WAVEHDR));
            }
        }
    }

    waveOutReset(waveOut);
    for (size_t i = 0; i < MixBufferCount; ++i) {
        waveOutUnprepareHeader(waveOut, &headers[i], sizeof(WAVEHDR));
    }
    waveOutClose(waveOut);
    CloseHandle(doneEvent);
}

} // namespace pie
