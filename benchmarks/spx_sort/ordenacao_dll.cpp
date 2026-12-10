#include <cstddef>
#include <cstdint>
#include <new>

namespace {
constexpr std::size_t capacity = 16384;
std::int64_t storage[capacity];
const std::int64_t* observed = nullptr;
struct Smooth { bool ready = false; double result = 0; };

// The same max-heap and hole-sifting strategy as src/Core/Sorting.cpp.
void siftDown(std::int64_t* data, std::size_t root, std::size_t count) {
    const auto value = data[root];
    for (std::size_t child = 2 * root + 1; child < count; child = 2 * root + 1) {
        if (child + 1 < count && data[child] < data[child + 1]) ++child;
        const auto candidate = data[child];
        if (!(value < candidate)) break;
        data[root] = candidate;
        root = child;
    }
    data[root] = value;
}
void sortBuffer(std::int64_t* data, std::int64_t count) {
    if (!data || count < 2 || count > static_cast<std::int64_t>(capacity)) return;
    const auto n = static_cast<std::size_t>(count);
    for (std::size_t root = n / 2; root > 0;) siftDown(data, --root, n);
    for (std::size_t end = n - 1; end > 0; --end) {
        const auto maximum = data[0];
        data[0] = data[end];
        data[end] = maximum;
        siftDown(data, 0, end);
    }
}
}

extern "C" __declspec(dllexport) void bench_sort(std::int64_t count) {
    sortBuffer(storage, count);
}

extern "C" __declspec(dllexport) void bench_sort_byref(std::int64_t* data, std::int64_t count) {
    observed = data;
    sortBuffer(data, count);
}

extern "C" __declspec(dllexport) const std::int64_t* bench_observed_buffer() { return observed; }

extern "C" __declspec(dllexport) void bench_put(std::int64_t index, std::int64_t value) {
    if (index >= 0 && index < static_cast<std::int64_t>(capacity)) storage[index] = value;
}

extern "C" __declspec(dllexport) std::int64_t bench_get(std::int64_t index) {
    return index >= 0 && index < static_cast<std::int64_t>(capacity) ? storage[index] : 0;
}

// Only the benchmark harness uses this export, before and after timing the SPX resident case.
extern "C" __declspec(dllexport) std::int64_t* bench_fixture_buffer() { return storage; }

extern "C" __declspec(dllexport) std::int64_t bench_smooth_create() {
    return reinterpret_cast<std::intptr_t>(new (std::nothrow) Smooth);
}
extern "C" __declspec(dllexport) void bench_smooth_destroy(std::int64_t handle) {
    delete reinterpret_cast<Smooth*>(static_cast<std::intptr_t>(handle));
}
extern "C" __declspec(dllexport) double bench_smooth_update(std::int64_t handle, double x) {
    auto* state = reinterpret_cast<Smooth*>(static_cast<std::intptr_t>(handle));
    if (!state) return 0;
    constexpr double factor = 0.20;
    const long double old = state->result, input = x;
    state->result = state->ready ? static_cast<double>(old + factor * (input - old)) : x;
    state->ready = true;
    return state->result;
}

extern "C" __declspec(dllexport) void bench_smooth_batch(std::int64_t handle, const double* input, double* output, std::int64_t count) {
    if (!input || !output || count < 0 || count > static_cast<std::int64_t>(capacity)) return;
    for (std::int64_t i = 0; i < count; ++i) output[i] = bench_smooth_update(handle, input[i]);
}
