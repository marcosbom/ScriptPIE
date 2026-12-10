#include "Devices/XInput.h"
#include "BundledSpxTest.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pie;

namespace {

void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

bool near(double a, double b, double eps = 1e-6) {
    return std::abs(a - b) <= eps;
}

struct MockXInputService final : XInputService {
    XInputSnapshot current;
    std::array<std::pair<double, double>, XInputMaxSlots> motors{};
    std::array<bool, XInputMaxSlots> motorActive{};
    int applyCalls = 0;
    int releaseSlotCalls = 0;
    int releaseAllCalls = 0;
    bool paused = false;

    XInputSnapshot snapshot(bool consumeButtons) override {
        auto out = current;
        if (consumeButtons) current.buttonSamples.clear();
        return out;
    }

    void applyVibration(int slot1Based, double leftMotor, double rightMotor) noexcept override {
        if (slot1Based < 1 || slot1Based > XInputMaxSlots) return;
        ++applyCalls;
        motors[size_t(slot1Based - 1)] = {leftMotor, rightMotor};
        motorActive[size_t(slot1Based - 1)] = true;
    }

    void releaseSlot(int slot1Based) noexcept override {
        if (slot1Based < 1 || slot1Based > XInputMaxSlots) return;
        ++releaseSlotCalls;
        motors[size_t(slot1Based - 1)] = {0.0, 0.0};
        motorActive[size_t(slot1Based - 1)] = false;
    }

    void setExecutionPaused(bool p) noexcept override {
        paused = p;
    }

