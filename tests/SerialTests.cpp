#include "Core/Serial.h"
#include <algorithm>
#include <chrono>
#include <deque>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks = 0;
void require(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
void error(const std::function<void()>& action, int code) {
    bool caught = false;
    try { action(); }
    catch (const Error& e) {
        caught = true;
        require(int(e.code) == code, e.what());
    }
    require(caught, "expected serial error");
}
struct State {
    int opens = 0, closes = 0, lists = 0;
    bool closed = false, dtr = true, rts = true, failed = false;
    SerialConfig config;
    std::deque<uint8_t> rx;
    std::vector<uint8_t> tx;
    size_t room = 65536;
};
class Fake final : public SerialPort {
    std::shared_ptr<State> state;
    void check(Location at) { if (state->failed) throw Error(at, "Disconnected (Windows 1167).", ErrorCode::DeviceIo); }
public:
    explicit Fake(std::shared_ptr<State> s) : state(std::move(s)) { state->closed = false; }
    ~Fake() override { close(); }
    bool connected() const noexcept override { return !state->closed && !state->failed; }
    uint32_t error() const noexcept override { return state->failed ? 1167 : 0; }
    size_t available(Location at) override { check(at); return state->rx.size(); }
    size_t pending(Location at) override { check(at); return state->tx.size(); }
    size_t read(uint8_t* data, size_t n, Location at) override {
        check(at);
        n = std::min(n, state->rx.size());
        for (size_t i = 0; i < n; ++i) { data[i] = state->rx.front(); state->rx.pop_front(); }
        return n;
    }
    size_t write(const uint8_t* data, size_t n, Location at) override {
        check(at);
        n = std::min(n, state->room);
        state->tx.insert(state->tx.end(), data, data + n);
        state->room -= n;
        return n;
    }
    void line(bool dtr, bool enabled, Location at) override {
        check(at);
        (dtr ? state->dtr : state->rts) = enabled;
    }
    void close() noexcept override {
        if (!state->closed) { state->closed = true; ++state->closes; }
    }
};
SerialServices service(const std::shared_ptr<State>& state) {
    return {
        [state](Location) {
            ++state->lists;
            return std::vector<SerialPortInfo>{
                {"COM2", "Native RS232", "ACPI\\PNP0501\\2"},
                {"COM8", "USB device", "USB\\VID_2341"}
            };
        },
        [state](const SerialConfig& c, Location) {
            ++state->opens;
            state->config = c;
            state->dtr = c.dtr;
            state->rts = c.rts;
            return std::make_shared<Fake>(state);
        }
    };
}
Runtime script(const std::string& source, const std::shared_ptr<State>& state, const std::string& routines = {}) {
    auto p = compile(source, routines, [](const std::string& name, PropertyInfo& info) {
        if (name == "go") { info.type = PropertyInfo::Boolean; return true; }
        return false;
    });
    p.serialServices = service(state);
    return Runtime(std::move(p));
}
int64_t value(const Runtime& r, const std::string& name) { return std::get<int64_t>(r.variables().at(name)); }
}

