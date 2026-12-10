#include "WindowsDualShock.h"
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
}
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>

namespace pie {
namespace {

constexpr uint16_t SonyVid = 0x054C;
constexpr uint16_t PidDualShock3 = 0x0268;
constexpr uint16_t PidDualShock4V1 = 0x05C4;
constexpr uint16_t PidDualShock4V2 = 0x09CC;
constexpr uint16_t PidDualShock4Dongle = 0x0BA0;
constexpr uint16_t PidDualSense = 0x0CE6;
constexpr uint16_t PidDualSenseEdge = 0x0DF2;

constexpr Uint32 RumbleRefreshDurationMs = 5000;
constexpr double TriggerButtonThreshold = 0.25;

double normStick(Sint16 raw) {
    if (raw == 0) return 0.0;
    if (raw < 0) return std::clamp(double(raw) / 32768.0, -1.0, 0.0);
    return std::clamp(double(raw) / 32767.0, 0.0, 1.0);
}

double normTrigger(Sint16 raw) {
    if (raw <= 0) return 0.0;
    return std::clamp(double(raw) / 32767.0, 0.0, 1.0);
}

Uint16 motorWord(double v) {
    const double clamped = std::clamp(v, 0.0, 1.0);
    return static_cast<Uint16>(std::lround(clamped * 65535.0));
}

int64_t modelFromGamepadType(SDL_GamepadType type) {
    switch (type) {
        case SDL_GAMEPAD_TYPE_PS3: return int64_t(DualShockModel::DualShock3);
        case SDL_GAMEPAD_TYPE_PS4: return int64_t(DualShockModel::DualShock4);
        case SDL_GAMEPAD_TYPE_PS5: return int64_t(DualShockModel::DualSense);
        default: return int64_t(DualShockModel::Unknown);
    }
}

int64_t modelFromSonyPid(uint16_t vid, uint16_t pid) {
    if (vid != SonyVid) return int64_t(DualShockModel::Unknown);
    switch (pid) {
        case PidDualShock3: return int64_t(DualShockModel::DualShock3);
        case PidDualShock4V1:
        case PidDualShock4V2:
        case PidDualShock4Dongle: return int64_t(DualShockModel::DualShock4);
        case PidDualSense:
        case PidDualSenseEdge: return int64_t(DualShockModel::DualSense);
        default: return int64_t(DualShockModel::Unknown);
    }
}

int64_t classifyPlayStationId(SDL_JoystickID id) {
    if (SDL_IsGamepad(id)) {
        const auto m = modelFromGamepadType(SDL_GetGamepadTypeForID(id));
        if (m != int64_t(DualShockModel::Unknown)) return m;
    }
    const uint16_t vid = SDL_GetJoystickVendorForID(id);
    const uint16_t pid = SDL_GetJoystickProductForID(id);
    return modelFromSonyPid(vid, pid);
}

bool probePs3HidUsbBlocked() noexcept {
    GUID guid{};
    HidD_GetHidGuid(&guid);
    HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return false;

    bool foundSonyPs3 = false;
    bool anyFeatureOk = false;
    bool anyInvalidParam = false;

    for (DWORD idx = 0;; ++idx) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        if (!SetupDiEnumDeviceInterfaces(set, nullptr, &guid, idx, &iface)) {
            break;
        }
        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &iface, nullptr, 0, &required, nullptr);
        if (required < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || required > 1024 * 1024) continue;
        std::vector<uint8_t> bytes(required);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(bytes.data());
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &iface, detail, required, nullptr, nullptr)) continue;

        HANDLE handle = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            handle = CreateFileW(detail->DevicePath, 0,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        }
        if (handle == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        if (HidD_GetAttributes(handle, &attrs) &&
            attrs.VendorID == SonyVid && attrs.ProductID == PidDualShock3) {
            foundSonyPs3 = true;
            std::array<uint8_t, 64> buf{};
            buf[0] = 0xF2;
            if (HidD_GetFeature(handle, buf.data(), ULONG(buf.size()))) {
                anyFeatureOk = true;
            } else if (GetLastError() == ERROR_INVALID_PARAMETER) {
                anyInvalidParam = true;
            }
        }
        CloseHandle(handle);
    }

    SetupDiDestroyDeviceInfoList(set);
    return foundSonyPs3 && !anyFeatureOk && anyInvalidParam;
}

