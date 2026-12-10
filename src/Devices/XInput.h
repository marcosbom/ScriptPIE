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

constexpr int XInputMaxSlots = 4;
constexpr int XInputButtonCount = 15;

enum class XInputButton : int {
    A = 0,
    B = 1,
    X = 2,
    Y = 3,
    LeftShoulder = 4,
    RightShoulder = 5,
    LeftThumb = 6,
    RightThumb = 7,
    Up = 8,
    Down = 9,
    Left = 10,
    Right = 11,
    Start = 12,
    Back = 13,
    Guide = 14
};

constexpr std::array<const char*, XInputButtonCount> XInputButtonNames{{
    "a", "b", "x", "y",
    "leftshoulder", "rightshoulder",
    "leftthumb", "rightthumb",
    "up", "down", "left", "right",
    "start", "back", "guide"
}};

inline std::string xinputButtonKey(int slot1Based, int buttonIndex) {
    return "@xinput:" + std::to_string(slot1Based) + "." + std::to_string(buttonIndex);
}

struct XInputSlotSnapshot {
    bool connected = false;
    uint64_t generation = 0;
    double leftStickX = 0.0;
    double leftStickY = 0.0;
    double rightStickX = 0.0;
    double rightStickY = 0.0;
    double leftTrigger = 0.0;
    double rightTrigger = 0.0;
    std::array<bool, XInputButtonCount> buttons{};
    int64_t subType = 0;
    int64_t batteryType = 0;
    int64_t batteryLevel = 0;
    bool wireless = false;
};

struct XInputSnapshot {
    std::array<XInputSlotSnapshot, XInputMaxSlots> controllers{};
    ButtonSamples buttonSamples;
};

inline constexpr char XInputServiceName[] = "scriptpie.xinput/1";

class XInputService {
public:
    virtual ~XInputService() = default;
    virtual XInputSnapshot snapshot(bool consumeButtons) = 0;
    virtual void applyVibration(int slot1Based, double leftMotor, double rightMotor) noexcept = 0;
    virtual void releaseSlot(int slot1Based) noexcept = 0;
    virtual void setExecutionPaused(bool paused) noexcept = 0;
    virtual void releaseAll() noexcept = 0;
};

} // namespace pie