    void releaseAll() noexcept override {
        ++releaseAllCalls;
        for (int i = 0; i < XInputMaxSlots; ++i) {
            motors[size_t(i)] = {0.0, 0.0};
            motorActive[size_t(i)] = false;
        }
    }
};

XInputSlotSnapshot makeController(uint64_t gen, double lx, double ly, double rx, double ry,
                                  double lt, double rt, int64_t subType = 1,
                                  int64_t batType = 1, int64_t batLevel = 3, bool wireless = false) {
    XInputSlotSnapshot s;
    s.connected = true;
    s.generation = gen;
    s.leftStickX = lx;
    s.leftStickY = ly;
    s.rightStickX = rx;
    s.rightStickY = ry;
    s.leftTrigger = lt;
    s.rightTrigger = rt;
    s.subType = subType;
    s.batteryType = batType;
    s.batteryLevel = batLevel;
    s.wireless = wireless;
    return s;
}

void testDefaultInstanceInventoryAndValues() {
    auto svc = std::make_shared<MockXInputService>();
    svc->current.controllers[0] = makeController(1, -0.5, -1.0, 0.25, 0.75, 0.4, 0.9, 1, 2, 2, true);
    svc->current.controllers[0].buttons[int(XInputButton::A)] = true;
    svc->current.controllers[0].buttons[int(XInputButton::LeftShoulder)] = true;
    svc->current.controllers[0].buttons[int(XInputButton::Up)] = true;
    svc->current.controllers[0].buttons[int(XInputButton::Guide)] = true;
    svc->current.controllers[2] = makeController(2, 0.8, 0.0, 0.0, 0.0, 0.0, 0.0, 2, 1, 3, false);

    auto noDev = [](const std::string&, PropertyInfo&) { return false; };
    auto program = spx_test::compile(R"(
        Cnt = XInput.Count
        Inv1 = XInput.DeviceConnected(1)
        Inv2 = XInput.DeviceConnected(2)
        Inv3 = XInput.DeviceConnected(3)
        InvOut = XInput.DeviceConnected(9)
        Sub3 = XInput.DeviceSubType(3)
        Att = XInput.Attached
        Conn = XInput.Connected
        Idx = XInput.Index
        LX = XInput.LeftStickX
        LY = XInput.LeftStickY
        RX = XInput.RightStickX
        RY = XInput.RightStickY
        LT = XInput.LeftTrigger
        RT = XInput.RightTrigger
        BtnA = XInput.A
        BtnLS = XInput.LeftShoulder
        BtnUp = XInput.Up
        BtnGuide = XInput.Guide
        BtnB = XInput.B
        SubT = XInput.SubType
        BatT = XInput.BatteryType
        BatL = XInput.BatteryLevel
        Wrl = XInput.Wireless
        IsGamepad = (XInput.SubType = XInputSubType.Gamepad)
        IsAlk = (XInput.BatteryType = XInputBatteryType.Alkaline)
        IsMed = (XInput.BatteryLevel = XInputBatteryLevel.Medium)
        IsWheel3 = (Sub3 = XInputSubType.Wheel)
    )", "", R"(
        Public Cnt As Long
        Public Inv1 As Boolean
        Public Inv2 As Boolean
        Public Inv3 As Boolean
        Public InvOut As Boolean
        Public Sub3 As Long
        Public Att As Boolean
        Public Conn As Boolean
        Public Idx As Long
        Public LX As Double
        Public LY As Double
        Public RX As Double
        Public RY As Double
        Public LT As Double
        Public RT As Double
        Public BtnA As Boolean
        Public BtnLS As Boolean
        Public BtnUp As Boolean
        Public BtnGuide As Boolean
        Public BtnB As Boolean
        Public SubT As Long
        Public BatT As Long
        Public BatL As Long
        Public Wrl As Boolean
        Public IsGamepad As Boolean
        Public IsAlk As Boolean
        Public IsMed As Boolean
        Public IsWheel3 As Boolean
    )", noDev);
    spx_test::setService<XInputService>(program,XInputServiceName,svc);
    Runtime runtime(std::move(program));

    runtime.cycle({});
    auto v = runtime.inspectedVariables();
    check(std::get<int64_t>(v.at("cnt")) == 2, "Count = 2");
    check(truth(v.at("inv1")) && !truth(v.at("inv2")) && truth(v.at("inv3")) && !truth(v.at("invout")), "DeviceConnected inventory");
    check(truth(v.at("att")) && truth(v.at("conn")) && std::get<int64_t>(v.at("idx")) == 1, "Default XInput auto-attached to slot 1");
    check(near(number(v.at("lx")), -0.5) && near(number(v.at("ly")), -1.0), "Left stick standardized Y (-1 = up)");
    check(near(number(v.at("rx")), 0.25) && near(number(v.at("ry")), 0.75), "Right stick values");
    check(near(number(v.at("lt")), 0.4) && near(number(v.at("rt")), 0.9), "Independent triggers");
    check(truth(v.at("btna")) && truth(v.at("btnls")) && truth(v.at("btnup")) && truth(v.at("btnguide")) && !truth(v.at("btnb")), "Buttons");
    check(truth(v.at("isgamepad")) && truth(v.at("isalk")) && truth(v.at("ismed")) && truth(v.at("iswheel3")) && truth(v.at("wrl")), "Metadata & enums");
    check(near(number(v.at("xinput.leftsticky")), -1.0) && truth(v.at("xinput.guide")), "Watch snapshot exposes XInput properties");
}

void testAttachDetachVibrationPersistenceClampRollback() {
    auto svc = std::make_shared<MockXInputService>();
    svc->current.controllers[0] = makeController(1, 0, 0, 0, 0, 0, 0);

    auto noDev = [](const std::string&, PropertyInfo&) { return false; };
    auto program = spx_test::compile(R"(
        If System.Cycle = 0 Then
            XInput.LeftMotor = 1.5
            XInput.RightMotor = -0.3
            P2.LeftMotor = 0.7
        ElseIf System.Cycle = 1 Then
            // Persistent across cycle without re-assigning
            ReadL = XInput.LeftMotor
            ReadR = XInput.RightMotor
        ElseIf System.Cycle = 2 Then
            // Rollback on error inside Sub
            On Error Resume Next
            FailVib()
            On Error GoTo 0
            AfterErrL = XInput.LeftMotor
        ElseIf System.Cycle = 3 Then
            XInput.StopVibration()
        ElseIf System.Cycle = 4 Then
            XInput.SetVibration(0.6, 0.25)
        ElseIf System.Cycle = 5 Then
            XInput.Detach()
        End If
        P2Conn = P2.Connected
        P2Att = P2.Attached
        P2Idx = P2.Index
        DefAtt = XInput.Attached
        DefIdx = XInput.Index
    )", R"(
        Sub FailVib()
            XInput.SetVibration(0.1, 0.9)
            Dim z As Long = 0
            Dim boom As Long = 1 / z
        End Sub
    )", R"(
        Public P2 As New XInput
        Public InitP2Att As Boolean
        Public InitP2Idx As Long
        Public Attach2Now As Boolean
        Public ReadL As Double
        Public ReadR As Double
        Public AfterErrL As Double
        Public P2Conn As Boolean
        Public P2Att As Boolean
        Public P2Idx As Long
        Public DefAtt As Boolean
        Public DefIdx As Long
        InitP2Att = P2.Attached
        InitP2Idx = P2.Index
        Attach2Now = P2.Attach(2)
    )", noDev);
    spx_test::setService<XInputService>(program,XInputServiceName,svc);
    Runtime runtime(std::move(program));

    // Cycle 0: clamp 1.5 -> 1.0, -0.3 -> 0.0; P2 disconnected write silently ignored
    auto r0 = spx_test::cycle(runtime,{{}, {}, InputClock::now()});
    spx_test::publish(runtime,r0);
    auto v = runtime.inspectedVariables();
    check(!truth(v.at("initp2att")) && std::get<int64_t>(v.at("initp2idx")) == 0, "As New XInput starts detached");
    check(!truth(v.at("attach2now")) && truth(v.at("p2att")) && !truth(v.at("p2conn")) && std::get<int64_t>(v.at("p2idx")) == 2, "Attach to offline slot keeps Attached=True and Index=2");
    check(svc->motorActive[0] && near(svc->motors[0].first, 1.0) && near(svc->motors[0].second, 0.0), "Clamp motors [0..1] on publish");
    runtime.setSpxPaused(true);
    check(svc->paused, "SPX pause reaches the XInput device service");
    runtime.setSpxPaused(false);
    check(!svc->paused, "SPX resume reaches the XInput device service");
    check(!svc->motorActive[1], "Disconnected P2 vibration silently ignored");

    // Cycle 1: slot 2 plugs in -> P2 auto-connects; slot 1 vibration persists
    svc->current.controllers[1] = makeController(2, 0.5, 0, 0, 0, 0, 0);
    auto r1 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r1);
    v = runtime.inspectedVariables();
    check(truth(v.at("p2conn")), "P2 auto-connects when slot 2 comes online");
    check(near(number(v.at("readl")), 1.0) && near(number(v.at("readr")), 0.0), "Motors persist across cycles");
    check(svc->motorActive[0] && near(svc->motors[0].first, 1.0), "Published vibration stays active across cycles");

