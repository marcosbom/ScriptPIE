#include "WindowsFfb.h"
#include "Core/VirtualJoy.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace pie {
namespace {

using Clock = std::chrono::steady_clock;
constexpr double pi = 3.14159265358979323846;

template <class T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ComPtr(ComPtr&& o) noexcept : ptr(o.ptr) { o.ptr = nullptr; }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) { reset(); ptr = o.ptr; o.ptr = nullptr; }
        return *this;
    }
    void reset() noexcept { if (ptr) { ptr->Release(); ptr = nullptr; } }
    T* operator->() const noexcept { return ptr; }
    explicit operator bool() const noexcept { return ptr != nullptr; }
};

std::string normalizeHidPath(std::string s) {
    s = lower(std::move(s));
    if (s.rfind("\\\\.\\", 0) == 0) s[2] = '?';
    return s;
}

std::string stripGuidSuffix(const std::string& path) {
    const auto pos = path.rfind("#{");
    return pos == std::string::npos ? path : path.substr(0, pos);
}

std::string wideToAsciiLower(const wchar_t* wide) {
    if (!wide || !*wide) return {};
    std::string out;
    for (const wchar_t* p = wide; *p; ++p) {
        if (*p < 128) out.push_back(char(*p));
    }
    return normalizeHidPath(std::move(out));
}

int effectKindFromGuid(REFGUID guid) {
    if (guid == GUID_ConstantForce) return 1;
    if (guid == GUID_RampForce) return 2;
    if (guid == GUID_Square) return 3;
    if (guid == GUID_Sine) return 4;
    if (guid == GUID_Triangle) return 5;
    if (guid == GUID_SawtoothUp) return 6;
    if (guid == GUID_SawtoothDown) return 7;
    if (guid == GUID_Spring) return 8;
    if (guid == GUID_Damper) return 9;
    if (guid == GUID_Inertia) return 10;
    if (guid == GUID_Friction) return 11;
    if (guid == GUID_CustomForce) return 12;
    return 0;
}

const GUID* guidForEffectKind(int64_t kind) {
    switch (kind) {
    case 1: return &GUID_ConstantForce;
    case 2: return &GUID_RampForce;
    case 3: return &GUID_Square;
    case 4: return &GUID_Sine;
    case 5: return &GUID_Triangle;
    case 6: return &GUID_SawtoothUp;
    case 7: return &GUID_SawtoothDown;
    case 8: return &GUID_Spring;
    case 9: return &GUID_Damper;
    case 10: return &GUID_Inertia;
    case 11: return &GUID_Friction;
    case 12: return &GUID_CustomForce;
    default: return nullptr;
    }
}

bool isConditionKind(int64_t kind) { return kind >= 8 && kind <= 11; }
bool isPeriodicKind(int64_t kind) { return kind >= 3 && kind <= 7; }

std::string formatHresult(const char* op, HRESULT hr) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s (HRESULT 0x%08lX)", op, static_cast<unsigned long>(hr));
    return buf;
}

bool sameSpecParams(const FfbEffectSpec& a, const FfbEffectSpec& b) {
    return a.type == b.type && a.duration == b.duration && a.period == b.period &&
           a.magnitude == b.magnitude && a.direction == b.direction && a.phase == b.phase &&
           a.gain == b.gain && a.offset == b.offset && a.startMagnitude == b.startMagnitude &&
           a.endMagnitude == b.endMagnitude && a.attackLevel == b.attackLevel &&
           a.attackTime == b.attackTime && a.fadeLevel == b.fadeLevel && a.fadeTime == b.fadeTime &&
           a.conditions[0] == b.conditions[0] && a.conditions[1] == b.conditions[1];
}

struct EnumCandidate {
    GUID instance{};
    uint16_t vid = 0, pid = 0;
    std::string path;
    std::string shortPath;
};

struct ActiveEffect {
    ComPtr<IDirectInputEffect> handle;
    FfbEffectSpec spec;
    bool playing = false;
};

struct SlotEntry {
    bool connected = false;
    std::string hidPath;
    uint16_t vid = 0, pid = 0;
    bool hasGuid = false;
    GUID instance{};
    FfbCaps caps;
    std::vector<DWORD> actuatorOffsets;

    ComPtr<IDirectInputDevice8W> device;
    bool acquired = false;
    std::string status = "Unavailable";
    std::string lastError;
    Clock::time_point retryAfter{};

