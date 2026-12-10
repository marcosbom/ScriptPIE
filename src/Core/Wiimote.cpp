#include "Core/Wiimote.h"
#include "Core/BinaryStorage.h"
#include "Core/StringEncoding.h"
#include "Core/ValueOps.h"
#include <algorithm>
#include <cstring>

namespace pie {

namespace {
constexpr auto StepDelay = std::chrono::milliseconds(60);
constexpr auto StepRetryTimeout = std::chrono::milliseconds(400);
constexpr auto IdleProbeInterval = std::chrono::milliseconds(600);
constexpr auto WatchdogKeepAlive = std::chrono::milliseconds(1000);
constexpr auto WatchdogDisconnect = std::chrono::milliseconds(2200);
constexpr auto ModeRetryInterval = std::chrono::milliseconds(120);

uint8_t ledMask(const std::array<bool, 4>& leds) {
    uint8_t mask = 0;
    for (int i = 0; i < 4; ++i)
        if (leds[size_t(i)]) mask |= uint8_t(0x10 << i);
    return mask;
}
std::string slotPrefix(int slot) {
    return "wiimote#" + std::to_string(slot + 1) + ".";
}
constexpr std::pair<const char*,bool WiimoteState::*> Buttons[]{
    {"a",&WiimoteState::a},{"b",&WiimoteState::b},{"one",&WiimoteState::one},{"two",&WiimoteState::two},
    {"plus",&WiimoteState::plus},{"minus",&WiimoteState::minus},{"home",&WiimoteState::home},
    {"up",&WiimoteState::up},{"down",&WiimoteState::down},{"left",&WiimoteState::left},{"right",&WiimoteState::right},
    {"nunchuk.c",&WiimoteState::nunchukC},{"nunchuk.z",&WiimoteState::nunchukZ}
};
constexpr size_t PrefixLength = sizeof("wiimote#1.") - 1;
const Properties& neutralProperties() {
    static const auto values = [] {
        Properties properties;
        wiimoteFillProperties(0,WiimoteState{},properties);
        return properties;
    }();
    return values;
}
bool isOutput(std::string_view member) {
    return member=="rumble"||member=="led1"||member=="led2"||member=="led3"||member=="led4";
}
} // namespace

bool isWiimoteHardware(uint16_t vid, uint16_t pid) {
    return vid == WiimoteVendorId && (pid == WiimoteProductOld || pid == WiimoteProductTR);
}

bool wiimoteSlotMember(std::string_view name, int& slot, std::string_view& member) {
    if(name.size()<=PrefixLength||name.rfind("wiimote#",0)!=0||name[9]!='.'||
       name[8]<'1'||name[8]>='1'+MaxWiimoteSlots)return false;
    slot=name[8]-'1';
    member=name.substr(PrefixLength);
    return true;
}

bool isWiimoteButton(std::string_view member) {
    return std::any_of(std::begin(Buttons),std::end(Buttons),[&](const auto& button){return member==button.first;});
}

void wiimoteFillProperties(int slot, const WiimoteState& s, Properties& out) {
    const std::string p = slotPrefix(slot);
    out[p + "connected"] = s.connected;
    out[p + "hasnunchuk"] = s.hasNunchuk;
    out[p + "hasmotionplus"] = s.hasMotionPlus;
    out[p + "battery"] = s.battery;
    out[p + "status"] = s.status;
    out[p + "lasterror"] = s.lastError;
    out[p + "uniqueid"] = s.uniqueId;
    out[p + "vid"] = s.vid;
    out[p + "pid"] = s.pid;
    out[p + "path"] = StringValue(s.path);

    for(const auto& [name,button]:Buttons)out[p+name]=s.*button;

    out[p + "accelx"] = s.accelX;
    out[p + "accely"] = s.accelY;
    out[p + "accelz"] = s.accelZ;

    for (int i = 0; i < 4; ++i) {
        const auto d = p + "dot" + std::to_string(i + 1);
        out[d + "vis"] = s.dotVis[size_t(i)];
        out[d + "x"] = s.dotX[size_t(i)];
        out[d + "y"] = s.dotY[size_t(i)];
    }

    out[p + "nunchuk.joyx"] = s.nunchukJoyX;
    out[p + "nunchuk.joyy"] = s.nunchukJoyY;
    out[p + "nunchuk.accelx"] = s.nunchukAccelX;
    out[p + "nunchuk.accely"] = s.nunchukAccelY;
    out[p + "nunchuk.accelz"] = s.nunchukAccelZ;

    out[p + "motionplus.yaw"] = s.mpYaw;
    out[p + "motionplus.roll"] = s.mpRoll;
    out[p + "motionplus.pitch"] = s.mpPitch;
    out[p + "motionplus.yawslow"] = s.mpYawSlow;
    out[p + "motionplus.rollslow"] = s.mpRollSlow;
    out[p + "motionplus.pitchslow"] = s.mpPitchSlow;

    out[p + "rumble"] = s.rumble;
    out[p + "led1"] = s.leds[0];
    out[p + "led2"] = s.leds[1];
    out[p + "led3"] = s.leds[2];
    out[p + "led4"] = s.leds[3];
}

void wiimoteRecordButtons(int slot, const WiimoteState& s, InputAccumulator& buttons, InputClock::time_point at, bool baseline) {
    const auto prefix=slotPrefix(slot);
    for(const auto& [name,button]:Buttons){
        if(baseline)buttons.baseline(prefix+name,s.*button,at);
        else buttons.update(prefix+name,s.*button,at);
    }
}

uint16_t WiimoteProtocol::calcCrc16(const uint8_t* data, size_t length) {
    uint16_t crc = 0xFFFF;
    constexpr uint16_t poly = 0x1021;
    for (size_t i = 0; i < length; ++i) {
        crc ^= uint16_t(data[i]) << 8;
        for (int j = 0; j < 8; ++j) {
            if (crc & 0x8000) crc = uint16_t((crc << 1) ^ poly);
            else crc = uint16_t(crc << 1);
        }
    }
    if (crc < 0x1000) crc |= 0x7000;
    return crc;
}

void WiimoteProtocol::irSensitivityBlocks(int level, std::array<uint8_t, 9>& b1, std::array<uint8_t, 2>& b2) {
    switch (level) {
    case 1:
        b1 = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0x64, 0x00, 0xFE};
        b2 = {0xFD, 0x05};
        break;
    case 2:
        b1 = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0x96, 0x00, 0xB4};
        b2 = {0xB3, 0x04};
        break;
    case 3:
        b1 = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xAA, 0x00, 0x64};
        b2 = {0x63, 0x03};
        break;
    case 4:
        b1 = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xC8, 0x00, 0x36};
        b2 = {0x35, 0x03};
        break;
    case 5:
        b1 = {0x07, 0x00, 0x00, 0x71, 0x01, 0x00, 0x72, 0x00, 0x20};
        b2 = {0x1F, 0x03};
        break;
    case 6:
        b1 = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0x90, 0x00, 0x41};
        b2 = {0x40, 0x00};
        break;
    default: // Level 7 (max sensitivity / Mayflash_Wii3 default)
        b1 = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x90, 0x00, 0x41};
        b2 = {0x40, 0x00};
        break;
    }
}

