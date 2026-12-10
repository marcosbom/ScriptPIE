#include "Bluetooth.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace pie {
namespace {

int hexValue(char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

std::string normalizeWiimoteMode(std::string_view raw, Location at) {
    std::string m = lower(std::string(raw));
    // Trim whitespace
    size_t a = 0;
    while (a < m.size() && std::isspace(static_cast<unsigned char>(m[a]))) ++a;
    size_t b = m.size();
    while (b > a && std::isspace(static_cast<unsigned char>(m[b - 1]))) --b;
    m = m.substr(a, b - a);
    if (m.empty() || m == "auto") return "auto";
    if (m == "sync" || m == "perm" || m == "permanent" || m == "permanente") return "sync";
    if (m == "1+2" || m == "12" || m == "temp" || m == "temporary" || m == "temporario") return "1+2";
    throw Error(at, "Modo Bluetooth.PairWiimote invalido (use \"Auto\", \"Sync\" ou \"1+2\"): " + std::string(raw),
                ErrorCode::InvalidArgument);
}

} // namespace

const BluetoothSignature* bluetoothSignature(std::string_view name) {
    static const BluetoothSignature sigVoid0{"void", "", 0};
    static const BluetoothSignature sigBoolOptI{"boolean", "i", 0};
    static const BluetoothSignature sigStrI{"string", "i", 1};
    static const BluetoothSignature sigBoolI{"boolean", "i", 1};
    static const BluetoothSignature sigLongI{"long", "i", 1};
    static const BluetoothSignature sigPairWii{"boolean", "si", 0};
    static const BluetoothSignature sigPair{"boolean", "ss", 1};
    static const BluetoothSignature sigBoolS{"boolean", "s", 1};
    static const BluetoothSignature sigLong0{"long", "", 0};

    if (name == "bluetooth.refresh" || name == "bluetooth.stopscan") return &sigVoid0;
    if (name == "bluetooth.startscan") return &sigBoolOptI;
    if (name == "bluetooth.name" || name == "bluetooth.address") return &sigStrI;
    if (name == "bluetooth.connected" || name == "bluetooth.remembered" || name == "bluetooth.authenticated") return &sigBoolI;
    if (name == "bluetooth.classofdevice") return &sigLongI;
    if (name == "bluetooth.pairwiimote") return &sigPairWii;
    if (name == "bluetooth.pair") return &sigPair;
    if (name == "bluetooth.enablehid" || name == "bluetooth.remove") return &sigBoolS;
    if (name == "bluetooth.removewiimotes") return &sigLong0;
    return nullptr;
}

const BluetoothPropertyInfo* bluetoothProperty(std::string_view name) {
    static const BluetoothPropertyInfo propBool{"boolean", false};
    static const BluetoothPropertyInfo propStr{"string", false};
    static const BluetoothPropertyInfo propLong{"long", false};

    if (name == "bluetooth.available" || name == "bluetooth.busy") return &propBool;
    if (name == "bluetooth.radioname" || name == "bluetooth.radioaddress" ||
        name == "bluetooth.status" || name == "bluetooth.lastmessage" ||
        name == "bluetooth.lasterror") return &propStr;
    if (name == "bluetooth.count") return &propLong;
    return nullptr;
}

bool parseBluetoothAddress(std::string_view input, std::array<uint8_t, 6>& outRgBytes, std::string& outFormatted) {
    std::string hex;
    hex.reserve(12);
    for (char ch : input) {
        if (ch == ':' || ch == '-' || ch == ' ' || ch == '\t') continue;
        if (hexValue(ch) < 0) return false;
        hex.push_back(ch);
    }
    if (hex.size() != 12) return false;
    std::array<uint8_t, 6> msb{};
    for (size_t i = 0; i < 6; ++i) {
        msb[i] = static_cast<uint8_t>((hexValue(hex[i * 2]) << 4) | hexValue(hex[i * 2 + 1]));
    }
    // Win32 BLUETOOTH_ADDRESS.rgBytes stores LSB first: rgBytes[5] is first MAC octet.
    for (size_t i = 0; i < 6; ++i) {
        outRgBytes[i] = msb[5 - i];
    }
    outFormatted = formatBluetoothAddress(outRgBytes);
    return true;
}

std::string formatBluetoothAddress(const std::array<uint8_t, 6>& rgBytes) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                  unsigned(rgBytes[5]), unsigned(rgBytes[4]), unsigned(rgBytes[3]),
                  unsigned(rgBytes[2]), unsigned(rgBytes[1]), unsigned(rgBytes[0]));
    return std::string(buf);
}