    bool appliedEnabled = true;
    bool appliedPaused = false;
    bool scriptPaused = false;
    double appliedGain = -1.0;
    bool appliedAutoCenter = false;
    bool appliedGlobalInit = false;
    uint64_t appliedResetRev = 0;
    uint64_t appliedStopAllRev = 0;

    ComPtr<IDirectInputEffect> directEffect;
    double directX = 0.0, directY = 0.0;
    bool directPlaying = false;

    std::map<int, ActiveEffect> effects;
};

} // namespace

struct WindowsFfbManager::Impl {
    std::mutex mutex;
    HWND hwnd = nullptr;
    ComPtr<IDirectInput8W> dinput;
    bool executionPaused = false;
    std::map<int, SlotEntry> slots;

    ~Impl() {
        releaseAllLocked();
        dinput.reset();
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }

    bool ensureDirectInput() {
        if (!hwnd) {
            hwnd = CreateWindowExW(0, L"STATIC", L"ScriptPIE FFB", WS_OVERLAPPED, 0, 0, 16, 16,
                                   nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        }
        if (!hwnd) return false;
        if (!dinput) {
            if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION,
                                          IID_IDirectInput8W, reinterpret_cast<void**>(&dinput.ptr), nullptr))) {
                dinput.reset();
                return false;
            }
        }
        return true;
    }

    std::vector<EnumCandidate> enumerateFfbDevices() {
        std::vector<EnumCandidate> result;
        if (!ensureDirectInput()) return result;

        struct Ctx {
            IDirectInput8W* di;
            std::vector<EnumCandidate>* list;
        } ctx{dinput.ptr, &result};

        auto cb = [](const DIDEVICEINSTANCEW* dev, void* raw) -> BOOL {
            auto* c = static_cast<Ctx*>(raw);
            EnumCandidate item;
            item.instance = dev->guidInstance;
            item.vid = uint16_t(dev->guidProduct.Data1 & 0xFFFFu);
            item.pid = uint16_t((dev->guidProduct.Data1 >> 16) & 0xFFFFu);

            ComPtr<IDirectInputDevice8W> probe;
            if (SUCCEEDED(c->di->CreateDevice(dev->guidInstance, &probe.ptr, nullptr))) {
                DIPROPGUIDANDPATH gp{};
                gp.diph.dwSize = sizeof(gp);
                gp.diph.dwHeaderSize = sizeof(DIPROPHEADER);
                gp.diph.dwObj = 0;
                gp.diph.dwHow = DIPH_DEVICE;
                if (SUCCEEDED(probe->GetProperty(DIPROP_GUIDANDPATH, &gp.diph))) {
                    item.path = wideToAsciiLower(gp.wszPath);
                    item.shortPath = stripGuidSuffix(item.path);
                }
            }
            c->list->push_back(std::move(item));
            return DIENUM_CONTINUE;
        };

        dinput->EnumDevices(DI8DEVCLASS_GAMECTRL, cb, &ctx, DIEDFL_ATTACHEDONLY | DIEDFL_FORCEFEEDBACK);
        return result;
    }

    bool probeCapabilities(const GUID& guid, FfbCaps& caps, std::vector<DWORD>& actuators) {
        caps = {};
        actuators.clear();
        if (!ensureDirectInput()) return false;
        ComPtr<IDirectInputDevice8W> dev;
        if (FAILED(dinput->CreateDevice(guid, &dev.ptr, nullptr))) return false;
        if (FAILED(dev->SetDataFormat(&c_dfDIJoystick2))) return false;

        DIDEVCAPS diCaps{};
        diCaps.dwSize = sizeof(diCaps);
        if (FAILED(dev->GetCapabilities(&diCaps)) || !(diCaps.dwFlags & DIDC_FORCEFEEDBACK)) return false;

        auto objCb = [](const DIDEVICEOBJECTINSTANCEW* obj, void* raw) -> BOOL {
            auto* list = static_cast<std::vector<DWORD>*>(raw);
            if ((obj->dwFlags & DIDOI_FFACTUATOR) && list->size() < 2) {
                list->push_back(obj->dwOfs);
            }
            return DIENUM_CONTINUE;
        };
        dev->EnumObjects(objCb, &actuators, DIDFT_AXIS);
        if (actuators.empty()) {
            // Fallback for drivers that report DIDC_FORCEFEEDBACK without DIDOI_FFACTUATOR flags on axes.
            actuators.push_back(DIJOFS_X);
        }

        auto effCb = [](const DIEFFECTINFOW* info, void* raw) -> BOOL {
            auto* bits = static_cast<std::bitset<16>*>(raw);
            if (int kind = effectKindFromGuid(info->guid); kind >= 1 && kind <= 12) {
                bits->set(size_t(kind));
            }
            return DIENUM_CONTINUE;
        };
        dev->EnumEffects(effCb, &caps.effects, DIEFT_ALL);
        if (caps.effects.none()) return false;

        caps.supported = true;
        caps.axisCount = int(std::min<size_t>(actuators.size(), 2));
        return true;
    }

    void releaseSlotEffects(SlotEntry& s) noexcept {
        if (s.directEffect) {
            try { s.directEffect->Stop(); } catch (...) {}
            try { s.directEffect->Unload(); } catch (...) {}
            s.directEffect.reset();
        }
        s.directPlaying = false;
        s.directX = s.directY = 0.0;
        for (auto& [id, active] : s.effects) {
            if (active.handle) {
                try { active.handle->Stop(); } catch (...) {}
                try { active.handle->Unload(); } catch (...) {}
                active.handle.reset();
            }
        }
        s.effects.clear();
    }

    void releaseSlotSession(SlotEntry& s) noexcept {
        releaseSlotEffects(s);
        if (s.device) {
            if (s.acquired) {
                try { s.device->SendForceFeedbackCommand(DISFFC_STOPALL); } catch (...) {}
                try { s.device->Unacquire(); } catch (...) {}
            }
            s.device.reset();
        }
        s.acquired = false;
        s.appliedGlobalInit = false;
        s.appliedPaused = false;
        s.scriptPaused = false;
        s.appliedEnabled = true;
        s.appliedGain = -1.0;
        s.appliedAutoCenter = false;
        if (!s.connected) s.status = "Disconnected";
        else s.status = s.caps.supported ? "Ready" : "Unavailable";
    }

    void releaseAllLocked() noexcept {
        executionPaused = false;
        for (auto& [slot, entry] : slots) releaseSlotSession(entry);
    }

    bool setAutoCenter(IDirectInputDevice8W* dev, bool enable) {
        DIPROPDWORD prop{};
        prop.diph.dwSize = sizeof(prop);
        prop.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        prop.diph.dwObj = 0;
        prop.diph.dwHow = DIPH_DEVICE;
        prop.dwData = enable ? DIPROPAUTOCENTER_ON : DIPROPAUTOCENTER_OFF;
        return SUCCEEDED(dev->SetProperty(DIPROP_AUTOCENTER, &prop.diph));
    }

    bool setGain(IDirectInputDevice8W* dev, double gain) {
        DIPROPDWORD prop{};
        prop.diph.dwSize = sizeof(prop);
        prop.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        prop.diph.dwObj = 0;
        prop.diph.dwHow = DIPH_DEVICE;
        prop.dwData = DWORD(std::clamp(std::lround(gain * 10000.0), 0L, 10000L));
        return SUCCEEDED(dev->SetProperty(DIPROP_FFGAIN, &prop.diph));
    }

    bool ensureAcquired(SlotEntry& s, bool autoCenter, std::string& error) {
        if (s.acquired && s.device) return true;
        const auto now = Clock::now();
        if (now < s.retryAfter) {
            error = s.lastError;
            return false;
        }
        if (!s.hasGuid || !ensureDirectInput()) {
            s.status = "Unavailable";
            return false;
        }
        if (!s.device) {
            HRESULT hr = dinput->CreateDevice(s.instance, &s.device.ptr, nullptr);
            if (FAILED(hr)) {
                s.lastError = formatHresult("CreateDevice FFB falhou", hr);
                s.status = "Error";
                s.retryAfter = now + std::chrono::milliseconds(250);
                error = s.lastError;
                return false;
            }
            hr = s.device->SetDataFormat(&c_dfDIJoystick2);
            if (FAILED(hr)) {
                s.device.reset();
                s.lastError = formatHresult("SetDataFormat FFB falhou", hr);
                s.status = "Error";
                s.retryAfter = now + std::chrono::milliseconds(250);
                error = s.lastError;
                return false;
            }
            hr = s.device->SetCooperativeLevel(hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
            if (FAILED(hr)) {
                s.device.reset();
                s.lastError = formatHresult("SetCooperativeLevel FFB falhou", hr);
                s.status = "Lost";
                s.retryAfter = now + std::chrono::milliseconds(250);
                error = s.lastError;
                return false;
            }
        }
        setAutoCenter(s.device.ptr, autoCenter);
        s.appliedAutoCenter = autoCenter;
        HRESULT hr = s.device->Acquire();
        if (FAILED(hr)) {
            s.lastError = formatHresult("Acquire FFB falhou", hr);
            s.status = (hr == DIERR_OTHERAPPHASPRIO || hr == DIERR_INPUTLOST) ? "Lost" : "Error";
            s.retryAfter = now + std::chrono::milliseconds(250);
            error = s.lastError;
            return false;
        }
        s.acquired = true;
        s.status = "Acquired";
        s.lastError.clear();
        s.device->SendForceFeedbackCommand(DISFFC_RESET);
        s.device->SendForceFeedbackCommand(DISFFC_SETACTUATORSON);
        s.appliedEnabled = true;
        s.appliedPaused = false;
        s.appliedGain = -1.0;
        s.appliedGlobalInit = true;
        return true;
    }

    template <class Fn>
    HRESULT withReacquire(SlotEntry& s, Fn&& fn) {
        HRESULT hr = fn();
        if ((hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) && s.device) {
            if (SUCCEEDED(s.device->Acquire())) {
                hr = fn();
            } else {
                s.acquired = false;
                s.status = "Lost";
                s.retryAfter = Clock::now() + std::chrono::milliseconds(250);
            }
        }
        return hr;
    }

    bool syncDirectForce(SlotEntry& s, const FfbOutputFrame& frame, std::string& error) {
        if (!s.caps.effects[1] || s.actuatorOffsets.empty()) return true;
        const int axesCount = int(std::min<size_t>(s.actuatorOffsets.size(), 2));
        const double fx = frame.forceX;
        const double fy = axesCount >= 2 ? frame.forceY : 0.0;
        const bool nonZero = std::abs(fx) >= 1e-9 || std::abs(fy) >= 1e-9;

        if (!nonZero) {
            if (s.directPlaying && s.directEffect) {
                withReacquire(s, [&] { return s.directEffect->Stop(); });
                s.directPlaying = false;
            }
            s.directX = s.directY = 0.0;
            return true;
        }

        const bool changed = !s.directEffect || std::abs(fx - s.directX) >= 1e-6 || std::abs(fy - s.directY) >= 1e-6;
        if (changed) {
            DWORD axes[2]{s.actuatorOffsets[0], axesCount >= 2 ? s.actuatorOffsets[1] : 0};
            LONG dir[2]{1, 0};
            DICONSTANTFORCE cf{};
            if (axesCount == 1) {
                cf.lMagnitude = LONG(std::clamp(std::lround(fx * 10000.0), -10000L, 10000L));
                dir[0] = 1;
            } else {
                const double mag = std::min(1.0, std::hypot(fx, fy));
                cf.lMagnitude = LONG(std::clamp(std::lround(mag * 10000.0), 0L, 10000L));
                dir[0] = LONG(std::clamp(std::lround(fx * 10000.0), -10000L, 10000L));
                dir[1] = LONG(std::clamp(std::lround(fy * 10000.0), -10000L, 10000L));
            }
            DIEFFECT spec{};
            spec.dwSize = sizeof(spec);
            spec.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
            spec.dwDuration = INFINITE;
            spec.dwGain = DI_FFNOMINALMAX;
            spec.dwTriggerButton = DIEB_NOTRIGGER;
            spec.cAxes = DWORD(axesCount);
            spec.rgdwAxes = axes;
            spec.rglDirection = dir;
            spec.cbTypeSpecificParams = sizeof(cf);
            spec.lpvTypeSpecificParams = &cf;

            HRESULT hr = S_OK;
            if (!s.directEffect) {
                hr = withReacquire(s, [&] {
                    return s.device->CreateEffect(GUID_ConstantForce, &spec, &s.directEffect.ptr, nullptr);
                });
            } else {
                hr = withReacquire(s, [&] {
                    return s.directEffect->SetParameters(&spec, DIEP_DIRECTION | DIEP_TYPESPECIFICPARAMS | DIEP_NORESTART);
                });
                if (hr == DIERR_NOTDOWNLOADED) {
                    withReacquire(s, [&] { return s.directEffect->Download(); });
                    hr = withReacquire(s, [&] {
                        return s.directEffect->SetParameters(&spec, DIEP_DIRECTION | DIEP_TYPESPECIFICPARAMS | DIEP_NORESTART);
                    });
                }
            }
            if (FAILED(hr)) {
                error = formatHresult("DirectForce falhou", hr);
                return false;
            }
            s.directX = fx;
            s.directY = fy;
        }
        if (!s.directPlaying && s.directEffect) {
            HRESULT hr = withReacquire(s, [&] { return s.directEffect->Start(INFINITE, 0); });
            if (FAILED(hr)) {
                error = formatHresult("Start DirectForce falhou", hr);
                return false;
            }
            s.directPlaying = true;
        }
        return true;
    }

    bool syncManualEffect(SlotEntry& s, int id, const FfbEffectSpec& spec, std::string& error) {
        auto existing = s.effects.find(id);
        if (spec.type < 1 || spec.type > 12 || !s.caps.effects[size_t(spec.type)] || s.actuatorOffsets.empty()) {
            // Silently ignore unsupported effect kinds.
            if (existing != s.effects.end()) {
                if (existing->second.handle) {
                    withReacquire(s, [&] { return existing->second.handle->Stop(); });
                    existing->second.handle->Unload();
                }
                s.effects.erase(existing);
            }
            return true;
        }
        const GUID* guid = guidForEffectKind(spec.type);
        if (!guid) return true;

        if (existing != s.effects.end() && existing->second.spec.type != spec.type) {
            if (existing->second.handle) {
                withReacquire(s, [&] { return existing->second.handle->Stop(); });
                existing->second.handle->Unload();
            }
            s.effects.erase(existing);
            existing = s.effects.end();
        }

        const int axesCount = int(std::min<size_t>(s.actuatorOffsets.size(), 2));
        DWORD axes[2]{s.actuatorOffsets[0], axesCount >= 2 ? s.actuatorOffsets[1] : 0};
        const double rad = spec.direction * pi / 180.0;
        LONG dir[2]{
            LONG(std::clamp(std::lround(std::sin(rad) * 10000.0), -10000L, 10000L)),
            LONG(std::clamp(std::lround(-std::cos(rad) * 10000.0), -10000L, 10000L))
        };
        if (axesCount == 1 && dir[0] == 0) dir[0] = 1;

        DICONSTANTFORCE cf{};
        DIRAMPFORCE rf{};
        DIPERIODIC pf{};
        DICONDITION cond[2]{};
        DIENVELOPE env{};
        const bool hasEnv = spec.attackTime > 0 || spec.fadeTime > 0;
        if (hasEnv) {
            env.dwSize = sizeof(env);
            env.dwAttackLevel = DWORD(std::clamp(std::lround(spec.attackLevel * 10000.0), 0L, 10000L));
            env.dwAttackTime = DWORD(std::clamp<int64_t>(spec.attackTime, 0, 4000000) * 1000);
            env.dwFadeLevel = DWORD(std::clamp(std::lround(spec.fadeLevel * 10000.0), 0L, 10000L));
            env.dwFadeTime = DWORD(std::clamp<int64_t>(spec.fadeTime, 0, 4000000) * 1000);
        }

        DIEFFECT di{};
        di.dwSize = sizeof(di);
        di.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
        di.dwDuration = spec.duration < 0 ? INFINITE : DWORD(std::clamp<int64_t>(spec.duration, 0, 4000000) * 1000);
        di.dwGain = DWORD(std::clamp(std::lround(spec.gain * 10000.0), 0L, 10000L));
        di.dwTriggerButton = DIEB_NOTRIGGER;
        di.cAxes = DWORD(axesCount);
        di.rgdwAxes = axes;
        di.rglDirection = dir;
        di.lpEnvelope = hasEnv ? &env : nullptr;

        if (spec.type == 1) {
            cf.lMagnitude = LONG(std::clamp(std::lround(spec.magnitude * 10000.0), -10000L, 10000L));
            di.cbTypeSpecificParams = sizeof(cf);
            di.lpvTypeSpecificParams = &cf;
        } else if (spec.type == 2) {
            rf.lStart = LONG(std::clamp(std::lround(spec.startMagnitude * 10000.0), -10000L, 10000L));
            rf.lEnd = LONG(std::clamp(std::lround(spec.endMagnitude * 10000.0), -10000L, 10000L));
            di.cbTypeSpecificParams = sizeof(rf);
            di.lpvTypeSpecificParams = &rf;
        } else if (isPeriodicKind(spec.type)) {
            pf.dwMagnitude = DWORD(std::clamp(std::lround(std::abs(spec.magnitude) * 10000.0), 0L, 10000L));
            pf.lOffset = LONG(std::clamp(std::lround(spec.offset * 10000.0), -10000L, 10000L));
            pf.dwPhase = DWORD(std::clamp(std::lround(spec.phase * 100.0), 0L, 35999L));
            pf.dwPeriod = DWORD(std::clamp<int64_t>(spec.period, 1, 4000000) * 1000);
            di.cbTypeSpecificParams = sizeof(pf);
            di.lpvTypeSpecificParams = &pf;
        } else if (isConditionKind(spec.type)) {
            auto fillCond = [](const FfbCondition& src, DICONDITION& dst) {
                dst.lOffset = LONG(std::clamp(std::lround(src.centerOffset * 10000.0), -10000L, 10000L));
                dst.lPositiveCoefficient = LONG(std::clamp(std::lround(src.positiveCoefficient * 10000.0), -10000L, 10000L));
                dst.lNegativeCoefficient = LONG(std::clamp(std::lround(src.negativeCoefficient * 10000.0), -10000L, 10000L));
                dst.dwPositiveSaturation = DWORD(std::clamp(std::lround(src.positiveSaturation * 10000.0), 0L, 10000L));
                dst.dwNegativeSaturation = DWORD(std::clamp(std::lround(src.negativeSaturation * 10000.0), 0L, 10000L));
                dst.lDeadBand = LONG(std::clamp(std::lround(src.deadBand * 10000.0), 0L, 10000L));
            };
            fillCond(spec.conditions[0], cond[0]);
            if (axesCount >= 2 && spec.conditions[1].present) {
                fillCond(spec.conditions[1], cond[1]);
                di.cbTypeSpecificParams = sizeof(DICONDITION) * 2;
            } else {
                di.cbTypeSpecificParams = sizeof(DICONDITION);
            }
            di.lpvTypeSpecificParams = cond;
        } else {
            // Custom effect without custom raw buffer is ignored silently in Phase 1.
            return true;
        }

        if (existing == s.effects.end()) {
            ActiveEffect active;
            HRESULT hr = withReacquire(s, [&] {
                return s.device->CreateEffect(*guid, &di, &active.handle.ptr, nullptr);
            });
            if (FAILED(hr)) {
                error = formatHresult("CreateEffect FFB falhou", hr);
                return false;
            }
            active.spec = spec;
            active.playing = false;
            existing = s.effects.emplace(id, std::move(active)).first;
        } else if (!sameSpecParams(existing->second.spec, spec)) {
            const DWORD flags = DIEP_DURATION | DIEP_GAIN | DIEP_DIRECTION | DIEP_TYPESPECIFICPARAMS | DIEP_ENVELOPE | DIEP_NORESTART;
            HRESULT hr = withReacquire(s, [&] { return existing->second.handle->SetParameters(&di, flags); });
            if (hr == DIERR_NOTDOWNLOADED) {
                withReacquire(s, [&] { return existing->second.handle->Download(); });
                hr = withReacquire(s, [&] { return existing->second.handle->SetParameters(&di, flags); });
            }
            if (FAILED(hr)) {
                error = formatHresult("SetParameters FFB falhou", hr);
                return false;
            }
            const auto prevRev = existing->second.spec.startRevision;
            existing->second.spec = spec;
            existing->second.spec.startRevision = prevRev;
        }

        auto& active = existing->second;
        if (spec.playing && (!active.playing || spec.startRevision != active.spec.startRevision)) {
            const DWORD iterations = spec.loops == 0 ? INFINITE : DWORD(spec.loops);
            const DWORD flags = spec.solo ? DIES_SOLO : 0;
            HRESULT hr = withReacquire(s, [&] { return active.handle->Start(iterations, flags); });
            if (FAILED(hr)) {
                error = formatHresult("Start Effect FFB falhou", hr);
                return false;
            }
            active.playing = true;
            active.spec.startRevision = spec.startRevision;
            active.spec.loops = spec.loops;
            active.spec.solo = spec.solo;
        } else if (!spec.playing && active.playing) {
            withReacquire(s, [&] { return active.handle->Stop(); });
            active.playing = false;
        }
        return true;
    }
};

