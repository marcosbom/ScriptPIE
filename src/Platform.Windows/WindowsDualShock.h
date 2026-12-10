#pragma once
#include "Devices/DualShock.h"
#include "Devices/Backend.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>

namespace pie {

class WindowsDualShockManager final : public DualShockService {
public:
    WindowsDualShockManager();
    ~WindowsDualShockManager() override;

    DualShockSnapshot snapshot(bool consumeButtons) override;
    void applyOutput(int slot1Based, double leftMotor, double rightMotor,
                     bool hasLed, uint8_t ledR, uint8_t ledG, uint8_t ledB) noexcept override;
    void releaseSlot(int slot1Based) noexcept override;
    void setExecutionPaused(bool paused) noexcept override;
    void releaseAll() noexcept override;

    void poll();
    void shutdown() noexcept;
    std::vector<Device> devices() const;

private:
    struct SlotEntry {
        bool connected = false;
        bool justConnected = false;
        SDL_JoystickID id = 0;
        SDL_Gamepad* gamepad = nullptr;
        SDL_Joystick* joystick = nullptr;
        bool hasAccel = false;
        bool hasGyro = false;
        bool suspectHidUsb = false;
        bool baselineCaptured = false;
        std::array<int, 6> baselineAxes{};
        std::array<bool, DualShockButtonCount> baselineButtons{};
        DualShockSlotSnapshot state;
        InputClock::time_point lastPowerProbe{};
        InputClock::time_point lastRumbleRefresh{};
        bool outputActive = false;
        bool everSentRumble = false;
        bool everSentLed = false;
        double leftMotor = 0.0;
        double rightMotor = 0.0;
        bool hasLed = false;
        uint8_t ledR = 0;
        uint8_t ledG = 0;
        uint8_t ledB = 0;
        Uint16 lastSentLeft = 0;
        Uint16 lastSentRight = 0;
        uint8_t lastSentR = 0;
        uint8_t lastSentG = 0;
        uint8_t lastSentB = 0;
    };

    mutable std::mutex mutex_;
    std::array<SlotEntry, DualShockMaxSlots> entries_{};
    InputAccumulator buttons_;
    uint64_t nextGeneration_ = 0;
    bool paused_ = false;
    bool closed_ = false;

    void sendRumbleLocked(int slotIndex, Uint16 left, Uint16 right, InputClock::time_point now) noexcept;
    void sendLedLocked(int slotIndex, uint8_t r, uint8_t g, uint8_t b) noexcept;
    void closeSlotLocked(int slotIndex, InputClock::time_point now) noexcept;
};

} // namespace pie