std::array<uint8_t, 6> wiimotePinFromRgBytes(const std::array<uint8_t, 6>& rgBytes) noexcept {
    // Reversed MAC order matches Win32 little-endian rgBytes[0..5] directly.
    return rgBytes;
}

bool isWiimoteBluetoothName(std::string_view name, uint32_t classOfDevice) {
    const std::string low = lower(std::string(name));
    if (low.rfind("nintendo rvl-cnt-01", 0) == 0) return true;
    if (low.rfind("nintendo rvl-wbc-01", 0) == 0) return true;
    // Accept common clone / alternate naming when Class of Device matches Wiimote (0x002504).
    if ((classOfDevice & 0x00FFFFu) == 0x002504u) {
        if (low.find("rvl-cnt") != std::string::npos || low.find("wiimote") != std::string::npos ||
            low.find("nintendo") != std::string::npos) {
            return true;
        }
    }
    return false;
}

void Runtime::snapshotBluetooth() {
    if (!program_.bluetoothService) {
        if (!bluetooth_) bluetooth_ = std::make_shared<BluetoothSnapshot>();
        return;
    }
    bluetooth_ = std::make_shared<BluetoothSnapshot>(program_.bluetoothService->snapshot());
}

void Runtime::closeBluetooth() noexcept {
    if (program_.bluetoothService) {
        program_.bluetoothService->cancelAll();
    }
}

Value Runtime::bluetoothGet(const std::string& name, Location at) const {
    if (worker_) throw Error(at, "Bluetooth nao esta disponivel em Worker.");
    static const BluetoothSnapshot empty{};
    const auto& s = bluetooth_ ? *bluetooth_ : empty;
    if (name == "bluetooth.available") return s.available;
    if (name == "bluetooth.radioname") return encodeString(s.radioName, program_.stringCode, at);
    if (name == "bluetooth.radioaddress") return encodeString(s.radioAddress, program_.stringCode, at);
    if (name == "bluetooth.busy") return s.busy;
    if (name == "bluetooth.status") return encodeString(s.status, program_.stringCode, at);
    if (name == "bluetooth.lastmessage") return encodeString(s.lastMessage, program_.stringCode, at);
    if (name == "bluetooth.lasterror") return encodeString(s.lastError, program_.stringCode, at);
    if (name == "bluetooth.count") return int64_t(s.devices.size());
    throw Error(at, "Propriedade Bluetooth desconhecida: " + name);
}