WindowsFfbManager::WindowsFfbManager() : impl_(std::make_unique<Impl>()) {}
WindowsFfbManager::~WindowsFfbManager() = default;

FfbCaps WindowsFfbManager::syncSlot(int slot, bool connected, const std::string& hidPath, uint16_t vid, uint16_t pid) {
    std::lock_guard lock(impl_->mutex);
    auto& s = impl_->slots[slot];
    const auto normPath = normalizeHidPath(hidPath);
    if (!connected) {
        s.connected = false;
        s.hasGuid = false;
        s.caps = {};
        s.actuatorOffsets.clear();
        impl_->releaseSlotSession(s);
        return {};
    }
    if (s.connected && s.vid == vid && s.pid == pid && s.hidPath == normPath) {
        return s.caps;
    }
    impl_->releaseSlotSession(s);
    s.connected = true;
    s.hidPath = normPath;
    s.vid = vid;
    s.pid = pid;
    s.hasGuid = false;
    s.caps = {};
    s.actuatorOffsets.clear();
    s.status = "Unavailable";
    s.lastError.clear();

    if (isVJoyHardware(vid, pid)) return {};

    const auto candidates = impl_->enumerateFfbDevices();
    const auto shortTarget = stripGuidSuffix(normPath);

    std::set<std::string> usedGuids;
    auto guidKey = [](const GUID& g) {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                      g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
                      g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        return std::string(buf);
    };
    for (const auto& [otherSlot, other] : impl_->slots) {
        if (otherSlot != slot && other.connected && other.hasGuid) usedGuids.insert(guidKey(other.instance));
    }

    const EnumCandidate* matched = nullptr;
    if (!normPath.empty()) {
        for (const auto& c : candidates) {
            if (isVJoyHardware(c.vid, c.pid) || usedGuids.count(guidKey(c.instance))) continue;
            if (!c.path.empty() && c.path == normPath) { matched = &c; break; }
        }
        if (!matched && !shortTarget.empty()) {
            for (const auto& c : candidates) {
                if (isVJoyHardware(c.vid, c.pid) || usedGuids.count(guidKey(c.instance))) continue;
                if (!c.shortPath.empty() && c.shortPath == shortTarget) { matched = &c; break; }
            }
        }
    }
    if (!matched && vid && pid) {
        const EnumCandidate* uniqueVidPid = nullptr;
        int count = 0;
        for (const auto& c : candidates) {
            if (isVJoyHardware(c.vid, c.pid) || usedGuids.count(guidKey(c.instance))) continue;
            if (c.vid == vid && c.pid == pid) { uniqueVidPid = &c; ++count; }
        }
        if (count == 1) matched = uniqueVidPid;
    }

    if (matched && impl_->probeCapabilities(matched->instance, s.caps, s.actuatorOffsets)) {
        s.hasGuid = true;
        s.instance = matched->instance;
        s.status = "Ready";
    }
    return s.caps;
}

