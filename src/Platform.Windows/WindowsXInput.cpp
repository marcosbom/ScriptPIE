#include "WindowsXInput.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace pie {
namespace {

#pragma pack(push, 1)
struct RawXInputGamepad {
    WORD wButtons;
    BYTE bLeftTrigger;
    BYTE bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
};

struct RawXInputState {
    DWORD dwPacketNumber;
    RawXInputGamepad Gamepad;
};

struct RawXInputVibration {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
};

struct RawXInputCapabilities {
    BYTE Type;
    BYTE SubType;
    WORD Flags;
    RawXInputGamepad Gamepad;
    RawXInputVibration Vibration;
};

struct RawXInputBatteryInfo {
    BYTE BatteryType;
    BYTE BatteryLevel;
};
#pragma pack(pop)

using FnGetState = DWORD(WINAPI*)(DWORD, RawXInputState*);
using FnSetState = DWORD(WINAPI*)(DWORD, RawXInputVibration*);
using FnGetCaps = DWORD(WINAPI*)(DWORD, DWORD, RawXInputCapabilities*);
using FnGetBattery = DWORD(WINAPI*)(DWORD, BYTE, RawXInputBatteryInfo*);

constexpr WORD MaskDpadUp        = 0x0001;
constexpr WORD MaskDpadDown      = 0x0002;
constexpr WORD MaskDpadLeft      = 0x0004;
constexpr WORD MaskDpadRight     = 0x0008;
constexpr WORD MaskStart         = 0x0010;
constexpr WORD MaskBack          = 0x0020;
constexpr WORD MaskLeftThumb     = 0x0040;
constexpr WORD MaskRightThumb    = 0x0080;
constexpr WORD MaskLeftShoulder  = 0x0100;
constexpr WORD MaskRightShoulder = 0x0200;
constexpr WORD MaskGuide         = 0x0400;
constexpr WORD MaskA             = 0x1000;
constexpr WORD MaskB             = 0x2000;
constexpr WORD MaskX             = 0x4000;
constexpr WORD MaskY             = 0x8000;
constexpr WORD CapsWirelessFlag  = 0x0002;
constexpr DWORD FlagGamepad      = 0x00000001;
constexpr BYTE BatteryDevGamepad = 0x00;

constexpr std::array<WORD, XInputButtonCount> ButtonMasks{{
    MaskA, MaskB, MaskX, MaskY,
    MaskLeftShoulder, MaskRightShoulder,
    MaskLeftThumb, MaskRightThumb,
    MaskDpadUp, MaskDpadDown, MaskDpadLeft, MaskDpadRight,
    MaskStart, MaskBack, MaskGuide
}};

double normalizeStickX(SHORT raw) {
    if (raw == 0) return 0.0;
    return raw < 0 ? std::max(-1.0, double(raw) / 32768.0) : double(raw) / 32767.0;
}

double normalizeStickY(SHORT raw) {
    // Standardize Y to match Joystick.Y and Mouse.Y: -1.0 = up, +1.0 = down.
    if (raw == 0) return 0.0;
    double v = -normalizeStickX(raw);
    return v == 0.0 ? 0.0 : v;
}

double normalizeTrigger(BYTE raw) {
    return double(raw) / 255.0;
}

WORD motorWord(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    return static_cast<WORD>(std::lround(clamped * 65535.0));
}

const char* subTypeLabel(int64_t subType) {
    switch (subType) {
        case 1: return "Gamepad";
        case 2: return "Wheel";
        case 3: return "ArcadeStick";
        case 4: return "FlightStick";
        case 5: return "DancePad";
        case 6: return "Guitar";
        case 7: return "GuitarAlternate";
        case 8: return "DrumKit";
        case 11: return "GuitarBass";
        case 19: return "ArcadePad";
        default: return "XInput";
    }
}

} // namespace

WindowsXInputManager::WindowsXInputManager() {
    static constexpr const wchar_t* dllCandidates[] = {
        L"xinput1_4.dll",
        L"xinput1_3.dll",
        L"xinput9_1_0.dll"
    };
    for (const wchar_t* dll : dllCandidates) {
        module_ = LoadLibraryW(dll);
        if (module_) break;
    }
    if (!module_) return;
    getStateExFn_ = reinterpret_cast<void*>(GetProcAddress(module_, reinterpret_cast<LPCSTR>(uintptr_t(100))));
    getStateFn_ = reinterpret_cast<void*>(GetProcAddress(module_, "XInputGetState"));
    setStateFn_ = reinterpret_cast<void*>(GetProcAddress(module_, "XInputSetState"));
    getCapsFn_ = reinterpret_cast<void*>(GetProcAddress(module_, "XInputGetCapabilities"));
    getBatteryFn_ = reinterpret_cast<void*>(GetProcAddress(module_, "XInputGetBatteryInformation"));
}

