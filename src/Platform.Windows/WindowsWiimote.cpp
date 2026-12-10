#include "Platform.Windows/WindowsWiimote.h"
#include "Platform.Windows/WindowsHid.h"
#include <windows.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <set>
#include <thread>

namespace pie {

namespace {
constexpr auto ScanInterval = std::chrono::milliseconds(500);
constexpr auto MemoryTimeout = std::chrono::milliseconds(500);

struct WinHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    WinHandle() = default;
    WinHandle(const WinHandle&) = delete;
    WinHandle& operator=(const WinHandle&) = delete;
    ~WinHandle() { close(); }
    void close() noexcept {
        if (value && value != INVALID_HANDLE_VALUE) {
            CloseHandle(value);
            value = INVALID_HANDLE_VALUE;
        }
    }
    bool valid() const noexcept { return value && value != INVALID_HANDLE_VALUE; }
};

std::wstring utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size_t(size), 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), result.data(), size);
    return result;
}

size_t wiimoteExactReportLength(uint8_t reportId) noexcept {
    switch (reportId) {
    case 0x11: return 2;  // LEDs
    case 0x12: return 3;  // Data reporting mode
    case 0x13: return 2;  // IR enable
    case 0x14: return 2;  // Speaker enable
    case 0x15: return 2;  // Status request
    case 0x16: return 22; // Write memory
    case 0x17: return 7;  // Read memory
    case 0x19: return 2;  // Speaker mute
    case 0x1A: return 2;  // IR enable 2
    default:   return WiimoteReportLength;
    }
}
} // namespace

class WindowsWiimoteManager::SlotWorker {
public:
    SlotWorker(int slot, std::string path, int64_t vid, int64_t pid,
               WiimoteInput& input, std::atomic<uint64_t>& disconnects)
        : slot_(slot), path_(std::move(path)), vid_(vid), pid_(pid),
          protocol_(slot), input_(input), disconnects_(disconnects) {
        protocol_.setIdentity(path_, vid_, pid_);
        stopEvent_.value = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        wakeEvent_.value = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        readEvent_.value = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        writeEvent_.value = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (openDevice()) {
            publishState(true);
            thread_ = std::thread([this] { run(); });
        }
    }

    ~SlotWorker() {
        stop();
    }

    bool alive() const noexcept { return !dead_.load(); }
    const std::string& path() const noexcept { return path_; }

    void stop() noexcept {
        if (stopEvent_.valid()) SetEvent(stopEvent_.value);
        if (wakeEvent_.valid()) SetEvent(wakeEvent_.value);
        if (device_.valid()) CancelIoEx(device_.value, nullptr);
        if (thread_.joinable()) thread_.join();
        {
            std::lock_guard lock(txCondMutex_);
            cancelTransactionsLocked();
        }
        device_.close();
    }

    WiimoteState snapshot() const {
        std::lock_guard lock(stateMutex_);
        return protocol_.state();
    }

    void publishOutputs(bool rumble, const std::array<bool, 4>& leds, bool applyLeds) {
        std::vector<WiimoteProtocol::Report> reports;
        {
            std::lock_guard lock(stateMutex_);
            if (WaitForSingleObject(stopEvent_.value, 0) == WAIT_OBJECT_0) return;
            reports = protocol_.setOutputs(rumble, leds, applyLeds);
            if (!reports.empty() && protocol_.state().connected) publishState(false);
        }
        enqueue(reports);
    }

    void releaseRumble() {
        WiimoteProtocol::Report report{};
        bool send = false;
        {
            std::lock_guard lock(stateMutex_);
            if (WaitForSingleObject(stopEvent_.value, 0) == WAIT_OBJECT_0) return;
            send = protocol_.setRumble(false, report);
            if (send && protocol_.state().connected) publishState(false);
        }
        if (send) enqueue({report});
    }