FfbCaps WindowsFfbManager::bindVJoyForTest(int slot) {
    std::lock_guard lock(impl_->mutex);
    auto& s = impl_->slots[slot];
    impl_->releaseSlotSession(s);
    s.connected = true;
    s.vid = VJoyVendorId;
    s.pid = VJoyProductId;
    s.hasGuid = false;
    s.caps = {};
    s.actuatorOffsets.clear();
    s.status = "Unavailable";
    s.lastError.clear();
    for (const auto& c : impl_->enumerateFfbDevices()) {
        if (isVJoyHardware(c.vid, c.pid)) {
            if (impl_->probeCapabilities(c.instance, s.caps, s.actuatorOffsets)) {
                s.hasGuid = true;
                s.instance = c.instance;
                s.hidPath = c.path;
                s.status = "Ready";
                return s.caps;
            }
        }
    }
    return {};
}

FfbSlotStatus WindowsFfbManager::status(int slot) {
    std::lock_guard lock(impl_->mutex);
    FfbSlotStatus out;
    auto it = impl_->slots.find(slot);
    if (it == impl_->slots.end()) return out;
    const auto& s = it->second;
    out.caps = s.caps;
    out.connected = s.connected;
    out.acquired = s.acquired;
    out.status = s.status;
    out.lastError = s.lastError;
    return out;
}

