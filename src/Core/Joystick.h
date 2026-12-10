#pragma once
#include "Script.h"
#include "Temporal.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pie {

constexpr int JoystickMaxAxes = 99;
constexpr int JoystickMaxButtons = 128;

inline std::string joystickButtonKey(uint64_t deviceKey, int button1Based) {
    return "@joy:" + std::to_string(deviceKey) + ".button" + std::to_string(button1Based);
}

struct JoystickDeviceSnapshot {
    uint64_t deviceKey = 0;
    int ffbSlot = 0;
    std::string name;
    int64_t vid = 0;
    int64_t pid = 0;
    std::string path;
    std::string normalizedPath;
    std::string serialNumber;
    bool hasFfb = false;
    int axisCount = 0;
    int buttonCount = 0;
    std::array<double, 6> standardAxes{};
    std::vector<double> axes;
    std::vector<bool> buttons;
    int64_t pov = 0;
};

struct JoystickSnapshot {
    std::vector<JoystickDeviceSnapshot> devices;
    ButtonSamples buttonSamples;
};

class JoystickService {
public:
    virtual ~JoystickService() = default;
    virtual JoystickSnapshot snapshot() = 0;
};

struct JoystickBinding {
    enum class Mode { Detached, ByIndex, ById, ByPath };
    int instanceId = 0;
    bool isDefault = false;
    Mode mode = Mode::Detached;
    int targetIndex = 0;
    int64_t targetVid = 0;
    int64_t targetPid = 0;
    int targetOccurrence = 1;
    std::string targetPath;
    bool connected = false;
    int currentIndex = 0;
    JoystickDeviceSnapshot device;
    std::string error;
};

struct JoystickRuntimeState {
    JoystickSnapshot snapshot;
    int nextInstanceId = 1;
    std::vector<std::weak_ptr<JoystickBinding>> instances;
};

void installJoystick(Program& program);
bool isJoystickButtonMember(std::string_view member, int& button1Based);

} // namespace pie
