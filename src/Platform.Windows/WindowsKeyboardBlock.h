#pragma once
#include "Core/KeyboardBlock.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace pie {

class WindowsKeyboardBlockManager final : public KeyboardBlockService {
public:
    static constexpr ULONG_PTR SelfInputMarker = 0x50494531;

    WindowsKeyboardBlockManager();
    ~WindowsKeyboardBlockManager() override;

    WindowsKeyboardBlockManager(const WindowsKeyboardBlockManager&) = delete;
    WindowsKeyboardBlockManager& operator=(const WindowsKeyboardBlockManager&) = delete;

    void apply(const KeyboardBlockState& state) noexcept override;
    void setExecutionPaused(bool paused) noexcept override;
    void releaseAll() noexcept override;

    void setEmergencyStopTarget(HWND hwnd) noexcept;
    bool isHookInstalled() const noexcept;
    bool isBlockingActive() const noexcept;
    uint64_t swallowedCount() const noexcept;

    // Deterministic event-decision entry point (used by both the Win32 hook proc and unit tests).
    bool handleKeyEvent(uint32_t vkCode, uint32_t scanCode, uint32_t flags, ULONG_PTR extraInfo, bool isDown, bool isUp) noexcept;

private:
    static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam);
    void hookThreadMain();
    void ensureHookStarted() noexcept;
    void stopHook() noexcept;
    bool isVkBlockedAtomic(uint8_t vk) const noexcept;

    std::atomic<bool> active_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> blockAll_{false};
    std::array<std::atomic<uint64_t>, 4> blockedBits_{};
    std::array<std::atomic<uint64_t>, 4> exceptBits_{};
    std::atomic<uintptr_t> stopTargetHwnd_{0};
    std::atomic<uint64_t> swallowedCount_{0};

    // Hook-thread-only state (accessed only on the hook thread or before/after thread lifetime).
    std::array<bool, 256> swallowedDown_{};
    bool physLCtrl_ = false;
    bool physRCtrl_ = false;
    bool physLAlt_ = false;
    bool physRAlt_ = false;

    mutable std::mutex lifecycleMutex_;
    std::condition_variable readyCv_;
    std::thread hookThread_;
    DWORD hookThreadId_ = 0;
    bool hookReady_ = false;
    bool hookInstalled_ = false;
};

} // namespace pie
