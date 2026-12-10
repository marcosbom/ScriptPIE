#include "Core/Wiimote.h"
#include "Core/Script.h"
#include "Core/Temporal.h"
#include "Devices/WiimoteInput.h"
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int checks = 0;
void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

using Clock = pie::WiimoteProtocol::Clock;
using Report = pie::WiimoteProtocol::Report;

auto wiimoteResolver() {
    return [](const std::string&, pie::PropertyInfo&) {return false;};
}

Report makeStatusReport(uint8_t statusFlags, uint8_t battery, uint8_t b1 = 0, uint8_t b2 = 0) {
    Report r{};
    r[0] = 0x20;
    r[1] = b1;
    r[2] = b2;
    r[3] = statusFlags;
    r[6] = battery;
    return r;
}

Report makeReadReply(uint16_t addrLow, uint8_t errNibble, const std::vector<uint8_t>& payload) {
    Report r{};
    r[0] = 0x21;
    const uint8_t sz = payload.empty() ? 0 : uint8_t((payload.size() - 1) & 0x0F);
    r[3] = uint8_t((sz << 4) | (errNibble & 0x0F));
    r[4] = uint8_t((addrLow >> 8) & 0xFF);
    r[5] = uint8_t(addrLow & 0xFF);
    for (size_t i = 0; i < payload.size() && i < 16; ++i) r[6 + i] = payload[i];
    return r;
}

