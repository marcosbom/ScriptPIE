#include "Platform.Windows/WindowsXInput.h"
#include "Platform.Windows/WindowsBackend.h"
#include "BundledSpxTest.h"
#include <iostream>
#include <stdexcept>

using namespace pie;

namespace {

void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

} // namespace

int main() {
    try {
        WindowsXInputManager mgr;
        auto snap0 = mgr.snapshot(false);
        auto snap1 = mgr.snapshot(true);

        int connected = 0;
        for (int s = 0; s < XInputMaxSlots; ++s) {
            const auto& c = snap1.controllers[size_t(s)];
            if (c.connected) {
                ++connected;
                require(c.leftStickX >= -1.0 && c.leftStickX <= 1.0, "LeftStickX in [-1, 1]");
                require(c.leftStickY >= -1.0 && c.leftStickY <= 1.0, "LeftStickY in [-1, 1]");
                require(c.rightStickX >= -1.0 && c.rightStickX <= 1.0, "RightStickX in [-1, 1]");
                require(c.rightStickY >= -1.0 && c.rightStickY <= 1.0, "RightStickY in [-1, 1]");
                require(c.leftTrigger >= 0.0 && c.leftTrigger <= 1.0, "LeftTrigger in [0, 1]");
                require(c.rightTrigger >= 0.0 && c.rightTrigger <= 1.0, "RightTrigger in [0, 1]");
                std::cout << "XInput #" << (s + 1) << " connected | SubType=" << c.subType
                          << " BatteryType=" << c.batteryType << " BatteryLevel=" << c.batteryLevel
                          << " Wireless=" << (c.wireless ? "True" : "False") << "\n";
            }
        }

        // Exercise vibration lifecycle safely even when no XInput gamepad is connected
        mgr.applyVibration(1, 0.2, 0.1);
        mgr.setExecutionPaused(true);
        mgr.setExecutionPaused(false);
        mgr.releaseSlot(1);
        mgr.releaseAll();

        // Verify WindowsBackend integrates xinputService and exposes devices consistently
        WindowsBackend backend;
        require(backend.nativeServices().providerService(XInputServiceName) != nullptr, "WindowsBackend exposes the XInput host service");
        auto xiSnap = backend.xinputSnapshot(false);
        int backendConnected = 0;
        for (const auto& c : xiSnap.controllers) {
            if (c.connected) ++backendConnected;
        }
        auto devs = backend.devices();
        int xiDevs = 0;
        for (const auto& d : devs) {
            if (d.object == "xinput" || d.object.rfind("xinput#", 0) == 0) ++xiDevs;
        }
        require(xiDevs == backendConnected, "Device tree count matches connected XInput slots");

        // Run a real ScriptPIE Runtime against WindowsBackend's XInputService
        auto noDev = [](const std::string&, PropertyInfo&) { return false; };
        auto program = spx_test::compile(R"(
            Cnt = XInput.Count
            Att = XInput.Attached
            Idx = XInput.Index
            Conn = XInput.Connected
            XInput.LeftMotor = 0.0
            XInput.RightMotor = 0.0
        )", "", R"(
            Public Cnt As Long
            Public Att As Boolean
            Public Idx As Long
            Public Conn As Boolean
        )", noDev);
        program.nativeServices = backend.nativeServices();
        Runtime runtime(std::move(program));
        auto res = spx_test::cycle(runtime,{{}, {}, InputClock::now()});
        spx_test::publish(runtime,res);
        auto vars = runtime.inspectedVariables();
        require(truth(vars.at("att")) && std::get<int64_t>(vars.at("idx")) == 1, "Runtime default XInput attached to slot 1");
        require(std::get<int64_t>(vars.at("cnt")) == backendConnected, "Runtime XInput.Count matches backend");
        runtime.finishObjects();

        std::cout << "PASS: WindowsXInput DLL load, polling, vibration pause/release and backend integration verified (connected=" << connected << ")\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
