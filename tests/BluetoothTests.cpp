#include "Core/Bluetooth.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Wiimote.h"
#include <array>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int checks = 0;

void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

std::string asText(const pie::Value& v) {
    if (const auto* s = std::get_if<pie::StringValue>(&v)) {
        return pie::stringToUtf8(*s, pie::StringCode::Unicode, pie::Location{});
    }
    throw std::runtime_error("Esperada StringValue.");
}

struct MockBluetoothService final : pie::BluetoothService {
    pie::BluetoothSnapshot state;
    int refreshCalls = 0;
    int scanCalls = 0;
    int stopCalls = 0;
    int cancelCalls = 0;
    int removeWiimotesCalls = 0;
    std::string lastPairWiimoteMode;
    int lastPairWiimoteTimeout = 0;
    std::string lastPairAddr;
    std::string lastPairPin;
    std::string lastEnableHidAddr;
    std::string lastRemoveAddr;

    MockBluetoothService() {
        state.available = true;
        state.radioName = "Generic Bluetooth Radio";
        state.radioAddress = "00:1A:7D:DA:71:13";
        state.status = "Idle";
        state.lastMessage = "Pronto";
        state.devices = {
            {"Nintendo RVL-CNT-01", "00:1F:C5:12:34:56", true, true, true, 0x002504},
            {"Nintendo RVL-CNT-01-TR", "E0:E7:51:AA:BB:CC", false, true, false, 0x002504}
        };
    }

    pie::BluetoothSnapshot snapshot() const override { return state; }
    void refresh() override { ++refreshCalls; }
    bool startScan(int timeoutSeconds) override {
        ++scanCalls;
        state.busy = true;
        state.status = "Scanning";
        state.lastMessage = "Buscando (" + std::to_string(timeoutSeconds) + "s)";
        return true;
    }
    void stopScan() override {
        ++stopCalls;
        state.busy = false;
        state.status = "Idle";
    }
    bool pairWiimote(const std::string& mode, int timeoutSeconds) override {
        lastPairWiimoteMode = mode;
        lastPairWiimoteTimeout = timeoutSeconds;
        state.busy = true;
        state.status = "Pairing";
        state.lastMessage = "Pareando (" + mode + ")";
        return true;
    }
    bool pair(const std::string& address, const std::string& pin) override {
        lastPairAddr = address;
        lastPairPin = pin;
        state.busy = true;
        state.status = "Pairing";
        return true;
    }
    bool enableHid(const std::string& address) override {
        lastEnableHidAddr = address;
        return true;
    }
    bool remove(const std::string& address) override {
        lastRemoveAddr = address;
        return true;
    }
    int64_t removeWiimotes() override {
        ++removeWiimotesCalls;
        const int64_t n = int64_t(state.devices.size());
        state.devices.clear();
        return n;
    }
    void cancelAll() noexcept override {
        ++cancelCalls;
        state.busy = false;
    }
};

pie::ResolveProperty wiimoteResolver() {
    return [](const std::string&, pie::PropertyInfo&) {return false;};
}

void testAddressAndPinHelpers() {
    std::array<uint8_t, 6> rg{};
    std::string formatted;
    require(pie::parseBluetoothAddress("00:1a:7d:da:71:13", rg, formatted), "parse colon MAC");
    require(formatted == "00:1A:7D:DA:71:13", "canonical uppercase colon MAC");
    // Win32 BLUETOOTH_ADDRESS.rgBytes is little-endian: rg[0] = 0x13 ... rg[5] = 0x00.
    require(rg[0] == 0x13 && rg[1] == 0x71 && rg[2] == 0xDA && rg[3] == 0x7D && rg[4] == 0x1A && rg[5] == 0x00,
            "rgBytes order is little-endian (reversed MAC)");
    auto pin = pie::wiimotePinFromRgBytes(rg);
    require(pin == rg, "Wiimote binary PIN equals reversed MAC bytes");

    std::array<uint8_t, 6> rg2{};
    std::string fmt2;
    require(pie::parseBluetoothAddress("AA-BB-CC-DD-EE-FF", rg2, fmt2) && fmt2 == "AA:BB:CC:DD:EE:FF",
            "parse dash MAC");
    require(pie::parseBluetoothAddress("aabbccddeeff", rg2, fmt2) && fmt2 == "AA:BB:CC:DD:EE:FF",
            "parse compact MAC");
    require(!pie::parseBluetoothAddress("AA:BB:CC", rg2, fmt2), "reject short MAC");
    require(!pie::parseBluetoothAddress("GG:BB:CC:DD:EE:FF", rg2, fmt2), "reject non-hex MAC");

    require(pie::isWiimoteBluetoothName("Nintendo RVL-CNT-01"), "recognize RVL-CNT-01");
    require(pie::isWiimoteBluetoothName("Nintendo RVL-CNT-01-TR"), "recognize RVL-CNT-01-TR");
    require(pie::isWiimoteBluetoothName("Nintendo RVL-WBC-01"), "recognize Balance Board");
    require(pie::isWiimoteBluetoothName("Custom Wiimote Clone", 0x002504), "recognize clone with Wiimote CoD");
    require(!pie::isWiimoteBluetoothName("Xbox Wireless Controller", 0x002508), "reject non-Wiimote");
}

