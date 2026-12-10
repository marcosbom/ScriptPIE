#include "Core/Ffb.h"
#include "Core/Joystick.h"
#include "Core/Script.h"
#include "Devices/Backend.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool near(double a, double b, double eps = 1e-4) {
    return std::abs(a - b) <= eps;
}

class MockFfbService final : public pie::FfbOutputService {
public:
    std::map<int, pie::FfbSlotStatus> slots;
    std::map<int, pie::FfbOutputFrame> published;
    int publishCalls = 0;
    int releaseCalls = 0;
    int releaseSlotCalls = 0;
    bool paused = false;

    pie::FfbSlotStatus status(int slot) override {
        auto it = slots.find(slot);
        return it == slots.end() ? pie::FfbSlotStatus{} : it->second;
    }

    bool publish(int slot, const pie::FfbOutputFrame& frame, std::string& error) override {
        ++publishCalls;
        auto it = slots.find(slot);
        if (it == slots.end() || !it->second.connected || !it->second.caps.supported) {
            return true; // Silently ignored
        }
        published[slot] = frame;
        it->second.acquired = true;
        it->second.status = "Acquired";
        error.clear();
        return true;
    }

    void setExecutionPaused(bool p) noexcept override { paused = p; }
    void releaseSlot(int slot) noexcept override {
        ++releaseSlotCalls;
        auto it = slots.find(slot);
        if (it != slots.end()) {
            it->second.acquired = false;
            if (it->second.connected && it->second.caps.supported) it->second.status = "Ready";
        }
    }
    void releaseAll() noexcept override {
        ++releaseCalls;
        for (auto& [slot, st] : slots) {
            st.acquired = false;
            if (st.connected && st.caps.supported) st.status = "Ready";
        }
    }
};

struct MockJoystickService final : pie::JoystickService {
    pie::JoystickSnapshot snap;
    pie::JoystickSnapshot snapshot() override { return snap; }
};

std::shared_ptr<MockJoystickService> makeJoysticks() {
    auto svc = std::make_shared<MockJoystickService>();
    pie::JoystickDeviceSnapshot d1;
    d1.deviceKey = 1; d1.ffbSlot = 1; d1.name = "FFB Wheel"; d1.hasFfb = true;
    d1.axisCount = 2; d1.buttonCount = 4; d1.axes.assign(2, 0.0); d1.buttons.assign(4, false);
    pie::JoystickDeviceSnapshot d2;
    d2.deviceKey = 2; d2.ffbSlot = 2; d2.name = "Basic Pad"; d2.hasFfb = false;
    d2.axisCount = 2; d2.buttonCount = 4; d2.axes.assign(2, 0.0); d2.buttons.assign(4, false);
    svc->snap.devices = {d1, d2};
    return svc;
    }

bool emptyResolver(const std::string&, pie::PropertyInfo&) { return false; }

std::shared_ptr<MockFfbService> makeService() {
    auto svc = std::make_shared<MockFfbService>();
    pie::FfbSlotStatus s1;
    s1.connected = true;
    s1.status = "Ready";
    s1.caps.supported = true;
    s1.caps.axisCount = 2;
    for (int k : {1, 2, 3, 4, 8, 9}) s1.caps.effects.set(size_t(k));
    svc->slots[1] = s1;

    pie::FfbSlotStatus s2;
    s2.connected = true;
    s2.status = "Unavailable";
    s2.caps.supported = false;
    svc->slots[2] = s2;
    return svc;
}