const char* ps3DriverNoticeText() {
    return "PS3 conectado com driver HidUsb padrao do Windows (bloqueia ativacao 0xF2). "
           "Instale o DsHidMini para ativar USB/Bluetooth.";
}

} // namespace

WindowsDualShockManager::WindowsDualShockManager() = default;

WindowsDualShockManager::~WindowsDualShockManager() {
    shutdown();
}

void WindowsDualShockManager::sendRumbleLocked(int slotIndex, Uint16 left, Uint16 right,
                                               InputClock::time_point now) noexcept {
    if (slotIndex < 0 || slotIndex >= DualShockMaxSlots) return;
    auto& entry = entries_[size_t(slotIndex)];
    if (!entry.connected) return;
    const Uint32 duration = (left == 0 && right == 0) ? 0u : RumbleRefreshDurationMs;
    if (entry.gamepad) {
        SDL_RumbleGamepad(entry.gamepad, left, right, duration);
    } else if (entry.joystick) {
        SDL_RumbleJoystick(entry.joystick, left, right, duration);
    }
    entry.lastSentLeft = left;
    entry.lastSentRight = right;
    entry.everSentRumble = true;
    entry.lastRumbleRefresh = now;
}

void WindowsDualShockManager::sendLedLocked(int slotIndex, uint8_t r, uint8_t g, uint8_t b) noexcept {
    if (slotIndex < 0 || slotIndex >= DualShockMaxSlots) return;
    auto& entry = entries_[size_t(slotIndex)];
    if (!entry.connected) return;
    if (entry.gamepad) {
        SDL_SetGamepadLED(entry.gamepad, r, g, b);
    } else if (entry.joystick) {
        SDL_SetJoystickLED(entry.joystick, r, g, b);
    }
    entry.lastSentR = r;
    entry.lastSentG = g;
    entry.lastSentB = b;
    entry.everSentLed = true;
}

void WindowsDualShockManager::closeSlotLocked(int slotIndex, InputClock::time_point now) noexcept {
    if (slotIndex < 0 || slotIndex >= DualShockMaxSlots) return;
    auto& entry = entries_[size_t(slotIndex)];
    if (entry.connected) {
        if (entry.everSentRumble || entry.outputActive) {
            sendRumbleLocked(slotIndex, 0, 0, now);
        }
        buttons_.erasePrefix("@dualshock:" + std::to_string(slotIndex + 1) + ".");
    }
    if (entry.gamepad) {
        SDL_CloseGamepad(entry.gamepad);
        entry.gamepad = nullptr;
    }
    if (entry.joystick) {
        SDL_CloseJoystick(entry.joystick);
        entry.joystick = nullptr;
    }
    entry = SlotEntry{};
}

void WindowsDualShockManager::shutdown() noexcept {
    std::lock_guard lock(mutex_);
    if (closed_) return;
    closed_ = true;
    paused_ = false;
    const auto now = InputClock::now();
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        closeSlotLocked(s, now);
    }
}

