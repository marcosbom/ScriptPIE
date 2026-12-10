#pragma once
#include "Devices/Backend.h"
#include "Devices/WiimoteInput.h"
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace pie {

class WindowsWiimoteManager {
public:
    WindowsWiimoteManager();
    ~WindowsWiimoteManager();

    WindowsWiimoteManager(const WindowsWiimoteManager&) = delete;
    WindowsWiimoteManager& operator=(const WindowsWiimoteManager&) = delete;

    // Lightweight periodic discovery (throttled internally unless force=true).
    void pollDevices(bool force = false);

    // Fill the physical slot snapshots; a cycle also takes the matching transitions.
    void snapshotInto(Properties& out, ButtonSamples* buttons = nullptr) { input_.snapshotInto(out, buttons); }

    // Return Device entries for present/connected Wiimotes.
    std::vector<Device> devices() const;

    // Apply outputs desired by the current cycle.
    void publish(const Properties& desired);

    // Release rumble on all slots (called on Stop/error/endExecution).
    void releaseAll();

    // Disconnect counter increment when any slot drops from connected -> disconnected.
    uint64_t disconnectCount() const;

    // Services exposed to pie::Program / Runtime.
    WiimoteServices services();

private:
    class SlotWorker;
    struct SlotEntry {
        std::string identity; // lower(path)
        std::string path;
        int64_t vid = 0;
        int64_t pid = 0;
        std::shared_ptr<SlotWorker> worker;
    };

    WiimoteInput input_;
    std::mutex scanMutex_;
    mutable std::mutex mutex_;
    std::array<SlotEntry, MaxWiimoteSlots> slots_;
    std::chrono::steady_clock::time_point lastScan_{};
    std::atomic<uint64_t> disconnects_{0};

    std::shared_ptr<SlotWorker> workerFor(int slot) const;
    void closeAll() noexcept;
};

} // namespace pie
