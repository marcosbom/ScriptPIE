#include "Platform.Windows/WindowsBackend.h"
#include "Platform.Windows/WindowsFfb.h"
#include "Core/VirtualJoy.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace pie { std::shared_ptr<VirtualJoyService> windowsVirtualJoyService(); }

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool waitFeedback(pie::VirtualJoyService& vj, int id, const std::function<bool(const pie::VjFeedback&)>& pred, pie::VjFeedback& out) {
    auto deadline = Clock::now() + 2s;
    do {
        out = vj.feedback(id, Clock::now());
        if (pred(out)) return true;
        std::this_thread::sleep_for(15ms);
    } while (Clock::now() < deadline);
    return false;
}

struct LoopbackJoystickService final : pie::JoystickService {
    pie::JoystickSnapshot snap;
    pie::JoystickSnapshot snapshot() override { return snap; }
};

void testVJoyLoopback() {
    auto vj = pie::windowsVirtualJoyService();
    const auto inv = vj->inventory();
    require(inv.available && !inv.devices.empty(), "vJoy device must be available for --vjoy-loopback");
    const int vjId = inv.devices.begin()->first;
    pie::VjCaps vjCaps;
    std::string err;
    require(vj->acquire(vjId, vjCaps, err), "Acquire vJoy for FFB loopback");
    require(vjCaps.ffb, "vJoy device must have FFB enabled");

    auto ffb = std::make_shared<pie::WindowsFfbManager>();
    const auto caps = ffb->bindVJoyForTest(1);
    require(caps.supported && caps.effects[1] && caps.effects[4] && caps.effects[8],
            "DirectInput vJoy must expose Constant, Sine and Spring");

    auto joySvc = std::make_shared<LoopbackJoystickService>();
    pie::JoystickDeviceSnapshot dev;
    dev.deviceKey = 1; dev.ffbSlot = 1; dev.name = "vJoy Loopback"; dev.hasFfb = true;
    joySvc->snap.devices = {dev};

    const std::string init =
        "Public Etapa As Long = 0\n"
        "Joystick.FFB.Gain = 1.0\n"
        "Joystick.FFB.ForceX = 0.5\n";
    const std::string loop =
        "Etapa++\n"
        "If Etapa = 2 Then\n"
        "    Joystick.FFB.SetForcePolar(0.4, 0)\n"
        "ElseIf Etapa = 3 Then\n"
        "    Joystick.FFB.Gain = 0.5\n"
        "ElseIf Etapa = 4 Then\n"
        "    Joystick.FFB.ForceX = 0\n"
        "    Joystick.FFB.ForceY = 0\n"
        "    With Joystick.FFB.Effect(1)\n"
        "        .Type = FfbEffectKind.Spring\n"
        "        .DeadBand = 0.05\n"
        "        .PositiveCoefficient = 0.6\n"
        "        .NegativeCoefficient = 0.6\n"
        "        .Start(0)\n"
        "    End With\n"
        "ElseIf Etapa = 5 Then\n"
        "    Joystick.FFB.StopAll()\n"
        "End If\n";

    auto program = pie::compile(loop, "", init, [](const std::string&, pie::PropertyInfo&) { return false; });
    program.ffbOutputService = ffb;
    program.joystickService = joySvc;
    pie::Runtime runtime(std::move(program));
    pie::InputFrame frame;

    pie::VjFeedback fb;
    // Init: ForceX = 0.5 -> magnitude ~0.5, direction ~90 deg
    runtime.publishFfb(runtime.initialize(frame));
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) {
        return f.active && f.forceValid && std::abs(f.x - 0.5) < 0.05 && std::abs(f.y) < 0.05;
    }, fb), "vJoy loopback received ForceX=0.5");
    std::cout << "Loopback 1 (ForceX=0.5): x=" << fb.x << " y=" << fb.y << " mag=" << fb.magnitude << " dir=" << fb.direction << '\n';

    // Cycle 1: persists
    runtime.publishFfb(runtime.cycleFrame(frame));
    // Cycle 2: SetForcePolar(0.4, 0 deg = up) -> y ~ -0.4
    runtime.publishFfb(runtime.cycleFrame(frame));
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) {
        return f.active && f.forceValid && std::abs(f.y + 0.4) < 0.05 && std::abs(f.x) < 0.05;
    }, fb), "vJoy loopback received SetForcePolar(0.4, 0)");
    std::cout << "Loopback 2 (Polar 0.4 @ 0 deg): x=" << fb.x << " y=" << fb.y << " dir=" << fb.direction << '\n';

    // Cycle 3: Gain = 0.5 -> magnitude ~0.2
    runtime.publishFfb(runtime.cycleFrame(frame));
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) {
        return f.active && f.forceValid && std::abs(f.gain - 0.5) < 0.03 && std::abs(f.magnitude - 0.2) < 0.04;
    }, fb), "vJoy loopback received Gain=0.5");
    std::cout << "Loopback 3 (Gain=0.5): gain=" << fb.gain << " mag=" << fb.magnitude << '\n';

    // Pause/Resume check
    ffb->setExecutionPaused(true);
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) { return f.paused && !f.active; }, fb),
            "Execution pause pauses DirectInput FFB");
    ffb->setExecutionPaused(false);
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) { return !f.paused && f.active; }, fb),
            "Execution resume continues DirectInput FFB");

    // Cycle 4: Spring effect
    runtime.publishFfb(runtime.cycleFrame(frame));
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) {
        for (const auto& [id, e] : f.effects) if (e.type == 8 && e.playing) return true;
        return false;
    }, fb), "vJoy loopback received playing Spring effect");
    std::cout << "Loopback 4 (Spring): effects=" << fb.effects.size() << " active=" << fb.active << '\n';

    // Cycle 5: StopAll
    runtime.publishFfb(runtime.cycleFrame(frame));
    require(waitFeedback(*vj, vjId, [](const pie::VjFeedback& f) { return !f.active; }, fb),
            "StopAll stops all FFB effects");

    runtime.finishObjects();
    vj->release(vjId);
    std::cout << "PASS: DirectInput -> vJoy closed-loop FFB verified (ForceX, Polar, Gain, Pause/Resume, Spring, StopAll, Release)\n";
}

