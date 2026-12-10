#pragma once
#include "Script.h"
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pie {

struct BluetoothSignature {
    const char* result;
    const char* args; // 's' = string, 'i' = integer
    size_t required;
};

struct BluetoothPropertyInfo {
    const char* type;
    bool writable;
};

struct BluetoothDeviceSnapshot {
    std::string name;
    std::string address;
    bool connected = false;
    bool remembered = false;
    bool authenticated = false;
    int64_t classOfDevice = 0;
};

struct BluetoothSnapshot {
    bool available = false;
    std::string radioName;
    std::string radioAddress;
    bool busy = false;
    std::string status = "Unavailable";
    std::string lastMessage;
    std::string lastError;
    std::vector<BluetoothDeviceSnapshot> devices;
};

class BluetoothService {
public:
    virtual ~BluetoothService() = default;
    virtual BluetoothSnapshot snapshot() const = 0;
    virtual void refresh() = 0;
    virtual bool startScan(int timeoutSeconds) = 0;
    virtual void stopScan() = 0;
    virtual bool pairWiimote(const std::string& mode, int timeoutSeconds) = 0;
    virtual bool pair(const std::string& address, const std::string& pin) = 0;
    virtual bool enableHid(const std::string& address) = 0;
    virtual bool remove(const std::string& address) = 0;
    virtual int64_t removeWiimotes() = 0;
    virtual void cancelAll() noexcept = 0;
};

const BluetoothSignature* bluetoothSignature(std::string_view name);
const BluetoothPropertyInfo* bluetoothProperty(std::string_view name);

// Win32 BLUETOOTH_ADDRESS.rgBytes uses little-endian byte order:
// MAC "AA:BB:CC:DD:EE:FF" -> rgBytes = {0xFF, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA}.
// Wiimote binary PIN (reversed MAC) is literally rgBytes[0..5].
bool parseBluetoothAddress(std::string_view input, std::array<uint8_t, 6>& outRgBytes, std::string& outFormatted);
std::string formatBluetoothAddress(const std::array<uint8_t, 6>& rgBytes);
std::array<uint8_t, 6> wiimotePinFromRgBytes(const std::array<uint8_t, 6>& rgBytes) noexcept;
bool isWiimoteBluetoothName(std::string_view name, uint32_t classOfDevice = 0);

} // namespace pie
