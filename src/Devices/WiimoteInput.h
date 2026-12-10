#pragma once
#include "Core/Wiimote.h"
#include <mutex>

namespace pie {
// The report and its button history always cross the capture boundary together.
class WiimoteInput {
public:
    void publish(int slot, const WiimoteState& state, InputClock::time_point at, bool baseline) {
        std::lock_guard lock(mutex_);
        states_[size_t(slot)] = state;
        wiimoteRecordButtons(slot, state, buttons_, at, baseline);
    }

    void snapshotInto(Properties& values, ButtonSamples* buttons = nullptr) {
        std::array<WiimoteState, MaxWiimoteSlots> states;
        {
            std::lock_guard lock(mutex_);
            states = states_;
            if (buttons) buttons->merge(buttons_.capture());
        }
        for (int slot = 0; slot < MaxWiimoteSlots; ++slot)
            wiimoteFillProperties(slot, states[size_t(slot)], values);
    }

private:
    std::mutex mutex_;
    std::array<WiimoteState, MaxWiimoteSlots> states_{};
    InputAccumulator buttons_;
};
} // namespace pie