WindowsXInputManager::~WindowsXInputManager() {
    releaseAll();
    if (module_) {
        FreeLibrary(module_);
        module_ = nullptr;
    }
}

void WindowsXInputManager::sendRawVibrationLocked(int slotIndex, WORD left, WORD right) noexcept {
    if (!setStateFn_ || slotIndex < 0 || slotIndex >= XInputMaxSlots) return;
    auto fn = reinterpret_cast<FnSetState>(setStateFn_);
    RawXInputVibration vib{left, right};
    fn(DWORD(slotIndex), &vib);
    entries_[size_t(slotIndex)].lastSentLeft = left;
    entries_[size_t(slotIndex)].lastSentRight = right;
    entries_[size_t(slotIndex)].everSent = true;
}

void WindowsXInputManager::pollLocked(InputClock::time_point now) {
    auto fnState = reinterpret_cast<FnGetState>(getStateExFn_ ? getStateExFn_ : getStateFn_);
    if (!fnState) return;
    auto fnCaps = reinterpret_cast<FnGetCaps>(getCapsFn_);
    auto fnBattery = reinterpret_cast<FnGetBattery>(getBatteryFn_);

    for (int s = 0; s < XInputMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        // Throttle polling of disconnected slots to avoid Windows PnP overhead at high FPS.
        if (!entry.connected && entry.lastProbe != InputClock::time_point{} &&
            (now - entry.lastProbe) < std::chrono::milliseconds(250)) {
            continue;
        }
        entry.lastProbe = now;

        RawXInputState raw{};
        const DWORD rc = fnState(DWORD(s), &raw);
        if (rc == ERROR_SUCCESS) {
            const bool justConnected = !entry.connected;
            if (justConnected) {
                entry.connected = true;
                entry.state = {};
                entry.state.connected = true;
                entry.state.generation = ++nextGeneration_;
                if (fnCaps) {
                    RawXInputCapabilities caps{};
                    if (fnCaps(DWORD(s), FlagGamepad, &caps) == ERROR_SUCCESS) {
                        entry.state.subType = int64_t(caps.SubType);
                        entry.state.wireless = (caps.Flags & CapsWirelessFlag) != 0;
                    }
                }
                if (fnBattery) {
                    RawXInputBatteryInfo bat{};
                    if (fnBattery(DWORD(s), BatteryDevGamepad, &bat) == ERROR_SUCCESS) {
                        entry.state.batteryType = int64_t(bat.BatteryType);
                        entry.state.batteryLevel = int64_t(bat.BatteryLevel);
                    }
                }
                entry.lastBatteryProbe = now;
            } else if (fnBattery && (now - entry.lastBatteryProbe) >= std::chrono::seconds(5)) {
                RawXInputBatteryInfo bat{};
                if (fnBattery(DWORD(s), BatteryDevGamepad, &bat) == ERROR_SUCCESS) {
                    entry.state.batteryType = int64_t(bat.BatteryType);
                    entry.state.batteryLevel = int64_t(bat.BatteryLevel);
                }
                entry.lastBatteryProbe = now;
            }

            entry.state.leftStickX = normalizeStickX(raw.Gamepad.sThumbLX);
            entry.state.leftStickY = normalizeStickY(raw.Gamepad.sThumbLY);
            entry.state.rightStickX = normalizeStickX(raw.Gamepad.sThumbRX);
            entry.state.rightStickY = normalizeStickY(raw.Gamepad.sThumbRY);
            entry.state.leftTrigger = normalizeTrigger(raw.Gamepad.bLeftTrigger);
            entry.state.rightTrigger = normalizeTrigger(raw.Gamepad.bRightTrigger);

            for (int b = 0; b < XInputButtonCount; ++b) {
                const bool down = (raw.Gamepad.wButtons & ButtonMasks[size_t(b)]) != 0;
                entry.state.buttons[size_t(b)] = down;
                const auto key = xinputButtonKey(s + 1, b);
                if (justConnected) buttons_.baseline(key, down, now);
                else buttons_.update(key, down, now);
            }
        } else if (entry.connected) {
            entry.connected = false;
            entry.state = {};
            entry.vibActive = false;
            entry.everSent = false;
            entry.leftMotor = 0.0;
            entry.rightMotor = 0.0;
            entry.lastSentLeft = 0;
            entry.lastSentRight = 0;
            buttons_.erasePrefix("@xinput:" + std::to_string(s + 1) + ".");
        }
    }
}