WiimoteProtocol::Report WiimoteProtocol::makeReport(uint8_t id, const uint8_t* payload, size_t len, bool rumble) {
    Report out{};
    out[0] = id;
    if (payload && len > 0) {
        const size_t copy = std::min(len, WiimoteReportLength - 1);
        std::memcpy(out.data() + 1, payload, copy);
    }
    if (rumble) out[1] |= 0x01;
    else out[1] &= uint8_t(~0x01);
    return out;
}

WiimoteProtocol::WiimoteProtocol(int slot) : slot_(slot) {
    reset(false);
}

void WiimoteProtocol::clearNunchuk() {
    state_.hasNunchuk = false;
    state_.nunchukJoyX = 0;
    state_.nunchukJoyY = 0;
    state_.nunchukAccelX = 0;
    state_.nunchukAccelY = 0;
    state_.nunchukAccelZ = 0;
    state_.nunchukC = false;
    state_.nunchukZ = false;
}

void WiimoteProtocol::clearMotionPlus() {
    state_.hasMotionPlus = false;
    state_.mpYaw = 0;
    state_.mpRoll = 0;
    state_.mpPitch = 0;
    state_.mpYawSlow = false;
    state_.mpRollSlow = false;
    state_.mpPitchSlow = false;
}

void WiimoteProtocol::clearInputs() {
    state_.connected = false;
    state_.battery = 0;
    state_.status = 0;
    state_.lastError = 0;
    state_.uniqueId = 0;
    state_.a = state_.b = state_.one = state_.two = false;
    state_.plus = state_.minus = state_.home = false;
    state_.up = state_.down = state_.left = state_.right = false;
    state_.accelX = state_.accelY = state_.accelZ = 0;
    state_.dotVis = {false, false, false, false};
    state_.dotX = {1023, 1023, 1023, 1023};
    state_.dotY = {1023, 1023, 1023, 1023};
    clearNunchuk();
    clearMotionPlus();
}

void WiimoteProtocol::reset(bool keepIdentity) {
    const auto path = state_.path;
    const auto vid = state_.vid;
    const auto pid = state_.pid;
    state_ = {};
    if (keepIdentity) {
        state_.path = path;
        state_.vid = vid;
        state_.pid = pid;
    }
    stage_ = Stage::Idle;
    ledsApplied_ = false;
    motionPlusChecked_ = false;
    nunchukInitialized_ = false;
    watchdogProbed_ = false;
    lastReportId_ = 0;
    lastRx_ = {};
    lastStep_ = {};
    lastProbe_ = {};
    lastModeReq_ = {};
}

void WiimoteProtocol::setIdentity(std::string path, int64_t vid, int64_t pid) {
    state_.path = std::move(path);
    state_.vid = vid;
    state_.pid = pid;
}

void WiimoteProtocol::requestRestart(Clock::time_point now) {
    const bool rumble = state_.rumble;
    const auto leds = state_.leds;
    clearInputs();
    state_.rumble = rumble;
    state_.leds = leds;
    ledsApplied_ = false;
    motionPlusChecked_ = false;
    nunchukInitialized_ = false;
    watchdogProbed_ = false;
    lastReportId_ = 0;
    stage_ = Stage::WaitStatus;
    lastStep_ = now - StepRetryTimeout;
    lastProbe_ = now - IdleProbeInterval;
}

void WiimoteProtocol::setIrSensitivity(int level) {
    irSensitivity_ = std::clamp(level, 1, 7);
}