Value Runtime::bluetoothCall(const std::string& name, const std::vector<Expression>& arguments, Location at) {
    if (worker_) throw Error(at, "Bluetooth nao esta disponivel em Worker.");

    auto evalString = [&](size_t idx, const std::string& fallback) -> std::string {
        if (idx >= arguments.size() || !arguments[idx]) return fallback;
        auto v = evaluate(arguments[idx]);
        const auto* sv = std::get_if<StringValue>(&v);
        if (!sv) throw Error(arguments[idx]->at, "Esperada String em " + name, ErrorCode::TypeMismatch);
        return stringToUtf8(*sv, program_.stringCode, arguments[idx]->at);
    };

    auto evalLong = [&](size_t idx, int64_t fallback) -> int64_t {
        if (idx >= arguments.size() || !arguments[idx]) return fallback;
        return std::get<int64_t>(detail::convert(evaluate(arguments[idx]), "long", arguments[idx]->at));
    };

    if (!bluetooth_) snapshotBluetooth();

    // Indexed snapshot accessors (1-based)
    if (name == "bluetooth.name" || name == "bluetooth.address" ||
        name == "bluetooth.connected" || name == "bluetooth.remembered" ||
        name == "bluetooth.authenticated" || name == "bluetooth.classofdevice") {
        const int64_t index = evalLong(0, 0);
        if (index < 1 || size_t(index) > bluetooth_->devices.size()) {
            throw Error(at, "Indice Bluetooth fora dos limites (1 a " +
                            std::to_string(bluetooth_->devices.size()) + ").", ErrorCode::Subscript);
        }
        const auto& dev = bluetooth_->devices[size_t(index - 1)];
        if (name == "bluetooth.name") return encodeString(dev.name, program_.stringCode, at);
        if (name == "bluetooth.address") return encodeString(dev.address, program_.stringCode, at);
        if (name == "bluetooth.connected") return dev.connected;
        if (name == "bluetooth.remembered") return dev.remembered;
        if (name == "bluetooth.authenticated") return dev.authenticated;
        return dev.classOfDevice;
    }

    if (name == "bluetooth.refresh") {
        if (program_.bluetoothService) {
            program_.bluetoothService->refresh();
            snapshotBluetooth();
        }
        return int64_t(0);
    }

    if (name == "bluetooth.stopscan") {
        if (program_.bluetoothService) {
            program_.bluetoothService->stopScan();
            snapshotBluetooth();
        }
        return int64_t(0);
    }

    if (name == "bluetooth.startscan") {
        const int64_t sec = evalLong(0, 8);
        if (sec < 1 || sec > 60) {
            throw Error(at, "Timeout de Bluetooth.StartScan deve estar entre 1 e 60 segundos.", ErrorCode::InvalidArgument);
        }
        if (!program_.bluetoothService) return false;
        const bool ok = program_.bluetoothService->startScan(int(sec));
        snapshotBluetooth();
        return ok;
    }

    if (name == "bluetooth.pairwiimote") {
        const std::string mode = normalizeWiimoteMode(evalString(0, "Auto"), at);
        const int64_t sec = evalLong(1, 15);
        if (sec < 3 || sec > 60) {
            throw Error(at, "Timeout de Bluetooth.PairWiimote deve estar entre 3 e 60 segundos.", ErrorCode::InvalidArgument);
        }
        if (!program_.bluetoothService) return false;
        const bool ok = program_.bluetoothService->pairWiimote(mode, int(sec));
        snapshotBluetooth();
        return ok;
    }

    if (name == "bluetooth.pair") {
        const std::string rawAddr = evalString(0, "");
        std::array<uint8_t, 6> rg{};
        std::string formatted;
        if (!parseBluetoothAddress(rawAddr, rg, formatted)) {
            throw Error(at, "Endereco MAC Bluetooth invalido: " + rawAddr, ErrorCode::InvalidArgument);
        }
        const std::string pin = evalString(1, "");
        if (!program_.bluetoothService) return false;
        const bool ok = program_.bluetoothService->pair(formatted, pin);
        snapshotBluetooth();
        return ok;
    }

    if (name == "bluetooth.enablehid") {
        const std::string rawAddr = evalString(0, "");
        std::array<uint8_t, 6> rg{};
        std::string formatted;
        if (!parseBluetoothAddress(rawAddr, rg, formatted)) {
            throw Error(at, "Endereco MAC Bluetooth invalido: " + rawAddr, ErrorCode::InvalidArgument);
        }
        if (!program_.bluetoothService) return false;
        const bool ok = program_.bluetoothService->enableHid(formatted);
        snapshotBluetooth();
        return ok;
    }

    if (name == "bluetooth.remove") {
        const std::string rawAddr = evalString(0, "");
        std::array<uint8_t, 6> rg{};
        std::string formatted;
        if (!parseBluetoothAddress(rawAddr, rg, formatted)) {
            throw Error(at, "Endereco MAC Bluetooth invalido: " + rawAddr, ErrorCode::InvalidArgument);
        }
        if (!program_.bluetoothService) return false;
        const bool ok = program_.bluetoothService->remove(formatted);
        snapshotBluetooth();
        return ok;
    }

    if (name == "bluetooth.removewiimotes") {
        if (!program_.bluetoothService) return int64_t(0);
        const int64_t removed = program_.bluetoothService->removeWiimotes();
        snapshotBluetooth();
        return removed;
    }

    throw Error(at, "Metodo Bluetooth desconhecido: " + name);
}

} // namespace pie