void testDirectForcePersistenceAndPolar() {
    auto svc = makeService();
    auto joySvc = makeJoysticks();
    const std::string init =
        "Public Rodadas As Long = 0\n"
        "If Joystick.HasFFB And Joystick.FFB.Supports(FfbEffectKind.Constant) Then\n"
        "    Joystick.FFB.Gain = 0.75\n"
        "    Joystick.FFB.AutoCenter = False\n"
        "    Joystick.FFB.ForceX = 0.5\n"
        "End If\n";
    const std::string loop =
        "Rodadas++\n"
        "If Rodadas = 2 Then\n"
        "    Joystick.FFB.SetForcePolar(0.4, 0)\n"
        "ElseIf Rodadas = 4 Then\n"
        "    Joystick.FFB.StopAll()\n"
        "End If\n";

    auto program = pie::compile(loop, "", init, emptyResolver);
    require(program.usesFfbOutput, "usesFfbOutput set by compiler");
    program.ffbOutputService = svc;
    program.joystickService = joySvc;
    pie::Runtime runtime(std::move(program));

    pie::InputFrame frame;
    auto initRes = runtime.initialize(frame);
    runtime.publishFfb(initRes);
    require(svc->published.count(1) == 1, "init published slot 1");
    require(near(svc->published[1].gain, 0.75) && near(svc->published[1].forceX, 0.5), "init gain & ForceX published");

    // Cycle 1: no FFB write -> ForceX MUST persist!
    auto r1 = runtime.cycleFrame(frame);
    runtime.publishFfb(r1);
    require(near(svc->published[1].forceX, 0.5) && near(svc->published[1].forceY, 0.0), "ForceX persists across cycles");

    // Cycle 2: SetForcePolar(0.4, 0 deg = up -> ForceX=0, ForceY=-0.4)
    auto r2 = runtime.cycleFrame(frame);
    runtime.publishFfb(r2);
    require(near(svc->published[1].forceX, 0.0) && near(svc->published[1].forceY, -0.4), "SetForcePolar(0.4, 0) maps to (0, -0.4)");

    // Cycle 3: persists again
    auto r3 = runtime.cycleFrame(frame);
    runtime.publishFfb(r3);
    require(near(svc->published[1].forceY, -0.4), "ForceY persists on cycle 3");

    // Watch check
    auto watch = runtime.inspectedVariables();
    require(std::get<bool>(watch.at("joystick.ffb.supported")), "Watch exposes supported");
    require(std::get<bool>(watch.at("joystick.ffb.active")), "Watch exposes active");
    require(near(std::get<double>(watch.at("joystick.ffb.forcemagnitude")), 0.4), "Watch exposes ForceMagnitude");
    require(near(std::get<double>(watch.at("joystick.ffb.forcedirection")), 0.0), "Watch exposes ForceDirection");

    // Cycle 4: StopAll zeroes ForceX/ForceY
    auto r4 = runtime.cycleFrame(frame);
    runtime.publishFfb(r4);
    require(near(svc->published[1].forceX, 0.0) && near(svc->published[1].forceY, 0.0), "StopAll zeroes direct force");
    require(svc->published[1].stopAllRevision == 1, "StopAll increments revision");

    runtime.finishObjects();
    require(svc->releaseCalls >= 1, "finishObjects releases FFB");
}

void testManualEffectsWithAndConditions() {
    auto svc = makeService();
    auto joySvc = makeJoysticks();
    const std::string init =
        "Public CountOk As Boolean\n"
        "Public Id1 As Long\n"
        "Public Id2 As Long\n"
        "Public CondYOk As Boolean\n"
        "Public Pad2 As New Joystick\n"
        "Pad2.Attach(2)\n"
        "With Joystick.FFB\n"
        "    .Gain = 0.8\n"
        "    With .Effect(1)\n"
        "        .Type = FfbEffectKind.Spring\n"
        "        .DeadBand = 0.05\n"
        "        .PositiveCoefficient = 0.6\n"
        "        .NegativeCoefficient = 0.5\n"
        "        .Condition(FfbAxis.Y).PositiveCoefficient = 0.3\n"
        "        .Start(0)\n"
        "    End With\n"
        "    With .Effect(2)\n"
        "        .Type = FfbEffectKind.Sine\n"
        "        .Magnitude = 0.7\n"
        "        .Period = 80\n"
        "        .Duration = 500\n"
        "        .AttackLevel = 0.2\n"
        "        .AttackTime = 50\n"
        "        .FadeLevel = 0.1\n"
        "        .FadeTime = 100\n"
        "    End With\n"
        "End With\n";
    const std::string loop =
        "CountOk = Joystick.FFB.EffectCount = 2 And Joystick.FFB.Effect(1).Playing And Not Joystick.FFB.Effect(2).Playing\n"
        "Id1 = Joystick.FFB.EffectId(1)\n"
        "Id2 = Joystick.FFB.EffectId(2)\n"
        "CondYOk = Joystick.FFB.Effect(1).Condition(FfbAxis.Y).Present And Joystick.FFB.Effect(1).DeadBand = 0.05\n"
        "Joystick.FFB.Effect(2).StartSolo(2)\n"
        "Joystick.FFB.Effect(3).Type = FfbEffectKind.Friction\n" // Unsupported on mock: silently accepted
        "Joystick.FFB.Effect(3).Start()\n"
        "Pad2.FFB.ForceX = 0.9\n"; // Device 2 has no FFB: silently accepted

    auto program = pie::compile(loop, "", init, emptyResolver);
    program.ffbOutputService = svc;
    program.joystickService = joySvc;
    pie::Runtime runtime(std::move(program));

    pie::InputFrame frame;
    auto initRes = runtime.initialize(frame);
    runtime.publishFfb(initRes);
    require(svc->published[1].effects.size() == 2, "two effects created in init");
    require(svc->published[1].effects[1].type == 8 && svc->published[1].effects[1].playing && svc->published[1].effects[1].loops == 0,
            "Spring effect started with infinite loops");
    require(near(svc->published[1].effects[1].conditions[0].deadBand, 0.05) &&
            svc->published[1].effects[1].conditions[1].present &&
            near(svc->published[1].effects[1].conditions[1].positiveCoefficient, 0.3),
            "X shortcut and Y condition stored");

    auto res = runtime.cycleFrame(frame);
    runtime.publishFfb(res);
    require(std::get<bool>(runtime.variables().at("countok")), "EffectCount and Playing queries");
    require(std::get<int64_t>(runtime.variables().at("id1")) == 1 && std::get<int64_t>(runtime.variables().at("id2")) == 2, "EffectId enumeration");
    require(std::get<bool>(runtime.variables().at("condyok")), "Condition Y and X shortcut readback");
    require(!svc->published[1].effects[1].playing && svc->published[1].effects[2].playing && svc->published[1].effects[2].loops == 2,
            "StartSolo stops effect 1 and starts effect 2 with 2 loops");
    require(svc->published.count(2) == 0, "Slot 2 without FFB silently ignored by service");
}

