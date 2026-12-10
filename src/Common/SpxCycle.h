#ifndef SCRIPTPIE_SPX_CYCLE_H
#define SCRIPTPIE_SPX_CYCLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PIE_SPX_START = 1, PIE_SPX_CAPTURE, PIE_SPX_AFTER_TIMERS, PIE_SPX_PUBLISH, PIE_SPX_ABORT,
    PIE_SPX_PAUSE, PIE_SPX_RESUME, PIE_SPX_CHECKPOINT, PIE_SPX_ACCEPT, PIE_SPX_ROLLBACK, PIE_SPX_STOP
};

enum { PIE_SPX_CYCLE_ABI = 1, PIE_SPX_INITIALIZATION = 1 };

typedef struct PieSpxButton {
    int64_t id;
    int64_t presses;
    int64_t releases;
    uint64_t generation;
    uint64_t held_ns;
    uint32_t down;
    uint32_t has_held_ns;
} PieSpxButton;

typedef struct PieSpxCycleEvent {
    uint32_t size;
    uint32_t abi;
    uint32_t phase;
    uint32_t flags;
    uint64_t cycle;
    uint64_t checkpoint;
    void* host;
    int32_t (*add_button)(void* host, const PieSpxButton* sample);
    int32_t (*cancelled)(void* host);
    /* Optional host services, available during START. Test size before using. */
    void* (*service)(void* host, const char* name);
} PieSpxCycleEvent;

/* START assigns *session; every subsequent call receives that same cookie.
 * Return 0 or a ScriptPIE error code. Never throw across the ABI. */
typedef int32_t (*PieSpxCycleProvider)(int64_t* session, const PieSpxCycleEvent* event);

#ifdef __cplusplus
}
#endif
#endif
