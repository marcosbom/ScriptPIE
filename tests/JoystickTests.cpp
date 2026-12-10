#include "Core/Joystick.h"
#include "Core/Ffb.h"
#include "Core/Temporal.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pie;
using Clock = std::chrono::steady_clock;

namespace {

void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

bool near(double a, double b, double eps = 1e-6) {
    return std::abs(a - b) <= eps;
}

struct MockJoystickService final : JoystickService {
    JoystickSnapshot current;
    JoystickSnapshot snapshot() override {
        auto out = current;
        current.buttonSamples.clear();
        return out;
    }
};

JoystickDeviceSnapshot makeDevice(uint64_t key, const std::string& name, int64_t vid, int64_t pid,
                                  const std::string& path, const std::string& serial,
                                  double x, double y, bool btn1, bool btn2, bool hasFfb = false) {
    JoystickDeviceSnapshot d;
    d.deviceKey = key;
    d.ffbSlot = int(key);
    d.name = name;
    d.vid = vid;
    d.pid = pid;
    d.path = path;
    d.normalizedPath = lower(path);
    d.serialNumber = serial;
    d.hasFfb = hasFfb;
    d.axisCount = 2;
    d.buttonCount = 2;
    d.standardAxes[0] = x;
    d.standardAxes[1] = y;
    d.axes = {x, y};
    d.buttons = {btn1, btn2};
    d.pov = 0;
    return d;
}

void testDefaultAutoAttachAndDynamicIndex() {
    auto svc = std::make_shared<MockJoystickService>();
    svc->current.devices = {
        makeDevice(10, "Pad Alpha", 0x045E, 0x028E, "\\\\?\\hid#vid_045e&pid_028e#1", "SER-A", 0.5, -0.25, true, false, true),
        makeDevice(20, "Wheel Beta", 0x046D, 0xC24F, "\\\\?\\hid#vid_046d&pid_c24f#2", "SER-B", -0.75, 0.25, false, true, true)
    };

    auto program = compile(R"(
        CountNow = Joystick.Count
        D1Name = Joystick.DeviceName(1)
        D2Vid = Joystick.DeviceVID(2)
        D2Pid = Joystick.DevicePID(2)
        D2Path = Joystick.DevicePath(2)
        D2Serial = Joystick.DeviceSerial(2)
        D2Ffb = Joystick.DeviceHasFFB(2)
        OutOfRange = Joystick.DeviceName(9)

        DefAttached = Joystick.Attached
        DefConn = Joystick.Connected
        DefIndex = Joystick.Index
        DefName = Joystick.Name
        DefX = Joystick.X
        DefBtn1 = Joystick.Button1
        DefHasFfb = Joystick.HasFFB
    )", "", R"(
        Public CountNow As Long
        Public D1Name As String
        Public D2Vid As Long
        Public D2Pid As Long
        Public D2Path As String
        Public D2Serial As String
        Public D2Ffb As Boolean
        Public OutOfRange As String
        Public DefAttached As Boolean
        Public DefConn As Boolean
        Public DefIndex As Long
        Public DefName As String
        Public DefX As Double
        Public DefBtn1 As Boolean
        Public DefHasFfb As Boolean
    )", {});
    program.joystickService = svc;
    Runtime runtime(std::move(program));

    runtime.cycle({});
    auto v = runtime.inspectedVariables();
    check(std::get<int64_t>(v.at("countnow")) == 2, "Count reports 2 devices");
    check(display(v.at("d1name")) == "Pad Alpha", "DeviceName(1)");
    check(std::get<int64_t>(v.at("d2vid")) == 0x046D && std::get<int64_t>(v.at("d2pid")) == 0xC24F, "DeviceVID/PID(2)");
    check(display(v.at("d2path")) == "\\\\?\\hid#vid_046d&pid_c24f#2", "DevicePath(2)");
    check(display(v.at("d2serial")) == "SER-B", "DeviceSerial(2)");
    check(truth(v.at("d2ffb")), "DeviceHasFFB(2)");
    check(display(v.at("outofrange")).empty(), "out-of-range DeviceName returns empty");
    check(truth(v.at("defattached")) && truth(v.at("defconn")) && std::get<int64_t>(v.at("defindex")) == 1, "default Joystick auto-attached to index 1");
    check(display(v.at("defname")) == "Pad Alpha" && near(number(v.at("defx")), 0.5) && truth(v.at("defbtn1")) && truth(v.at("defhasffb")), "default Joystick reads device 1");

    // Unplug device 1; device 2 moves to index 1 -> default Joystick follows index 1 dynamically regardless of VID/PID/Path!
    svc->current.devices = {
        makeDevice(20, "Wheel Beta", 0x046D, 0xC24F, "\\\\?\\hid#vid_046d&pid_c24f#2", "SER-B", -0.75, 0.25, false, true, true)
    };
    runtime.cycle({});
    v = runtime.inspectedVariables();
    check(std::get<int64_t>(v.at("countnow")) == 1, "Count updates to 1");
    check(truth(v.at("defattached")) && truth(v.at("defconn")) && std::get<int64_t>(v.at("defindex")) == 1, "default Joystick stays connected on new index 1");
    check(display(v.at("defname")) == "Wheel Beta" && near(number(v.at("defx")), -0.75) && !truth(v.at("defbtn1")), "default Joystick dynamically reads new device 1");

    // Unplug all devices -> Attached stays True, Connected becomes False, values neutral
    svc->current.devices.clear();
    runtime.cycle({});
    v = runtime.inspectedVariables();
    check(truth(v.at("defattached")) && !truth(v.at("defconn")) && std::get<int64_t>(v.at("defindex")) == 0, "empty inventory sets Connected=False while keeping default attachment");
    check(display(v.at("defname")).empty() && near(number(v.at("defx")), 0.0) && !truth(v.at("defbtn1")), "disconnected values are neutral");

    // Plug a brand new hardware model -> default Joystick auto-picks it up
    svc->current.devices = {
        makeDevice(99, "Arcade Stick", 0x0E8F, 0x0003, "\\\\?\\hid#vid_0e8f&pid_0003#99", "", 1.0, 0.0, true, false, false)
    };
    runtime.cycle({});
    v = runtime.inspectedVariables();
    check(truth(v.at("defconn")) && display(v.at("defname")) == "Arcade Stick" && near(number(v.at("defx")), 1.0), "brand new device picked up automatically by index 1");
}

void testDeclaredInstancesAttachModesAndReconnect() {
    auto svc = std::make_shared<MockJoystickService>();
    svc->current.devices = {
        makeDevice(1, "Pad A", 0x1111, 0x2222, "\\\\?\\hid#pad_a", "S1", 0.2, 0.0, false, false),
        makeDevice(2, "Pad B", 0x1111, 0x2222, "\\\\?\\hid#pad_b", "S2", 0.4, 0.0, true, false),
        makeDevice(3, "Pedals", 0x3333, 0x4444, "\\\\?\\hid#pedals", "S3", -0.8, 0.0, false, true)
    };

    auto program = compile(R"(
        IdX = ById.X
        IdConn = ById.Connected
        IdIdx = ById.Index
        PathX = ByPath.X
        PathConn = ByPath.Connected
        If System.Cycle = 2 Then ByPath.Detach()
        PathAtt = ByPath.Attached
    )", "", R"(
        Public Unbound As New Joystick
        Public ById As New Joystick
        Public ByPath As New Joystick
        Public InitUnboundAtt As Boolean
        Public InitUnboundConn As Boolean
        Public OkId As Boolean
        Public OkPath As Boolean
        Public IdX As Double
        Public IdConn As Boolean
        Public IdIdx As Long
        Public PathX As Double
        Public PathConn As Boolean
        Public PathAtt As Boolean
        InitUnboundAtt = Unbound.Attached
        InitUnboundConn = Unbound.Connected
        OkId = ById.AttachById(0x1111, 0x2222, 2)
        OkPath = ByPath.AttachByPath("\\?\HID#PEDALS")
    )", {});
    program.joystickService = svc;
    Runtime runtime(std::move(program));

    runtime.cycle({});
    auto v = runtime.inspectedVariables();
    check(!truth(v.at("initunboundatt")) && !truth(v.at("initunboundconn")), "As New Joystick starts detached");
    check(truth(v.at("okid")) && truth(v.at("okpath")), "AttachById(occ=2) and case-insensitive AttachByPath succeed");
    check(near(number(v.at("idx")), 0.4) && std::get<int64_t>(v.at("ididx")) == 2, "AttachById picked 2nd occurrence");
    check(near(number(v.at("pathx")), -0.8) && truth(v.at("pathconn")), "AttachByPath picked Pedals");

    // Reorder devices and remove 1st Pad A -> Pedals moves to index 1, Pad B moves to index 2 (occurrence 1 of 1111:2222)
    svc->current.devices = {
        makeDevice(3, "Pedals", 0x3333, 0x4444, "\\\\?\\hid#pedals", "S3", -0.6, 0.0, false, true),
        makeDevice(2, "Pad B", 0x1111, 0x2222, "\\\\?\\hid#pad_b", "S2", 0.4, 0.0, true, false)
    };
    runtime.cycle({});
    v = runtime.inspectedVariables();
    check(!truth(v.at("idconn")), "AttachById(occ=2) disconnects when only 1 unit of VID/PID remains");
    check(truth(v.at("pathconn")) && near(number(v.at("pathx")), -0.6), "AttachByPath tracks Pedals even when index changes");

    // Cycle 2 detaches ByPath
    runtime.cycle({});
    v = runtime.inspectedVariables();
    check(!truth(v.at("pathatt")), "Detach clears Attached");
}

void testTemporalOnDefaultAndDeclaredInstances() {
    auto svc = std::make_shared<MockJoystickService>();
    svc->current.devices = {
        makeDevice(10, "Pad 1", 0x1000, 0x0001, "\\\\?\\hid#1", "", 0, 0, false, false),
        makeDevice(20, "Pad 2", 0x1000, 0x0002, "\\\\?\\hid#2", "", 0, 0, false, false)
    };

    auto program = compile(R"(
        P1Edge = Pressed(Joystick.Button1)
        P1Rel = Released(Joystick.Button1)
        P1Count = PressCount(Joystick.Button1)
        P1Held = HeldTime(Joystick.Button1)
        P1Long = HeldDown(Joystick.Button1, 0.5)
        With P2
            P2Edge = Pressed(.Button1)
            P2Count = PressCount(.Button1)
        End With
    )", "", R"(
        Public P2 As New Joystick
        Public P1Edge As Boolean
        Public P1Rel As Boolean
        Public P1Count As Long
        Public P1Held As Double
        Public P1Long As Boolean
        Public P2Edge As Boolean
        Public P2Count As Long
        P2.Attach(2)
    )", {});
    program.joystickService = svc;
    Runtime runtime(std::move(program));

    auto at = [](int64_t ms) { return InputClock::time_point{} + std::chrono::milliseconds(ms); };

    runtime.cycleFrame({{}, {}, at(0)});
    auto v = runtime.inspectedVariables();
    check(!truth(v.at("p1edge")) && !truth(v.at("p2edge")), "initial cycle has no edges");

    svc->current.devices[0].buttons[0] = true;
    svc->current.devices[1].buttons[0] = true;
    runtime.cycleFrame({{}, {}, at(100)});
    v = runtime.inspectedVariables();
    check(truth(v.at("p1edge")) && std::get<int64_t>(v.at("p1count")) == 1, "Joystick.Button1 Pressed");
    check(truth(v.at("p2edge")) && std::get<int64_t>(v.at("p2count")) == 1, "With P2 Pressed(.Button1)");

    runtime.cycleFrame({{}, {}, at(650)});
    v = runtime.inspectedVariables();
    check(!truth(v.at("p1edge")) && truth(v.at("p1long")) && near(number(v.at("p1held")), 0.55, 1e-3), "HeldTime and HeldDown on Joystick.Button1");

    svc->current.devices[0].buttons[0] = false;
    runtime.cycleFrame({{}, {}, at(700)});
    v = runtime.inspectedVariables();
    check(truth(v.at("p1rel")) && !truth(v.at("p1long")), "Released on Joystick.Button1");

    // Compile-time rejections: legacy Joystick1 removed, non-button temporal rejected, read-only rejected
    auto noDev = [](const std::string&, PropertyInfo&) { return false; };
    bool rejectedLegacy = false;
    try { compile("Dim X As Double = Joystick1.X\n", noDev); }
    catch (const Error&) { rejectedLegacy = true; }
    check(rejectedLegacy, "Legacy Joystick1 must be rejected at compile time");

    bool rejectedTemporalNonButton = false;
    try { compile("Dim B As Boolean = Pressed(Joystick.Connected)\n", noDev); }
    catch (const Error& e) { rejectedTemporalNonButton = e.code == ErrorCode::TypeMismatch; }
    check(rejectedTemporalNonButton, "Pressed(Joystick.Connected) rejected with TypeMismatch");

    bool rejectedWrite = false;
    try { compile("Joystick.X = 0.5\n", noDev); }
    catch (const Error&) { rejectedWrite = true; }
    check(rejectedWrite, "Joystick.X is read-only");
}

} // namespace

int main() {
    try {
        testDefaultAutoAttachAndDynamicIndex();
        testDeclaredInstancesAttachModesAndReconnect();
        testTemporalOnDefaultAndDeclaredInstances();
        std::cout << "PASS: Joystick default auto-attach, dynamic Index, AttachById/ByPath/Detach, inventory, temporal and no-legacy checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
