#pragma once
#include "Devices/XInput.h"
#include "Devices/Backend.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <chrono>
#include <mutex>
#include <vector>

namespace pie {

class WindowsXInputManager final : public XInputService {
public:
    WindowsXInputManager();
    ~WindowsXInputManager() override;

    XInputSnapshot snapshot(bool consumeButtons) override;
    void applyVibration(int slot1Based, double leftMotor, double rightMotor) noexcept override;
    void releaseSlot(int slot1Based) noexcept override;
    void setExecutionPaused(bool paused) noexcept override;
    void releaseAll() noexcept override;

    void poll();
    std::vector<Device> devices() const;

private:
    struct SlotEntry {
        bool connected = false;
        XInputSlotSnapshot state;
        InputClock::time_point lastProbe{};
        InputClock::time_point lastBatteryProbe{};
        bool vibActive = false;
        bool everSent = false;
        double leftMotor = 0.0;
        double rightMotor = 0.0;
        WORD lastSentLeft = 0;
        WORD lastSentRight = 0;
    };

    HMODULE module_ = nullptr;
    void* getStateExFn_ = nullptr;
    void* getStateFn_ = nullptr;
    void* setStateFn_ = nullptr;
    void* getCapsFn_ = nullptr;
    void* getBatteryFn_ = nullptr;

    mutable std::mutex mutex_;
    std::array<SlotEntry, XInputMaxSlots> entries_{};
    InputAccumulator buttons_;
    uint64_t nextGeneration_ = 0;
    bool paused_ = false;

    void pollLocked(InputClock::time_point now);
    void sendRawVibrationLocked(int slotIndex, WORD left, WORD right) noexcept;
};

} // namespace pie