WiimoteProtocol::Report WiimoteProtocol::makeStatusRequest() const {
    const uint8_t payload[1] = {0x00};
    return makeReport(0x15, payload, 1, state_.rumble);
}

WiimoteProtocol::Report WiimoteProtocol::makeMode37Report() const {
    const uint8_t payload[2] = {0x00, 0x37};
    return makeReport(0x12, payload, 2, state_.rumble);
}

WiimoteProtocol::Report WiimoteProtocol::makeReadMemoryReport(bool eeprom, uint32_t address, uint16_t size) const {
    uint8_t payload[6];
    payload[0] = eeprom ? 0x00 : 0x04;
    payload[1] = uint8_t((address >> 16) & 0xFF);
    payload[2] = uint8_t((address >> 8) & 0xFF);
    payload[3] = uint8_t(address & 0xFF);
    payload[4] = uint8_t((size >> 8) & 0xFF);
    payload[5] = uint8_t(size & 0xFF);
    return makeReport(0x17, payload, 6, state_.rumble);
}

WiimoteProtocol::Report WiimoteProtocol::makeWriteMemoryReport(bool eeprom, uint32_t address, const uint8_t* data, uint8_t size) const {
    uint8_t payload[21]{};
    payload[0] = eeprom ? 0x00 : 0x04;
    payload[1] = uint8_t((address >> 16) & 0xFF);
    payload[2] = uint8_t((address >> 8) & 0xFF);
    payload[3] = uint8_t(address & 0xFF);
    const uint8_t count = std::min<uint8_t>(size, 16);
    payload[4] = count;
    if (data && count > 0) std::memcpy(payload + 5, data, count);
    return makeReport(0x16, payload, 21, state_.rumble);
}

std::vector<WiimoteProtocol::Report> WiimoteProtocol::makeIrSensitivityReports(int level) const {
    std::array<uint8_t, 9> b1{};
    std::array<uint8_t, 2> b2{};
    irSensitivityBlocks(level, b1, b2);
    return {
        makeWriteMemoryReport(false, 0xB00000, b1.data(), uint8_t(b1.size())),
        makeWriteMemoryReport(false, 0xB0001A, b2.data(), uint8_t(b2.size()))
    };
}

bool WiimoteProtocol::setRumble(bool enable, Report& out) {
    if (state_.rumble == enable) return false;
    state_.rumble = enable;
    if (!state_.connected) return false;
    const uint8_t payload[1] = {0x00};
    out = makeReport(0x10, payload, 1, state_.rumble);
    return true;
}

bool WiimoteProtocol::setLeds(const std::array<bool, 4>& leds, Report& out) {
    if (state_.leds == leds && ledsApplied_) return false;
    state_.leds = leds;
    if (!state_.connected) return false;
    ledsApplied_ = true;
    const uint8_t payload[1] = {ledMask(leds)};
    out = makeReport(0x11, payload, 1, state_.rumble);
    return true;
}

std::vector<WiimoteProtocol::Report> WiimoteProtocol::setOutputs(bool rumble, const std::array<bool, 4>& leds, bool applyLeds) {
    std::vector<Report> out;
    if (applyLeds && (state_.leds != leds || !ledsApplied_)) {
        state_.rumble = rumble;
        state_.leds = leds;
        if (state_.connected) {
            ledsApplied_ = true;
            const uint8_t payload[1] = {ledMask(leds)};
            out.push_back(makeReport(0x11, payload, 1, state_.rumble));
        }
        return out;
    }
    Report r{};
    if (setRumble(rumble, r)) out.push_back(r);
    return out;
}

void WiimoteProtocol::parseCoreButtons(const uint8_t* buf) {
    const uint8_t b1 = buf[1] & 0x1F;
    const uint8_t b2 = buf[2] & 0x9F;
    state_.left  = (b1 & 0x01) != 0;
    state_.right = (b1 & 0x02) != 0;
    state_.down  = (b1 & 0x04) != 0;
    state_.up    = (b1 & 0x08) != 0;
    state_.plus  = (b1 & 0x10) != 0;

    state_.two   = (b2 & 0x01) != 0;
    state_.one   = (b2 & 0x02) != 0;
    state_.b     = (b2 & 0x04) != 0;
    state_.a     = (b2 & 0x08) != 0;
    state_.minus = (b2 & 0x10) != 0;
    state_.home  = (b2 & 0x80) != 0;
}

void WiimoteProtocol::parseAccel(const uint8_t* buf) {
    // 10-bit raw accelerometer (0..1023); shifting >> 2 recovers buf[3..5].
    state_.accelX = (int64_t(buf[3]) << 2) | ((buf[1] >> 5) & 0x03);
    state_.accelY = (int64_t(buf[4]) << 2) | ((buf[2] >> 4) & 0x02);
    state_.accelZ = (int64_t(buf[5]) << 2) | ((buf[2] >> 5) & 0x02);
}