void WindowsXInputManager::poll() {
    std::lock_guard lock(mutex_);
    pollLocked(InputClock::now());
}

XInputSnapshot WindowsXInputManager::snapshot(bool consumeButtons) {
    std::lock_guard lock(mutex_);
    pollLocked(InputClock::now());
    XInputSnapshot out;
    for (int s = 0; s < XInputMaxSlots; ++s) {
        out.controllers[size_t(s)] = entries_[size_t(s)].state;
    }
    if (consumeButtons) out.buttonSamples = buttons_.capture();
    return out;
}

void WindowsXInputManager::applyVibration(int slot1Based, double leftMotor, double rightMotor) noexcept {
    if (slot1Based < 1 || slot1Based > XInputMaxSlots) return;
    std::lock_guard lock(mutex_);
    const int idx = slot1Based - 1;
    auto& entry = entries_[size_t(idx)];
    entry.leftMotor = std::clamp(leftMotor, 0.0, 1.0);
    entry.rightMotor = std::clamp(rightMotor, 0.0, 1.0);
    entry.vibActive = true;
    if (paused_ || !entry.connected) return;
    const WORD wLeft = motorWord(entry.leftMotor);
    const WORD wRight = motorWord(entry.rightMotor);
    if (!entry.everSent || wLeft != entry.lastSentLeft || wRight != entry.lastSentRight) {
        sendRawVibrationLocked(idx, wLeft, wRight);
    }
}

void WindowsXInputManager::releaseSlot(int slot1Based) noexcept {
    if (slot1Based < 1 || slot1Based > XInputMaxSlots) return;
    std::lock_guard lock(mutex_);
    const int idx = slot1Based - 1;
    auto& entry = entries_[size_t(idx)];
    if (entry.vibActive || entry.everSent) {
        sendRawVibrationLocked(idx, 0, 0);
    }
    entry.vibActive = false;
    entry.everSent = false;
    entry.leftMotor = 0.0;
    entry.rightMotor = 0.0;
    entry.lastSentLeft = 0;
    entry.lastSentRight = 0;
}

void WindowsXInputManager::setExecutionPaused(bool paused) noexcept {
    std::lock_guard lock(mutex_);
    if (paused_ == paused) return;
    paused_ = paused;
    for (int s = 0; s < XInputMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (!entry.vibActive) continue;
        if (paused_) {
            sendRawVibrationLocked(s, 0, 0);
        } else if (entry.connected) {
            sendRawVibrationLocked(s, motorWord(entry.leftMotor), motorWord(entry.rightMotor));
        }
    }
}

void WindowsXInputManager::releaseAll() noexcept {
    std::lock_guard lock(mutex_);
    paused_ = false;
    for (int s = 0; s < XInputMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (entry.vibActive || entry.everSent) {
            sendRawVibrationLocked(s, 0, 0);
        }
        entry.vibActive = false;
        entry.everSent = false;
        entry.leftMotor = 0.0;
        entry.rightMotor = 0.0;
        entry.lastSentLeft = 0;
        entry.lastSentRight = 0;
    }
}

std::vector<Device> WindowsXInputManager::devices() const {
    std::lock_guard lock(mutex_);
    std::vector<Device> out;
    static const std::vector<std::string> props{
        "connected", "index", "subtype", "batterytype", "batterylevel", "wireless",
        "leftstickx", "leftsticky", "rightstickx", "rightsticky",
        "lefttrigger", "righttrigger",
        "a", "b", "x", "y",
        "leftshoulder", "rightshoulder",
        "leftthumb", "rightthumb",
        "up", "down", "left", "right",
        "start", "back", "guide",
        "leftmotor", "rightmotor"
    };
    for (int s = 0; s < XInputMaxSlots; ++s) {
        const auto& entry = entries_[size_t(s)];
        if (!entry.connected) continue;
        Device d;
        d.id = "xinput" + std::to_string(s + 1);
        d.name = std::string("XInput #") + std::to_string(s + 1) + " (" + subTypeLabel(entry.state.subType) + ")";
        d.object = s == 0 ? "xinput" : ("xinput#" + std::to_string(s + 1));
        d.connected = true;
        d.properties = props;
        out.push_back(std::move(d));
    }
    return out;
}

} // namespace pie