void WindowsDualShockManager::poll() {
    std::lock_guard lock(mutex_);
    if (closed_) return;
    const auto now = InputClock::now();

    int count = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&count);
    std::set<SDL_JoystickID> present;
    std::vector<SDL_JoystickID> candidates;
    if (ids) {
        for (int i = 0; i < count; ++i) {
            present.insert(ids[i]);
            if (classifyPlayStationId(ids[i]) != int64_t(DualShockModel::Unknown)) {
                candidates.push_back(ids[i]);
            }
        }
        SDL_free(ids);
    }

    // 1. Drop disconnected slots.
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (!entry.connected) continue;
        const bool alive = present.count(entry.id) > 0 &&
            ((entry.gamepad && SDL_GamepadConnected(entry.gamepad)) ||
             (entry.joystick && SDL_JoystickConnected(entry.joystick)));
        if (!alive) {
            closeSlotLocked(s, now);
        }
    }

    // 2. Assign newly connected PlayStation controllers to free slots.
    for (SDL_JoystickID id : candidates) {
        bool alreadyAssigned = false;
        for (const auto& entry : entries_) {
            if (entry.connected && entry.id == id) {
                alreadyAssigned = true;
                break;
            }
        }
        if (alreadyAssigned) continue;

        int freeSlot = -1;
        for (int s = 0; s < DualShockMaxSlots; ++s) {
            if (!entries_[size_t(s)].connected) {
                freeSlot = s;
                break;
            }
        }
        if (freeSlot < 0) break;

        auto& entry = entries_[size_t(freeSlot)];
        SDL_Gamepad* gp = SDL_IsGamepad(id) ? SDL_OpenGamepad(id) : nullptr;
        SDL_Joystick* js = gp ? nullptr : SDL_OpenJoystick(id);
        if (!gp && !js) continue;

        entry = SlotEntry{};
        entry.connected = true;
        entry.justConnected = true;
        entry.id = id;
        entry.gamepad = gp;
        entry.joystick = js;
        entry.state.connected = true;
        entry.state.generation = ++nextGeneration_;

        uint16_t vid = 0;
        uint16_t pid = 0;
        const char* rawName = nullptr;
        int64_t model = int64_t(DualShockModel::Unknown);
        if (gp) {
            vid = SDL_GetGamepadVendor(gp);
            pid = SDL_GetGamepadProduct(gp);
            rawName = SDL_GetGamepadName(gp);
            model = modelFromGamepadType(SDL_GetGamepadType(gp));
            if (model == int64_t(DualShockModel::Unknown)) model = modelFromSonyPid(vid, pid);
            entry.hasAccel = SDL_GamepadHasSensor(gp, SDL_SENSOR_ACCEL);
            entry.hasGyro = SDL_GamepadHasSensor(gp, SDL_SENSOR_GYRO);
            if (entry.hasAccel) SDL_SetGamepadSensorEnabled(gp, SDL_SENSOR_ACCEL, true);
            if (entry.hasGyro) SDL_SetGamepadSensorEnabled(gp, SDL_SENSOR_GYRO, true);
            entry.state.hasSensors = entry.hasAccel || entry.hasGyro;
            entry.state.hasTouchpad = SDL_GetNumGamepadTouchpads(gp) > 0;
        } else {
            vid = SDL_GetJoystickVendor(js);
            pid = SDL_GetJoystickProduct(js);
            rawName = SDL_GetJoystickName(js);
            model = modelFromSonyPid(vid, pid);
            entry.state.hasSensors = false;
            entry.state.hasTouchpad = false;
        }

        entry.state.vid = int64_t(vid);
        entry.state.pid = int64_t(pid);
        entry.state.model = model;
        entry.state.name = (rawName && *rawName) ? std::string(rawName) : std::string(dualShockModelLabel(model));

        if (model == int64_t(DualShockModel::DualShock3) &&
            vid == SonyVid && pid == PidDualShock3 && !entry.state.hasSensors) {
            if (probePs3HidUsbBlocked()) {
                entry.suspectHidUsb = true;
                entry.state.needsDriver = true;
                entry.state.driverNotice = ps3DriverNoticeText();
            }
        }
    }

    // 3. Poll state for all connected slots.
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (!entry.connected) continue;

        auto& st = entry.state;
        std::array<int, 6> rawAxes{};
        std::array<bool, DualShockButtonCount> btns{};

        if (entry.gamepad) {
            SDL_Gamepad* g = entry.gamepad;
            rawAxes[0] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX);
            rawAxes[1] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
            rawAxes[2] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHTX);
            rawAxes[3] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHTY);
            rawAxes[4] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
            rawAxes[5] = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);

            const double lx = normStick(Sint16(rawAxes[0]));
            const double ly = normStick(Sint16(rawAxes[1]));
            const double rx = normStick(Sint16(rawAxes[2]));
            const double ry = normStick(Sint16(rawAxes[3]));
            const double l2 = normTrigger(Sint16(rawAxes[4]));
            const double r2 = normTrigger(Sint16(rawAxes[5]));

            btns[size_t(DualShockButton::Cross)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_SOUTH);
            btns[size_t(DualShockButton::Circle)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_EAST);
            btns[size_t(DualShockButton::Square)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_WEST);
            btns[size_t(DualShockButton::Triangle)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_NORTH);
            btns[size_t(DualShockButton::L1)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            btns[size_t(DualShockButton::R1)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            btns[size_t(DualShockButton::L2Button)] = (l2 >= TriggerButtonThreshold);
            btns[size_t(DualShockButton::R2Button)] = (r2 >= TriggerButtonThreshold);
            btns[size_t(DualShockButton::L3)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_STICK);
            btns[size_t(DualShockButton::R3)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            btns[size_t(DualShockButton::Up)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_UP);
            btns[size_t(DualShockButton::Down)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            btns[size_t(DualShockButton::Left)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
            btns[size_t(DualShockButton::Right)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
            btns[size_t(DualShockButton::Share)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_BACK);
            btns[size_t(DualShockButton::Options)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_START);
            btns[size_t(DualShockButton::PS)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_GUIDE);
            btns[size_t(DualShockButton::Touchpad)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_TOUCHPAD);
            btns[size_t(DualShockButton::Mute)] = SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_MISC1);

            if (entry.suspectHidUsb) {
                if (!entry.baselineCaptured) {
                    entry.baselineAxes = rawAxes;
                    entry.baselineButtons = btns;
                    entry.baselineCaptured = true;
                } else if (rawAxes != entry.baselineAxes || btns != entry.baselineButtons) {
                    entry.suspectHidUsb = false;
                    st.needsDriver = false;
                    st.driverNotice.clear();
                }
            }

            if (entry.suspectHidUsb) {
                st.leftStickX = st.leftStickY = st.rightStickX = st.rightStickY = 0.0;
                st.l2 = st.r2 = 0.0;
                st.buttons.fill(false);
            } else {
                st.leftStickX = lx;
                st.leftStickY = ly;
                st.rightStickX = rx;
                st.rightStickY = ry;
                st.l2 = l2;
                st.r2 = r2;
                st.buttons = btns;
            }

            if (entry.hasAccel) {
                float data[3]{0.0f, 0.0f, 0.0f};
                if (SDL_GetGamepadSensorData(g, SDL_SENSOR_ACCEL, data, 3)) {
                    st.accelX = double(data[0]);
                    st.accelY = double(data[1]);
                    st.accelZ = double(data[2]);
                }
            }
            if (entry.hasGyro) {
                float data[3]{0.0f, 0.0f, 0.0f};
                if (SDL_GetGamepadSensorData(g, SDL_SENSOR_GYRO, data, 3)) {
                    st.gyroX = double(data[0]);
                    st.gyroY = double(data[1]);
                    st.gyroZ = double(data[2]);
                }
            }

            if (st.hasTouchpad) {
                bool down1 = false, down2 = false;
                float x1 = 0.0f, y1 = 0.0f, p1 = 0.0f;
                float x2 = 0.0f, y2 = 0.0f, p2 = 0.0f;
                const int fingers = SDL_GetNumGamepadTouchpadFingers(g, 0);
                if (fingers >= 1 && SDL_GetGamepadTouchpadFinger(g, 0, 0, &down1, &x1, &y1, &p1)) {
                    st.touch1Active = down1;
                    st.touch1X = down1 ? double(x1) : 0.0;
                    st.touch1Y = down1 ? double(y1) : 0.0;
                } else {
                    st.touch1Active = false;
                    st.touch1X = st.touch1Y = 0.0;
                }
                if (fingers >= 2 && SDL_GetGamepadTouchpadFinger(g, 0, 1, &down2, &x2, &y2, &p2)) {
                    st.touch2Active = down2;
                    st.touch2X = down2 ? double(x2) : 0.0;
                    st.touch2Y = down2 ? double(y2) : 0.0;
                } else {
                    st.touch2Active = false;
                    st.touch2X = st.touch2Y = 0.0;
                }
            }

            if (entry.lastPowerProbe == InputClock::time_point{} ||
                (now - entry.lastPowerProbe) >= std::chrono::milliseconds(500)) {
                entry.lastPowerProbe = now;
                const auto conn = SDL_GetGamepadConnectionState(g);
                st.wireless = (conn == SDL_JOYSTICK_CONNECTION_WIRELESS);
                int pct = -1;
                const auto power = SDL_GetGamepadPowerInfo(g, &pct);
                st.charging = (power == SDL_POWERSTATE_CHARGING || power == SDL_POWERSTATE_CHARGED);
                st.battery = (pct >= 0 && pct <= 100) ? int64_t(pct) : int64_t(-1);
            }
        } else if (entry.joystick) {
            SDL_Joystick* j = entry.joystick;
            const int nAxes = SDL_GetNumJoystickAxes(j);
            const int nBtns = SDL_GetNumJoystickButtons(j);
            for (int a = 0; a < 4 && a < nAxes; ++a) rawAxes[size_t(a)] = SDL_GetJoystickAxis(j, a);
            for (int b = 0; b < DualShockButtonCount && b < nBtns; ++b) {
                btns[size_t(b)] = SDL_GetJoystickButton(j, b);
            }

            if (entry.suspectHidUsb) {
                if (!entry.baselineCaptured) {
                    entry.baselineAxes = rawAxes;
                    entry.baselineButtons = btns;
                    entry.baselineCaptured = true;
                } else if (rawAxes != entry.baselineAxes || btns != entry.baselineButtons) {
                    entry.suspectHidUsb = false;
                    st.needsDriver = false;
                    st.driverNotice.clear();
                }
            }

            if (entry.suspectHidUsb) {
                st.leftStickX = st.leftStickY = st.rightStickX = st.rightStickY = 0.0;
                st.l2 = st.r2 = 0.0;
                st.buttons.fill(false);
            } else {
                st.leftStickX = normStick(Sint16(rawAxes[0]));
                st.leftStickY = normStick(Sint16(rawAxes[1]));
                st.rightStickX = normStick(Sint16(rawAxes[2]));
                st.rightStickY = normStick(Sint16(rawAxes[3]));
                st.l2 = 0.0;
                st.r2 = 0.0;
                st.buttons = btns;
            }

            if (entry.lastPowerProbe == InputClock::time_point{} ||
                (now - entry.lastPowerProbe) >= std::chrono::milliseconds(500)) {
                entry.lastPowerProbe = now;
                const auto conn = SDL_GetJoystickConnectionState(j);
                st.wireless = (conn == SDL_JOYSTICK_CONNECTION_WIRELESS);
                int pct = -1;
                const auto power = SDL_GetJoystickPowerInfo(j, &pct);
                st.charging = (power == SDL_POWERSTATE_CHARGING || power == SDL_POWERSTATE_CHARGED);
                st.battery = (pct >= 0 && pct <= 100) ? int64_t(pct) : int64_t(-1);
            }
        }

        for (int b = 0; b < DualShockButtonCount; ++b) {
            const auto key = dualShockButtonKey(s + 1, b);
            const bool down = st.buttons[size_t(b)];
            if (entry.justConnected) buttons_.baseline(key, down, now);
            else buttons_.update(key, down, now);
        }
        entry.justConnected = false;

        // Refresh active rumble before SDL's duration timeout expires.
        if (entry.outputActive && !paused_ && (entry.lastSentLeft > 0 || entry.lastSentRight > 0) &&
            (now - entry.lastRumbleRefresh) >= std::chrono::milliseconds(1500)) {
            sendRumbleLocked(s, entry.lastSentLeft, entry.lastSentRight, now);
        }
    }
}

DualShockSnapshot WindowsDualShockManager::snapshot(bool consumeButtons) {
    std::lock_guard lock(mutex_);
    DualShockSnapshot out;
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        out.controllers[size_t(s)] = entries_[size_t(s)].state;
    }
    if (consumeButtons) out.buttonSamples = buttons_.capture();
    return out;
}

void WindowsDualShockManager::applyOutput(int slot1Based, double leftMotor, double rightMotor,
                                          bool hasLed, uint8_t ledR, uint8_t ledG, uint8_t ledB) noexcept {
    if (slot1Based < 1 || slot1Based > DualShockMaxSlots) return;
    std::lock_guard lock(mutex_);
    if (closed_) return;
    const int idx = slot1Based - 1;
    auto& entry = entries_[size_t(idx)];
    entry.leftMotor = std::clamp(leftMotor, 0.0, 1.0);
    entry.rightMotor = std::clamp(rightMotor, 0.0, 1.0);
    if (hasLed) {
        entry.hasLed = true;
        entry.ledR = ledR;
        entry.ledG = ledG;
        entry.ledB = ledB;
    }
    entry.outputActive = true;
    if (paused_ || !entry.connected) return;

    const auto now = InputClock::now();
    const Uint16 wLeft = motorWord(entry.leftMotor);
    const Uint16 wRight = motorWord(entry.rightMotor);
    if (!entry.everSentRumble || wLeft != entry.lastSentLeft || wRight != entry.lastSentRight) {
        sendRumbleLocked(idx, wLeft, wRight, now);
    }
    if (entry.hasLed && (!entry.everSentLed || entry.ledR != entry.lastSentR ||
                         entry.ledG != entry.lastSentG || entry.ledB != entry.lastSentB)) {
        sendLedLocked(idx, entry.ledR, entry.ledG, entry.ledB);
    }
}

void WindowsDualShockManager::releaseSlot(int slot1Based) noexcept {
    if (slot1Based < 1 || slot1Based > DualShockMaxSlots) return;
    std::lock_guard lock(mutex_);
    if (closed_) return;
    const int idx = slot1Based - 1;
    auto& entry = entries_[size_t(idx)];
    if (entry.outputActive || entry.everSentRumble) {
        sendRumbleLocked(idx, 0, 0, InputClock::now());
    }
    entry.outputActive = false;
    entry.everSentRumble = false;
    entry.everSentLed = false;
    entry.leftMotor = 0.0;
    entry.rightMotor = 0.0;
    entry.hasLed = false;
    entry.ledR = entry.ledG = entry.ledB = 0;
    entry.lastSentLeft = entry.lastSentRight = 0;
    entry.lastSentR = entry.lastSentG = entry.lastSentB = 0;
}

void WindowsDualShockManager::setExecutionPaused(bool paused) noexcept {
    std::lock_guard lock(mutex_);
    if (closed_ || paused_ == paused) return;
    paused_ = paused;
    const auto now = InputClock::now();
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (!entry.outputActive || !entry.connected) continue;
        if (paused_) {
            sendRumbleLocked(s, 0, 0, now);
        } else {
            sendRumbleLocked(s, motorWord(entry.leftMotor), motorWord(entry.rightMotor), now);
            if (entry.hasLed) sendLedLocked(s, entry.ledR, entry.ledG, entry.ledB);
        }
    }
}