void testPropertiesMethodsAndWatch() {
    auto svc = std::make_shared<MockBluetoothService>();
    auto prog = pie::compile(
        "Dim avail As Boolean\n"
        "Dim rname As String\n"
        "Dim raddr As String\n"
        "Dim cnt As Long\n"
        "Dim d1Name As String\n"
        "Dim d1Addr As String\n"
        "Dim d1Conn As Boolean\n"
        "Dim d1Rem As Boolean\n"
        "Dim d1Auth As Boolean\n"
        "Dim d1Cod As Long\n"
        "Dim okScan As Boolean\n"
        "Dim busyAfterScan As Boolean\n"
        "Dim okPairWii As Boolean\n"
        "Dim okPairGen As Boolean\n"
        "Dim okHid As Boolean\n"
        "Dim okRem As Boolean\n"
        "Dim removedCnt As Long\n"
        "With Bluetooth\n"
        "    avail = .Available\n"
        "    rname = .RadioName\n"
        "    raddr = .RadioAddress\n"
        "    cnt = .Count\n"
        "    d1Name = .Name(1)\n"
        "    d1Addr = .Address(1)\n"
        "    d1Conn = .Connected(1)\n"
        "    d1Rem = .Remembered(1)\n"
        "    d1Auth = .Authenticated(1)\n"
        "    d1Cod = .ClassOfDevice(1)\n"
        "    .Refresh\n"
        "    okScan = .StartScan(10)\n"
        "    busyAfterScan = .Busy\n"
        "    .StopScan\n"
        "    okPairWii = .PairWiimote(\"Auto\", 20)\n"
        "    okPairGen = .Pair(\"00-1f-c5-12-34-56\", \"0000\")\n"
        "    okHid = .EnableHid(\"00:1F:C5:12:34:56\")\n"
        "    okRem = .Remove(\"E0:E7:51:AA:BB:CC\")\n"
        "    removedCnt = .RemoveWiimotes()\n"
        "End With\n",
        wiimoteResolver());

    require(prog.usesBluetooth, "Program using Bluetooth must set usesBluetooth");
    prog.bluetoothService = svc;

    pie::Runtime rt(std::move(prog));
    rt.cycle({});

    require(std::get<bool>(rt.variables().at("avail")) == true, "Bluetooth.Available");
    require(asText(rt.variables().at("rname")) == "Generic Bluetooth Radio", "Bluetooth.RadioName");
    require(asText(rt.variables().at("raddr")) == "00:1A:7D:DA:71:13", "Bluetooth.RadioAddress");
    require(std::get<int64_t>(rt.variables().at("cnt")) == 2, "Bluetooth.Count");
    require(asText(rt.variables().at("d1name")) == "Nintendo RVL-CNT-01", "Bluetooth.Name(1)");
    require(asText(rt.variables().at("d1addr")) == "00:1F:C5:12:34:56", "Bluetooth.Address(1)");
    require(std::get<bool>(rt.variables().at("d1conn")) == true, "Bluetooth.Connected(1)");
    require(std::get<bool>(rt.variables().at("d1rem")) == true, "Bluetooth.Remembered(1)");
    require(std::get<bool>(rt.variables().at("d1auth")) == true, "Bluetooth.Authenticated(1)");
    require(std::get<int64_t>(rt.variables().at("d1cod")) == 0x002504, "Bluetooth.ClassOfDevice(1)");
    require(std::get<bool>(rt.variables().at("okscan")) == true, "StartScan returned True");
    require(std::get<bool>(rt.variables().at("busyafterscan")) == true, "Busy updated immediately after StartScan");
    require(std::get<bool>(rt.variables().at("okpairwii")) == true && svc->lastPairWiimoteMode == "auto" && svc->lastPairWiimoteTimeout == 20,
            "PairWiimote mode and timeout forwarded");
    require(std::get<bool>(rt.variables().at("okpairgen")) == true && svc->lastPairAddr == "00:1F:C5:12:34:56" && svc->lastPairPin == "0000",
            "Pair normalized MAC and PIN");
    require(std::get<bool>(rt.variables().at("okhid")) == true && svc->lastEnableHidAddr == "00:1F:C5:12:34:56",
            "EnableHid forwarded");
    require(std::get<bool>(rt.variables().at("okrem")) == true && svc->lastRemoveAddr == "E0:E7:51:AA:BB:CC",
            "Remove forwarded");
    require(std::get<int64_t>(rt.variables().at("removedcnt")) == 2 && svc->removeWiimotesCalls == 1,
            "RemoveWiimotes returned count");
    require(svc->refreshCalls == 1 && svc->scanCalls == 1 && svc->stopCalls == 1, "Refresh/StartScan/StopScan invoked");

    auto watch = rt.inspectedVariables();
    require(watch.count("bluetooth.available") == 1 && watch.count("bluetooth.status") == 1 &&
            watch.count("bluetooth.count") == 1 && watch.count("bluetooth.radioname") == 1,
            "Watch exposes Bluetooth properties");

    rt.finishObjects();
    require(svc->cancelCalls >= 1, "finishObjects cancels active Bluetooth work");
}