void WiimoteProtocol::parseIrBasic(const uint8_t* buf) {
    state_.dotX[0] = int64_t(buf[6])  | ((int64_t(buf[8]  & 0x30)) << 4);
    state_.dotY[0] = int64_t(buf[7])  | ((int64_t(buf[8]  & 0xC0)) << 2);
    state_.dotX[1] = int64_t(buf[9])  | ((int64_t(buf[8]  & 0x03)) << 8);
    state_.dotY[1] = int64_t(buf[10]) | ((int64_t(buf[8]  & 0x0C)) << 6);
    state_.dotX[2] = int64_t(buf[11]) | ((int64_t(buf[13] & 0x30)) << 4);
    state_.dotY[2] = int64_t(buf[12]) | ((int64_t(buf[13] & 0xC0)) << 2);
    state_.dotX[3] = int64_t(buf[14]) | ((int64_t(buf[13] & 0x03)) << 8);
    state_.dotY[3] = int64_t(buf[15]) | ((int64_t(buf[13] & 0x0C)) << 6);
    for (size_t i = 0; i < 4; ++i)
        state_.dotVis[i] = state_.dotX[i] < 1023 && state_.dotY[i] < 768;
}

void WiimoteProtocol::parseExtension(const uint8_t* buf) {
    if (state_.hasMotionPlus) {
        const bool extConnected = (buf[20] & 0x01) != 0;
        if (!extConnected) {
            clearNunchuk();
        }
        if ((buf[21] & 0x02) == 0x00) {
            // Interleaved Nunchuk passthrough packet
            if (extConnected) {
                state_.hasNunchuk = true;
                state_.nunchukJoyX = buf[16];
                state_.nunchukJoyY = buf[17];
                state_.nunchukAccelX = (int64_t(buf[18]) << 2) | ((buf[21] >> 3) & 0x02);
                state_.nunchukAccelY = (int64_t(buf[19]) << 2) | ((buf[21] >> 4) & 0x02);
                state_.nunchukAccelZ = (int64_t(buf[20] & 0xFE) << 2) | ((buf[21] >> 5) & 0x06);
                state_.nunchukZ = (buf[21] & 0x04) == 0;
                state_.nunchukC = (buf[21] & 0x08) == 0;
            }
        } else {
            // MotionPlus gyro packet
            if (extConnected) {
                state_.hasNunchuk = true;
            }
            state_.mpYaw   = int64_t(buf[16]) | ((int64_t(buf[19] & 0xFC)) << 6);
            state_.mpRoll  = int64_t(buf[17]) | ((int64_t(buf[20] & 0xFC)) << 6);
            state_.mpPitch = int64_t(buf[18]) | ((int64_t(buf[21] & 0xFC)) << 6);
            state_.mpYawSlow   = (buf[19] & 0x02) != 0;
            state_.mpPitchSlow = (buf[19] & 0x01) != 0;
            state_.mpRollSlow  = (buf[20] & 0x02) != 0;
        }
    } else if (state_.hasNunchuk) {
        state_.nunchukJoyX = buf[16];
        state_.nunchukJoyY = buf[17];
        state_.nunchukAccelX = (int64_t(buf[18]) << 2) | ((buf[21] >> 2) & 0x03);
        state_.nunchukAccelY = (int64_t(buf[19]) << 2) | ((buf[21] >> 4) & 0x03);
        state_.nunchukAccelZ = (int64_t(buf[20]) << 2) | ((buf[21] >> 6) & 0x03);
        state_.nunchukZ = (buf[21] & 0x01) == 0;
        state_.nunchukC = (buf[21] & 0x02) == 0;
    }
}

