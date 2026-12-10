#include "Platform.Windows/WindowsBackend.h"
#include "Core/Wiimote.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>

namespace {
std::string hexBytes(const uint8_t* data, size_t n) {
    std::ostringstream oss;
    oss << std::hex << std::uppercase << std::setfill('0');
    for (size_t i = 0; i < n; ++i) {
        if (i) oss << ' ';
        oss << std::setw(2) << int(data[i]);
    }
    return oss.str();
}

int64_t getInt(const pie::Properties& p, const std::string& k) {
    auto it = p.find(k);
    if (it == p.end()) return -1;
    if (auto v = std::get_if<int64_t>(&it->second)) return *v;
    return -1;
}
bool getBool(const pie::Properties& p, const std::string& k) {
    auto it = p.find(k);
    if (it == p.end()) return false;
    return pie::truth(it->second);
}
std::string getStr(const pie::Properties& p, const std::string& k) {
    auto it = p.find(k);
    if (it == p.end()) return {};
    if (auto v = std::get_if<pie::StringValue>(&it->second)) return pie::stringForDisplay(*v);
    return {};
}
} // namespace

int main() {
    try {
        std::cout << "=== ScriptPIE Wiimote Hardware Test (DolphinBar / Bluetooth) ===\n";
        pie::WindowsBackend backend;

        // Check SDL Joystick exclusion
        auto devs = backend.devices();
        std::cout << "\n[Dispositivos iniciais no WindowsBackend]\n";
        int joystickCount = 0;
        for (const auto& d : devs) {
            std::cout << "  - " << d.object << " (" << d.name << ") connected=" << (d.connected ? "True" : "False") << "\n";
            if (d.object.rfind("joystick", 0) == 0) ++joystickCount;
        }
        std::cout << "Joysticks SDL detectados (esperado 0 da DolphinBar): " << joystickCount << "\n";

        // Wait up to 4.5s for all connected Wiimotes to complete handshake (IR + MotionPlus + Nunchuk + UniqueId + Mode 0x37)
        std::cout << "\nAguardando handshake dos 4 slots (ate 4.5s)...\n";
        int connectedCount = 0;
        for (int step = 0; step < 45; ++step) {
            backend.updateControllers();
            auto snap = backend.snapshot(false);
            connectedCount = 0;
            for (int i = 1; i <= 4; ++i) {
                if (getBool(snap, "wiimote#" + std::to_string(i) + ".connected")) ++connectedCount;
            }
            if (connectedCount == 4 && step >= 20) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        // Wait an extra 500ms so interleaved MotionPlus + Nunchuk frames arrive
        for (int k = 0; k < 5; ++k) {
            backend.updateControllers();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        auto snap = backend.snapshot(false);
        auto services = backend.wiimoteServices();

        std::cout << "\n=== Estado dos 4 Slots ===\n";
        for (int i = 1; i <= 4; ++i) {
            const std::string p = "wiimote#" + std::to_string(i) + ".";
            const bool conn = getBool(snap, p + "connected");
            std::cout << "\n--- Wiimote #" << i << " ---\n";
            std::cout << "  Connected=" << (conn ? "True" : "False")
                      << " VID=0x" << std::hex << std::uppercase << getInt(snap, p + "vid")
                      << " PID=0x" << getInt(snap, p + "pid") << std::dec
                      << " Battery=" << getInt(snap, p + "battery")
                      << " Status=0x" << std::hex << getInt(snap, p + "status")
                      << " UniqueId=0x" << std::setw(4) << std::setfill('0') << getInt(snap, p + "uniqueid")
                      << std::dec << " (" << getInt(snap, p + "uniqueid") << ")\n";
            std::cout << "  Path=" << getStr(snap, p + "path") << "\n";
            std::cout << "  HasNunchuk=" << (getBool(snap, p + "hasnunchuk") ? "True" : "False")
                      << " HasMotionPlus=" << (getBool(snap, p + "hasmotionplus") ? "True" : "False")
                      << " LastError=" << getInt(snap, p + "lasterror") << "\n";
            if (!conn) continue;

            const int64_t ax = getInt(snap, p + "accelx");
            const int64_t ay = getInt(snap, p + "accely");
            const int64_t az = getInt(snap, p + "accelz");
            std::cout << "  Accel10=(" << ax << ", " << ay << ", " << az << ")"
                      << " Accel8=(" << (ax >> 2) << ", " << (ay >> 2) << ", " << (az >> 2) << ")\n";
            std::cout << "  IR: ";
            for (int d = 1; d <= 4; ++d) {
                const std::string dp = p + "dot" + std::to_string(d);
                std::cout << "D" << d << "[" << (getBool(snap, dp + "vis") ? "VIS" : "-")
                          << " " << getInt(snap, dp + "x") << "," << getInt(snap, dp + "y") << "] ";
            }
            std::cout << "\n";
            if (getBool(snap, p + "hasnunchuk")) {
                std::cout << "  Nunchuk: Joy=(" << getInt(snap, p + "nunchuk.joyx") << ", " << getInt(snap, p + "nunchuk.joyy") << ")"
                          << " Accel10=(" << getInt(snap, p + "nunchuk.accelx") << ", " << getInt(snap, p + "nunchuk.accely") << ", " << getInt(snap, p + "nunchuk.accelz") << ")"
                          << " C=" << getBool(snap, p + "nunchuk.c") << " Z=" << getBool(snap, p + "nunchuk.z") << "\n";
            }
            if (getBool(snap, p + "hasmotionplus")) {
                std::cout << "  MotionPlus: Yaw=" << getInt(snap, p + "motionplus.yaw")
                          << "(slow=" << getBool(snap, p + "motionplus.yawslow") << ")"
                          << " Roll=" << getInt(snap, p + "motionplus.roll")
                          << "(slow=" << getBool(snap, p + "motionplus.rollslow") << ")"
                          << " Pitch=" << getInt(snap, p + "motionplus.pitch")
                          << "(slow=" << getBool(snap, p + "motionplus.pitchslow") << ")\n";
            }

            // Test ReadEEPROM 0x0016 (10 bytes accel calib) & 0x16E0 (16 bytes UniqueId block)
            try {
                uint8_t cal[10]{};
                size_t n1 = services.readMemory(i - 1, true, 0x0016, cal, 10, {});
                std::cout << "  ReadEEPROM(0x0016, 10) -> " << n1 << " bytes: " << hexBytes(cal, n1) << "\n";
                uint8_t uidBlock[16]{};
                size_t n2 = services.readMemory(i - 1, true, 0x16E0, uidBlock, 16, {});
                const uint16_t crc = pie::WiimoteProtocol::calcCrc16(uidBlock, n2);
                std::cout << "  ReadEEPROM(0x16E0, 16) -> " << n2 << " bytes CRC16=0x" << std::hex << std::setw(4) << std::setfill('0') << crc << std::dec
                          << " (matches UniqueId=" << (crc == getInt(snap, p + "uniqueid") ? "YES" : "NO") << ")\n";
            } catch (const std::exception& e) {
                std::cout << "  ReadEEPROM ERROR: " << e.what() << "\n";
            }

            // Test ReadRegister 0xA400FA (extension ID, 6 bytes)
            try {
                uint8_t extId[6]{};
                size_t n3 = services.readMemory(i - 1, false, 0xA400FA, extId, 6, {});
                std::cout << "  ReadRegister(0xA400FA, 6) -> " << n3 << " bytes: " << hexBytes(extId, n3) << "\n";
            } catch (const std::exception& e) {
                std::cout << "  ReadRegister(0xA400FA) info: " << e.what() << "\n";
            }

            // Test SetIRSensitivity(7)
            try {
                services.setIrSensitivity(i - 1, 7, {});
                std::cout << "  SetIRSensitivity(7) -> OK\n";
            } catch (const std::exception& e) {
                std::cout << "  SetIRSensitivity ERROR: " << e.what() << "\n";
            }
        }

        // Brief visual LED + Rumble test on connected slots
        std::cout << "\n=== Teste de LEDs (todos acesos 400ms) + pulso curto de Rumble (120ms) ===\n";
        pie::Properties outputs;
        for (int i = 1; i <= 4; ++i) {
            const std::string p = "wiimote#" + std::to_string(i) + ".";
            if (!getBool(snap, p + "connected")) continue;
            outputs[p + "rumble"] = true;
            outputs[p + "led1"] = true;
            outputs[p + "led2"] = true;
            outputs[p + "led3"] = true;
            outputs[p + "led4"] = true;
        }
        backend.publish(outputs);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        // Release rumble, keep all 4 LEDs for 300ms
        for (int i = 1; i <= 4; ++i) outputs["wiimote#" + std::to_string(i) + ".rumble"] = false;
        backend.publish(outputs);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        // Restore slot LED 1..4
        pie::Properties restore;
        for (int i = 1; i <= 4; ++i) {
            const std::string p = "wiimote#" + std::to_string(i) + ".";
            if (!getBool(snap, p + "connected")) continue;
            restore[p + "led1"] = (i == 1);
            restore[p + "led2"] = (i == 2);
            restore[p + "led3"] = (i == 3);
            restore[p + "led4"] = (i == 4);
        }
        backend.publish(restore);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // Test ForceRestart on Wiimote #1 if connected
        if (getBool(snap, "wiimote#1.connected")) {
            std::cout << "\n=== Teste de ForceRestart() no Wiimote #1 ===\n";
            services.forceRestart(0, {});
            bool reconnected = false;
            for (int k = 0; k < 35; ++k) {
                backend.updateControllers();
                auto s2 = backend.snapshot(false);
                if (getBool(s2, "wiimote#1.connected")) {
                    reconnected = true;
                    std::cout << "  Wiimote #1 reconectado apos ForceRestart em ~" << (k * 100) << " ms! "
                              << "HasNunchuk=" << getBool(s2, "wiimote#1.hasnunchuk")
                              << " HasMotionPlus=" << getBool(s2, "wiimote#1.hasmotionplus")
                              << " UniqueId=0x" << std::hex << getInt(s2, "wiimote#1.uniqueid") << std::dec << "\n";
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (!reconnected) std::cout << "  AVISO: Wiimote #1 nao reconectou em 3.5s apos ForceRestart!\n";
        }

        // Check final backend.devices()
        std::cout << "\n[Dispositivos finais no WindowsBackend]\n";
        for (const auto& d : backend.devices()) {
            std::cout << "  - " << d.object << " (" << d.name << ") connected=" << (d.connected ? "True" : "False") << "\n";
        }

        backend.releaseAll();
        std::cout << "\n=== FIM DO TESTE DE HARDWARE ===\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERRO: " << e.what() << "\n";
        return 1;
    }
}