    void forceRestart() {
        std::vector<WiimoteProtocol::Report> reports;
        {
            std::lock_guard lock(stateMutex_);
            if (WaitForSingleObject(stopEvent_.value, 0) == WAIT_OBJECT_0) return;
            const bool wasConnected = protocol_.state().connected;
            protocol_.requestRestart(WiimoteProtocol::Clock::now());
            if (wasConnected) ++disconnects_;
            reports = protocol_.tick(WiimoteProtocol::Clock::now());
            publishState(true);
        }
        enqueue(reports);
    }

    void setIrSensitivity(int level, Location at) {
        {
            std::lock_guard lock(stateMutex_);
            if (!protocol_.state().connected||dead_.load()) return;
            protocol_.setIrSensitivity(level);
        }
        std::array<uint8_t, 9> b1{};
        std::array<uint8_t, 2> b2{};
        WiimoteProtocol::irSensitivityBlocks(level, b1, b2);
        writeMemory(false, 0xB00000, b1.data(), b1.size(), at);
        writeMemory(false, 0xB0001A, b2.data(), b2.size(), at);
    }

    size_t readMemory(bool eeprom, uint32_t address, uint8_t* data, size_t count, Location at) {
        std::lock_guard txLock(transactionMutex_);
        size_t done = 0;
        while (done < count) {
            const uint16_t chunk = uint16_t(std::min<size_t>(16, count - done));
            const uint32_t chunkAddr = address + uint32_t(done);
            WiimoteProtocol::Report req{};
            {
                std::lock_guard lock(stateMutex_);
                if (!protocol_.state().connected||dead_.load())return done;
                req = protocol_.makeReadMemoryReport(eeprom, chunkAddr, chunk);
            }

            {
                std::lock_guard lock(txCondMutex_);
                pendingRead_.active = true;
                pendingRead_.done = false;
                pendingRead_.error = 0;
                pendingRead_.expectedAddrLo = uint16_t(chunkAddr & 0xFFFF);
                pendingRead_.expectedSize = chunk;
                pendingRead_.received = 0;
                pendingRead_.data.fill(0);
            }

            enqueue({req});

            std::unique_lock lock(txCondMutex_);
            const bool ok = txCv_.wait_for(lock, MemoryTimeout, [&] {
                return pendingRead_.done || dead_.load();
            });
            const bool finished = pendingRead_.done;
            const uint8_t err = pendingRead_.error;
            const size_t got = pendingRead_.received;
            const auto payload = pendingRead_.data;
            pendingRead_.active = false;
            lock.unlock();

            if (!ok || !finished) {
                if (dead_.load()||!snapshot().connected) return done;
                throw Error(at, "Timeout na leitura de memoria Wiimote.", ErrorCode::DeviceIo);
            }
            if (err == 0xFF) return done; // Transaction canceled when this connection disappeared.
            if (err == 8) throw Error(at, "Endereco de memoria Wiimote invalido.", ErrorCode::InvalidArgument);
            if (err != 0) throw Error(at, "Erro do Wiimote na leitura de memoria (codigo " + std::to_string(err) + ").", ErrorCode::DeviceIo);
            const size_t toCopy = std::min<size_t>(got, chunk);
            std::memcpy(data + done, payload.data(), toCopy);
            done += toCopy;
            if (toCopy < chunk) break;
        }
        return done;
    }

