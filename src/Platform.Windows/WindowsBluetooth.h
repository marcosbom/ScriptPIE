#pragma once
#include "Core/Bluetooth.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace pie {

class WindowsBluetoothManager final : public BluetoothService {
public:
    WindowsBluetoothManager();
    ~WindowsBluetoothManager() override;

    WindowsBluetoothManager(const WindowsBluetoothManager&) = delete;
    WindowsBluetoothManager& operator=(const WindowsBluetoothManager&) = delete;

    BluetoothSnapshot snapshot() const override;
    void refresh() override;
    bool startScan(int timeoutSeconds) override;
    void stopScan() override;
    bool pairWiimote(const std::string& mode, int timeoutSeconds) override;
    bool pair(const std::string& address, const std::string& pin) override;
    bool enableHid(const std::string& address) override;
    bool remove(const std::string& address) override;
    int64_t removeWiimotes() override;
    void cancelAll() noexcept override;

    bool apiLoaded() const noexcept;

private:
    struct Api;
    std::unique_ptr<Api> api_;

    mutable std::mutex stateMutex_;
    BluetoothSnapshot state_;

    std::mutex workerMutex_;
    std::thread worker_;
    std::atomic<bool> cancel_{false};

    void stopWorkerLocked() noexcept;
    void refreshLocked(bool issueInquiry, uint8_t inquiryMultiplier);
    void runScan(int timeoutSeconds);
    void runPairWiimote(std::string mode, int timeoutSeconds);
    void runPairGeneric(std::string address, std::string pin);
};

} // namespace pie
