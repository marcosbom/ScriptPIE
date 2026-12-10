#pragma once
#include "Core/Temporal.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pie {

constexpr int DualShockMaxSlots = 4;
constexpr int DualShockButtonCount = 19;

enum class DualShockModel : int64_t {
    Unknown = 0,
    DualShock3 = 1,
    DualShock4 = 2,
    DualSense = 3
};

enum class DualShockButton : int {
    Cross = 0,
    Circle = 1,
    Square = 2,
    Triangle = 3,
    L1 = 4,
    R1 = 5,
    L2Button = 6,
    R2Button = 7,
    L3 = 8,
    R3 = 9,
    Up = 10,
    Down = 11,
    Left = 12,
    Right = 13,
    Share = 14,
    Options = 15,
    PS = 16,
    Touchpad = 17,
    Mute = 18
};

constexpr std::array<const char*, DualShockButtonCount> DualShockButtonNames{{
    "cross", "circle", "square", "triangle",
    "l1", "r1", "l2button", "r2button",
    "l3", "r3",
    "up", "down", "left", "right",
    "share", "options", "ps", "touchpad", "mute"
}};

inline std::string dualShockButtonKey(int slot1Based, int buttonIndex) {
    return "@dualshock:" + std::to_string(slot1Based) + "." + std::to_string(buttonIndex);
}

inline const char* dualShockModelLabel(int64_t model) {
    switch (model) {
        case int64_t(DualShockModel::DualShock3): return "DualShock 3";
        case int64_t(DualShockModel::DualShock4): return "DualShock 4";
        case int64_t(DualShockModel::DualSense):  return "DualSense";
        default: return "";
    }
}

struct DualShockSlotSnapshot {
    bool connected = false;
    uint64_t generation = 0;
    int64_t model = 0; // DualShockModel
    std::string name;
    int64_t vid = 0;
    int64_t pid = 0;
    bool wireless = false;
    bool charging = false;
    int64_t battery = -1; // 0..100 or -1 when unknown
    bool hasSensors = false;
    bool hasTouchpad = false;
    bool needsDriver = false;
    std::string driverNotice;
    double leftStickX = 0.0;
    double leftStickY = 0.0;
    double rightStickX = 0.0;
    double rightStickY = 0.0;
    double l2 = 0.0;
    double r2 = 0.0;
    double accelX = 0.0;
    double accelY = 0.0;
    double accelZ = 0.0;
    double gyroX = 0.0;
    double gyroY = 0.0;
    double gyroZ = 0.0;
    bool touch1Active = false;
    double touch1X = 0.0;
    double touch1Y = 0.0;
    bool touch2Active = false;
    double touch2X = 0.0;
    double touch2Y = 0.0;
    std::array<bool, DualShockButtonCount> buttons{};
};

struct DualShockSnapshot {
    std::array<DualShockSlotSnapshot, DualShockMaxSlots> controllers{};
    ButtonSamples buttonSamples;
};

inline constexpr char DualShockServiceName[] = "scriptpie.dualshock/1";

class DualShockService {
public:
    virtual ~DualShockService() = default;
    virtual DualShockSnapshot snapshot(bool consumeButtons) = 0;
    virtual void applyOutput(int slot1Based, double leftMotor, double rightMotor,
                             bool hasLed, uint8_t ledR, uint8_t ledG, uint8_t ledB) noexcept = 0;
    virtual void releaseSlot(int slot1Based) noexcept = 0;
    virtual void setExecutionPaused(bool paused) noexcept = 0;
    virtual void releaseAll() noexcept = 0;
};

} // namespace pie