    // Cycle 2: error inside FailVib rolls back staged vibration
    auto r2 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r2);
    v = runtime.inspectedVariables();
    check(near(number(v.at("aftererrl")), 1.0) && near(svc->motors[0].first, 1.0) && near(svc->motors[0].second, 0.0), "OutputGuard rolls back failed vibration update");

    // Cycle 3: StopVibration zeroes motors
    auto r3 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r3);
    check(near(svc->motors[0].first, 0.0) && near(svc->motors[0].second, 0.0), "StopVibration sets motors to 0");

    // Cycle 4: SetVibration(0.6, 0.25)
    auto r4 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r4);
    check(near(svc->motors[0].first, 0.6) && near(svc->motors[0].second, 0.25), "SetVibration publishes both motors");

    // Cycle 5: Detach() immediately releases slot 1
    auto r5 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r5);
    v = runtime.inspectedVariables();
    check(!truth(v.at("defatt")) && std::get<int64_t>(v.at("defidx")) == 0, "Detach clears Attached and Index");
    check(svc->releaseSlotCalls >= 1 && !svc->motorActive[0], "Detach releases slot vibration immediately");

    // finishObjects calls releaseAll
    runtime.finishObjects();
    check(svc->releaseAllCalls >= 1, "finishObjects releases all XInput slots");
}

void testDisconnectClearsStaleVibrationAndInvalidSlot() {
    auto svc = std::make_shared<MockXInputService>();
    svc->current.controllers[0] = makeController(1, 0, 0, 0, 0, 0, 0);

    auto noDev = [](const std::string&, PropertyInfo&) { return false; };
    auto program = spx_test::compile(R"(
        If System.Cycle = 0 Then XInput.LeftMotor = 0.8
        M = XInput.LeftMotor
        On Error Resume Next
        Dim Bad As Boolean = XInput.Attach(5)
        ErrCode = Err.Number
        On Error GoTo 0
    )", "", R"(
        Public M As Double
        Public ErrCode As Long
    )", noDev);
    spx_test::setService<XInputService>(program,XInputServiceName,svc);
    Runtime runtime(std::move(program));

    auto r0 = spx_test::cycle(runtime,{{}, {}, InputClock::now()});
    spx_test::publish(runtime,r0);
    auto v = runtime.inspectedVariables();
    check(std::get<int64_t>(v.at("errcode")) == 5, "Attach(5) raises Error 5");
    check(near(svc->motors[0].first, 0.8), "Initial motor active");

    // Unplug slot 1 -> clears staged vibration and releases slot
    svc->current.controllers[0] = {};
    auto r1 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r1);
    check(!svc->motorActive[0], "Disconnect releases vibration");

    // Reconnect slot 1 -> stays silent (0.0) until script writes again
    svc->current.controllers[0] = makeController(2, 0, 0, 0, 0, 0, 0);
    auto r2 = runtime.cycleFrame({{}, {}, InputClock::now()});
    spx_test::publish(runtime,r2);
    v = runtime.inspectedVariables();
    check(near(number(v.at("m")), 0.0) && !svc->motorActive[0], "Reconnect does not replay stale pre-disconnect vibration");
}