void testPhysicalControllers() {
    pie::WindowsBackend backend;
    backend.updateControllers();
    const auto joySnap = backend.joystickSnapshot(false);
    auto ffb = backend.ffbOutputService();
    int foundIndex = 0;
    int foundFfbSlot = 0;

    for (size_t i = 0; i < joySnap.devices.size(); ++i) {
        const auto& dev = joySnap.devices[i];
        const auto st = ffb->status(dev.ffbSlot);
        std::cout << "Joystick #" << (i + 1) << " | " << dev.name
                  << " | VID=0x" << std::hex << dev.vid
                  << " PID=0x" << dev.pid << std::dec
                  << " | HasFFB=" << (dev.hasFfb ? "True" : "False")
                  << " | Axes=" << st.caps.axisCount
                  << " | Status=" << st.status << '\n';
        if (dev.hasFfb && !foundIndex) { foundIndex = int(i + 1); foundFfbSlot = dev.ffbSlot; }
    }

    if (!foundFfbSlot) {
        std::cout << "INFO: no physical DirectInput FFB controller detected.\n";
        return;
    }

    auto resolver = [&](const std::string& name, pie::PropertyInfo& info) { return backend.resolve(name, info); };
    const std::string init =
        "Public Etapa As Long\n"
        "Joystick.Attach(" + std::to_string(foundIndex) + ")\n"
        "Joystick.FFB.Gain = 0.6\n"
        "With Joystick.FFB.Effect(1)\n"
        "    .Type = FfbEffectKind.Sine\n"
        "    .Magnitude = 0.5\n"
        "    .Period = 120\n"
        "    .Duration = 250\n"
        "End With\n";
    const std::string loop =
        "Etapa++\n"
        "If Etapa = 1 Then\n"
        "    Joystick.FFB.ForceX = 0.45\n"
        "ElseIf Etapa = 2 Then\n"
        "    Joystick.FFB.ForceX = 0\n"
        "    Joystick.FFB.Effect(1).Start(1)\n"
        "Else\n"
        "    Joystick.FFB.StopAll()\n"
        "End If\n";

    auto program = pie::compile(loop, "", init, resolver);
    program.ffbOutputService = ffb;
    program.joystickService = backend.joystickService();
    pie::Runtime runtime(std::move(program));
    auto frame = backend.captureInput();

    runtime.publishFfb(runtime.initialize(frame));
    runtime.publishFfb(runtime.cycleFrame(frame));
    auto st = ffb->status(foundFfbSlot);
    std::cout << "Physical FFB step 1 (ForceX): acquired=" << st.acquired << " status=" << st.status << " err='" << st.lastError << "'\n";
    require(st.acquired && st.lastError.empty(), "Physical controller DirectInput ForceX must succeed");
    std::this_thread::sleep_for(150ms);

    runtime.publishFfb(runtime.cycleFrame(frame));
    st = ffb->status(foundFfbSlot);
    std::cout << "Physical FFB step 2 (Sine): acquired=" << st.acquired << " status=" << st.status << " err='" << st.lastError << "'\n";
    require(st.acquired && st.lastError.empty(), "Physical controller DirectInput Sine must succeed");
    std::this_thread::sleep_for(150ms);

    runtime.publishFfb(runtime.cycleFrame(frame));
    runtime.finishObjects();
    st = ffb->status(foundFfbSlot);
    require(!st.acquired, "Physical controller DirectInput released after finishObjects");
    std::cout << "PASS: physical DirectInput FFB controller verified on Joystick #" << foundIndex << "\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--vjoy-loopback") {
            testVJoyLoopback();
        } else {
            testPhysicalControllers();
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
