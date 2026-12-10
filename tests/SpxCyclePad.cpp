#include "Common/SpxCycle.h"
#include <array>
#include <cstddef>
#include <map>
#include <memory>

namespace {
using Levels = std::array<int64_t, 3>; // Slot zero is unattached.
struct Session {
    Levels staged{}, prepared{}, physical{};
    std::array<bool, 3> connected{}, down{};
    std::map<uint64_t, Levels> checkpoints;
    size_t objects = 0;
    bool paused = false;
};
Session& session(int64_t key) { return *reinterpret_cast<Session*>(key); }
struct Pad { size_t slot; };
Pad& pad(int64_t key) { return *reinterpret_cast<Pad*>(key); }
}

#define EXPORT extern "C" __declspec(dllexport)
EXPORT int32_t pad_cycle(int64_t* key, const PieSpxCycleEvent* event) noexcept {
    if (event->size != offsetof(PieSpxCycleEvent, service) || event->abi != PIE_SPX_CYCLE_ABI) return 5;
    if (event->phase == PIE_SPX_START) {
        auto state = new (std::nothrow) Session;
        if (!state) return 1003;
        *key = reinterpret_cast<int64_t>(state);
        return 0;
    }
    auto& state = session(*key);
    switch (event->phase) {
    case PIE_SPX_CAPTURE: {
        const auto cycle = event->cycle;
        state.staged = state.physical;
        state.connected = {false, true, cycle != 2};
        state.down = {false, true, cycle != 0 && state.connected[2]};
        for (size_t slot = 1; slot < state.connected.size(); ++slot) {
            if (!state.connected[slot]) continue;
            auto button = PieSpxButton{};
            button.id = int64_t(slot);
            button.down = state.down[slot];
            button.generation = slot == 2 && cycle >= 3 ? 2 : 1;
            if (slot == 2 && cycle == 1) {
                button.presses = 2;
                button.releases = 1;
            }
            if (slot == 1 && cycle != 0) {
                button.has_held_ns = 1;
                button.held_ns = 80000000;
            }
            if (auto error = event->add_button(event->host, &button)) return error;
        }
        return 0;
    }
    case PIE_SPX_CHECKPOINT:
        try { return state.checkpoints.emplace(event->checkpoint, state.staged).second ? 0 : 5; }
        catch (...) { return 1003; }
    case PIE_SPX_ROLLBACK:
    case PIE_SPX_ACCEPT:
        if (auto saved = state.checkpoints.find(event->checkpoint); saved != state.checkpoints.end()) {
            if (event->phase == PIE_SPX_ROLLBACK) state.staged = saved->second;
            state.checkpoints.erase(saved);
            return 0;
        }
        return 5;
    case PIE_SPX_AFTER_TIMERS:
        if (!state.checkpoints.empty()) return 5;
        state.prepared = state.staged;
        for (size_t slot = 1; slot < state.connected.size(); ++slot)
            if (!state.connected[slot]) state.prepared[slot] = 0;
        return 0;
    case PIE_SPX_PUBLISH:
        if (state.paused || event->cancelled(event->host)) return 5;
        state.physical = state.prepared;
        return 0;
    case PIE_SPX_ABORT:
        state.staged = state.prepared = {};
        state.checkpoints.clear();
        return 0;
    case PIE_SPX_PAUSE:
        state.paused = true;
        state.physical = {};
        return 0;
    case PIE_SPX_RESUME:
        state.paused = false;
        return 0;
    case PIE_SPX_STOP: {
        const bool clean = state.objects == 0 && state.checkpoints.empty();
        delete &state;
        return clean ? 0 : 5;
    }
    default:
        return 5;
    }
}
EXPORT int64_t pad_create(int64_t key, int64_t isDefault) {
    auto object = new Pad{isDefault ? 1u : 0u};
    ++session(key).objects;
    return reinterpret_cast<int64_t>(object);
}
EXPORT void pad_destroy(int64_t key, int64_t handle) {
    delete &pad(handle);
    --session(key).objects;
}
EXPORT void pad_attach(int64_t, int64_t handle, int64_t slot) { pad(handle).slot = size_t(slot); }
EXPORT int64_t pad_a_key(int64_t key, int64_t handle) {
    const auto slot = pad(handle).slot;
    return session(key).connected.at(slot) ? int64_t(slot) : 0;
}
EXPORT uint8_t pad_a(int64_t key, int64_t handle) { return session(key).down.at(pad(handle).slot); }
EXPORT int64_t pad_published(int64_t key, int64_t handle) { return session(key).physical.at(pad(handle).slot); }
EXPORT void pad_stage(int64_t key, int64_t handle, int64_t level) {
    session(key).staged.at(pad(handle).slot) = level;
}