    size_t writeMemory(bool eeprom, uint32_t address, const uint8_t* data, size_t count, Location at) {
        std::lock_guard txLock(transactionMutex_);
        size_t done = 0;
        while (done < count) {
            const uint8_t chunk = uint8_t(std::min<size_t>(16, count - done));
            const uint32_t chunkAddr = address + uint32_t(done);
            WiimoteProtocol::Report req{};
            {
                std::lock_guard lock(stateMutex_);
                if (!protocol_.state().connected||dead_.load())return done;
                req = protocol_.makeWriteMemoryReport(eeprom, chunkAddr, data + done, chunk);
            }

            {
                std::lock_guard lock(txCondMutex_);
                pendingWrite_.active = true;
                pendingWrite_.done = false;
                pendingWrite_.error = 0;
            }

            enqueue({req});

            std::unique_lock lock(txCondMutex_);
            const bool ok = txCv_.wait_for(lock, MemoryTimeout, [&] {
                return pendingWrite_.done || dead_.load();
            });
            const bool finished = pendingWrite_.done;
            const uint8_t err = pendingWrite_.error;
            pendingWrite_.active = false;
            lock.unlock();

            if (!ok || !finished) {
                if (dead_.load()||!snapshot().connected) return done;
                throw Error(at, "Timeout na escrita de memoria Wiimote.", ErrorCode::DeviceIo);
            }
            if (err == 0xFF) return done;
            if (err != 0) throw Error(at, "Erro do Wiimote na escrita de memoria (codigo " + std::to_string(err) + ").", ErrorCode::DeviceIo);
            done += chunk;
        }
        return done;
    }

private:
    struct PendingRead {
        bool active = false;
        bool done = false;
        uint8_t error = 0;
        uint16_t expectedAddrLo = 0;
        uint16_t expectedSize = 0;
        size_t received = 0;
        std::array<uint8_t, 16> data{};
    };
    struct PendingWrite {
        bool active = false;
        bool done = false;
        uint8_t error = 0;
    };

    int slot_ = 0;
    std::string path_;
    int64_t vid_ = 0;
    int64_t pid_ = 0;
    WinHandle device_, stopEvent_, wakeEvent_, readEvent_, writeEvent_;
    bool useSetOutputReport_ = false;
    size_t inputReportLen_ = WiimoteReportLength;
    size_t outputReportLen_ = WiimoteReportLength;
    std::atomic_bool dead_{false};

    mutable std::mutex stateMutex_;
    WiimoteProtocol protocol_;
    WiimoteInput& input_;
    std::atomic<uint64_t>& disconnects_;

    void publishState(bool baseline) {
        input_.publish(slot_, protocol_.state(), InputClock::now(), baseline);
    }

    std::mutex txQueueMutex_;
    std::deque<WiimoteProtocol::Report> txQueue_;

    std::mutex transactionMutex_;
    std::mutex txCondMutex_;
    std::condition_variable txCv_;
    PendingRead pendingRead_;
    PendingWrite pendingWrite_;

    std::thread thread_;

    bool openDevice() {
        const auto wpath = utf8ToWide(path_);
        if (wpath.empty()) { dead_ = true; return false; }
        device_.value = CreateFileW(
            wpath.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (!device_.valid()) {
            dead_ = true;
            return false;
        }
        HidD_SetNumInputBuffers(device_.value, 64);
        PHIDP_PREPARSED_DATA preparsed = nullptr;
        if (HidD_GetPreparsedData(device_.value, &preparsed) && preparsed) {
            HIDP_CAPS caps{};
            if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                if (caps.InputReportByteLength >= WiimoteReportLength && caps.InputReportByteLength <= 128)
                    inputReportLen_ = caps.InputReportByteLength;
                if (caps.OutputReportByteLength >= WiimoteReportLength && caps.OutputReportByteLength <= 128)
                    outputReportLen_ = caps.OutputReportByteLength;
            }
            HidD_FreePreparsedData(preparsed);
        }
        return true;
    }

    void enqueue(const std::vector<WiimoteProtocol::Report>& reports) {
        if (reports.empty() || dead_.load()) return;
        {
            std::lock_guard lock(txQueueMutex_);
            for (const auto& r : reports) {
                if (txQueue_.size() >= 64) txQueue_.pop_front();
                txQueue_.push_back(r);
            }
        }
        if (wakeEvent_.valid()) SetEvent(wakeEvent_.value);
    }

    void cancelTransactionsLocked() {
        if (pendingRead_.active) { pendingRead_.done = true; pendingRead_.error = 0xFF; }
        if (pendingWrite_.active) { pendingWrite_.done = true; pendingWrite_.error = 0xFF; }
        txCv_.notify_all();
    }