void testHandshakeAndSensors() {
    pie::WiimoteProtocol proto(0);
    proto.setIdentity("\\\\?\\hid#vid_057e&pid_0306&mi_00#test", 0x057E, 0x0306);
    auto t = Clock::now();

    // 1) Idle probes status (0x15)
    auto out = proto.tick(t);
    require(out.size() == 1 && out[0][0] == 0x15, "idle tick sends status request 0x15");
    require(!proto.state().connected, "not connected before reply");

    // 2) Status arrives -> starts IR init sequence
    auto status = makeStatusReport(0x00, 0xC8);
    int irPackets = int(proto.onReport(status.data(), status.size(), t).size());
    require(proto.state().battery == 0xC8, "battery captured from 0x20");

    // Advance through IR init (7 steps: 0x13, 0x1A, 0xB00030, 0xB00000, 0xB0001A, 0xB00033, 0xB00030)
    for (int i = 0; i < 8; ++i) {
        t += std::chrono::milliseconds(65);
        auto reps = proto.tick(t);
        irPackets += int(reps.size());
    }
    require(irPackets >= 7, "IR initialization sequence emitted");

    // Confirm IR enabled in status (bit 3 = 0x08) and extension attached (bit 1 = 0x02)
    t += std::chrono::milliseconds(65);
    auto irStatus = makeStatusReport(0x0A, 0xC0);
    // onReport immediately advances from WaitIrStatus -> ProbeMpActive and emits 0xA400FA read
    out = proto.onReport(irStatus.data(), irStatus.size(), t);
    require(!out.empty() && out[0][0] == 0x17 && out[0][2] == 0xA4 && out[0][4] == 0xFA, "probes active MotionPlus at 0xA400FA");

    // Reply: Nunchuk/non-MP ID (00 00 A4 20 00 00) -> immediately probes inactive MotionPlus at 0xA600FA
    auto notMp = makeReadReply(0x00FA, 0x00, {0x00, 0x00, 0xA4, 0x20, 0x00, 0x00});
    out = proto.onReport(notMp.data(), notMp.size(), t);
    require(!out.empty() && out[0][0] == 0x17 && out[0][2] == 0xA6 && out[0][4] == 0xFA, "probes inactive MotionPlus at 0xA600FA");

    // Reply: MotionPlus present at 0xA600FA (bytes[4]==0x00, bytes[5]==0x05)
    auto mpFound = makeReadReply(0x00FA, 0x00, {0x00, 0x00, 0xA6, 0x20, 0x00, 0x05});
    // Immediately emits ActivateMp1 (0xA600F0=0x55)
    auto mp1 = proto.onReport(mpFound.data(), mpFound.size(), t);
    require(!mp1.empty() && mp1[0][0] == 0x16 && mp1[0][2] == 0xA6 && mp1[0][4] == 0xF0 && mp1[0][6] == 0x55, "ActivateMp1 writes 0x55");

    // Next tick emits ActivateMp2 (0xA600FE=0x05)
    t += std::chrono::milliseconds(65);
    auto mp2 = proto.tick(t);
    require(!mp2.empty() && mp2[0][0] == 0x16 && mp2[0][2] == 0xA6 && mp2[0][4] == 0xFE && mp2[0][6] == 0x05, "ActivateMp2 writes passthrough 0x05");
    require(proto.state().hasMotionPlus, "hasMotionPlus set after activation");

    // Next tick reads UniqueId at EEPROM 0x16E0 (16 bytes)
    t += std::chrono::milliseconds(65);
    out = proto.tick(t);
    require(!out.empty() && out[0][0] == 0x17 && out[0][1] == 0x00 && out[0][3] == 0x16 && out[0][4] == 0xE0, "reads UniqueId from EEPROM 0x16E0");
    std::vector<uint8_t> eeData{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    const uint16_t expectedCrc = pie::WiimoteProtocol::calcCrc16(eeData.data(), eeData.size());
    auto eeReply = makeReadReply(0x16E0, 0x00, eeData);
    // Immediately switches to Report Mode 0x37 and applies default slot LED 1
    out = proto.onReport(eeReply.data(), eeReply.size(), t);
    require(proto.state().uniqueId == expectedCrc, "UniqueId matches CRC-16 of EEPROM 0x16E0");
    require(out.size() == 2 && out[0][0] == 0x12 && out[0][2] == 0x37 && out[1][0] == 0x11 && out[1][1] == 0x10, "enters mode 0x37 and sets slot 1 LED");
    require(proto.state().connected, "connected becomes true in Running stage");

    // 3) Feed a Mode 0x37 report: buttons + 10-bit accel + 4 IR dots + MotionPlus data
    Report r37{};
    r37[0] = 0x37;
    // Core buttons: Right(0x02) + Up(0x08) + AccelX LSBs=3 (0x60) in buf[1]; A(0x08) + B(0x04) + AccelY LSB=1 (0x20) + AccelZ LSB=1 (0x40) in buf[2]
    r37[1] = 0x02 | 0x08 | 0x60;
    r37[2] = 0x08 | 0x04 | 0x20 | 0x40;
    r37[3] = 0x80; // AccelX MSB -> (0x80 << 2) | 3 = 515; 515 >> 2 == 0x80
    r37[4] = 0x7F; // AccelY MSB -> (0x7F << 2) | 2 = 510; 510 >> 2 == 0x7F
    r37[5] = 0x99; // AccelZ MSB -> (0x99 << 2) | 2 = 614; 614 >> 2 == 0x99
    // IR basic 10 bytes at r37[6..15]:
    // Dot1: X=300 (0x12C), Y=200 (0x0C8); Dot2: X=700 (0x2BC), Y=400 (0x190)
    r37[6] = 0x2C;
    r37[7] = 0xC8;
    r37[8] = uint8_t(((0x00 << 6) | (0x01 << 4) | (0x01 << 2) | 0x02));
    r37[9] = 0xBC;
    r37[10] = 0x90;
    // Dot3 & Dot4 invisible (0xFF)
    r37[11] = 0xFF; r37[12] = 0xFF; r37[13] = 0xFF; r37[14] = 0xFF; r37[15] = 0xFF;
    // Extension 6 bytes at r37[16..21]: MotionPlus packet (bit 1 of r37[21] == 1)
    // Yaw = 8192 (0x2000), Roll = 8000 (0x1F40), Pitch = 8300 (0x206C)
    // YawSlow = true (bit 1 of r37[19]), PitchSlow = true (bit 0 of r37[19]), RollSlow = false (bit 1 of r37[20])
    r37[16] = 0x00; // Yaw LSB
    r37[17] = 0x40; // Roll LSB
    r37[18] = 0x6C; // Pitch LSB
    r37[19] = uint8_t(((0x2000 >> 6) & 0xFC) | 0x02 | 0x01); // Yaw MSB + YawSlow + PitchSlow
    r37[20] = uint8_t(((0x1F40 >> 6) & 0xFC) | 0x01);        // Roll MSB + RollSlow=0 + extConnected(0x01)
    r37[21] = uint8_t(((0x206C >> 6) & 0xFC) | 0x02);        // Pitch MSB + isMP(0x02)
    t += std::chrono::milliseconds(10);
    proto.onReport(r37.data(), r37.size(), t);

    const auto& s = proto.state();
    require(s.a && s.b && s.up && s.right && !s.one && !s.home, "core buttons decoded");
    require(s.accelX == 515 && (s.accelX >> 2) == 0x80, "10-bit AccelX and >> 2 compatibility");
    require(s.accelY == 510 && (s.accelY >> 2) == 0x7F, "10-bit AccelY and >> 2 compatibility");
    require(s.accelZ == 614 && (s.accelZ >> 2) == 0x99, "10-bit AccelZ and >> 2 compatibility");
    require(s.dotVis[0] && s.dotX[0] == 300 && s.dotY[0] == 200, "IR Dot1 parsed");
    require(s.dotVis[1] && s.dotX[1] == 700 && s.dotY[1] == 400, "IR Dot2 parsed");
    require(!s.dotVis[2] && s.dotX[2] == 1023 && !s.dotVis[3], "IR Dot3/Dot4 invisible");
    require(s.mpYaw == 8192 && s.mpRoll == 8000 && s.mpPitch == 8300, "MotionPlus 14-bit Yaw/Roll/Pitch decoded");
    require(s.mpYawSlow && s.mpPitchSlow && !s.mpRollSlow, "MotionPlus Slow flags decoded");
    require(s.hasNunchuk, "passthrough extension bit marks HasNunchuk=true");

    // 4) Feed interleaved Nunchuk passthrough packet (bit 1 of r37[21] == 0)
    Report rNun = r37;
    rNun[16] = 128; // JoyX
    rNun[17] = 200; // JoyY
    rNun[18] = 0x90; // AccelX MSB (10-bit: (0x90 << 2) | ((0x10>>4)&1)<<1 -> check bit mapping)
    rNun[19] = 0x80; // AccelY MSB
    rNun[20] = 0x70 | 0x01; // AccelZ MSB (bits 7..1) + extConnected (bit 0 = 1)
    // Passthrough byte 5 (rNun[21]): bit 2 = !Z (0 -> Z pressed), bit 3 = !C (1 -> C released), bits 1..0 = 00 (nunchuk frame)
    // LSBs: bit4=ax, bit5=ay, bits6..7=az -> set ax=1(0x10), ay=0, az=2(0x80)
    rNun[21] = uint8_t(0x80 | 0x10 | 0x08);
    t += std::chrono::milliseconds(10);
    proto.onReport(rNun.data(), rNun.size(), t);
    require(proto.state().nunchukJoyX == 128 && proto.state().nunchukJoyY == 200, "Nunchuk passthrough JoyX/JoyY");
    require(proto.state().nunchukZ && !proto.state().nunchukC, "Nunchuk passthrough C/Z buttons");
    require((proto.state().nunchukAccelX >> 2) == 0x90, "Nunchuk passthrough 10-bit AccelX");
    require((proto.state().nunchukAccelY >> 2) == 0x80, "Nunchuk passthrough 10-bit AccelY");
    require(proto.state().nunchukAccelZ == ((0x70 << 2) | 4) && (proto.state().nunchukAccelZ >> 2) == 0x71, "Nunchuk passthrough 10-bit AccelZ");

    // 5) Rumble bit preserved in outgoing reports
    Report rumbleRep{};
    require(proto.setRumble(true, rumbleRep) && rumbleRep[0] == 0x10 && (rumbleRep[1] & 0x01) == 0x01, "setRumble emits 0x10 with bit 0");
    auto stWithRumble = proto.makeStatusRequest();
    require(stWithRumble[0] == 0x15 && (stWithRumble[1] & 0x01) == 0x01, "rumble bit preserved in 0x15");
    auto readWithRumble = proto.makeReadMemoryReport(true, 0x0016, 16);
    require(readWithRumble[0] == 0x17 && (readWithRumble[1] & 0x01) == 0x01, "rumble bit preserved in 0x17");

    // 6) Watchdog keep-alive at 1s and disconnect at >2.2s
    t += std::chrono::milliseconds(1100);
    out = proto.tick(t);
    require(!out.empty() && out[0][0] == 0x15 && proto.state().connected, "watchdog probes status at ~1s");
    t += std::chrono::milliseconds(1300);
    proto.tick(t);
    require(!proto.state().connected && proto.stage() == pie::WiimoteProtocol::Stage::Idle, "watchdog disconnects after 2.2s silence");

    // 7) ForceRestart resets cleanly and starts handshake
    proto.requestRestart(t);
    require(proto.stage() == pie::WiimoteProtocol::Stage::WaitStatus && !proto.state().connected, "requestRestart moves to WaitStatus");

    // 8) Direct Nunchuk without MotionPlus (verifies 0xA4 0x20 0x00 0x00 is NOT mistaken for MotionPlus)
    pie::WiimoteProtocol nunProto(1);
    auto t2 = Clock::now();
    nunProto.tick(t2);
    auto stNun = makeStatusReport(0x0A, 0xA0); // IR already on + extension connected
    auto nOut = nunProto.onReport(stNun.data(), stNun.size(), t2);
    require(!nOut.empty() && nOut[0][0] == 0x17 && nOut[0][2] == 0xA4 && nOut[0][4] == 0xFA, "Nunchuk-only probes 0xA400FA");
    auto nunId = makeReadReply(0x00FA, 0x00, {0x00, 0x00, 0xA4, 0x20, 0x00, 0x00});
    nOut = nunProto.onReport(nunId.data(), nunId.size(), t2);
    require(!nOut.empty() && nOut[0][0] == 0x17 && nOut[0][2] == 0xA6 && nOut[0][4] == 0xFA, "Nunchuk-only probes 0xA600FA");
    auto noMp = makeReadReply(0x00FA, 0x07, {}); // error 7 = no MotionPlus
    nOut = nunProto.onReport(noMp.data(), noMp.size(), t2);
    require(!nOut.empty() && nOut[0][0] == 0x16 && nOut[0][2] == 0xA4 && nOut[0][4] == 0xF0 && nOut[0][6] == 0x55, "Nunchuk-only initializes 0xA400F0=0x55");
    t2 += std::chrono::milliseconds(65);
    nOut = nunProto.tick(t2);
    require(!nOut.empty() && nOut[0][0] == 0x16 && nOut[0][2] == 0xA4 && nOut[0][4] == 0xFB && nOut[0][6] == 0x00, "Nunchuk-only writes 0xA400FB=0x00");
    require(nunProto.state().hasNunchuk && !nunProto.state().hasMotionPlus, "Nunchuk-only sets HasNunchuk=true, HasMotionPlus=false");
    t2 += std::chrono::milliseconds(65);
    nunProto.tick(t2); // ReadUniqueId
    auto ee2 = makeReadReply(0x16E0, 0x00, eeData);
    nunProto.onReport(ee2.data(), ee2.size(), t2); // SetMode37 -> Running
    Report rDirect{};
    rDirect[0] = 0x37;
    rDirect[16] = 64; rDirect[17] = 192;
    rDirect[18] = 0x55; rDirect[19] = 0x66; rDirect[20] = 0x77;
    rDirect[21] = uint8_t((3 << 6) | (2 << 4) | (1 << 2) | 0x02); // Z pressed (bit0=0), C released (bit1=1), axLsb=1, ayLsb=2, azLsb=3
    nunProto.onReport(rDirect.data(), rDirect.size(), t2 + std::chrono::milliseconds(10));
    require(nunProto.state().nunchukJoyX == 64 && nunProto.state().nunchukJoyY == 192, "Direct Nunchuk JoyX/JoyY");
    require(nunProto.state().nunchukZ && !nunProto.state().nunchukC, "Direct Nunchuk C/Z");
    require(nunProto.state().nunchukAccelX == ((0x55 << 2) | 1) && nunProto.state().nunchukAccelY == ((0x66 << 2) | 2) && nunProto.state().nunchukAccelZ == ((0x77 << 2) | 3), "Direct Nunchuk 10-bit AccelX/Y/Z");
}

void testScriptIntegration() {
    // Prepare mock WiimoteServices
    int lastSensitivitySlot = -1;
    int64_t lastSensitivityLevel = -1;
    int restartCount = 0;
    std::vector<uint8_t> mockEeprom(0x1700, 0);
    std::vector<uint8_t> mockReg(0x40, 0);
    mockEeprom[0x16] = 0xAA;
    mockEeprom[0x17] = 0xBB;
    mockEeprom[0x18] = 0xCC;
    mockEeprom[0x19] = 0xDD;
    mockReg[0x20] = 0x12;
    mockReg[0x21] = 0x34;

    pie::WiimoteServices services;
    services.setIrSensitivity = [&](int slot, int64_t level, pie::Location) {
        lastSensitivitySlot = slot;
        lastSensitivityLevel = level;
    };
    services.forceRestart = [&](int slot, pie::Location) {
        if (slot == 0) ++restartCount;
    };
    services.readMemory = [&](int, bool eeprom, uint32_t addr, uint8_t* data, size_t count, pie::Location) -> size_t {
        if (eeprom) {
            std::memcpy(data, mockEeprom.data() + addr, count);
            return count;
        }
        if (addr >= 0xA40000 && addr - 0xA40000 + count <= mockReg.size()) {
            std::memcpy(data, mockReg.data() + (addr - 0xA40000), count);
            return count;
        }
        return 0;
    };
    services.writeMemory = [&](int, bool eeprom, uint32_t addr, const uint8_t* data, size_t count, pie::Location) -> size_t {
        if (eeprom) {
            std::memcpy(mockEeprom.data() + addr, data, count);
            return count;
        }
        if (addr >= 0xA40000 && addr - 0xA40000 + count <= mockReg.size()) {
            std::memcpy(mockReg.data() + (addr - 0xA40000), data, count);
            return count;
        }
        return 0;
    };

    const std::string src = R"(
Type CalibData
    Bytes(0 To 3) As Byte
End Type
Dim buf(0 To 7) As Byte
Dim cal As CalibData
Dim nRead As Long
Dim nWrite As Long
Dim nReg As Long
Dim aPressed As Boolean
Dim zPressed As Boolean
Dim rawMsb As Long
Dim mpYawVal As Long
Wiimote.SetIRSensitivity(5)
Wiimote.ForceRestart()
nRead = Wiimote.ReadEEPROM(0x0016, buf(), 4, 2)
buf(0) = (Byte)0x55
buf(1) = (Byte)0x66
nWrite = Wiimote.WriteEEPROM(0x0020, buf(), 2)
nReg = Wiimote.ReadRegister(0xA40020, cal.Bytes(), 2)
aPressed = Pressed(Wiimote.A)
zPressed = Pressed(Wiimote.Nunchuk.Z)
rawMsb = Wiimote.AccelX >> 2
mpYawVal = Wiimote.MotionPlus.Yaw
Wiimote.Rumble = Wiimote.A
Wiimote.Led2 = True
)";

    auto program = pie::compile(src, wiimoteResolver());
    program.wiimoteServices = services;
    pie::Runtime runtime(program);

    pie::WiimoteState ws;
    ws.connected = true;
    ws.a = true;
    ws.accelX = (0x84 << 2) | 3;
    ws.hasNunchuk = true;
    ws.nunchukZ = true;
    ws.hasMotionPlus = true;
    ws.mpYaw = 9001;

    pie::WiimoteState neutral;
    neutral.connected = true;
    pie::Properties props0;
    pie::wiimoteFillProperties(0, neutral, props0);
    pie::Properties props;
    pie::wiimoteFillProperties(0, ws, props);
    pie::InputAccumulator acc;
    auto t0 = pie::InputClock::now();
    pie::wiimoteRecordButtons(0, neutral, acc, t0, true);
    pie::InputFrame frame0{props0, acc.capture(), t0 + std::chrono::milliseconds(1)};
    runtime.cycleFrame(frame0);

    pie::wiimoteRecordButtons(0, ws, acc, t0 + std::chrono::milliseconds(5), false);
    pie::InputFrame frame{props, acc.capture(), t0 + std::chrono::milliseconds(10)};

    auto out = runtime.cycleFrame(frame);
    require(lastSensitivitySlot == 0 && lastSensitivityLevel == 5, "SetIRSensitivity called with slot 0 and level 5");
    require(restartCount == 2, "ForceRestart called on slot 0");
    require(std::get<int64_t>(runtime.variables().at("nread")) == 4, "ReadEEPROM returned 4 bytes");
    require(std::get<int64_t>(runtime.variables().at("nwrite")) == 2, "WriteEEPROM returned 2 bytes");
    require(mockEeprom[0x20] == 0x55 && mockEeprom[0x21] == 0x66, "WriteEEPROM persisted bytes");
    require(std::get<int64_t>(runtime.variables().at("nreg")) == 2, "ReadRegister into Type Byte field returned 2");
    require(std::get<bool>(runtime.variables().at("apressed")), "Pressed(Wiimote.A) works");
    require(std::get<bool>(runtime.variables().at("zpressed")), "Pressed(Wiimote.Nunchuk.Z) works");
    require(std::get<int64_t>(runtime.variables().at("rawmsb")) == 0x84, "Wiimote.AccelX >> 2 gives 8-bit MSB");
    require(std::get<int64_t>(runtime.variables().at("mpyawval")) == 9001, "Wiimote.MotionPlus.Yaw read");
    require(pie::truth(out.outputs.at("wiimote#1.rumble")), "Wiimote.Rumble output published");
    require(pie::truth(out.outputs.at("wiimote#1.led2")), "Wiimote.Led2 output published");

    // Compile-time rejections
    auto expectCompileError = [](const std::string& code, pie::ErrorCode expected, const std::string& why) {
        try {
            pie::compile(code, wiimoteResolver());
            throw std::runtime_error("Expected compile error: " + why);
        } catch (const pie::Error& e) {
            require(e.code == expected, why + " (got error code " + std::to_string(int(e.code)) + ")");
        }
    };

    expectCompileError("Dim x As Long\nx = Wiimote.SetIRSensitivity(3)\n", pie::ErrorCode::InvalidArgument, "void method cannot be used as value");
    expectCompileError("Dim x As Long\nx = Wiimote.ForceRestart()\n", pie::ErrorCode::InvalidArgument, "ForceRestart cannot be used as value");
    expectCompileError("Dim a(0 To 3) As Long\nDim n As Long\nn = Wiimote.ReadEEPROM(0, a(), 4)\n", pie::ErrorCode::TypeMismatch, "ReadEEPROM rejects non-Byte array");
    expectCompileError("Wiimote.AccelX = 10\n", pie::ErrorCode::InvalidArgument, "read-only Wiimote property rejects assignment");
    expectCompileError("Wiimote.Nunchuk.JoyX = 10\n", pie::ErrorCode::InvalidArgument, "read-only Nunchuk property rejects assignment");
    expectCompileError("Dim N As New WiimoteNunchuk\n", pie::ErrorCode::InvalidArgument, "extension views require a Wiimote");
    for(int slot=1;slot<=4;++slot)
        expectCompileError("Dim b As Boolean = Wiimote"+std::to_string(slot)+".Connected\n",
                           pie::ErrorCode::InvalidArgument,"numbered Wiimote names are no longer script objects");
    expectCompileError(R"(
Function Tarefa(ByVal x As Long) As Long
    If Wiimote.A Then Tarefa = 1
End Function
Dim T As New Thread
T.Execute = AddressOf Tarefa
)", pie::ErrorCode::InvalidArgument, "worker cannot access Wiimote");

    // Runtime range errors
    auto expectRuntimeError = [&](const std::string& code, pie::ErrorCode expected, const std::string& why) {
        auto p = pie::compile(code, wiimoteResolver());
        p.wiimoteServices = services;
        pie::Runtime rt(p);
        try {
            rt.cycle(props);
            throw std::runtime_error("Expected runtime error: " + why);
        } catch (const pie::Error& e) {
            require(e.code == expected, why + " (got " + std::to_string(int(e.code)) + ")");
        }
    };

    expectRuntimeError("Wiimote.SetIRSensitivity(0)\n", pie::ErrorCode::InvalidArgument, "SetIRSensitivity(0) fails with Error 5");
    expectRuntimeError("Wiimote.SetIRSensitivity(8)\n", pie::ErrorCode::InvalidArgument, "SetIRSensitivity(8) fails with Error 5");
    expectRuntimeError("Dim b(0 To 3) As Byte\nDim n As Long\nn = Wiimote.ReadEEPROM(0x16FF, b(), 2)\n", pie::ErrorCode::InvalidArgument, "ReadEEPROM past 0x16FF fails");
    expectRuntimeError("Dim b(0 To 3) As Byte\nDim n As Long\nn = Wiimote.ReadEEPROM(0, b(), 4, 2)\n", pie::ErrorCode::Subscript, "ReadEEPROM past buffer bounds fails with Error 9");
}

