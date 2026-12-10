#pragma once
#include <cstdint>

#ifdef _WIN32
#  ifdef PIE_RUNTIME_EXPORTS
#    define PIE_RT_API __declspec(dllexport)
#  else
#    define PIE_RT_API __declspec(dllimport)
#  endif
#else
#  define PIE_RT_API
#endif

extern "C" {

typedef struct PieRuntimeHost PieRuntimeHost;

typedef void (*PieRuntimeLogFn)(void* userData, const char* utf8Message);
typedef void (*PieRuntimeStateFn)(void* userData, int state, const char* utf8Detail);
// state values: 0 = Stopped, 1 = Running, 2 = Paused, 3 = Error

typedef struct PieRuntimeStatus {
    int state;
    int targetFps;
    double measuredFps;
    uint64_t cycles;
    char lastError[512];
} PieRuntimeStatus;

PIE_RT_API PieRuntimeHost* pie_runtime_create(
    void* emergencyStopHwnd,
    PieRuntimeLogFn logFn,
    PieRuntimeStateFn stateFn,
    void* userData);

PIE_RT_API int pie_runtime_start(
    PieRuntimeHost* host,
    const char* spiePathUtf8,
    const char* localPathUtf8,
    char* errorOut,
    int errorOutCapacity);

PIE_RT_API void pie_runtime_set_paused(PieRuntimeHost* host, int paused);
PIE_RT_API int  pie_runtime_is_paused(PieRuntimeHost* host);
PIE_RT_API int  pie_runtime_is_running(PieRuntimeHost* host);
PIE_RT_API void pie_runtime_get_status(PieRuntimeHost* host, PieRuntimeStatus* outStatus);
PIE_RT_API void pie_runtime_poll_devices(PieRuntimeHost* host);
PIE_RT_API void pie_runtime_stop(PieRuntimeHost* host);
PIE_RT_API void pie_runtime_destroy(PieRuntimeHost* host);

// Headless synchronous execution for automated tests: runs up to maxCycles and stops cleanly.
// Returns 1 on success, 0 on compile/runtime error.
PIE_RT_API int pie_runtime_run_cycles_sync(
    const char* spiePathUtf8,
    const char* localPathUtf8,
    int maxCycles,
    PieRuntimeLogFn logFn,
    void* userData,
    char* errorOut,
    int errorOutCapacity);

} // extern "C"