    bool trySetOutputReport(const std::vector<uint8_t>& padded, uint8_t reportId, bool& fatal) {
        fatal = false;
        if (HidD_SetOutputReport(device_.value, const_cast<uint8_t*>(padded.data()), ULONG(padded.size()))) {
            return true;
        }
        const DWORD err = GetLastError();
        if (err == ERROR_DEVICE_NOT_CONNECTED || err == ERROR_INVALID_HANDLE) {
            fatal = true;
            return false;
        }
        // Some Bluetooth HID drivers expect the exact report length for the report ID instead of max output length.
        const size_t exactLen = wiimoteExactReportLength(reportId);
        if (exactLen != padded.size() && exactLen <= padded.size()) {
            if (HidD_SetOutputReport(device_.value, const_cast<uint8_t*>(padded.data()), ULONG(exactLen))) {
                return true;
            }
            const DWORD err2 = GetLastError();
            if (err2 == ERROR_DEVICE_NOT_CONNECTED || err2 == ERROR_INVALID_HANDLE) {
                fatal = true;
            }
        }
        return false;
    }

    bool sendReport(WiimoteProtocol::Report& report) {
        if (!device_.valid()) return false;
        std::vector<uint8_t> out(outputReportLen_, 0);
        std::memcpy(out.data(), report.data(), std::min(out.size(), report.size()));

        if (!useSetOutputReport_) {
            OVERLAPPED ov{};
            ov.hEvent = writeEvent_.value;
            ResetEvent(writeEvent_.value);
            DWORD written = 0;
            if (WriteFile(device_.value, out.data(), DWORD(out.size()), &written, &ov)) {
                return written >= report.size();
            }
            const DWORD err = GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE waitHandles[2] = {stopEvent_.value, writeEvent_.value};
                const DWORD res = WaitForMultipleObjects(2, waitHandles, FALSE, 120);
                if (res == WAIT_OBJECT_0 + 1) {
                    if (GetOverlappedResult(device_.value, &ov, &written, FALSE)) return written >= report.size();
                } else if (res == WAIT_OBJECT_0) {
                    CancelIoEx(device_.value, &ov);
                    GetOverlappedResult(device_.value, &ov, &written, TRUE);
                    return false;
                } else {
                    // Timeout on WriteFile (common on Microsoft Bluetooth stack for RVL-CNT-01 0x0306): fall back to HidD_SetOutputReport.
                    CancelIoEx(device_.value, &ov);
                    GetOverlappedResult(device_.value, &ov, &written, TRUE);
                }
            } else if (err == ERROR_DEVICE_NOT_CONNECTED || err == ERROR_INVALID_HANDLE) {
                dead_ = true;
                return false;
            }
            // Try HidD_SetOutputReport immediately; latch only if it actually succeeds (preserves WriteFile for -TR 0x0330 waking up).
            bool fatal = false;
            if (trySetOutputReport(out, report[0], fatal)) {
                useSetOutputReport_ = true;
                return true;
            }
            if (fatal) dead_ = true;
            return false;
        }
        bool fatal = false;
        if (trySetOutputReport(out, report[0], fatal)) return true;
        if (fatal) dead_ = true;
        else useSetOutputReport_ = false; // Allow WriteFile retry on next report if Bluetooth transport changed.
        return false;
    }

    void matchPendingTransactions(const uint8_t* data, size_t len) {
        std::lock_guard lock(txCondMutex_);
        if (len >= 22 && data[0] == 0x21 && pendingRead_.active && !pendingRead_.done) {
            const uint8_t err = data[3] & 0x0F;
            const uint8_t size = uint8_t(((data[3] >> 4) & 0x0F) + 1);
            const uint16_t addrLo = uint16_t((uint16_t(data[4]) << 8) | data[5]);
            if (addrLo == pendingRead_.expectedAddrLo) {
                pendingRead_.error = err;
                pendingRead_.received = std::min<size_t>(size, 16);
                if (err == 0) std::memcpy(pendingRead_.data.data(), data + 6, pendingRead_.received);
                pendingRead_.done = true;
                txCv_.notify_all();
            }
        } else if (len >= 5 && data[0] == 0x22 && data[3] == 0x16 && pendingWrite_.active && !pendingWrite_.done) {
            pendingWrite_.error = data[4];
            pendingWrite_.done = true;
            txCv_.notify_all();
        }
    }

    void handleIncoming(const uint8_t* data, size_t len) {
        matchPendingTransactions(data, len);
        std::vector<WiimoteProtocol::Report> outgoing;
        {
            std::lock_guard lock(stateMutex_);
            const bool wasConnected = protocol_.state().connected;
            outgoing = protocol_.onReport(data, len, WiimoteProtocol::Clock::now());
            const bool nowConnected = protocol_.state().connected;
            if (wasConnected && !nowConnected) ++disconnects_;
            if (wasConnected || nowConnected) publishState(wasConnected != nowConnected);
        }
        enqueue(outgoing);
    }

    void run() noexcept {
        std::vector<uint8_t> rxBuf(inputReportLen_, 0);
        OVERLAPPED readOv{};
        readOv.hEvent = readEvent_.value;
        bool reading = false;

        while (WaitForSingleObject(stopEvent_.value, 0) != WAIT_OBJECT_0 && !dead_.load()) {
            // Start overlapped read if not active
            if (!reading) {
                ResetEvent(readEvent_.value);
                DWORD count = 0;
                if (ReadFile(device_.value, rxBuf.data(), DWORD(rxBuf.size()), &count, &readOv)) {
                    if (count > 0) handleIncoming(rxBuf.data(), count);
                    continue;
                }
                const DWORD err = GetLastError();
                if (err == ERROR_IO_PENDING) {
                    reading = true;
                } else {
                    dead_ = true;
                    break;
                }
            }

            // Periodic protocol tick (handshake steps, watchdog)
            {
                std::vector<WiimoteProtocol::Report> tickReports;
                bool dropped = false;
                {
                    std::lock_guard lock(stateMutex_);
                    const bool wasConnected = protocol_.state().connected;
                    tickReports = protocol_.tick(WiimoteProtocol::Clock::now());
                    if (wasConnected && !protocol_.state().connected) {
                        dropped = true;
                        ++disconnects_;
                        publishState(true);
                    }
                }
                if (dropped) {
                    std::lock_guard lock(txCondMutex_);
                    cancelTransactionsLocked();
                }
                enqueue(tickReports);
            }

            // Drain TX queue
            for (;;) {
                WiimoteProtocol::Report next{};
                {
                    std::lock_guard lock(txQueueMutex_);
                    if (txQueue_.empty()) break;
                    next = txQueue_.front();
                    txQueue_.pop_front();
                }
                sendReport(next);
                if (dead_.load()) break;
            }
            if (dead_.load()) break;

            HANDLE handles[3] = {stopEvent_.value, wakeEvent_.value, readEvent_.value};
            const DWORD waited = WaitForMultipleObjects(3, handles, FALSE, 25);
            if (waited == WAIT_OBJECT_0) break;
            if (waited == WAIT_OBJECT_0 + 2 && reading) {
                DWORD count = 0;
                reading = false;
                if (GetOverlappedResult(device_.value, &readOv, &count, FALSE)) {
                    if (count > 0) handleIncoming(rxBuf.data(), count);
                } else {
                    const DWORD err = GetLastError();
                    if (err == ERROR_DEVICE_NOT_CONNECTED || err == ERROR_INVALID_HANDLE || err == ERROR_GEN_FAILURE) {
                        dead_ = true;
                        break;
                    }
                }
            }
        }

        if (reading && device_.valid()) {
            CancelIoEx(device_.value, &readOv);
            DWORD ignored = 0;
            GetOverlappedResult(device_.value, &readOv, &ignored, TRUE);
        }

        {
            std::lock_guard lock(stateMutex_);
            const bool wasConnected = protocol_.state().connected;
            protocol_.reset(true);
            if (wasConnected) ++disconnects_;
            publishState(true);
        }
        {
            std::lock_guard lock(txCondMutex_);
            cancelTransactionsLocked();
        }
    }
};

