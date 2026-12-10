#include "Core/Bluetooth.h"
#include "Core/Script.h"
#include "Platform.Windows/WindowsBackend.h"
#include "Platform.Windows/WindowsBluetooth.h"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

int checks = 0;

void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

void testDynamicBluetoothApiAndRadio() {
    pie::WindowsBluetoothManager mgr;
    require(mgr.apiLoaded(), "bthprops.cpl must load dynamically on Windows");

    mgr.refresh();
    auto snap = mgr.snapshot();
    require(!snap.busy, "Fresh Bluetooth manager is not busy");
    if (snap.available) {
        std::array<uint8_t, 6> rg{};
        std::string fmt;
        require(pie::parseBluetoothAddress(snap.radioAddress, rg, fmt) && fmt == snap.radioAddress,
                "RadioAddress must be a valid canonical MAC when radio is present");
        require(!snap.radioName.empty(), "RadioName must be populated when radio is present");

        // Verify startScan + stopScan work asynchronously without deadlocking or blocking caller.
        require(mgr.startScan(4), "startScan returns True when radio is available");
        auto busySnap = mgr.snapshot();
        require(busySnap.busy && busySnap.status == "Scanning", "Snapshot reflects Scanning immediately");
        mgr.stopScan();
        mgr.cancelAll();
        auto stoppedSnap = mgr.snapshot();
        require(!stoppedSnap.busy, "stopScan stops background worker cleanly");
    } else {
        require(snap.status == "Unavailable", "Status must be Unavailable when no radio is present");
    }
}

void testWindowsBackendBluetoothIntegration() {
    pie::WindowsBackend backend;
    auto svc = backend.bluetoothService();
    require(svc != nullptr, "WindowsBackend exposes bluetoothService");

    auto prog = pie::compile(
        "Dim avail As Boolean\n"
        "Dim st As String\n"
        "Bluetooth.Refresh()\n"
        "avail = Bluetooth.Available\n"
        "st = Bluetooth.Status\n",
        [&](const std::string& name, pie::PropertyInfo& info) { return backend.resolve(name, info); });
    require(prog.usesBluetooth, "Compiled program marks usesBluetooth");
    prog.bluetoothService = svc;

    pie::Runtime rt(std::move(prog));
    rt.cycle({});
    rt.finishObjects();
    backend.releaseAll();

    auto snap = svc->snapshot();
    require(!snap.busy, "No active Bluetooth scan left after finishObjects + releaseAll");
    std::cout << "INFO: Bluetooth radio available=" << (snap.available ? "true" : "false")
              << " name=\"" << snap.radioName << "\" addr=\"" << snap.radioAddress
              << "\" remembered=" << snap.devices.size() << "\n";
}

} // namespace

int main() {
    try {
        testDynamicBluetoothApiAndRadio();
        testWindowsBackendBluetoothIntegration();
        std::cout << "PASS: " << checks << " bluetooth Windows checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