int main() {
    try {
        // 1. Initialization tab with Public As New Serial + startup failure cleanup.
        {
            auto state = std::make_shared<State>();
            auto resolver = [](const auto&, auto&) { return false; };
            auto start =
                "Public Porta As New Serial\n"
                "For Each Nome As String In Serial.Ports()\n"
                "    If Serial.PortDescription(Nome) = \"USB device\" Then\n"
                "        Porta.Open(Nome, 115200)\n"
                "        Exit For\n"
                "    End If\n"
                "Next Nome\n";
            auto program = compile("Dim Vivo As Boolean\nVivo = Porta.Connected\n", "", start, resolver);
            program.serialServices = service(state);
            Runtime run(std::move(program));
            run.cycle({});
            run.cycle({});
            require(state->opens == 1 && state->lists == 1 && state->config.port == "COM8" && state->config.baud == 115200 && std::get<bool>(run.variables().at("vivo")), "selected startup Serial instance is reused across cycles");
            run.closeSerialPorts();
            require(state->closes == 1, "normal end closes startup Serial instances");

            auto failing = compile("Dim visitou As Boolean = True\n", "", std::string(start) + "Debug.Print(1 / 0)\n", resolver);
            failing.serialServices = service(state);
            Runtime failed(std::move(failing));
            error([&] { failed.cycle({}); }, 11);
            require(state->opens == 2 && state->closes == 2 && !failed.variables().count("visitou"), "failed startup cleans open Serial instances and never executes loop");
            error([&] { failed.cycle({}); }, 5);
            require(state->opens == 2, "failed startup is not retried in the same runtime");
        }

        auto state = std::make_shared<State>();

        // 2. Enumeration snapshot: Ports(), For Each, PortDescription, PortId (case-insensitive & unknown).
        {
            auto r = script(
                "Dim portas() As String\n"
                "If System.Cycle = 0 Then portas = Serial.Ports()\n"
                "Dim count As Long = portas.Length\n"
                "Dim p0 As String = portas(0)\n"
                "Dim p1 As String = portas(1)\n"
                "Dim descr As String = Serial.PortDescription(\"com2\")\n"
                "Dim id As String = Serial.PortId(\"\\\\.\\COM8\")\n"
                "Dim missing As String = Serial.PortDescription(\"COM99\")\n",
                state);
            r.cycle({});
            require(value(r, "count") == 2, "Ports() count");
            require(pie::display(r.variables().at("p0")) == "COM2" && pie::display(r.variables().at("p1")) == "COM8", "Ports() names");
            require(pie::display(r.variables().at("descr")) == "Native RS232", "case-insensitive PortDescription");
            require(pie::display(r.variables().at("id")) == "USB\\VID_2341", "Win32-prefix PortId");
            require(pie::display(r.variables().at("missing")).empty(), "unknown port returns empty string");
            require(state->lists == 1, "enumeration snapshot stable across metadata lookups");
            r.cycle({});
            require(state->lists == 1, "Ports() only re-enumerates when explicitly called");
        }

        // 3. Auto-enumeration on first PortDescription call.
        {
            state->lists = 0;
            auto r = script("Dim d As String = Serial.PortDescription(\"COM8\")\n", state);
            r.cycle({});
            require(state->lists == 1 && pie::display(r.variables().at("d")) == "USB device", "PortDescription auto-enumerates on first call");
        }

        // 4. Default properties, Open() defaults, Watch snapshot, TypeName/VarType, and cleanup.
        {
            auto r = script(
                "Dim defPort As String = Serial.Port\n"
                "Dim defBaud As Long = Serial.Baud\n"
                "Dim defBits As Long = Serial.DataBits\n"
                "Dim defParity As String = Serial.Parity\n"
                "Dim defStop As Double = Serial.StopBits\n"
                "Dim defFlow As String = Serial.FlowControl\n"
                "Dim defDtr As Boolean = Serial.Dtr\n"
                "Dim defRts As Boolean = Serial.Rts\n"
                "Dim beforeOpen As Boolean = Serial.IsOpen\n"
                "Dim beforeConn As Boolean = Serial.Connected\n"
                "Dim beforeAvail As Long = Serial.Available\n"
                "Dim beforePend As Long = Serial.Pending\n"
                "Serial.Open(\"COM8\")\n"
                "Dim afterOpen As Boolean = Serial.IsOpen\n"
                "Dim live As Boolean = Serial.Connected\n"
                "Dim errCode As Long = Serial.Error\n"
                "Dim tn As String = TypeName(Serial)\n"
                "Dim vt As Long = VarType(Serial)\n",
                state);
            r.cycle({});
            require(pie::display(r.variables().at("defport")).empty() && value(r, "defbaud") == 9600 && value(r, "defbits") == 8, "default Port/Baud/DataBits");
            require(pie::display(r.variables().at("defparity")) == "None" && std::get<double>(r.variables().at("defstop")) == 1.0 && pie::display(r.variables().at("defflow")) == "None", "default Parity/StopBits/FlowControl");
            require(std::get<bool>(r.variables().at("defdtr")) && std::get<bool>(r.variables().at("defrts")), "default Dtr/Rts");
            require(!std::get<bool>(r.variables().at("beforeopen")) && !std::get<bool>(r.variables().at("beforeconn")) && value(r, "beforeavail") == 0 && value(r, "beforepend") == 0, "closed state properties");
            require(std::get<bool>(r.variables().at("afteropen")) && std::get<bool>(r.variables().at("live")) && value(r, "errcode") == 0, "open state properties");
            require(pie::display(r.variables().at("tn")) == "Serial" && value(r, "vt") == 9, "TypeName and VarType for Serial");
            auto watch = r.inspectedVariables();
            require(pie::display(watch.at("serial.port")) == "COM8" && std::get<int64_t>(watch.at("serial.baud")) == 9600 && std::get<bool>(watch.at("serial.isopen")) && std::get<bool>(watch.at("serial.connected")), "Watch exposes Serial properties");
            r.closeSerialPorts();
            require(state->closed, "explicit execution cleanup closes default Serial");
        }

        // 5. Property configuration, order-independent StopBits/DataBits, live Dtr/Rts, RTSCTS guard, idempotent Close.
        {
            auto r = script(
                "Dim Com As New Serial\n"
                "Com.Port = \"COM8\"\n"
                "Com.Baud = 115200\n"
                "Com.StopBits = 2\n"
                "Com.DataBits = 7\n"
                "Com.Parity = \"even\"\n"
                "Com.FlowControl = \"xonxoff\"\n"
                "Com.Dtr = False\n"
                "Com.Rts = False\n"
                "Com.Open()\n"
                "Dim pNorm As String = Com.Parity\n"
                "Dim fNorm As String = Com.FlowControl\n"
                "Com.Dtr = True\n"
                "Com.Rts = True\n"
                "On Error Resume Next\n"
                "Com.Baud = 9600\n"
                "Dim busyBaud As Long = Err.Number\n"
                "Err.Clear\n"
                "Com.Open()\n"
                "Dim reopenErr As Long = Err.Number\n"
                "On Error GoTo 0\n"
                "Com.Close()\n"
                "Com.Close()\n"
                "Dim closedNow As Boolean = Not Com.IsOpen\n",
                state);
            r.cycle({});
            require(state->config.baud == 115200 && state->config.dataBits == 7 && state->config.parity == "even" && state->config.stopBits == 2 && state->config.flowControl == "xonxoff" && !state->config.dtr && !state->config.rts, "explicit RS232 configuration sent to backend");
            require(pie::display(r.variables().at("pnorm")) == "Even" && pie::display(r.variables().at("fnorm")) == "XONXOFF", "canonical casing for Parity and FlowControl");
            require(state->dtr && state->rts && state->closed, "live modem line updates and close");
            require(value(r, "busybaud") == 5 && value(r, "reopenerr") == 5 && std::get<bool>(r.variables().at("closednow")), "reject config mutation and reopen while open; idempotent Close");
        }

        // 6. Order-independent StopBits = 1.5 before DataBits = 5, Open(, baud) shortcut, and RTSCTS guard on Rts.
        {
            auto r = script(
                "Dim Com As New Serial\n"
                "Com.Port = \"COM8\"\n"
                "Com.StopBits = 1.5\n"
                "Com.DataBits = 5\n"
                "Com.FlowControl = \"RTSCTS\"\n"
                "Com.Open(, 57600)\n"
                "On Error Resume Next\n"
                "Com.Rts = False\n"
                "Dim rtsErr As Long = Err.Number\n",
                state);
            r.cycle({});
            require(state->config.port == "COM8" && state->config.baud == 57600 && state->config.dataBits == 5 && state->config.stopBits == 1.5 && state->config.flowControl == "rtscts", "order-independent 5/1.5 config and Open(, baud)");
            require(value(r, "rtserr") == 5, "RTS rejected while open in RTSCTS mode");
        }

        // 7. Invalid configuration rejected before opening backend.
        for (const auto& assign : std::vector<std::string>{
            "Serial.Baud = 0", "Serial.Baud = 4000001", "Serial.DataBits = 4", "Serial.DataBits = 9",
            "Serial.Parity = \"bad\"", "Serial.StopBits = 0", "Serial.FlowControl = \"bad\"",
            "Serial.DataBits = 8\nSerial.StopBits = 1.5\nSerial.Open(\"COM8\")",
            "Serial.DataBits = 5\nSerial.StopBits = 2\nSerial.Open(\"COM8\")",
            "Serial.Open(\"COM8\", 0)"
        }) {
            int opens = state->opens;
            auto r = script(assign + "\n", state);
            error([&] { r.cycle({}); }, 5);
            require(state->opens == opens, "invalid config rejected before opening");
        }

        // 8. Compile-time checks: removed legacy functions, read-only properties, void calls, type mismatches.
        for (const auto& bad : std::vector<std::pair<std::string, int>>{
            {"Dim h As Long = OpenSerial(\"COM8\")", 5},
            {"CloseSerial(1)", 5},
            {"Dim n As Long = ListSerialPorts()", 5},
            {"Serial = Serial", 5},
            {"Serial.IsOpen = True", 5},
            {"Serial.Connected = False", 5},
            {"Serial.Error = 0", 5},
            {"Serial.Available = 0", 5},
            {"Serial.Pending = 0", 5},
            {"Serial.UnknownProp = 1", 5},
            {"Dim x As Long = Serial.UnknownProp", 5},
            {"Serial.UnknownMethod()", 5},
            {"Dim x As Long = Serial.Open(\"COM8\")", 5},
            {"Dim x As Long = Serial.Close()", 5},
            {"Serial.Ports()", 5},
            {"Serial.Open(\"COM8\", 9600, 8)", 5},
            {"Serial.Open(1)", 13},
            {"Serial.Open(\"COM8\", True)", 13},
            {"Serial.Read(\"text\")", 13},
            {"Dim b(4) As Long\nSerial.Read(b())", 13},
            {"Serial.Write(True)", 13},
            {"Serial.Write(1)", 13},
            {"Serial.ReadText(\"x\")", 13},
            {"Serial.PortDescription(1)", 13},
            {"Serial.Dtr = 1", 13},
            {"Serial.Baud = \"9600\"", 13}
        }) {
            error([&] { compile(bad.first, [](const auto&, auto&) { return false; }); }, bad.second);
        }

        // 9. Binary Read/Write with Byte arrays, offsets, counts, NUL/high bytes, and range validation.
        state->rx = {0, 255, 128, 13, 10};
        state->tx.clear();
        state->room = 65536;
        {
            auto r = script(
                "Serial.Open(\"COM8\")\n"
                "Dim b(-2 To 5) As Byte\n"
                "b(-2) = 42\n"
                "b(5) = 99\n"
                "Dim ready As Long = Serial.Available\n"
                "Dim n As Long = Serial.Read(b(), 3, 1)\n"
                "Dim w As Long = Serial.Write(b(), 3, 1)\n"
                "Dim left As Long = Serial.Available\n"
                "Dim queued As Long = Serial.Pending\n",
                state);
            r.cycle({});
            auto b = r.arraySnapshots().at("b");
            require(value(r, "ready") == 5 && value(r, "n") == 3 && value(r, "left") == 2, "partial binary read consumes exact requested bytes");
            require(std::get<int64_t>(b.elements.front()) == 42 && std::get<int64_t>(b.elements.back()) == 99, "buffer outside read range untouched");
            require(value(r, "w") == 3 && value(r, "queued") == 3 && state->tx == std::vector<uint8_t>({0, 255, 128}), "binary write preserves NUL and high bytes");
        }
        for (const auto& suffix : std::vector<std::string>{",-2", ",1,-1", ",9", ",1,9", ",9223372036854775807"}) {
            state->rx = {1, 2, 3};
            auto r = script("Serial.Open(\"COM8\")\nDim b(7) As Byte\nSerial.Read(b()" + suffix + ")\n", state);
            error([&] { r.cycle({}); }, 9);
            require(state->rx.size() == 3, "bad buffer ranges do not consume RX bytes");
        }

        // 10. Non-blocking empty read and partial/full TX queue.
        {
            state->rx.clear();
            state->tx.clear();
            state->room = 2;
            auto r = script(
                "Option String Code ANSI\n"
                "Serial.Open(\"COM8\")\n"
                "Dim b(3) As Byte\n"
                "Dim r As Long = Serial.Read(b())\n"
                "Dim w As Long = Serial.Write(\"abc\")\n"
                "Dim z As Long = Serial.Write(\"d\")\n",
                state);
            r.cycle({});
            require(value(r, "r") == 0 && value(r, "w") == 2 && value(r, "z") == 0 && state->tx == std::vector<uint8_t>({'a', 'b'}), "nonblocking empty read and partial/full TX queue");
        }

        // 11. String Write encoding (ANSI & Unicode) and ReadText (ANSI & Unicode even-byte safety).
        for (const auto& code : std::vector<std::pair<std::string, std::vector<uint8_t>>>{{"Unicode", {0xe9, 0x00}}, {"ANSI", {0xe9}}}) {
            state->tx.clear();
            state->room = 65536;
            auto r = script("Option String Code " + code.first + "\nSerial.Open(\"COM8\")\nDim n As Long = Serial.Write(\"é\")\n", state);
            r.cycle({});
            require(state->tx == code.second && value(r, "n") == int64_t(code.second.size()), "String writes use exact configured bytes");
        }
        {
            state->rx = {'O', 'K', '\n', 'X', 'Y'};
            auto r = script(
                "Option String Code ANSI\n"
                "Serial.Open(\"COM8\")\n"
                "Dim part1 As String = Serial.ReadText(3)\n"
                "Dim part2 As String = Serial.ReadText()\n"
                "Dim part3 As String = Serial.ReadText()\n",
                state);
            r.cycle({});
            require(pie::display(r.variables().at("part1")) == "OK\n" && pie::display(r.variables().at("part2")) == "XY" && pie::display(r.variables().at("part3")).empty(), "ANSI ReadText with maxBytes and empty queue");
        }
        {
            // Unicode mode: 5 bytes ('A', 'B', half of 'C') -> reads 4 bytes ("AB") leaving 1 byte intact!
            state->rx = {'A', 0x00, 'B', 0x00, 'C'};
            auto r = script(
                "Option String Code Unicode\n"
                "If Not Serial.IsOpen Then Serial.Open(\"COM8\")\n"
                "Dim chunk As String\n"
                "Dim left As Long\n"
                "chunk = Serial.ReadText()\n"
                "left = Serial.Available\n",
                state);
            r.cycle({});
            require(pie::display(r.variables().at("chunk")) == "AB" && value(r, "left") == 1, "Unicode ReadText never splits UTF-16 code units");
            state->rx.push_back(0x00);
            r.cycle({});
            require(pie::display(r.variables().at("chunk")) == "C" && value(r, "left") == 0, "Unicode ReadText completes unit once second byte arrives");
            state->rx = {'X', 0x00, 'Y', 0x00};
            auto r2 = script("Option String Code Unicode\nSerial.Open(\"COM8\")\nDim c As String = Serial.ReadText(3)\nDim rem As Long = Serial.Available\n", state);
            r2.cycle({});
            require(pie::display(r2.variables().at("c")) == "X" && value(r2, "rem") == 2, "Unicode ReadText(odd maxBytes) rounds down to even bytes");
            auto r3 = script("Serial.Open(\"COM8\")\nDim c As String = Serial.ReadText(-2)\n", state);
            error([&] { r3.cycle({}); }, 9);
        }

        // 12. Packed Type Byte field Read/Write.
        {
            state->rx = {255, 0, 7};
            state->tx.clear();
            state->room = 65536;
            auto r = script(
                "Serial.Open(\"COM8\")\n"
                "Dim p As Packet\n"
                "p.Tag = 77\n"
                "Dim n As Long = Serial.Read(p.Data)\n"
                "Serial.Write(p.Data)\n",
                state,
                "Type Packet\nTag As Byte\nData(-1 To 1) As Byte\nEnd Type\n");
            r.cycle({});
            require(value(r, "n") == 3 && std::get<RecordValue>(r.variables().at("p")).bytes == std::vector<uint8_t>({77, 255, 0, 7}), "packed byte field read");
            require(state->tx == std::vector<uint8_t>({255, 0, 7}), "packed byte field write");
        }

        // 13. ByVal vs ByRef buffer isolation and passing Serial instance to routine.
        {
            state->rx = {8, 9};
            auto r = script(
                "Dim Com As New Serial\n"
                "Com.Open(\"COM8\")\n"
                "Dim b(1) As Byte\n"
                "Copy(Com, b())\n"
                "Dim first As Long = b(0)\n"
                "Touch(Com, b())\n",
                state,
                "Sub Copy(ByVal c As Serial, ByVal b() As Byte)\n"
                "    c.Read(b())\n"
                "End Sub\n"
                "Sub Touch(ByVal c As Serial, ByRef b() As Byte)\n"
                "    c.Read(b())\n"
                "End Sub\n");
            r.cycle({});
            require(value(r, "first") == 0, "ByVal Byte buffer does not modify original");
        }

        // 14. Disconnect leaves zero transfers, diagnostics visible and Close() usable.
        {
            auto r = script(
                "If Not Serial.IsOpen Then Serial.Open(\"COM8\")\n"
                "If go Then\n"
                "    Dim b(1) As Byte\n"
                "    b(0) = 42\n"
                "    Dim rx As Long = Serial.Read(b())\n"
                "    Dim tx As Long = Serial.Write(b())\n"
                "    Dim e As Long = Err.Number\n"
                "    Dim connected As Boolean = Serial.Connected\n"
                "    Dim os As Long = Serial.Error\n"
                "    Serial.Close()\n"
                "EndIf\n",
                state);
            r.cycle({{"go", false}});
            state->failed = true;
            auto watch = r.inspectedVariables();
            require(!std::get<bool>(watch.at("serial.connected")) && std::get<int64_t>(watch.at("serial.error")) == 1167 && std::get<bool>(watch.at("serial.isopen")), "Watch snapshot safe after async disconnect");
            r.cycle({{"go", true}});
            require(value(r,"rx")==0 && value(r,"tx")==0 && value(r,"e")==0 && !std::get<bool>(r.variables().at("connected")) && value(r,"os")==1167 && state->closed,"disconnect leaves zero transfers without interrupting Close");
            state->failed = false;
        }

        // 15. Closed port errors (52), uninitialized instance (91), missing backend (91), and 16-port resource limit (1003).
        {
            auto r = script(
                "Dim b(3) As Byte\n"
                "On Error Resume Next\n"
                "Serial.Read(b())\n"
                "Dim eRead As Long = Err.Number\n"
                "Err.Clear\n"
                "Serial.Write(\"x\")\n"
                "Dim eWrite As Long = Err.Number\n"
                "Err.Clear\n"
                "Dim t As String = Serial.ReadText()\n"
                "Dim eText As Long = Err.Number\n",
                state);
            r.cycle({});
            require(value(r, "eread") == 52 && value(r, "ewrite") == 52 && value(r, "etext") == 52, "Read/Write/ReadText on closed port throw BadHandle 52");
        }
        {
            auto r = script("Dim Uninit As Serial\nUninit.Open(\"COM8\")\n", state);
            error([&] { r.cycle({}); }, 91);
        }
        {
            auto p = compile("Dim list() As String\nlist = Serial.Ports()\n", [](const auto&, auto&) { return false; });
            Runtime r(std::move(p));
            error([&] { r.cycle({}); }, 91);
        }
        {
            std::string limitCode;
            for (int i = 1; i <= 16; ++i) limitCode += "Dim c" + std::to_string(i) + " As New Serial\nc" + std::to_string(i) + ".Open(\"COM" + std::to_string(i) + "\")\n";
            auto rFail = script(limitCode + "Dim c17 As New Serial\nc17.Open(\"COM17\")\n", state);
            error([&] { rFail.cycle({}); }, 1003);
            auto r = script(limitCode + "Dim c17 As New Serial\nc1.Close()\nc17.Open(\"COM17\")\nDim ok17 As Boolean = c17.IsOpen\n", state);
            r.cycle({});
            require(std::get<bool>(r.variables().at("ok17")), "16-open-port limit enforced across instances and freed on Close");
        }

        // 16. Native enumeration time excluded from BASIC deadline, and Worker isolation.
        {
            auto p = compile("Dim list() As String\nlist = Serial.Ports()\nDim ok As Long = 1\n", [](const auto&, auto&) { return false; });
            p.serialServices.list = [](Location) { std::this_thread::sleep_for(std::chrono::milliseconds(25)); return std::vector<SerialPortInfo>{}; };
            Runtime r(std::move(p));
            r.cycle({});
            require(value(r, "ok") == 1, "native enumeration time excluded from BASIC deadline");
        }
        {
            error([&] {
                compile("Dim T As New Thread\nT.Execute = AddressOf W\n",
                        "Function W(ByVal x As Long) As Long\nDim a() As String\na = Serial.Ports()\nReturn 0\nEnd Function\n",
                        [](const auto&, auto&) { return false; });
            }, 5);
            error([&] {
                compile("Dim T As New Thread\nT.Execute = AddressOf W\n",
                        "Function W(ByVal x As Long) As Long\nDim c As New Serial\nReturn 0\nEnd Function\n",
                        [](const auto&, auto&) { return false; });
            }, 5);
        }

        std::cout << "PASS: " << checks << " serial core checks (object API, properties, ReadText, Ports, buffers, encoding, errors and cleanup)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << ": " << e.what() << "\n";
        return 1;
    }
}