void WiimoteProtocol::advance(Clock::time_point now, std::vector<Report>& out) {
    auto emitStep = [&](const Report& r, Stage next) {
        out.push_back(r);
        stage_ = next;
        lastStep_ = now;
    };
    switch (stage_) {
    case Stage::Idle:
        if (lastProbe_ == Clock::time_point{} || now - lastProbe_ >= IdleProbeInterval) {
            lastProbe_ = now;
            out.push_back(makeStatusRequest());
        }
        break;
    case Stage::WaitStatus:
        if (lastStep_ == Clock::time_point{} || now - lastStep_ >= StepRetryTimeout) {
            lastStep_ = now;
            out.push_back(makeStatusRequest());
        }
        break;
    case Stage::InitIr1:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t p[1] = {0x04};
            emitStep(makeReport(0x13, p, 1, state_.rumble), Stage::InitIr2);
        }
        break;
    case Stage::InitIr2:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t p[1] = {0x04};
            emitStep(makeReport(0x1A, p, 1, state_.rumble), Stage::InitIr3);
        }
        break;
    case Stage::InitIr3:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t v = 0x08;
            emitStep(makeWriteMemoryReport(false, 0xB00030, &v, 1), Stage::InitIr4);
        }
        break;
    case Stage::InitIr4:
        if (now - lastStep_ >= StepDelay) {
            std::array<uint8_t, 9> b1{};
            std::array<uint8_t, 2> b2{};
            irSensitivityBlocks(irSensitivity_, b1, b2);
            emitStep(makeWriteMemoryReport(false, 0xB00000, b1.data(), 9), Stage::InitIr5);
        }
        break;
    case Stage::InitIr5:
        if (now - lastStep_ >= StepDelay) {
            std::array<uint8_t, 9> b1{};
            std::array<uint8_t, 2> b2{};
            irSensitivityBlocks(irSensitivity_, b1, b2);
            emitStep(makeWriteMemoryReport(false, 0xB0001A, b2.data(), 2), Stage::InitIr6);
        }
        break;
    case Stage::InitIr6:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t mode = 0x01; // Basic 10-byte IR mode (4 dots)
            emitStep(makeWriteMemoryReport(false, 0xB00033, &mode, 1), Stage::InitIr7);
        }
        break;
    case Stage::InitIr7:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t v = 0x08;
            emitStep(makeWriteMemoryReport(false, 0xB00030, &v, 1), Stage::WaitIrStatus);
        }
        break;
    case Stage::WaitIrStatus:
        if (now - lastStep_ >= StepDelay) {
            out.push_back(makeStatusRequest());
            lastStep_ = now;
            // After sending status check, move to MotionPlus probe once status updates or retry on timeout.
            if (state_.status & 0x08) {
                stage_ = Stage::ProbeMpActive;
            }
        }
        break;
    case Stage::ProbeMpActive:
        if (now - lastStep_ >= StepDelay) {
            lastStep_ = now;
            out.push_back(makeReadMemoryReport(false, 0xA400FA, 6));
        }
        break;
    case Stage::ProbeMpInactive:
        if (now - lastStep_ >= StepDelay) {
            lastStep_ = now;
            out.push_back(makeReadMemoryReport(false, 0xA600FA, 6));
        }
        break;
    case Stage::ActivateMp1:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t v = 0x55;
            emitStep(makeWriteMemoryReport(false, 0xA600F0, &v, 1), Stage::ActivateMp2);
        }
        break;
    case Stage::ActivateMp2:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t mode = 0x05; // MotionPlus Nunchuk passthrough
            emitStep(makeWriteMemoryReport(false, 0xA600FE, &mode, 1), Stage::ReadUniqueId);
            state_.hasMotionPlus = true;
            motionPlusChecked_ = true;
        }
        break;
    case Stage::InitNunchuk1:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t v = 0x55;
            emitStep(makeWriteMemoryReport(false, 0xA400F0, &v, 1), Stage::InitNunchuk2);
        }
        break;
    case Stage::InitNunchuk2:
        if (now - lastStep_ >= StepDelay) {
            const uint8_t v = 0x00;
            nunchukInitialized_ = true;
            state_.hasNunchuk = true;
            const Stage next = state_.uniqueId == 0 ? Stage::ReadUniqueId : Stage::SetMode37;
            emitStep(makeWriteMemoryReport(false, 0xA400FB, &v, 1), next);
        }
        break;
    case Stage::ReadUniqueId:
        if (now - lastStep_ >= StepDelay) {
            lastStep_ = now;
            out.push_back(makeReadMemoryReport(true, 0x16E0, 16));
        }
        break;
    case Stage::SetMode37:
        if (now - lastStep_ >= StepDelay) {
            out.push_back(makeMode37Report());
            stage_ = Stage::Running;
            state_.connected = true;
            lastStep_ = now;
            lastModeReq_ = now;
            if (!ledsApplied_) {
                state_.leds = {slot_ == 0, slot_ == 1, slot_ == 2, slot_ == 3};
                ledsApplied_ = true;
                const uint8_t payload[1] = {ledMask(state_.leds)};
                out.push_back(makeReport(0x11, payload, 1, state_.rumble));
            }
        }
        break;
    case Stage::Running:
        if (lastReportId_ != 0x37 && (lastModeReq_ == Clock::time_point{} || now - lastModeReq_ >= ModeRetryInterval)) {
            lastModeReq_ = now;
            out.push_back(makeMode37Report());
        }
        break;
    }
}

