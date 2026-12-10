#pragma once
#include "Core/Ffb.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace pie {

class WindowsFfbManager final : public FfbOutputService {
public:
    WindowsFfbManager();
    ~WindowsFfbManager() override;

    // Called by WindowsBackend when SDL3 detects slot connection or disconnection.
    FfbCaps syncSlot(int slot, bool connected, const std::string& hidPath, uint16_t vid, uint16_t pid);

    // Hardware test helper: binds a slot directly to the first attached DirectInput vJoy FFB device.
    FfbCaps bindVJoyForTest(int slot);

    FfbSlotStatus status(int slot) override;
    bool publish(int slot, const FfbOutputFrame& frame, std::string& error) override;
    void setExecutionPaused(bool paused) noexcept override;
    void releaseSlot(int slot) noexcept override;
    void releaseAll() noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pie
