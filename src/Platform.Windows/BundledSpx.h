#pragma once
#include "Core/ProjectSource.h"

namespace pie {
inline std::vector<BundledSpx> windowsBundledSpx() {
    return {
        {"XInput.spx", {"XInput", "XInputSubType", "XInputBatteryType", "XInputBatteryLevel"}},
        {"DualShock.spx", {"DualShock", "DualShockModel"}},
        {"Registry.spx", {"Registry"}}
    };
}
}