void testInstanceBinding() {
    const auto program=pie::compile(R"(
If System.Cycle = 0 Then
    WasDetached = Not P2.Attached And P2.Index = 0 And Not P2.Connected
    Missing = Not P2.Attach(2) And P2.Attached And P2.Index = 2
    P2.Attach(3)
    Other.Attach(3)
End If
DefaultIndex = Wiimote.Index
ConnectedCount = Wiimote.Count
Slot2Available = Wiimote.DeviceConnected(2)
StillBound = Other.Attached And Other.Index = 3
OtherConnected = Other.Connected
OtherPressed = Pressed(Other.Nunchuk.C)
If System.Cycle = 1 Then
    With P2.Nunchuk
        Edge = Pressed(.C)
        Stick = .JoyX
    End With
    P2.Led3 = True
    On Error Resume Next
    StageAndFail
    On Error GoTo 0
End If
If System.Cycle = 2 Then
    P2.Detach
    IsDetached = Not P2.Attached And Not P2.Connected
End If
If System.Cycle = 3 Then Other.Led1 = True
)",R"(
Sub StageAndFail()
    P2.Rumble = True
    P2.Attach(5)
End Sub
)",R"(
Public P2 As New Wiimote
Public Other As New Wiimote
Public WasDetached As Boolean
Public Missing As Boolean
Public Edge As Boolean
Public Stick As Long
Public DefaultIndex As Long
Public ConnectedCount As Long
Public Slot2Available As Boolean
Public IsDetached As Boolean
Public StillBound As Boolean
Public OtherConnected As Boolean
Public OtherPressed As Boolean
)",wiimoteResolver());
    pie::Runtime runtime(program);
    pie::WiimoteInput input;
    const auto now=pie::InputClock::now();
    pie::WiimoteState first,third;
    first.connected=third.connected=true;
    third.hasNunchuk=true;
    input.publish(0,first,now,true);
    input.publish(2,third,now,true);
    auto cycle=[&](int step){
        pie::InputFrame frame;
        input.snapshotInto(frame.values,&frame.buttons);
        frame.at=now+std::chrono::milliseconds(step);
        return runtime.cycleFrame(frame);
    };
    cycle(0);
    auto& vars=runtime.variables();
    require(pie::truth(vars.at("wasdetached"))&&pie::truth(vars.at("missing")),"new instances detach by default and can bind to an empty slot");
    require(std::get<int64_t>(vars.at("defaultindex"))==1&&std::get<int64_t>(vars.at("connectedcount"))==2&&
            !pie::truth(vars.at("slot2available")),"inventory preserves a gap in physical slots");
    third.nunchukC=true;
    third.nunchukJoyX=137;
    input.publish(2,third,now+std::chrono::milliseconds(1),false);
    const auto cycle1=cycle(1);
    require(pie::truth(vars.at("edge"))&&std::get<int64_t>(vars.at("stick"))==137,"bound Nunchuk exposes its own temporal state");
    require(pie::truth(cycle1.outputs.at("wiimote#3.led3"))&&!cycle1.outputs.count("wiimote#3.rumble"),
            "bound outputs target slot 3 and recoverable errors roll back staged vibration");
    auto buttons=runtime.temporalSnapshot();
    require(std::get<int64_t>(runtime.inspectedVariables(false,&buttons).at("p2.nunchuk.joyx"))==137&&
            buttons.at("p2.nunchuk.c").presses==1&&pie::truth(vars.at("otherpressed")),"instances and Watch share the slot snapshot");
    cycle(2);
    require(pie::truth(vars.at("isdetached"))&&pie::truth(vars.at("otherconnected")),"Detach only clears the selected instance");
    input.publish(2,pie::WiimoteState{},now+std::chrono::milliseconds(3),true);
    const auto cycle3=cycle(3);
    require(pie::truth(vars.at("stillbound"))&&!pie::truth(vars.at("otherconnected")),"disconnect preserves the slot binding");
    require(pie::truth(cycle3.outputs.at("wiimote#3.led1")),"bound LEDs can be staged during the HID handshake");
    input.publish(2,third,now+std::chrono::milliseconds(4),true);
    cycle(4);
    require(pie::truth(vars.at("stillbound"))&&pie::truth(vars.at("otherconnected"))&&!pie::truth(vars.at("otherpressed")),
            "the same slot reconnects without synthesizing a button press");
}

