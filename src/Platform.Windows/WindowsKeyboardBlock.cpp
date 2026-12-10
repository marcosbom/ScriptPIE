#include "WindowsKeyboardBlock.h"

namespace pie {
namespace {

std::atomic<WindowsKeyboardBlockManager*> gActiveHookManager{nullptr};

uint8_t normalizeVk(uint32_t vkCode, uint32_t scanCode, uint32_t flags) noexcept {
    if (vkCode >= 256) return 0;
    uint8_t vk = static_cast<uint8_t>(vkCode);
    const bool extended = (flags & LLKHF_EXTENDED) != 0;
    if (vk == VK_SHIFT) {
        if (scanCode == 0x36 || extended) return VK_RSHIFT;
        return VK_LSHIFT;
    }
    if (vk == VK_CONTROL) return extended ? VK_RCONTROL : VK_LCONTROL;
    if (vk == VK_MENU) return extended ? VK_RMENU : VK_LMENU;
    return vk;
}

} // namespace

WindowsKeyboardBlockManager::WindowsKeyboardBlockManager() {
    for (auto& word : blockedBits_) word.store(0, std::memory_order_relaxed);
    for (auto& word : exceptBits_) word.store(0, std::memory_order_relaxed);
}

WindowsKeyboardBlockManager::~WindowsKeyboardBlockManager() {
    releaseAll();
}

void WindowsKeyboardBlockManager::setEmergencyStopTarget(HWND hwnd) noexcept {
    stopTargetHwnd_.store(reinterpret_cast<uintptr_t>(hwnd), std::memory_order_release);
}

bool WindowsKeyboardBlockManager::isHookInstalled() const noexcept {
    std::lock_guard lock(lifecycleMutex_);
    return hookInstalled_;
}

bool WindowsKeyboardBlockManager::isBlockingActive() const noexcept {
    return active_.load(std::memory_order_acquire) && !paused_.load(std::memory_order_acquire);
}

uint64_t WindowsKeyboardBlockManager::swallowedCount() const noexcept {
    return swallowedCount_.load(std::memory_order_relaxed);
}

bool WindowsKeyboardBlockManager::isVkBlockedAtomic(uint8_t vk) const noexcept {
    if (vk == KeyboardVkF12) return false;
    const uint64_t mask = uint64_t(1) << (vk & 63);
    const size_t word = vk >> 6;
    if (blockAll_.load(std::memory_order_acquire)) {
        return (exceptBits_[word].load(std::memory_order_acquire) & mask) == 0;
    }
    return (blockedBits_[word].load(std::memory_order_acquire) & mask) != 0;
}

void WindowsKeyboardBlockManager::apply(const KeyboardBlockState& state) noexcept {
    for (size_t i = 0; i < 4; ++i) {
        blockedBits_[i].store(state.blockedBits[i], std::memory_order_release);
        exceptBits_[i].store(state.exceptBits[i], std::memory_order_release);
    }
    blockAll_.store(state.blockAll, std::memory_order_release);
    const bool wantActive = state.active();
    active_.store(wantActive, std::memory_order_release);
    if (wantActive) {
        ensureHookStarted();
    }
}

void WindowsKeyboardBlockManager::setExecutionPaused(bool paused) noexcept {
    paused_.store(paused, std::memory_order_release);
}

void WindowsKeyboardBlockManager::releaseAll() noexcept {
    active_.store(false, std::memory_order_release);
    paused_.store(false, std::memory_order_release);
    blockAll_.store(false, std::memory_order_release);
    for (size_t i = 0; i < 4; ++i) {
        blockedBits_[i].store(0, std::memory_order_release);
        exceptBits_[i].store(0, std::memory_order_release);
    }
    stopHook();
    swallowedDown_.fill(false);
    physLCtrl_ = physRCtrl_ = physLAlt_ = physRAlt_ = false;
}

void WindowsKeyboardBlockManager::ensureHookStarted() noexcept {
    std::unique_lock lock(lifecycleMutex_);
    if (hookThread_.joinable()) return;
    hookReady_ = false;
    hookInstalled_ = false;
    hookThreadId_ = 0;
    try {
        hookThread_ = std::thread([this] { hookThreadMain(); });
    } catch (...) {
        return;
    }
    readyCv_.wait(lock, [this] { return hookReady_; });
    if (!hookInstalled_ && hookThread_.joinable()) {
        auto thread = std::move(hookThread_);
        lock.unlock();
        thread.join();
    }
}

void WindowsKeyboardBlockManager::stopHook() noexcept {
    std::thread toJoin;
    {
        std::lock_guard lock(lifecycleMutex_);
        if (!hookThread_.joinable()) return;
        if (hookThreadId_ != 0) {
            PostThreadMessageW(hookThreadId_, WM_QUIT, 0, 0);
        }
        toJoin = std::move(hookThread_);
    }
    if (toJoin.joinable()) {
        toJoin.join();
    }
    std::lock_guard lock(lifecycleMutex_);
    hookThreadId_ = 0;
    hookInstalled_ = false;
    hookReady_ = false;
}

void WindowsKeyboardBlockManager::hookThreadMain() {
    // Force message queue creation before signaling readiness.
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

    swallowedDown_.fill(false);
    physLCtrl_ = physRCtrl_ = physLAlt_ = physRAlt_ = false;

    WindowsKeyboardBlockManager* expected = nullptr;
    HHOOK hook = nullptr;
    const bool claimed = gActiveHookManager.compare_exchange_strong(expected, this, std::memory_order_acq_rel);
    if (claimed) {
        hook = SetWindowsHookExW(WH_KEYBOARD_LL, &WindowsKeyboardBlockManager::hookProc, GetModuleHandleW(nullptr), 0);
        if (!hook) {
            gActiveHookManager.store(nullptr, std::memory_order_release);
        }
    }

    {
        std::lock_guard lock(lifecycleMutex_);
        hookThreadId_ = GetCurrentThreadId();
        hookInstalled_ = (hook != nullptr);
        hookReady_ = true;
    }
    readyCv_.notify_all();

    if (!hook) return;

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnhookWindowsHookEx(hook);
    WindowsKeyboardBlockManager* self = this;
    gActiveHookManager.compare_exchange_strong(self, nullptr, std::memory_order_acq_rel);
}

bool WindowsKeyboardBlockManager::handleKeyEvent(uint32_t vkCode, uint32_t scanCode, uint32_t flags, ULONG_PTR extraInfo, bool isDown, bool isUp) noexcept {
    // Never block ScriptPIE's own SendInput outputs (avoids AutoIt-style self-blocking).
    if ((flags & LLKHF_INJECTED) != 0 && extraInfo == SelfInputMarker) {
        return false;
    }

    const uint8_t vk = normalizeVk(vkCode, scanCode, flags);
    if (vk == 0) return false;

    // Track physical modifier keys so Ctrl+Alt+F12 emergency stop works even during BlockAll().
    if (isDown || isUp) {
        if (vk == VK_LCONTROL) physLCtrl_ = isDown;
        else if (vk == VK_RCONTROL) physRCtrl_ = isDown;
        else if (vk == VK_LMENU) physLAlt_ = isDown;
        else if (vk == VK_RMENU) physRAlt_ = isDown;
    }

    // F12 is never blocked; Ctrl+Alt+F12 triggers immediate emergency unblock + stop.
    if (vk == KeyboardVkF12) {
        if (isDown) {
            const bool ctrl = physLCtrl_ || physRCtrl_ || (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            const bool alt = physLAlt_ || physRAlt_ || (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (ctrl && alt) {
                if (active_.exchange(false, std::memory_order_acq_rel)) {
                    HWND target = reinterpret_cast<HWND>(stopTargetHwnd_.load(std::memory_order_acquire));
                    if (target) PostMessageW(target, WM_HOTKEY, 1, 0);
                }
            }
        }
        return false;
    }

    // KeyUp: only swallow if we swallowed the matching KeyDown (prevents stuck keys in Windows).
    if (isUp) {
        if (swallowedDown_[vk]) {
            swallowedDown_[vk] = false;
            swallowedCount_.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        return false;
    }

    // KeyDown: swallow only when blocking is active, not paused, and the VK is blocked.
    if (isDown) {
        if (active_.load(std::memory_order_acquire) && !paused_.load(std::memory_order_acquire) && isVkBlockedAtomic(vk)) {
            swallowedDown_[vk] = true;
            swallowedCount_.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        swallowedDown_[vk] = false;
        return false;
    }

    return false;
}

LRESULT CALLBACK WindowsKeyboardBlockManager::hookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && lParam != 0) {
        if (auto* self = gActiveHookManager.load(std::memory_order_acquire)) {
            const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            const bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            const bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (self->handleKeyEvent(kb->vkCode, kb->scanCode, kb->flags, kb->dwExtraInfo, isDown, isUp)) {
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

} // namespace pie