void testErrorsAndCompileChecks() {
    auto svc = std::make_shared<MockBluetoothService>();
    auto prog = pie::compile(
        "Dim e1 As Long\n"
        "Dim e2 As Long\n"
        "Dim e3 As Long\n"
        "Dim e4 As Long\n"
        "Dim s As String\n"
        "Dim ok As Boolean\n"
        "On Error Resume Next\n"
        "s = Bluetooth.Name(0)\n"
        "e1 = Err.Number\n"
        "Err.Clear\n"
        "ok = Bluetooth.PairWiimote(\"ModoErrado\")\n"
        "e2 = Err.Number\n"
        "Err.Clear\n"
        "ok = Bluetooth.Pair(\"MAC-INVALIDO\")\n"
        "e3 = Err.Number\n"
        "Err.Clear\n"
        "ok = Bluetooth.StartScan(999)\n"
        "e4 = Err.Number\n",
        wiimoteResolver());
    prog.bluetoothService = svc;
    pie::Runtime rt(std::move(prog));
    rt.cycle({});
    require(std::get<int64_t>(rt.variables().at("e1")) == 9, "Out-of-bounds index raises Error 9");
    require(std::get<int64_t>(rt.variables().at("e2")) == 5, "Invalid PairWiimote mode raises Error 5");
    require(std::get<int64_t>(rt.variables().at("e3")) == 5, "Invalid MAC raises Error 5");
    require(std::get<int64_t>(rt.variables().at("e4")) == 5, "Out-of-range timeout raises Error 5");

    auto expectFail = [](const std::string& src, const std::string& label) {
        bool failed = false;
        try {
            pie::compile(src, wiimoteResolver());
        } catch (const pie::Error&) {
            failed = true;
        }
        require(failed, "Expected compile failure: " + label);
    };
    expectFail("Bluetooth.Available = True\n", "assigning to read-only Bluetooth.Available");
    expectFail("Bluetooth.Status = \"Idle\"\n", "assigning to read-only Bluetooth.Status");
    expectFail("Dim x As Long\nx = Bluetooth.Refresh()\n", "using void Bluetooth.Refresh as value");
    expectFail("Dim s As String\ns = Bluetooth.UnknownProp\n", "unknown Bluetooth property");
    expectFail("Bluetooth.UnknownMethod()\n", "unknown Bluetooth method");
    expectFail("Dim s As String\ns = Bluetooth.Name(\"abc\")\n", "passing String instead of Long to Name");

    auto plain = pie::compile("Dim x As Long\nx = 1\n", wiimoteResolver());
    require(!plain.usesBluetooth, "Script without Bluetooth must have usesBluetooth == false");
}

void testWiimoteAssistantScriptCompiles() {
    // Verify the exact Bluetooth + Gui + VirtualJoy + Wiimote steering wheel pattern compiles cleanly.
    const std::string init =
        "Public Volante As New VirtualJoy\n"
        "Public Assistente As New Gui\n"
        "If VirtualJoy.Available Then Volante.Attach(1)\n"
        "With Assistente\n"
        "    .Title = \"Assistente Wiimote Bluetooth\"\n"
        "    .Position(120, 120, 460, 290)\n"
        "    .Create.Label(\"Status\")\n"
        "    .Create.Button(\"Sincronizar\")\n"
        "    .Create.Button(\"Fechar\")\n"
        "    .Show()\n"
        "End With\n";
    const std::string loop =
        "If Assistente.Visible Then\n"
        "    If Assistente.Button(\"Sincronizar\").Clicked Then\n"
        "        If Bluetooth.Busy Then\n"
        "            Bluetooth.StopScan()\n"
        "        Else\n"
        "            Bluetooth.PairWiimote(\"Auto\", 20)\n"
        "        End If\n"
        "    End If\n"
        "    If Assistente.Button(\"Fechar\").Clicked Then Assistente.Close()\n"
        "    Assistente.Label(\"Status\").Caption = Bluetooth.LastMessage\n"
        "End If\n"
        "If Volante.Attached And Wiimote.Connected Then\n"
        "    Volante.X = Clamp((Double)(Wiimote.AccelX - 512) / 100.0, -1.0, 1.0)\n"
        "End If\n";
    auto prog = pie::compile(loop, "", init, wiimoteResolver());
    require(prog.usesBluetooth && prog.usesVirtualJoy, "Assistant script compiles and sets usesBluetooth + usesVirtualJoy");
}

} // namespace

int main() {
    try {
        testAddressAndPinHelpers();
        testPropertiesMethodsAndWatch();
        testErrorsAndCompileChecks();
        testWiimoteAssistantScriptCompiles();
        std::cout << "PASS: " << checks << " bluetooth core checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