void testConcurrentInputCapture() {
    constexpr int chords = 2000;
    const char* names[]{"wiimote#1.a", "wiimote#1.one", "wiimote#1.two"};
    pie::WiimoteInput input;
    pie::WiimoteState remote;
    remote.connected = true;
    input.publish(0, remote, pie::InputClock::now(), true);
    auto capture = [&] {
        pie::InputFrame frame;
        input.snapshotInto(frame.values, &frame.buttons);
        frame.at = pie::InputClock::now();
        return frame;
    };
    pie::TemporalState temporal;
    temporal.begin(capture(), {});
    temporal.finish();
    std::atomic_bool done{false};
    std::thread publisher([&] {
        for (int i = 0; i < chords; ++i) {
            remote.a = remote.one = remote.two = true;
            remote.accelX = 640;
            input.publish(0, remote, pie::InputClock::now(), false);
            remote.a = remote.one = remote.two = false;
            remote.accelX = 512;
            input.publish(0, remote, pie::InputClock::now(), false);
            if (i % 8 == 0) std::this_thread::yield();
        }
        done = true;
    });
    std::array<int64_t, 3> presses{}, releases{};
    bool coherent = true;
    auto checkFrame = [&] {
        pie::Properties monitor;
        input.snapshotInto(monitor); // Reading the monitor must not drain transitions.
        auto frame = capture();
        temporal.begin(frame, {});
        temporal.finish();
        const auto down = pie::truth(frame.values.at(names[0]));
        for (size_t i = 0; i < 3; ++i) {
            const auto& sample = frame.buttons.at(names[i]);
            coherent &= sample.down == down && pie::truth(frame.values.at(names[i])) == down;
            presses[i] += sample.presses;
            releases[i] += sample.releases;
        }
    };
    try {
        while (!done.load()) checkFrame();
        checkFrame();
    } catch (...) { publisher.join(); throw; }
    publisher.join();
    require(coherent, "A+1+2 state and button history agree in every concurrent snapshot");
    for (size_t i = 0; i < 3; ++i)
        require(presses[i] == chords && releases[i] == chords, "A+1+2 taps survive snapshots and monitor reads");
}

} // namespace

int main() {
    try {
        testHandshakeAndSensors();
        testScriptIntegration();
        testInstanceBinding();
        testConcurrentInputCapture();
        std::cout << "PASS: " << checks << " Wiimote core checks (protocol handshake, 10-bit accel, 4-dot IR, Nunchuk/MotionPlus passthrough, CRC-16 UniqueId, rumble/watchdog, EEPROM/Register, temporal buttons, worker isolation)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