WindowsWiimoteManager::WindowsWiimoteManager() {
    pollDevices(true);
}

WindowsWiimoteManager::~WindowsWiimoteManager() {
    closeAll();
}

void WindowsWiimoteManager::closeAll() noexcept {
    std::array<std::shared_ptr<SlotWorker>, MaxWiimoteSlots> toStop;
    {
        std::lock_guard lock(mutex_);
        for (int i = 0; i < MaxWiimoteSlots; ++i) {
            toStop[size_t(i)] = std::move(slots_[size_t(i)].worker);
            slots_[size_t(i)] = {};
        }
    }
    for (auto& w : toStop)
        if (w) w->stop();
}

void WindowsWiimoteManager::pollDevices(bool force) {
    std::unique_lock scan(scanMutex_, std::defer_lock);
    if (force) scan.lock();
    else if (!scan.try_lock()) return;
    const auto now = std::chrono::steady_clock::now();
    if (!force && lastScan_ != std::chrono::steady_clock::time_point{} && now - lastScan_ < ScanInterval) return;
    lastScan_ = now;

    std::vector<HidDeviceInfo> found;
    try {
        auto all = windowsHidServices().list(WiimoteVendorId, -1, {});
        for (auto& dev : all) {
            if (dev.vid >= 0 && dev.pid >= 0 && isWiimoteHardware(uint16_t(dev.vid), uint16_t(dev.pid)))
                found.push_back(std::move(dev));
        }
    } catch (...) {
        return;
    }

    std::sort(found.begin(), found.end(), [](const HidDeviceInfo& a, const HidDeviceInfo& b) {
        return lower(a.path) < lower(b.path);
    });

    std::set<std::string> presentIds;
    for (const auto& d : found) presentIds.insert(lower(d.path));

    std::array<std::shared_ptr<SlotWorker>, MaxWiimoteSlots> toStop;
    {
        std::lock_guard lock(mutex_);
        // Stop workers whose device disappeared or died.
        for (int i = 0; i < MaxWiimoteSlots; ++i) {
            auto& entry = slots_[size_t(i)];
            if (entry.worker && (!presentIds.count(entry.identity) || !entry.worker->alive()))
                toStop[size_t(i)] = std::move(entry.worker);
        }
    }

    // The retiring worker's final state must precede any replacement for this slot.
    for (int i = 0; i < MaxWiimoteSlots; ++i) if (auto& worker = toStop[size_t(i)]) {
        worker->stop();
        input_.publish(i, WiimoteState{}, InputClock::now(), true);
    }

    {
        std::lock_guard lock(mutex_);
        // Attach found devices: first reuse matching remembered slot, then free empty slot.
        for (const auto& dev : found) {
            const auto id = lower(dev.path);
            int target = -1;
            for (int i = 0; i < MaxWiimoteSlots; ++i) {
                if (slots_[size_t(i)].identity == id) { target = i; break; }
            }
            if (target < 0) {
                for (int i = 0; i < MaxWiimoteSlots; ++i) {
                    if (slots_[size_t(i)].identity.empty()) { target = i; break; }
                }
            }
            if (target < 0) {
                for (int i = 0; i < MaxWiimoteSlots; ++i) {
                    if (!slots_[size_t(i)].worker && !presentIds.count(slots_[size_t(i)].identity)) { target = i; break; }
                }
            }
            if (target < 0) continue;
            auto& entry = slots_[size_t(target)];
            if (entry.worker && entry.worker->alive()) continue;
            entry.identity = id;
            entry.path = dev.path;
            entry.vid = dev.vid;
            entry.pid = dev.pid;
            auto w = std::make_shared<SlotWorker>(target, dev.path, dev.vid, dev.pid, input_, disconnects_);
            if (w->alive()) entry.worker = std::move(w);
        }
    }
}