std::vector<WiimoteProtocol::Report> WiimoteProtocol::onReport(const uint8_t* data, size_t len, Clock::time_point now) {
    std::vector<Report> out;
    if (!data || len < 3) return out;

    const uint8_t id = data[0];
    // On DolphinBar, idle slots never send valid reports; any report >= 0x20 proves a live Wiimote.
    if (id < 0x20) return out;

    lastRx_ = now;
    watchdogProbed_ = false;
    lastReportId_ = id;
    parseCoreButtons(data);

    if (id == 0x20 && len >= 7) {
        const uint8_t prevStatus = uint8_t(state_.status);
        state_.status = data[3];
        state_.battery = data[6];
        const bool extNow = (data[3] & 0x02) != 0;
        const bool extPrev = (prevStatus & 0x02) != 0;
        if (!extNow && !state_.hasMotionPlus) {
            clearNunchuk();
            nunchukInitialized_ = false;
        }
        if (stage_ == Stage::Idle || stage_ == Stage::WaitStatus) {
            stage_ = (data[3] & 0x08) ? Stage::ProbeMpActive : Stage::InitIr1;
            lastStep_ = now - StepDelay;
            advance(now, out);
            return out;
        }
        if (stage_ == Stage::WaitIrStatus) {
            stage_ = Stage::ProbeMpActive;
            lastStep_ = now - StepDelay;
            advance(now, out);
            return out;
        }
        if (stage_ == Stage::Running) {
            if (extNow && !extPrev && !state_.hasMotionPlus) {
                stage_ = Stage::InitNunchuk1;
                lastStep_ = now - StepDelay;
                advance(now, out);
                return out;
            }
            // After status report 0x20, Wiimote reverts to 0x30 until mode 0x37 is re-sent.
            out.push_back(makeMode37Report());
            lastModeReq_ = now;
        }
        return out;
    }

    if (id == 0x22 && len >= 5) {
        state_.lastError = data[4];
        return out;
    }

    if (id == 0x21 && len >= 22) {
        const uint8_t err = data[3] & 0x0F;
        const uint16_t addrLo = uint16_t((uint16_t(data[4]) << 8) | data[5]);

        if (addrLo == 0x00FA) {
            if (stage_ == Stage::ProbeMpActive) {
                if (err == 0 && (data[3] & 0xF0) == 0x50 && data[8] == 0xA4 && data[9] == 0x20 && data[11] == 0x05) {
                    state_.hasMotionPlus = true;
                    motionPlusChecked_ = true;
                    stage_ = Stage::ReadUniqueId;
                } else {
                    stage_ = Stage::ProbeMpInactive;
                }
                lastStep_ = now - StepDelay;
                advance(now, out);
                return out;
            }
            if (stage_ == Stage::ProbeMpInactive) {
                if (err == 0 && (data[3] & 0xF0) == 0x50 && data[8] == 0xA6 && data[9] == 0x20 && data[11] == 0x05) {
                    stage_ = Stage::ActivateMp1;
                } else {
                    state_.hasMotionPlus = false;
                    motionPlusChecked_ = true;
                    stage_ = ((state_.status & 0x02) && !nunchukInitialized_) ? Stage::InitNunchuk1 : Stage::ReadUniqueId;
                }
                lastStep_ = now - StepDelay;
                advance(now, out);
                return out;
            }
        }

        if (addrLo == 0x16E0 && stage_ == Stage::ReadUniqueId) {
            if (err == 0) {
                state_.uniqueId = calcCrc16(&data[6], 16);
            }
            stage_ = Stage::SetMode37;
            lastStep_ = now - StepDelay;
            advance(now, out);
            return out;
        }
        return out;
    }

    // If a live button/data report arrives while Idle, start handshake immediately!
    if (stage_ == Stage::Idle) {
        stage_ = Stage::WaitStatus;
        lastStep_ = now - StepRetryTimeout;
        advance(now, out);
    }

    if ((id == 0x31 || id == 0x33 || id == 0x35 || id == 0x37) && len >= 6) {
        parseAccel(data);
    }
    if (id == 0x37 && len >= 22) {
        parseIrBasic(data);
        parseExtension(data);
    }

    return out;
}

std::vector<WiimoteProtocol::Report> WiimoteProtocol::tick(Clock::time_point now) {
    std::vector<Report> out;
    if (stage_ == Stage::Running) {
        if (lastRx_ != Clock::time_point{}) {
            const auto silent = now - lastRx_;
            if (silent >= WatchdogDisconnect) {
                clearInputs();
                ledsApplied_ = false;
                motionPlusChecked_ = false;
                nunchukInitialized_ = false;
                watchdogProbed_ = false;
                stage_ = Stage::Idle;
                lastProbe_ = now;
                return out;
            }
            if (silent >= WatchdogKeepAlive && !watchdogProbed_) {
                watchdogProbed_ = true;
                out.push_back(makeStatusRequest());
                return out;
            }
        }
    } else if (stage_ != Stage::Idle && lastRx_ != Clock::time_point{} && now - lastRx_ >= WatchdogDisconnect) {
        // Handshake stalled because controller turned off mid-init.
        clearInputs();
        ledsApplied_ = false;
        motionPlusChecked_ = false;
        nunchukInitialized_ = false;
        stage_ = Stage::Idle;
        lastProbe_ = now;
        return out;
    }
    advance(now, out);
    return out;
}

namespace {
struct WiimoteClass {
    Program& program;
    std::string type;
    ClassInfo& definition;
    WiimoteClass(Program& owner,const std::string& name)
        :program(owner),type(lower(name)),definition(owner.classes[type]){
        definition.name=name;
    }
    std::string method(const std::string& name,std::string result,std::initializer_list<Parameter> parameters={}){
        Routine routine;
        routine.name=type+"."+name;
        routine.shortName=name;
        routine.owner=type;
        routine.wiimote=true;
        routine.function=!result.empty();
        routine.returnType=std::move(result);
        routine.parameters=parameters;
        const auto key=routine.name;
        program.routines.emplace(key,std::move(routine));
        return key;
    }
    void property(const std::string& member,const std::string& valueType,bool writable=false){
        const auto name=member.substr(member.find_last_of('.')+1);
        auto get=method("@get:"+member,valueType);
        std::string let;
        if(writable){
            Parameter value;
            value.name="value";value.type=valueType;value.byRef=false;
            let=method("@let:"+member,"",{value});
        }
        definition.properties.emplace(name,ClassProperty{valueType,std::move(get),std::move(let),{},{}});
    }
};
Parameter integerParameter(const char* name){
    Parameter parameter;
    parameter.name=name;parameter.type="long";parameter.byRef=false;
    return parameter;
}
}