void testRollbackAndValidation() {
    auto svc = makeService();
    auto joySvc = makeJoysticks();
    const std::string init = "Public Passo As Long\n";
    const std::string loop =
        "Passo++\n"
        "If Passo = 1 Then\n"
        "    Joystick.FFB.ForceX = 0.25\n"
        "ElseIf Passo = 2 Then\n"
        "    On Error Resume Next\n"
        "    Joystick.FFB.ForceX = 2.5\n" // Invalid range -> Error 5, must NOT alter ForceX
        "    Joystick.FFB.Effect(0).Start()\n" // Invalid ID -> Error 5
        "ElseIf Passo = 3 Then\n"
        "    Joystick.Detach()\n"
        "End If\n";
    auto program = pie::compile(loop, "", init, emptyResolver);
    program.ffbOutputService = svc;
    program.joystickService = joySvc;
    pie::Runtime runtime(std::move(program));
    pie::InputFrame frame;

    auto r1 = runtime.cycleFrame(frame);
    runtime.publishFfb(r1);
    require(near(svc->published[1].forceX, 0.25), "cycle 1 sets 0.25");

    auto r2 = runtime.cycleFrame(frame);
    runtime.publishFfb(r2);
    require(near(svc->published[1].forceX, 0.25), "failed writes keep 0.25 intact");
    require(svc->published[1].effects.empty(), "invalid Effect(0) did not create block");

    auto r3 = runtime.cycleFrame(frame);
    runtime.publishFfb(r3);
    require(svc->releaseSlotCalls == 1 && !svc->slots[1].acquired, "Detach releases physical FFB slot immediately");

    // Compile-time rejections
    bool rejectedSet = false;
    try { pie::compile("Set Joystick.FFB = Nothing\n", emptyResolver); }
    catch (const pie::Error&) { rejectedSet = true; }
    require(rejectedSet, "Set Joystick.FFB must be rejected at compile time");

    bool rejectedReadOnly = false;
    try { pie::compile("Joystick.FFB.Supported = True\n", emptyResolver); }
    catch (const pie::Error&) { rejectedReadOnly = true; }
    require(rejectedReadOnly, "read-only FFB property rejected at compile time");

    bool rejectedHasFfbWrite = false;
    try { pie::compile("Joystick.HasFFB = True\n", emptyResolver); }
    catch (const pie::Error&) { rejectedHasFfbWrite = true; }
    require(rejectedHasFfbWrite, "Joystick.HasFFB is read-only");
}

} // namespace

int main() {
    try {
        testDirectForcePersistenceAndPolar();
        testManualEffectsWithAndConditions();
        testRollbackAndValidation();
        std::cout << "PASS: FFB output direct force persistence, manual effects/conditions, With, rollback, silent tolerance and Watch\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
