#pragma once
#include "Script.h"
#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace pie {

constexpr int FfbMinEffectId = 1, FfbMaxEffectId = 255;

struct FfbCaps {
    bool supported = false;
    int axisCount = 0;
    std::bitset<16> effects; // 1..12 indexed by FfbEffectKind
};

struct FfbCondition {
    bool present = false;
    double centerOffset = 0.0;
    double deadBand = 0.0;
    double positiveCoefficient = 0.0;
    double negativeCoefficient = 0.0;
    double positiveSaturation = 1.0;
    double negativeSaturation = 1.0;
    bool operator==(const FfbCondition& o) const {
        return present == o.present && centerOffset == o.centerOffset && deadBand == o.deadBand &&
               positiveCoefficient == o.positiveCoefficient && negativeCoefficient == o.negativeCoefficient &&
               positiveSaturation == o.positiveSaturation && negativeSaturation == o.negativeSaturation;
    }
    bool operator!=(const FfbCondition& o) const { return !(*this == o); }
};

struct FfbEffectSpec {
    int64_t type = 0; // FfbEffectKind
    bool playing = false;
    bool solo = false;
    uint32_t loops = 1; // 0 = infinite, 1..255 = loop count
    uint64_t startRevision = 0;
    int64_t duration = -1; // -1 = infinite, >= 0 ms
    int64_t period = 100;  // ms
    double magnitude = 0.0;
    double direction = 90.0; // degrees (0 = up / -Y, 90 = right / +X)
    double phase = 0.0;      // degrees [0, 360)
    double gain = 1.0;       // 0..1
    double offset = 0.0;     // -1..1
    double startMagnitude = 0.0; // -1..1 (Ramp)
    double endMagnitude = 0.0;   // -1..1 (Ramp)
    double attackLevel = 0.0;    // 0..1
    int64_t attackTime = 0;      // ms
    double fadeLevel = 0.0;      // 0..1
    int64_t fadeTime = 0;        // ms
    std::array<FfbCondition, 2> conditions;
};

struct FfbOutputFrame {
    bool activeSession = false;
    bool enabled = true;
    bool paused = false;
    double gain = 1.0;
    bool autoCenter = false;
    double forceX = 0.0;
    double forceY = 0.0;
    std::map<int, FfbEffectSpec> effects;
    uint64_t resetRevision = 0;
    uint64_t stopAllRevision = 0;
};

struct FfbOutputEntry {
    int instanceId = 0;
    int ffbSlot = 0;
    FfbOutputFrame frame;
};

struct FfbOutputBatch {
    std::map<int, FfbOutputFrame> workingByInstance;
    std::vector<FfbOutputEntry> entries;
    std::set<int> releaseSlots;
};

struct FfbSlotStatus {
    FfbCaps caps;
    bool connected = false;
    bool acquired = false;
    std::string status = "Unavailable";
    std::string lastError;
};

class FfbOutputService {
public:
    virtual ~FfbOutputService() = default;
    virtual FfbSlotStatus status(int slot) = 0;
    virtual bool publish(int slot, const FfbOutputFrame& frame, std::string& error) = 0;
    virtual void setExecutionPaused(bool paused) noexcept = 0;
    virtual void releaseSlot(int slot) noexcept = 0;
    virtual void releaseAll() noexcept = 0;
};

struct FfbRuntimeState {
    std::map<int, FfbSlotStatus> snapshots; // keyed by physical ffbSlot
    std::map<int, FfbOutputFrame> committed; // keyed by JoystickBinding::instanceId
    std::map<int, FfbOutputFrame> working;   // keyed by JoystickBinding::instanceId
    std::map<int, std::weak_ptr<JoystickBinding>> bindings; // keyed by instanceId
    std::map<int, int> activeSlots; // instanceId -> last published ffbSlot
    std::set<int> pendingReleaseSlots; // physical slots detached during cycle
    std::map<int, std::string> lastErrors; // keyed by instanceId
};

void installFfbEnums(Program& program);
void installFfbOutput(Program& program);

} // namespace pie