std::shared_ptr<WindowsWiimoteManager::SlotWorker> WindowsWiimoteManager::workerFor(int slot) const {
    if (slot < 0 || slot >= MaxWiimoteSlots) return {};
    std::lock_guard lock(mutex_);
    return slots_[size_t(slot)].worker;
}

std::vector<Device> WindowsWiimoteManager::devices() const {
    std::array<std::shared_ptr<SlotWorker>, MaxWiimoteSlots> workers;
    {
        std::lock_guard lock(mutex_);
        for (int i = 0; i < MaxWiimoteSlots; ++i) workers[size_t(i)] = slots_[size_t(i)].worker;
    }
    std::vector<Device> out;
    for (int i = 0; i < MaxWiimoteSlots; ++i) {
        if (!workers[size_t(i)]) continue;
        auto s = workers[size_t(i)]->snapshot();
        if (!s.connected) continue;
        Device d;
        d.id = "wiimote#" + std::to_string(i + 1);
        d.name = "Wiimote #" + std::to_string(i + 1) + " (Attach(" + std::to_string(i + 1) + "))";
        d.object = d.id;
        d.connected = true;
        d.properties = {"connected", "battery", "uniqueid", "hasnunchuk", "hasmotionplus", "a", "b", "one", "two", "plus", "minus", "home", "up", "down", "left", "right", "accelx", "accely", "accelz", "dot1x", "dot1y", "rumble", "led1"};
        out.push_back(std::move(d));
    }
    return out;
}