void testTemporalAndCompileRejections() {
    auto svc = std::make_shared<MockXInputService>();
    svc->current.controllers[0] = makeController(10, 0, 0, 0, 0, 0, 0);
    svc->current.controllers[1] = makeController(20, 0, 0, 0, 0, 0, 0);

    auto noDev = [](const std::string&, PropertyInfo&) { return false; };
    auto program = spx_test::compile(R"(
        P1Edge = Pressed(XInput.A)
        P1Rel = Released(XInput.A)
        P1Cnt = PressCount(XInput.A)
        P1Held = HeldTime(XInput.A)
        P1Long = HeldDown(XInput.A, 0.5)
        With P2
            P2Edge = Pressed(.Guide)
            P2Cnt = PressCount(.Guide)
        End With
    )", "", R"(
        Public P2 As New XInput
        Public P1Edge As Boolean
        Public P1Rel As Boolean
        Public P1Cnt As Long
        Public P1Held As Double
        Public P1Long As Boolean
        Public P2Edge As Boolean
        Public P2Cnt As Long
        P2.Attach(2)
    )", noDev);
    spx_test::setService<XInputService>(program,XInputServiceName,svc);
    Runtime runtime(std::move(program));

    auto at = [](int64_t ms) { return InputClock::time_point{} + std::chrono::milliseconds(ms); };

    runtime.cycleFrame({{}, {}, at(0)});
    auto v = runtime.inspectedVariables();
    check(!truth(v.at("p1edge")) && !truth(v.at("p2edge")), "Initial cycle has no temporal edges");

    svc->current.controllers[0].buttons[int(XInputButton::A)] = true;
    svc->current.controllers[1].buttons[int(XInputButton::Guide)] = true;
    svc->current.buttonSamples[xinputButtonKey(1,int(XInputButton::A))]={true,2,1,{},10};
    runtime.cycleFrame({{}, {}, at(100)});
    v = runtime.inspectedVariables();
    check(truth(v.at("p1edge")) && std::get<int64_t>(v.at("p1cnt")) == 2, "XInput preserves button transitions accumulated between cycles");
    check(truth(v.at("p2edge")) && std::get<int64_t>(v.at("p2cnt")) == 1, "With P2 Pressed(.Guide)");

    runtime.cycleFrame({{}, {}, at(650)});
    v = runtime.inspectedVariables();
    check(!truth(v.at("p1edge")) && truth(v.at("p1long")) && near(number(v.at("p1held")), 0.55, 1e-3), "HeldTime and HeldDown on XInput.A");

    svc->current.controllers[0].buttons[int(XInputButton::A)] = false;
    runtime.cycleFrame({{}, {}, at(700)});
    v = runtime.inspectedVariables();
    check(truth(v.at("p1rel")) && !truth(v.at("p1long")), "Released(XInput.A)");

    // Compile-time rejections
    bool rejectedAxisTemporal = false;
    try { spx_test::compile("Dim B As Boolean = Pressed(XInput.LeftStickX)\n", noDev); }
    catch (const Error& e) { rejectedAxisTemporal = e.code == ErrorCode::TypeMismatch; }
    check(rejectedAxisTemporal, "Pressed(XInput.LeftStickX) must fail with TypeMismatch");

    bool rejectedConnTemporal = false;
    try { spx_test::compile("Dim B As Boolean = Pressed(XInput.Connected)\n", noDev); }
    catch (const Error& e) { rejectedConnTemporal = e.code == ErrorCode::TypeMismatch; }
    check(rejectedConnTemporal, "Pressed(XInput.Connected) must fail with TypeMismatch");

    bool rejectedWriteBtn = false;
    try { spx_test::compile("XInput.A = True\n", noDev); }
    catch (const Error&) { rejectedWriteBtn = true; }
    check(rejectedWriteBtn, "XInput.A is read-only");

    bool rejectedWriteAxis = false;
    try { spx_test::compile("XInput.LeftStickY = 0.5\n", noDev); }
    catch (const Error&) { rejectedWriteAxis = true; }
    check(rejectedWriteAxis, "XInput.LeftStickY is read-only");
}

} // namespace

int main() {
    try {
        testDefaultInstanceInventoryAndValues();
        testAttachDetachVibrationPersistenceClampRollback();
        testDisconnectClearsStaleVibrationAndInvalidSlot();
        testTemporalAndCompileRejections();
        std::cout << "PASS: XInput default auto-attach, Attach/Detach, standardized Y, 15 buttons, temporal, persistent clamped vibration, rollback and Watch\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