bool WindowsFfbManager::publish(int slot, const FfbOutputFrame& frame, std::string& error) {
    std::lock_guard lock(impl_->mutex);
    auto it = impl_->slots.find(slot);
    if (it == impl_->slots.end() || !it->second.connected || !it->second.caps.supported) {
        // Silently ignore slots that are absent or lack FFB hardware.
        return true;
    }
    auto& s = it->second;
    if (!frame.activeSession) return true;
    if (!impl_->ensureAcquired(s, frame.autoCenter, error)) return false;

    if (frame.resetRevision != s.appliedResetRev) {
        impl_->releaseSlotEffects(s);
        impl_->withReacquire(s, [&] { return s.device->SendForceFeedbackCommand(DISFFC_STOPALL); });
        s.appliedResetRev = frame.resetRevision;
        s.appliedStopAllRev = frame.stopAllRevision;
    } else if (frame.stopAllRevision != s.appliedStopAllRev) {
        impl_->withReacquire(s, [&] { return s.device->SendForceFeedbackCommand(DISFFC_STOPALL); });
        s.directPlaying = false;
        for (auto& [id, active] : s.effects) active.playing = false;
        s.appliedStopAllRev = frame.stopAllRevision;
    }

    if (frame.autoCenter != s.appliedAutoCenter) {
        s.device->Unacquire();
        impl_->setAutoCenter(s.device.ptr, frame.autoCenter);
        if (SUCCEEDED(s.device->Acquire())) s.appliedAutoCenter = frame.autoCenter;
    }

    if (std::abs(frame.gain - s.appliedGain) >= 1e-6) {
        impl_->setGain(s.device.ptr, frame.gain);
        s.appliedGain = frame.gain;
    }

    if (frame.enabled != s.appliedEnabled) {
        impl_->withReacquire(s, [&] {
            return s.device->SendForceFeedbackCommand(frame.enabled ? DISFFC_SETACTUATORSON : DISFFC_SETACTUATORSOFF);
        });
        s.appliedEnabled = frame.enabled;
    }

    s.scriptPaused = frame.paused;
    const bool effectivePaused = frame.paused || impl_->executionPaused;
    if (effectivePaused != s.appliedPaused) {
        impl_->withReacquire(s, [&] {
            return s.device->SendForceFeedbackCommand(effectivePaused ? DISFFC_PAUSE : DISFFC_CONTINUE);
        });
        s.appliedPaused = effectivePaused;
    }

    // Remove freed manual effects.
    for (auto effIt = s.effects.begin(); effIt != s.effects.end();) {
        if (!frame.effects.count(effIt->first)) {
            if (effIt->second.handle) {
                impl_->withReacquire(s, [&] { return effIt->second.handle->Stop(); });
                effIt->second.handle->Unload();
            }
            effIt = s.effects.erase(effIt);
        } else {
            ++effIt;
        }
    }

    bool ok = impl_->syncDirectForce(s, frame, error);
    for (const auto& [id, spec] : frame.effects) {
        std::string effErr;
        if (!impl_->syncManualEffect(s, id, spec, effErr)) {
            ok = false;
            if (error.empty()) error = std::move(effErr);
        }
    }
    if (!ok && !error.empty()) s.lastError = error;
    else if (ok) s.lastError.clear();
    return ok;
}

void WindowsFfbManager::setExecutionPaused(bool paused) noexcept {
    std::lock_guard lock(impl_->mutex);
    if (impl_->executionPaused == paused) return;
    impl_->executionPaused = paused;
    for (auto& [slot, s] : impl_->slots) {
        if (!s.acquired || !s.device) continue;
        if (paused && !s.appliedPaused) {
            try { s.device->SendForceFeedbackCommand(DISFFC_PAUSE); } catch (...) {}
            s.appliedPaused = true;
        } else if (!paused && s.appliedPaused && !s.scriptPaused) {
            try { s.device->SendForceFeedbackCommand(DISFFC_CONTINUE); } catch (...) {}
            s.appliedPaused = false;
        }
    }
}

void WindowsFfbManager::releaseSlot(int slot) noexcept {
    std::lock_guard lock(impl_->mutex);
    auto it = impl_->slots.find(slot);
    if (it != impl_->slots.end()) {
        impl_->releaseSlotSession(it->second);
        if (it->second.connected && it->second.caps.supported) it->second.status = "Ready";
    }
}

void WindowsFfbManager::releaseAll() noexcept {
    std::lock_guard lock(impl_->mutex);
    impl_->releaseAllLocked();
}

} // namespace pie