void WindowsWiimoteManager::publish(const Properties& desired) {
    struct Desired {
        bool touched = false;
        bool rumble = false;
        bool hasRumble = false;
        bool anyLed = false;
        std::array<bool, 4> ledSet{false, false, false, false};
        std::array<bool, 4> ledVal{false, false, false, false};
    };
    std::array<Desired, MaxWiimoteSlots> perSlot;
    for (const auto& [name, value] : desired) {
        int slot = -1;
        std::string_view member;
        if (!wiimoteSlotMember(name, slot, member)) continue;
        auto& d = perSlot[size_t(slot)];
        d.touched = true;
        if (member == "rumble") { d.hasRumble = true; d.rumble = truth(value); }
        else if (member == "led1") { d.anyLed = true; d.ledSet[0] = true; d.ledVal[0] = truth(value); }
        else if (member == "led2") { d.anyLed = true; d.ledSet[1] = true; d.ledVal[1] = truth(value); }
        else if (member == "led3") { d.anyLed = true; d.ledSet[2] = true; d.ledVal[2] = truth(value); }
        else if (member == "led4") { d.anyLed = true; d.ledSet[3] = true; d.ledVal[3] = truth(value); }
    }
    for (int i = 0; i < MaxWiimoteSlots; ++i) {
        auto worker = workerFor(i);
        if (!worker) continue;
        const auto& d = perSlot[size_t(i)];
        if (!d.touched) {
            worker->releaseRumble();
            continue;
        }
        auto current = worker->snapshot();
        auto leds = current.leds;
        for (int k = 0; k < 4; ++k)
            if (d.ledSet[size_t(k)]) leds[size_t(k)] = d.ledVal[size_t(k)];
        worker->publishOutputs(d.hasRumble ? d.rumble : false, leds, d.anyLed);
    }
}

void WindowsWiimoteManager::releaseAll() {
    for (int i = 0; i < MaxWiimoteSlots; ++i) {
        if (auto worker = workerFor(i)) worker->releaseRumble();
    }
}

uint64_t WindowsWiimoteManager::disconnectCount() const {
    return disconnects_.load();
}

WiimoteServices WindowsWiimoteManager::services() {
    WiimoteServices s;
    s.setIrSensitivity = [this](int slot, int64_t level, Location at) {
        if (auto worker=workerFor(slot)) worker->setIrSensitivity(int(level), at);
    };
    s.forceRestart = [this](int slot, Location at) {
        (void)at;
        pollDevices(true);
        if (auto worker = workerFor(slot)) worker->forceRestart();
    };
    s.readMemory = [this](int slot, bool eeprom, uint32_t address, uint8_t* data, size_t count, Location at) -> size_t {
        auto worker = workerFor(slot);
        return worker?worker->readMemory(eeprom, address, data, count, at):0;
    };
    s.writeMemory = [this](int slot, bool eeprom, uint32_t address, const uint8_t* data, size_t count, Location at) -> size_t {
        auto worker = workerFor(slot);
        return worker?worker->writeMemory(eeprom, address, data, count, at):0;
    };
    return s;
}

} // namespace pie