void installWiimote(Program& program){
    WiimoteClass remote(program,"Wiimote"),nunchuk(program,"WiimoteNunchuk"),motionPlus(program,"WiimoteMotionPlus");
    remote.definition.wiimoteDefault=true;
    nunchuk.definition.viewOnly=motionPlus.definition.viewOnly=true;
    for(const auto& [key,value]:neutralProperties()){
        const auto member=key.substr(PrefixLength);
        const char* type=std::holds_alternative<bool>(value)?"boolean":std::holds_alternative<StringValue>(value)?"string":"long";
        auto& object=member.rfind("nunchuk.",0)==0?nunchuk:member.rfind("motionplus.",0)==0?motionPlus:remote;
        object.property(member,type,isOutput(member));
    }
    remote.property("nunchuk","wiimotenunchuk");
    remote.property("motionplus","wiimotemotionplus");
    remote.property("count","long");
    remote.property("attached","boolean");
    remote.property("index","long");
    remote.method("attach","boolean",{integerParameter("slot")});
    remote.method("detach","");
    remote.method("deviceconnected","boolean",{integerParameter("slot")});
    remote.method("setirsensitivity","",{integerParameter("level")});
    remote.method("forcerestart","");
    Parameter buffer;
    buffer.name="buffer";buffer.type="byte";buffer.array=true;
    auto offset=integerParameter("offset");
    offset.optional=true;offset.defaultExpression=std::make_shared<Expr>();offset.defaultExpression->value=int64_t(0);
    for(const auto* name:{"readeeprom","writeeeprom","readregister","writeregister"})
        remote.method(name,"long",{integerParameter("address"),buffer,integerParameter("count"),offset});
}

void Runtime::bindWiimote(ClassObject& object,bool isDefault){
    object.wiimote=std::make_shared<WiimoteBinding>();
    if(isDefault)object.wiimote->slot=1;
    for(const auto& [member,type]:{std::pair{"nunchuk","wiimotenunchuk"},std::pair{"motionplus","wiimotemotionplus"}}){
        auto view=std::make_shared<ClassObject>();
        view->type=type;view->at=object.at;view->initialized=true;view->wiimote=object.wiimote;
        object.fields.emplace(member,std::move(view));
    }
}

Value Runtime::readWiimote(int slot,const std::string& member,Location at)const{
    if(slot>0&&inputs_){
        if(auto found=inputs_->find(slotPrefix(slot-1)+member);found!=inputs_->end()){
            if(auto text=std::get_if<StringValue>(&found->second))return encodeString(*text,program_.stringCode,at);
            return found->second;
        }
    }
    return neutralProperties().at(slotPrefix(0)+member);
}

Value Runtime::wiimoteCall(const Routine& routine,const std::vector<Expression>& arguments,Location at,const ClassInstance& self){
    if(!self||!self->wiimote)throw Error(at,"Instancia Wiimote ausente.",ErrorCode::Uninitialized);
    if(worker_)throw Error(at,"Wiimote pertence ao Loop Principal.");
    tick(at);
    auto& slot=self->wiimote->slot;
    const auto& name=routine.shortName;
    if(name=="attach"||name=="deviceconnected"){
        const auto target=std::get<int64_t>(detail::convert(evaluate(arguments[0]),"long",at));
        if(target<1||target>MaxWiimoteSlots){
            if(name=="deviceconnected")return false;
            throw Error(at,"Slot Wiimote requer valor entre 1 e 4.");
        }
        if(name=="attach")slot=int(target);
        return truth(readWiimote(int(target),"connected",at),at);
    }
    if(name=="detach"){slot=0;return int64_t(0);}
    if(name.rfind("@get:",0)==0){
        const auto member=name.substr(5);
        if(member=="count"){
            int64_t count=0;
            for(int i=1;i<=MaxWiimoteSlots;++i)if(truth(readWiimote(i,"connected",at),at))++count;
            return count;
        }
        if(member=="index")return int64_t(slot);
        if(member=="attached")return slot!=0;
        if(member=="nunchuk"||member=="motionplus")return self->fields.at(member);
        return readWiimote(slot,member,at);
    }
    if(name.rfind("@let:",0)==0){
        const auto value=detail::strictBool(evaluate(arguments[0]),at);
        if(initializing_)throw Error(at,"Vibracao e LEDs do Wiimote devem ser definidos no Loop.");
        if(slot)stageOutput(slotPrefix(slot-1)+name.substr(5),value);
        return int64_t(0);
    }
    return wiimoteTransfer(slot-1,name,arguments,at);
}

Value Runtime::wiimoteTemporalQuery(const ClassInstance& self,const std::string& member,const std::string& function,double duration,Location at)const{
    const auto slot=self->wiimote->slot;
    if(!slot||!truth(readWiimote(slot,"connected",at),at))return temporal_->queryNeutral(function,duration,at);
    return temporal_->queryDynamic(function,slotPrefix(slot-1)+member,duration,at);
}

void Runtime::snapshotWiimoteWatch(Properties& target,const std::string& name,int slot,std::string_view prefix,
                                  std::map<std::string,ButtonObservation>* buttons)const{
    const bool connected=truth(readWiimote(slot,"connected",{}));
    const auto& observations=temporal_->observations();
    for(const auto& [key,value]:neutralProperties()){
        const auto member=key.substr(PrefixLength);
        if(member.rfind(prefix,0)!=0)continue;
        const auto watchName=name+"."+member.substr(prefix.size());
        target[watchName]=readWiimote(slot,member,{});
        if(buttons&&isWiimoteButton(member)){
            auto found=connected?observations.find(slotPrefix(slot-1)+member):observations.end();
            (*buttons)[watchName]=found==observations.end()?ButtonObservation{}:found->second;
        }
    }
    if(!prefix.empty())return;
    target[name+".attached"]=slot!=0;
    target[name+".index"]=int64_t(slot);
    int64_t count=0;
    for(int i=1;i<=MaxWiimoteSlots;++i)if(truth(readWiimote(i,"connected",{})))++count;
    target[name+".count"]=count;
}

