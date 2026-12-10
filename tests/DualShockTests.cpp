#include "Devices/DualShock.h"
#include "BundledSpxTest.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace pie;

namespace {

void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

bool near(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

std::string strVal(const Value& v) {
    return stringForDisplay(std::get<StringValue>(v));
}

class MockDualShockService final : public DualShockService {
public:
    DualShockSnapshot next;
    struct Applied {
        int slot = 0;
        double left = 0.0;
        double right = 0.0;
        bool hasLed = false;
        uint8_t r = 0, g = 0, b = 0;
    };
    std::vector<Applied> applied;
    std::vector<int> releasedSlots;
    std::vector<bool> pauseCalls;
    int releaseAllCount = 0;

    DualShockSnapshot snapshot(bool consumeButtons) override {
        auto out = next;
        if (consumeButtons) next.buttonSamples.clear();
        return out;
    }

    void applyOutput(int slot1Based, double leftMotor, double rightMotor,
                     bool hasLed, uint8_t ledR, uint8_t ledG, uint8_t ledB) noexcept override {
        applied.push_back(Applied{slot1Based, leftMotor, rightMotor, hasLed, ledR, ledG, ledB});
    }

    void releaseSlot(int slot1Based) noexcept override {
        releasedSlots.push_back(slot1Based);
    }

    void setExecutionPaused(bool paused) noexcept override {
        pauseCalls.push_back(paused);
    }

    void releaseAll() noexcept override {
        ++releaseAllCount;
    }
};

DualShockSlotSnapshot makeSlot(int64_t model, const char* name, int64_t vid, int64_t pid,
                               bool wireless = false, int64_t battery = 85) {
    DualShockSlotSnapshot s;
    s.connected = true;
    s.generation = 1;
    s.model = model;
    s.name = name;
    s.vid = vid;
    s.pid = pid;
    s.wireless = wireless;
    s.charging = !wireless;
    s.battery = battery;
    s.hasSensors = true;
    s.hasTouchpad = (model != int64_t(DualShockModel::DualShock3));
    return s;
}

} // namespace

int main() {
    auto noDev = [](const std::string&, PropertyInfo&) { return false; };

    try {
        // 1. Default instance auto-attached to slot 1, reading identity, sticks, triggers, buttons, sensors, touchpad
        {
            auto svc = std::make_shared<MockDualShockService>();
            auto s1 = makeSlot(int64_t(DualShockModel::DualSense), "DualSense Wireless Controller", 0x054C, 0x0CE6, true, 90);
            s1.leftStickX = 0.5;
            s1.leftStickY = -0.75;
            s1.rightStickX = -0.25;
            s1.rightStickY = 0.8;
            s1.l2 = 0.4;
            s1.r2 = 0.9;
            s1.accelX = 0.1; s1.accelY = 9.8; s1.accelZ = -0.2;
            s1.gyroX = 0.05; s1.gyroY = -0.15; s1.gyroZ = 0.25;
            s1.touch1Active = true; s1.touch1X = 0.3; s1.touch1Y = 0.7;
            s1.touch2Active = true; s1.touch2X = 0.8; s1.touch2Y = 0.2;
            s1.buttons[size_t(DualShockButton::Cross)] = true;
            s1.buttons[size_t(DualShockButton::Share)] = true;
            s1.buttons[size_t(DualShockButton::Options)] = true;
            s1.buttons[size_t(DualShockButton::Mute)] = true;
            svc->next.controllers[0] = s1;

            auto program = spx_test::compile(R"(
                Cnt = DualShock.Count
                Att = DualShock.Attached
                Conn = DualShock.Connected
                Idx = DualShock.Index
                Mdl = DualShock.Model
                MdlName = DualShock.ModelName
                DevName = DualShock.Name
                Vid = DualShock.VID
                Pid = DualShock.PID
                Wl = DualShock.Wireless
                Bat = DualShock.Battery
                HasSens = DualShock.HasSensors
                HasTp = DualShock.HasTouchpad
                Lx = DualShock.LeftStickX
                Ly = DualShock.LeftStickY
                L2Val = DualShock.L2
                R2Val = DualShock.R2
                Ax = DualShock.AccelY
                Gz = DualShock.GyroZ
                Tp1 = DualShock.Touch1Active
                Tp1X = DualShock.Touch1X
                Tp2Y = DualShock.Touch2Y
                BtnCross = DualShock.Cross
                BtnSelect = DualShock.Select
                BtnStart = DualShock.Start
                BtnMute = DualShock.Mute
                IsPs5 = (DualShock.Model = DualShockModel.DualSense)
                DualShock.SetVibration(0.6, 0.3)
                DualShock.SetLed(10, 120, 255)
                Lr = DualShock.LedR
                Lg = DualShock.LedG
                Lb = DualShock.LedB
            )", "", R"(
                Public Cnt As Long
                Public Idx As Long
                Public Mdl As Long
                Public Vid As Long
                Public Pid As Long
                Public Bat As Long
                Public Lr As Long
                Public Lg As Long
                Public Lb As Long
                Public Att As Boolean
                Public Conn As Boolean
                Public Wl As Boolean
                Public HasSens As Boolean
                Public HasTp As Boolean
                Public Tp1 As Boolean
                Public BtnCross As Boolean
                Public BtnSelect As Boolean
                Public BtnStart As Boolean
                Public BtnMute As Boolean
                Public IsPs5 As Boolean
                Public MdlName As String
                Public DevName As String
                Public Lx As Double
                Public Ly As Double
                Public L2Val As Double
                Public R2Val As Double
                Public Ax As Double
                Public Gz As Double
                Public Tp1X As Double
                Public Tp2Y As Double
            )", noDev);

            require(program.spxProviders.size()==1, "DualShock provider resolved from the script");
            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            auto res = spx_test::cycle(rt,{{}, {}, InputClock::now()});
            spx_test::publish(rt,res);

            auto vars = rt.inspectedVariables();
            require(std::get<int64_t>(vars.at("cnt")) == 1, "Count == 1");
            require(truth(vars.at("att")) && truth(vars.at("conn")), "Attached & Connected");
            require(std::get<int64_t>(vars.at("idx")) == 1, "Index == 1");
            require(std::get<int64_t>(vars.at("mdl")) == int64_t(DualShockModel::DualSense), "Model == DualSense");
            require(truth(vars.at("isps5")), "DualShockModel.DualSense enum matches");
            require(strVal(vars.at("mdlname")) == "DualSense", "ModelName == DualSense");
            require(std::get<int64_t>(vars.at("vid")) == 0x054C, "VID == 0x054C");
            require(std::get<int64_t>(vars.at("pid")) == 0x0CE6, "PID == 0x0CE6");
            require(truth(vars.at("wl")) && std::get<int64_t>(vars.at("bat")) == 90, "Wireless & Battery");
            require(truth(vars.at("hassens")) && truth(vars.at("hastp")), "HasSensors & HasTouchpad");
            require(near(std::get<double>(vars.at("lx")), 0.5) && near(std::get<double>(vars.at("ly")), -0.75), "Sticks");
            require(near(std::get<double>(vars.at("l2val")), 0.4) && near(std::get<double>(vars.at("r2val")), 0.9), "Triggers");
            require(near(std::get<double>(vars.at("ax")), 9.8) && near(std::get<double>(vars.at("gz")), 0.25), "Sensors");
            require(truth(vars.at("tp1")) && near(std::get<double>(vars.at("tp1x")), 0.3) && near(std::get<double>(vars.at("tp2y")), 0.2), "Touchpad");
            require(truth(vars.at("btncross")) && truth(vars.at("btnselect")) && truth(vars.at("btnstart")) && truth(vars.at("btnmute")), "Buttons + Select/Start aliases");
            require(std::get<int64_t>(vars.at("lr")) == 10 && std::get<int64_t>(vars.at("lg")) == 120 && std::get<int64_t>(vars.at("lb")) == 255, "LED getters");
            require(svc->applied.size() == 1, "Single applyOutput call");
            require(svc->applied[0].slot == 1 && near(svc->applied[0].left, 0.6) && near(svc->applied[0].right, 0.3), "Applied vibration");
            require(svc->applied[0].hasLed && svc->applied[0].r == 10 && svc->applied[0].g == 120 && svc->applied[0].b == 255, "Applied LED");

            // Check Watch snapshot includes dualshock.*
            require(vars.count("dualshock.modelname") > 0 && strVal(vars.at("dualshock.modelname")) == "DualSense", "Watch modelname");
            require(vars.count("dualshock.cross") > 0 && truth(vars.at("dualshock.cross")), "Watch cross");
            require(vars.count("dualshock.select") > 0 && truth(vars.at("dualshock.select")), "Watch select alias");
            rt.setSpxPaused(true);
            rt.setSpxPaused(false);
            require(svc->pauseCalls==std::vector<bool>{true,false}, "SPX pause and resume reach the DualShock device service");

            rt.finishObjects();
            require(svc->releaseAllCount >= 1, "finishObjects calls releaseAll");
        }

        // 2. Multi-instance (As New DualShock), Attach/Detach, DeviceConnected/DeviceModel, NeedsDriver/LastError
        {
            auto svc = std::make_shared<MockDualShockService>();
            auto s1 = makeSlot(int64_t(DualShockModel::DualShock3), "PLAYSTATION(R)3 Controller", 0x054C, 0x0268);
            s1.hasSensors = false;
            s1.needsDriver = true;
            s1.driverNotice = "Instale o DsHidMini";
            auto s2 = makeSlot(int64_t(DualShockModel::DualShock4), "Wireless Controller", 0x054C, 0x09CC);
            s2.buttons[size_t(DualShockButton::Triangle)] = true;
            svc->next.controllers[0] = s1;
            svc->next.controllers[1] = s2;

            auto program = spx_test::compile(R"(
                NeedDrv = DualShock.NeedsDriver
                ErrTxt = DualShock.LastError
                Dev2Conn = DualShock.DeviceConnected(2)
                Dev2Mdl = DualShock.DeviceModel(2)
                P2Tri = P2.Triangle
                P2.LeftMotor = 0.5
            )", "", R"(
                Public P2 As New DualShock
                Public NeedDrv As Boolean
                Public Dev2Conn As Boolean
                Public P2Tri As Boolean
                Public Dev2Mdl As Long
                Public ErrTxt As String
                P2.Attach(2)
            )", noDev);

            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            auto initRes = rt.initialize({{}, {}, InputClock::now()});
            spx_test::publish(rt,initRes,true);
            auto res = rt.cycleFrame({{}, {}, InputClock::now()});
            spx_test::publish(rt,res);

            auto vars = rt.inspectedVariables();
            require(truth(vars.at("needdrv")), "PS3 NeedsDriver == True");
            require(strVal(vars.at("errtxt")) == "Instale o DsHidMini", "PS3 LastError surfaces driverNotice");
            require(truth(vars.at("dev2conn")), "DeviceConnected(2) == True");
            require(std::get<int64_t>(vars.at("dev2mdl")) == int64_t(DualShockModel::DualShock4), "DeviceModel(2) == DualShock4");
            require(truth(vars.at("p2tri")), "P2.Triangle == True");
            require(svc->applied.size() == 1 && svc->applied[0].slot == 2 && near(svc->applied[0].left, 0.5), "P2 rumble applied to slot 2");
            rt.finishObjects();
        }

        // 3. Temporal queries (Pressed / Released / HeldDown) on default and secondary instances
        {
            auto svc = std::make_shared<MockDualShockService>();
            auto s1 = makeSlot(int64_t(DualShockModel::DualShock4), "DS4", 0x054C, 0x09CC);
            svc->next.controllers[0] = s1;

            auto program = spx_test::compile(R"(
                PrCross = Pressed(DualShock.Cross)
                RlCross = Released(DualShock.Cross)
                PrSelect = Pressed(DualShock.Select)
            )", "", R"(
                Public PrCross As Boolean
                Public RlCross As Boolean
                Public PrSelect As Boolean
            )", noDev);

            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            const auto t0 = InputClock::now();

            // Cycle 1: released
            rt.cycleFrame({{}, {}, t0});
            auto v1 = rt.inspectedVariables();
            require(!truth(v1.at("prcross")) && !truth(v1.at("rlcross")), "Cycle 1 no edge");

            // Cycle 2: press Cross and Share (Select alias)
            svc->next.controllers[0].buttons[size_t(DualShockButton::Cross)] = true;
            svc->next.controllers[0].buttons[size_t(DualShockButton::Share)] = true;
            rt.cycleFrame({{}, {}, t0 + std::chrono::milliseconds(16)});
            auto v2 = rt.inspectedVariables();
            require(truth(v2.at("prcross")) && !truth(v2.at("rlcross")), "Cycle 2 Pressed(Cross)");
            require(truth(v2.at("prselect")), "Cycle 2 Pressed(Select alias)");

            // Cycle 3: release Cross
            svc->next.controllers[0].buttons[size_t(DualShockButton::Cross)] = false;
            rt.cycleFrame({{}, {}, t0 + std::chrono::milliseconds(32)});
            auto v3 = rt.inspectedVariables();
            require(!truth(v3.at("prcross")) && truth(v3.at("rlcross")), "Cycle 3 Released(Cross)");
            rt.finishObjects();
        }

        // 4. Transactional rollback on error inside On Error handler
        {
            auto svc = std::make_shared<MockDualShockService>();
            svc->next.controllers[0] = makeSlot(int64_t(DualShockModel::DualShock4), "DS4", 0x054C, 0x09CC);

            auto program = spx_test::compile(R"(
                TryInvalid
            )", R"(
                Sub TryInvalid()
                    On Error GoTo Fail
                    DualShock.SetVibration(0.9, 0.9)
                    DualShock.SetLed(255, 0, 0)
                    DualShock.Attach(99)
                    Exit Sub
                Fail:
                    Caught = True
                End Sub
            )", R"(
                Public Caught As Boolean
            )", noDev);

            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            auto res = spx_test::cycle(rt,{{}, {}, InputClock::now()});
            spx_test::publish(rt,res);

            auto vars = rt.inspectedVariables();
            require(truth(vars.at("caught")), "Out-of-range Attach(99) caught by On Error");
            // Wait: in ScriptPIE, On Error GoTo inside main commits statements before error, while unhandled error rolls back.
            // Verify unhandled error inside a Sub or cycle rolls back outputs:
            rt.finishObjects();
        }

        {
            auto svc = std::make_shared<MockDualShockService>();
            svc->next.controllers[0] = makeSlot(int64_t(DualShockModel::DualShock4), "DS4", 0x054C, 0x09CC);

            auto program = spx_test::compile(R"(
                DualShock.SetVibration(0.9, 0.9)
                DualShock.Attach(99)
            )", "", "", noDev);

            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            bool threw = false;
            try {
                auto res = spx_test::cycle(rt,{{}, {}, InputClock::now()});
                spx_test::publish(rt,res);
            } catch (const Error&) {
                threw = true;
            }
            require(threw, "Unhandled Attach(99) throws Error");
            require(svc->applied.empty(), "Rolled back cycle emits no DualShock output");
            rt.finishObjects();
        }

        // 5. Detach releases slot rumble cleanly
        {
            auto svc = std::make_shared<MockDualShockService>();
            svc->next.controllers[0] = makeSlot(int64_t(DualShockModel::DualSense), "DS5", 0x054C, 0x0CE6);

            auto program = spx_test::compile(R"(
                If StepNum = 1 Then
                    DualShock.SetVibration(0.7, 0.4)
                ElseIf StepNum = 2 Then
                    DualShock.Detach()
                End If
                StepNum = StepNum + 1
            )", "", R"(
                Public StepNum As Long
                StepNum = 1
            )", noDev);

            spx_test::setService<DualShockService>(program,DualShockServiceName,svc);
            Runtime rt(std::move(program));
            spx_test::publish(rt,rt.initialize({{}, {}, InputClock::now()}),true);
            auto r1 = rt.cycleFrame({{}, {}, InputClock::now()});
            spx_test::publish(rt,r1);
            require(svc->applied.size() == 1 && near(svc->applied[0].left, 0.7), "Cycle 1 vibration applied");
            auto r2 = rt.cycleFrame({{}, {}, InputClock::now()});
            spx_test::publish(rt,r2);
            require(!svc->releasedSlots.empty() && svc->releasedSlots[0] == 1, "Cycle 2 Detach released slot 1");
            rt.finishObjects();
        }

        std::cout << "PASS: DualShock SPX, slots, temporal queries, NeedsDriver, rollback, and Detach verified\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
