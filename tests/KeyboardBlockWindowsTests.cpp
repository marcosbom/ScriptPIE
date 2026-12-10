#include "Core/KeyboardBlock.h"
#include "Core/Script.h"
#include "Platform.Windows/WindowsBackend.h"
#include "Platform.Windows/WindowsKeyboardBlock.h"
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

int checks = 0;

void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

std::atomic<int> gEmergencyHotkeys{0};

LRESULT CALLBACK testStopWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_HOTKEY && wParam == 1) {
        gEmergencyHotkeys.fetch_add(1, std::memory_order_relaxed);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void testDeterministicFilterRules() {
    pie::WindowsKeyboardBlockManager mgr;
    require(!mgr.isHookInstalled(), "Hook must not be installed lazily before any Block call");
    require(!mgr.isBlockingActive(), "Blocking must start inactive");

    pie::KeyboardBlockState empty;
    mgr.apply(empty);
    require(!mgr.isHookInstalled(), "Applying empty state must NOT install WH_KEYBOARD_LL hook");

    // Configure A and B blocked (unit-testing handleKeyEvent directly without depending on OS injection).
    pie::KeyboardBlockState st;
    st.blockVk('A');
    st.blockVk('B');
    mgr.apply(st);
    require(mgr.isHookInstalled(), "Applying active state must install WH_KEYBOARD_LL hook");
    require(mgr.isBlockingActive(), "Blocking must be active after apply");

    // 1. ScriptPIE's own SendInput (LLKHF_INJECTED + SelfInputMarker) MUST pass through!
    require(!mgr.handleKeyEvent('A', 0x1E, LLKHF_INJECTED, pie::WindowsKeyboardBlockManager::SelfInputMarker, true, false),
            "Self-injected SendInput KeyDown must pass through even for blocked key A");
    require(!mgr.handleKeyEvent('A', 0x1E, LLKHF_INJECTED | LLKHF_UP, pie::WindowsKeyboardBlockManager::SelfInputMarker, false, true),
            "Self-injected SendInput KeyUp must pass through");

    // 2. Physical key A is swallowed on KeyDown AND matching KeyUp.
    require(mgr.handleKeyEvent('A', 0x1E, 0, 0, true, false), "Physical A KeyDown must be swallowed");
    require(mgr.handleKeyEvent('A', 0x1E, LLKHF_UP, 0, false, true), "Matching physical A KeyUp must be swallowed");

    // 3. Key B held BEFORE blocking enabled: orphan KeyUp MUST pass through (prevents stuck keys!).
    require(!mgr.handleKeyEvent('B', 0x30, LLKHF_UP, 0, false, true),
            "KeyUp for B without prior swallowed KeyDown must pass through to avoid stuck key");

    // 4. Unblocked key C passes through.
    require(!mgr.handleKeyEvent('C', 0x2E, 0, 0, true, false), "Unblocked C KeyDown must pass through");
    require(!mgr.handleKeyEvent('C', 0x2E, LLKHF_UP, 0, false, true), "Unblocked C KeyUp must pass through");

    // 5. Mid-hold unblock: KeyDown A swallowed -> Unblock A -> repeat KeyDown A allowed -> KeyUp A allowed!
    require(mgr.handleKeyEvent('A', 0x1E, 0, 0, true, false), "Physical A KeyDown swallowed before unblock");
    st.unblockVk('A');
    mgr.apply(st);
    require(!mgr.handleKeyEvent('A', 0x1E, 0, 0, true, false), "Repeat KeyDown A after unblock must pass through");
    require(!mgr.handleKeyEvent('A', 0x1E, LLKHF_UP, 0, false, true), "Subsequent KeyUp A must pass through (no stuck key)");

    // 6. Debugger pause suspends blocking without losing configuration.
    mgr.setExecutionPaused(true);
    require(!mgr.isBlockingActive(), "isBlockingActive must be false while paused");
    require(!mgr.handleKeyEvent('B', 0x30, 0, 0, true, false), "Blocked key B must pass through while debugger paused");
    mgr.setExecutionPaused(false);
    require(mgr.isBlockingActive(), "isBlockingActive restored on resume");
    require(mgr.handleKeyEvent('B', 0x30, 0, 0, true, false), "Blocked key B swallowed again after resume");
    require(mgr.handleKeyEvent('B', 0x30, LLKHF_UP, 0, false, true), "Matching B KeyUp swallowed");

    // 7. BlockAll + F12 + Ctrl+Alt+F12 emergency stop!
    WNDCLASSW wc{};
    wc.lpfnWndProc = testStopWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ScriptPIE.KeyboardBlockTestTarget";
    RegisterClassW(&wc);
    HWND target = CreateWindowExW(0, wc.lpszClassName, L"TestStop", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    require(target != nullptr, "Created hidden test HWND for emergency stop");
    gEmergencyHotkeys.store(0);
    mgr.setEmergencyStopTarget(target);

    pie::KeyboardBlockState all;
    all.blockAllKeys();
    mgr.apply(all);

    // Self-injected still passes even under BlockAll!
    require(!mgr.handleKeyEvent('Z', 0x2C, LLKHF_INJECTED, pie::WindowsKeyboardBlockManager::SelfInputMarker, true, false),
            "Self-injected SendInput passes even under BlockAll()");

    // F12 alone is NEVER blocked.
    require(!mgr.handleKeyEvent(VK_F12, 0x58, 0, 0, true, false), "F12 must never be blocked under BlockAll()");
    require(!mgr.handleKeyEvent(VK_F12, 0x58, LLKHF_UP, 0, false, true), "F12 KeyUp must never be blocked");

    // Ctrl + Alt (both swallowed by BlockAll) + F12 triggers emergency unblock + WM_HOTKEY(1)!
    require(mgr.handleKeyEvent(VK_LCONTROL, 0x1D, 0, 0, true, false), "LCtrl swallowed under BlockAll");
    require(mgr.handleKeyEvent(VK_LMENU, 0x38, 0, 0, true, false), "LAlt swallowed under BlockAll");
    require(!mgr.handleKeyEvent(VK_F12, 0x58, 0, 0, true, false), "F12 passes through on Ctrl+Alt+F12");
    require(!mgr.isBlockingActive(), "Ctrl+Alt+F12 must immediately deactivate blocking");

    // Pump messages for target HWND and confirm WM_HOTKEY id 1 was delivered.
    MSG msg{};
    while (PeekMessageW(&msg, target, 0, 0, PM_REMOVE)) {
        DispatchMessageW(&msg);
    }
    require(gEmergencyHotkeys.load() == 1, "Ctrl+Alt+F12 must post WM_HOTKEY id 1 to emergency stop target");
    require(!mgr.handleKeyEvent('Z', 0x2C, 0, 0, true, false), "After emergency stop, physical keys pass through immediately");

    DestroyWindow(target);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    // 8. Clean release & re-arm cycle.
    mgr.releaseAll();
    require(!mgr.isHookInstalled(), "releaseAll must uninstall WH_KEYBOARD_LL hook and stop thread");
    require(!mgr.isBlockingActive(), "releaseAll must clear active state");

    pie::KeyboardBlockState st2;
    st2.blockVk('Q');
    mgr.apply(st2);
    require(mgr.isHookInstalled(), "Re-arming hook after releaseAll succeeds");
    mgr.releaseAll();
    require(!mgr.isHookInstalled(), "Second releaseAll cleanly uninstalls hook");
}

void testWindowsBackendIntegration() {
    pie::WindowsBackend backend;
    auto svc = backend.keyboardBlockService();
    require(svc != nullptr, "WindowsBackend must expose keyboardBlockService");
    auto* winMgr = dynamic_cast<pie::WindowsKeyboardBlockManager*>(svc.get());
    require(winMgr != nullptr, "keyboardBlockService must be WindowsKeyboardBlockManager");
    require(!winMgr->isHookInstalled(), "Fresh WindowsBackend must not install keyboard hook");

    auto prog = pie::compile(
        "Keyboard.Block(\"A, B\")\n"
        "Keyboard.B = Keyboard.A\n",
        [&](const std::string& name, pie::PropertyInfo& info) { return backend.resolve(name, info); });
    require(prog.usesKeyboardBlock, "Program resolved against WindowsBackend sets usesKeyboardBlock");
    prog.keyboardBlockService = svc;

    pie::Runtime rt(std::move(prog));
    auto res = rt.cycle({{"keyboard.a", true}});
    rt.publishKeyboardBlock(res);
    require(winMgr->isHookInstalled(), "publishKeyboardBlock installs hook through WindowsBackend");
    require(winMgr->isBlockingActive(), "Hook is actively blocking");

    rt.finishObjects();
    backend.releaseAll();
    require(!winMgr->isHookInstalled(), "finishObjects + releaseAll uninstalls hook cleanly");
}

} // namespace

int main() {
    try {
        testDeterministicFilterRules();
        testWindowsBackendIntegration();
        std::cout << "PASS: " << checks << " keyboard block Windows checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