Value Runtime::wiimoteTransfer(int slot, const std::string& member, const std::vector<Expression>& arguments, Location at) {
    if (member == "forcerestart") {
        if(slot<0)return int64_t(0);
        if (!program_.wiimoteServices.forceRestart) throw Error(at, "Servico Wiimote nao disponivel.", ErrorCode::Uninitialized);
        streamIo([&] { program_.wiimoteServices.forceRestart(slot, at); }, at);
        return int64_t(0);
    }
    if (member == "setirsensitivity") {
        auto levelVal = evaluate(arguments[0]);
        auto level = std::get_if<int64_t>(&levelVal);
        if (!level) throw Error(arguments[0]->at, "Nivel de sensibilidade IR requer inteiro de 1 a 7.", ErrorCode::TypeMismatch);
        if (*level < 1 || *level > 7) throw Error(arguments[0]->at, "Nivel de sensibilidade IR deve estar entre 1 e 7.", ErrorCode::InvalidArgument);
        if(slot<0)return int64_t(0);
        if (!program_.wiimoteServices.setIrSensitivity) throw Error(at, "Servico Wiimote nao disponivel.", ErrorCode::Uninitialized);
        streamIo([&] { program_.wiimoteServices.setIrSensitivity(slot, *level, at); }, at);
        return int64_t(0);
    }

    const bool isRead = (member == "readeeprom" || member == "readregister");
    const bool isEeprom = (member == "readeeprom" || member == "writeeeprom");

    auto addrVal = evaluate(arguments[0]);
    auto addrPtr = std::get_if<int64_t>(&addrVal);
    if (!addrPtr) throw Error(arguments[0]->at, "Endereco Wiimote requer inteiro.", ErrorCode::TypeMismatch);
    const uint32_t maxAddr = isEeprom ? WiimoteEepromMaxAddress : WiimoteRegisterMaxAddress;
    if (*addrPtr < 0 || uint64_t(*addrPtr) > maxAddr)
        throw Error(arguments[0]->at, isEeprom ? "Endereco EEPROM Wiimote fora da faixa (0x0000..0x16FF)." : "Endereco de registrador Wiimote fora da faixa (0x000000..0xFFFFFF).", ErrorCode::InvalidArgument);

    auto countVal = evaluate(arguments[2]);
    auto countPtr = std::get_if<int64_t>(&countVal);
    if (!countPtr) throw Error(arguments[2]->at, "Quantidade Wiimote requer inteiro.", ErrorCode::TypeMismatch);
    if (*countPtr < 1 || *countPtr > 65535)
        throw Error(arguments[2]->at, "Quantidade Wiimote deve estar entre 1 e 65535 bytes.", ErrorCode::InvalidArgument);
    if (isEeprom && uint64_t(*addrPtr) + uint64_t(*countPtr) - 1 > WiimoteEepromMaxAddress)
        throw Error(arguments[2]->at, "Leitura/escrita excede o limite da EEPROM Wiimote (0x16FF).", ErrorCode::InvalidArgument);

    int64_t offset = 0;
    if (arguments.size() > 3 && arguments[3]) {
        auto offVal = evaluate(arguments[3]);
        auto offPtr = std::get_if<int64_t>(&offVal);
        if (!offPtr) throw Error(arguments[3]->at, "Offset Wiimote requer inteiro.", ErrorCode::TypeMismatch);
        offset = *offPtr;
    }
    if (offset < 0) throw Error(at, "Offset Wiimote nao pode ser negativo.", ErrorCode::Subscript);

    size_t transferred = 0;
    auto runTransfer = [&](uint8_t* ptr, size_t totalBytes) {
        const uint64_t end = uint64_t(offset) + uint64_t(*countPtr);
        if (end < uint64_t(offset) || end > totalBytes)
            throw Error(at, "Buffer Byte insuficiente para a transferencia Wiimote.", ErrorCode::Subscript);
        if(slot<0)return;
        if (isRead) {
            if (!program_.wiimoteServices.readMemory) throw Error(at, "Servico Wiimote nao disponivel.", ErrorCode::Uninitialized);
            std::vector<uint8_t> staging(size_t(*countPtr), 0);
            transferred = streamIo([&] {
                return program_.wiimoteServices.readMemory(slot, isEeprom, uint32_t(*addrPtr), staging.data(), staging.size(), at);
            }, at);
            if (transferred > 0) std::memcpy(ptr + size_t(offset), staging.data(), std::min(transferred, staging.size()));
        } else {
            if (!program_.wiimoteServices.writeMemory) throw Error(at, "Servico Wiimote nao disponivel.", ErrorCode::Uninitialized);
            std::vector<uint8_t> staging(ptr + size_t(offset), ptr + size_t(offset) + size_t(*countPtr));
            transferred = streamIo([&] {
                return program_.wiimoteServices.writeMemory(slot, isEeprom, uint32_t(*addrPtr), staging.data(), staging.size(), at);
            }, at);
        }
    };

    const auto& bufferArg = arguments[1];
    Array buffer = array(bufferArg, bufferArg->at);
    if (!buffer || buffer->type != "byte")
        throw Error(bufferArg->at, "Transferencia Wiimote requer array Byte inteiro.", ErrorCode::TypeMismatch);
    runTransfer(buffer->data(), buffer->size());
    tick(at, true);
    return int64_t(transferred);
}

} // namespace pie
