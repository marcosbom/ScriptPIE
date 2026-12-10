#include "Platform.Windows/WindowsDualShock.h"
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
        // WindowsBackend initializes SDL3 with PS3/PS4/PS5 HIDAPI hints and polls DualShock
        WindowsBackend backend;
        auto services=backend.nativeServices();
        auto svc=static_cast<DualShockService*>(services.providerService(DualShockServiceName));
        require(svc != nullptr, "WindowsBackend exposes the DualShock host service");

        backend.updateControllers();
        auto snap0 = backend.dualShockSnapshot(false);
        auto snap1 = backend.dualShockSnapshot(true);

        int connected = 0;
        for (int s = 0; s < DualShockMaxSlots; ++s) {
            const auto& c = snap1.controllers[size_t(s)];
            if (c.connected) {
                ++connected;
                require(c.leftStickX >= -1.0 && c.leftStickX <= 1.0, "LeftStickX in [-1, 1]");
                require(c.leftStickY >= -1.0 && c.leftStickY <= 1.0, "LeftStickY in [-1, 1]");
                require(c.rightStickX >= -1.0 && c.rightStickX <= 1.0, "RightStickX in [-1, 1]");
                require(c.rightStickY >= -1.0 && c.rightStickY <= 1.0, "RightStickY in [-1, 1]");
                require(c.l2 >= 0.0 && c.l2 <= 1.0, "L2 in [0, 1]");
                require(c.r2 >= 0.0 && c.r2 <= 1.0, "R2 in [0, 1]");
                std::cout << "DualShock #" << (s + 1) << " connected | Model=" << dualShockModelLabel(c.model)
                          << " Name=\"" << c.name << "\" VID=0x" << std::hex << c.vid << " PID=0x" << c.pid << std::dec
                          << " Wireless=" << (c.wireless ? "True" : "False")
                          << " Battery=" << c.battery
                          << " Sensors=" << (c.hasSensors ? "True" : "False")
                          << " Touchpad=" << (c.hasTouchpad ? "True" : "False")
                          << " NeedsDriver=" << (c.needsDriver ? "True" : "False");
                if (!c.driverNotice.empty()) {
                    std::cout << " Notice=\"" << c.driverNotice << "\"";
                }
                std::cout << "\n";
            }
        }

        // Verify device tree count matches connected DualShock slots
        auto devs = backend.devices();
        int dsDevs = 0;
        for (const auto& d : devs) {
            if (d.object == "dualshock" || d.object.rfind("dualshock#", 0) == 0) ++dsDevs;
        }
        require(dsDevs == connected, "Device tree count matches connected DualShock slots");

        // Exercise output lifecycle safely (even if no controller or driver-blocked PS3)
        svc->applyOutput(1, 0.0, 0.0, false, 0, 0, 0);
        svc->setExecutionPaused(true);
        svc->setExecutionPaused(false);
        svc->releaseSlot(1);
        svc->releaseAll();

        // Run a real ScriptPIE Runtime against WindowsBackend's DualShockService
        auto noDev = [](const std::string&, PropertyInfo&) { return false; };
        auto program = spx_test::compile(R"(
            Cnt = DualShock.Count
            Att = DualShock.Attached
            Idx = DualShock.Index
            Conn = DualShock.Connected
            NeedDrv = DualShock.NeedsDriver
            DualShock.StopVibration()
        )", "", R"(
            Public Cnt As Long
            Public Att As Boolean
            Public Idx As Long
            Public Conn As Boolean
            Public NeedDrv As Boolean
        )", noDev);
        program.nativeServices = std::move(services);
        Runtime runtime(std::move(program));
        auto res = spx_test::cycle(runtime,{{}, {}, InputClock::now()});
        spx_test::publish(runtime,res);
        auto vars = runtime.inspectedVariables();
        require(truth(vars.at("att")) && std::get<int64_t>(vars.at("idx")) == 1, "Runtime default DualShock attached to slot 1");
        require(std::get<int64_t>(vars.at("cnt")) == connected, "Runtime DualShock.Count matches backend");
        runtime.finishObjects();

        std::cout << "PASS: WindowsDualShock SDL3 HIDAPI polling, pause/release, and backend integration verified (connected=" << connected << ")\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
