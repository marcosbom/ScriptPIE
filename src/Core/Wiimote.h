#pragma once
#include "Core/Script.h"
#include "Core/Temporal.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pie {

constexpr int MaxWiimoteSlots = 4;
constexpr uint16_t WiimoteVendorId = 0x057E;
constexpr uint16_t WiimoteProductOld = 0x0306;
constexpr uint16_t WiimoteProductTR = 0x0330;
constexpr size_t WiimoteReportLength = 22;
constexpr uint32_t WiimoteEepromMaxAddress = 0x16FF;
constexpr uint32_t WiimoteRegisterMaxAddress = 0xFFFFFF;

struct WiimoteBinding { int slot = 0; }; // 0 = detached, otherwise the stable physical slot (1..4).

struct WiimoteState {
    bool connected = false;
    bool hasNunchuk = false;
    bool hasMotionPlus = false;
    int64_t battery = 0;
    int64_t status = 0;
    int64_t lastError = 0;
    int64_t uniqueId = 0;
    int64_t vid = 0;
    int64_t pid = 0;
    std::string path;

    bool a = false, b = false, one = false, two = false;
    bool plus = false, minus = false, home = false;
    bool up = false, down = false, left = false, right = false;

    int64_t accelX = 0, accelY = 0, accelZ = 0; // 10-bit raw (0..1023)

    std::array<bool, 4> dotVis{false, false, false, false};
    std::array<int64_t, 4> dotX{1023, 1023, 1023, 1023};
    std::array<int64_t, 4> dotY{1023, 1023, 1023, 1023};

    int64_t nunchukJoyX = 0, nunchukJoyY = 0;
    int64_t nunchukAccelX = 0, nunchukAccelY = 0, nunchukAccelZ = 0;
    bool nunchukC = false, nunchukZ = false;

    int64_t mpYaw = 0, mpRoll = 0, mpPitch = 0;
    bool mpYawSlow = false, mpRollSlow = false, mpPitchSlow = false;

    bool rumble = false;
    std::array<bool, 4> leds{false, false, false, false};
};

// Pure-C++ Wii Remote protocol state machine (Report Mode 0x37, IR, Nunchuk, MotionPlus passthrough, UniqueId).
class WiimoteProtocol {
public:
    using Clock = std::chrono::steady_clock;
    using Report = std::array<uint8_t, WiimoteReportLength>;

    enum class Stage {
        Idle,
        WaitStatus,
        InitIr1,
        InitIr2,
        InitIr3,
        InitIr4,
        InitIr5,
        InitIr6,
        InitIr7,
        WaitIrStatus,
        ProbeMpActive,
        ProbeMpInactive,
        ActivateMp1,
        ActivateMp2,
        InitNunchuk1,
        InitNunchuk2,
        ReadUniqueId,
        SetMode37,
        Running
    };

    explicit WiimoteProtocol(int slot = 0);

    void reset(bool keepIdentity = false);
    void setIdentity(std::string path, int64_t vid, int64_t pid);
    void requestRestart(Clock::time_point now);
    void setIrSensitivity(int level);
    int irSensitivity() const { return irSensitivity_; }

    // Set desired outputs; returns an output report if an immediate report should be sent.
    std::vector<Report> setOutputs(bool rumble, const std::array<bool, 4>& leds, bool applyLeds);
    bool setRumble(bool enable, Report& out);
    bool setLeds(const std::array<bool, 4>& leds, Report& out);

    // Feed an incoming 22-byte HID input report. Returns any outgoing reports generated immediately.
    std::vector<Report> onReport(const uint8_t* data, size_t len, Clock::time_point now);

    // Periodic maintenance (step timers, keep-alive, watchdog). Returns any outgoing reports to transmit.
    std::vector<Report> tick(Clock::time_point now);

    // Build a 22-byte output report preserving the current rumble bit.
    Report makeStatusRequest() const;
    Report makeMode37Report() const;
    Report makeReadMemoryReport(bool eeprom, uint32_t address, uint16_t size) const;
    Report makeWriteMemoryReport(bool eeprom, uint32_t address, const uint8_t* data, uint8_t size) const;
    std::vector<Report> makeIrSensitivityReports(int level) const;

    const WiimoteState& state() const { return state_; }
    Stage stage() const { return stage_; }

    static uint16_t calcCrc16(const uint8_t* data, size_t length);
    static void irSensitivityBlocks(int level, std::array<uint8_t, 9>& block1, std::array<uint8_t, 2>& block2);
    static Report makeReport(uint8_t id, const uint8_t* payload, size_t len, bool rumble);

private:
    int slot_ = 0;
    Stage stage_ = Stage::Idle;
    WiimoteState state_;
    int irSensitivity_ = 7;
    bool ledsApplied_ = false;
    bool motionPlusChecked_ = false;
    bool nunchukInitialized_ = false;
    bool watchdogProbed_ = false;
    uint8_t lastReportId_ = 0;
    Clock::time_point lastRx_{};
    Clock::time_point lastStep_{};
    Clock::time_point lastProbe_{};
    Clock::time_point lastModeReq_{};

    void clearInputs();
    void clearNunchuk();
    void clearMotionPlus();
    void parseCoreButtons(const uint8_t* buf);
    void parseAccel(const uint8_t* buf);
    void parseIrBasic(const uint8_t* buf);
    void parseExtension(const uint8_t* buf);
    void advance(Clock::time_point now, std::vector<Report>& out);
};

bool isWiimoteHardware(uint16_t vid, uint16_t pid);
void installWiimote(Program& program);
bool isWiimoteButton(std::string_view member);
bool wiimoteSlotMember(std::string_view name, int& slot, std::string_view& member);
void wiimoteFillProperties(int slot, const WiimoteState& state, Properties& out);
void wiimoteRecordButtons(int slot, const WiimoteState& state, InputAccumulator& buttons, InputClock::time_point at, bool baseline);

} // namespace pie