void WindowsDualShockManager::releaseAll() noexcept {
    std::lock_guard lock(mutex_);
    paused_ = false;
    if (closed_) return;
    const auto now = InputClock::now();
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        auto& entry = entries_[size_t(s)];
        if (entry.outputActive || entry.everSentRumble) {
            sendRumbleLocked(s, 0, 0, now);
        }
        entry.outputActive = false;
        entry.everSentRumble = false;
        entry.everSentLed = false;
        entry.leftMotor = 0.0;
        entry.rightMotor = 0.0;
        entry.hasLed = false;
        entry.ledR = entry.ledG = entry.ledB = 0;
        entry.lastSentLeft = entry.lastSentRight = 0;
        entry.lastSentR = entry.lastSentG = entry.lastSentB = 0;
    }
}

std::vector<Device> WindowsDualShockManager::devices() const {
    std::lock_guard lock(mutex_);
    std::vector<Device> out;
    static const std::vector<std::string> props{
        "connected", "index", "modelname", "wireless", "charging", "battery",
        "hassensors", "hastouchpad", "needsdriver", "lasterror",
        "leftstickx", "leftsticky", "rightstickx", "rightsticky",
        "l2", "r2",
        "cross", "circle", "square", "triangle",
        "l1", "r1", "l2button", "r2button",
        "l3", "r3",
        "up", "down", "left", "right",
        "share", "options", "ps", "touchpad", "mute",
        "accelx", "accely", "accelz",
        "gyrox", "gyroy", "gyroz",
        "touch1active", "touch1x", "touch1y",
        "touch2active", "touch2x", "touch2y",
        "leftmotor", "rightmotor", "ledr", "ledg", "ledb"
    };
    for (int s = 0; s < DualShockMaxSlots; ++s) {
        const auto& entry = entries_[size_t(s)];
        if (!entry.connected) continue;
        Device d;
        d.id = "dualshock" + std::to_string(s + 1);
        const char* modelStr = dualShockModelLabel(entry.state.model);
        std::string label = (modelStr && *modelStr) ? std::string(modelStr) : entry.state.name;
        if (entry.state.needsDriver) label += " - Requer DsHidMini";
        d.name = std::string("DualShock #") + std::to_string(s + 1) + " (" + label + ")";
        d.object = s == 0 ? "dualshock" : ("dualshock#" + std::to_string(s + 1));
        d.connected = true;
        d.properties = props;
        out.push_back(std::move(d));
    }
    return out;
}

} // namespace pie
