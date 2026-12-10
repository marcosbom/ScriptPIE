#include "Core/ProjectSource.h"
#include "Platform.Windows/WindowsNative.h"
#include "Core/Temporal.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
namespace fs = std::filesystem;
constexpr int warmup = 24;
constexpr int samples = 400;
const char* modes[] = {"ciclo_vazio", "core", "spi", "spx_residente", "spx_escalares", "declare_byref", "spx_byref"};
enum Mode { Empty, Core, Spi, Resident, RoundTrip, DeclareBuffer, SpxBuffer, ModeCount };
struct BudgetLimit { int round; };
const pie::ResolveProperty noDevice = [](const std::string&, pie::PropertyInfo&) { return false; };

std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Could not read " + path.u8string());
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

struct Fixture {
    HMODULE dll = nullptr;
    std::int64_t* buffer = nullptr;
    explicit Fixture(const fs::path& path) {
        dll = LoadLibraryW(path.c_str());
        if (!dll) throw std::runtime_error("Could not load benchmark DLL: " + std::to_string(GetLastError()));
        try { buffer = entry<std::int64_t* (*)()>("bench_fixture_buffer")(); }
        catch (...) { FreeLibrary(dll); throw; }
    }
    template<class Function> Function entry(const char* name) const {
        auto symbol = GetProcAddress(dll, name);
        if (!symbol) throw std::runtime_error(std::string("Missing fixture export: ") + name);
        Function result = nullptr;
        static_assert(sizeof(result) == sizeof(symbol));
        std::memcpy(&result, &symbol, sizeof(result));
        return result;
    }
    ~Fixture() { FreeLibrary(dll); }
    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;
};

std::unique_ptr<pie::Runtime> makeRuntime(Mode mode, int count, const fs::path& root) {
    std::string startup = "Public Dados(0 To " + std::to_string(count - 1) + ") As Long\n";
    std::string source, script;
    if (mode == DeclareBuffer) {
        const auto dll = (root / "Library" / "OrdenacaoBench.dll").generic_u8string();
        source = "Declare Sub OrdenarByRef Lib \"" + dll + "\" Alias \"bench_sort_byref\" (ByRef Dados() As Long, ByVal Quantidade As Long)\n";
        script = "OrdenarByRef(Dados(), " + std::to_string(count) + ")\n";
    }
    if (mode == Spi) startup = "#Include \"OrdenacaoBench.spi\"\n" + startup;
    if (mode == Resident || mode == RoundTrip || mode == SpxBuffer) startup = "#Library \"OrdenacaoBench.spx\"\n" + startup;
    if (mode == SpxBuffer) script = "OrdenarBufferSPX(Dados(), " + std::to_string(count) + ")\n";
    if (mode == Core) script = "HeapSort(Dados())\n";
    if (mode == Spi) script = "OrdenarSPI(Dados(), " + std::to_string(count) + ")\n";
    if (mode == Resident) script = "OrdenarSPX(" + std::to_string(count) + ")\n";
    if (mode == RoundTrip) {
        const std::string end = std::to_string(count - 1);
        script = "Dim I As Long\nFor I = 0 To " + end + "\n    EscreverSPX(I, Dados(I))\nNext\n";
        script += "OrdenarSPX(" + std::to_string(count) + ")\n";
        script += "For I = 0 To " + end + "\n    Dados(I) = LerSPX(I)\nNext\n";
    }
    const auto plan = pie::prepareIncludes(startup);
    std::vector<pie::SourceUnit> units;
    for (const auto& entry : plan.active)
        units.push_back({entry.first, read(root / "Include" / entry.first), 3 + static_cast<int>(units.size())});
    const auto libraries = pie::loadSpxLibraries(plan, (root / "Library").u8string());
    auto program = pie::compileSources(script, source, &plan.initialization, units, noDevice, libraries);
    if (mode == Resident || mode == RoundTrip || mode == DeclareBuffer || mode == SpxBuffer) program.nativeServices = pie::windowsNativeServices();
    auto vm = std::make_unique<pie::Runtime>(std::move(program));
    vm->initialize(pie::InputFrame{{}, {}, pie::InputClock::now()});
    return vm;
}

double sample(pie::Runtime& vm, Mode mode, int round, const Fixture& fixture,
              const std::vector<std::int64_t>& input, const std::vector<std::int64_t>& sorted) {
    const auto bytes = input.size() * sizeof(std::int64_t);
    auto checkShape = [&](std::size_t count, std::size_t stride, const std::string& type) {
        if (count != input.size() || stride != sizeof(std::int64_t) || type != "long") throw std::runtime_error("Unexpected BASIC array layout");
    };
    const void* original = nullptr;
    if (mode == Resident) std::memcpy(fixture.buffer, input.data(), bytes);
    else vm.withNativeBuffer("Dados", [&](void* data, std::size_t count, std::size_t stride, const std::string& type) {
        checkShape(count, stride, type);
        original = data;
        std::memcpy(data, input.data(), bytes);
    });
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    try { vm.cycle({}); }
    catch (const pie::Error& e) {
        if (e.code == pie::ErrorCode::Budget && (mode == Spi || mode == RoundTrip)) throw BudgetLimit{round};
        throw std::runtime_error(std::string(modes[mode]) + ", N=" + std::to_string(input.size()) + ", round=" +
            std::to_string(round) + ", doc=" + std::to_string(e.where.document) + ", line=" + std::to_string(e.where.line) +
            ", code=" + std::to_string(static_cast<int>(e.code)) + ": " + e.what());
    }
    const auto elapsed = std::chrono::duration<double, std::micro>(clock::now() - start).count();
    if ((mode == DeclareBuffer || mode == SpxBuffer) && fixture.entry<const std::int64_t* (*)()>("bench_observed_buffer")() != original)
        throw std::runtime_error("Native ByRef did not receive the original BASIC buffer address");
    const auto& expected = mode == Empty ? input : sorted;
    const auto validate = [&](const void* actual) {
        if (std::memcmp(actual, expected.data(), bytes))
            throw std::runtime_error(std::string(modes[mode]) + " differs from the reference output");
    };
    if (mode == Resident) validate(fixture.buffer);
    else vm.withNativeBuffer("Dados", [&](void* data, std::size_t, std::size_t, const std::string&) { validate(data); });
    return elapsed;
}

void benchmark(int count, const fs::path& root, const Fixture& fixture) {
    std::unique_ptr<pie::Runtime> variants[ModeCount];
    std::vector<double> timings[ModeCount];
    int budgetRound[ModeCount];
    std::fill_n(budgetRound, ModeCount, -1);
    for (int i = 0; i < ModeCount; ++i) variants[i] = makeRuntime(static_cast<Mode>(i), count, root);
    std::mt19937_64 random(0x534f5254ULL + static_cast<unsigned>(count));
    std::vector<std::int64_t> input(static_cast<std::size_t>(count));
    for (int round = 0; round < samples + warmup; ++round) {
        for (auto& val : input) val = static_cast<std::int64_t>(random() % 4093) - 2046;
        input[0] = 9007199254740995LL; input[1] = 9007199254740993LL;
        input[2] = -9007199254740993LL; input[3] = input[4] = 0;
        auto sorted = input;
        std::sort(sorted.begin(), sorted.end());
        for (int i = 0; i < ModeCount; ++i) {
            const auto mode = static_cast<Mode>((i + round) % ModeCount);
            if (budgetRound[mode] >= 0) continue;
            try {
                const auto us = sample(*variants[mode], mode, round, fixture, input, sorted);
                if (round >= warmup) timings[mode].push_back(us);
            } catch (const BudgetLimit& limit) { budgetRound[mode] = limit.round; }
        }
    }
    for (int i = 0; i < ModeCount; ++i) {
        auto& times = timings[i];
        if (budgetRound[i] >= 0) {
            std::cout << count << ',' << modes[i] << ',' << times.size() << ",,,limite_1001," << budgetRound[i] << '\n';
            continue;
        }
        std::sort(times.begin(), times.end());
        const auto middle = times.size() / 2;
        const auto median = (times[middle - 1] + times[middle]) / 2;
        const auto p95 = times[(95 * times.size() + 99) / 100 - 1];
        std::cout << count << ',' << modes[i] << ',' << times.size() << ',' << median << ',' << p95 << ",ok,\n";
    }
}
enum class FilterMode { Integrated, Declare, Spx, Batch };
constexpr int filterModes = 4;
const char* filterLabels[] = {"filtro_core", "filtro_declare", "filtro_spx", "filtro_spx_lote"};
std::unique_ptr<pie::Runtime> filterRuntime(FilterMode mode, int count, const fs::path& root, std::int64_t directHandle) {
    const auto last = std::to_string(count - 1);
    std::string init = "Public Entrada(0 To " + last + ") As Double\nPublic Saida(0 To " + last + ") As Double\n";
    std::string source;
    if (mode == FilterMode::Integrated) init += "Public F As New Filter\nF.Mode = FilterMode.Smooth\nF.Factor = 0.20\n";
    else if (mode == FilterMode::Spx || mode == FilterMode::Batch) init = "#Library \"OrdenacaoBench.spx\"\n" + init + "Public F As New FiltroBench\n";
    else {
        init += "Public H As Long = " + std::to_string(directHandle) + "\n";
        source = "Declare Function Atualizar Lib \"" + (root / "Library" / "OrdenacaoBench.dll").generic_u8string() +
                 "\" Alias \"bench_smooth_update\" (ByVal H As Long, ByVal Amostra As Double) As Double\n";
    }
    const std::string index = count == 1 ? "0" : "I";
    const auto sample = "Entrada(" + index + ")";
    const auto call = mode == FilterMode::Declare ? "Atualizar(H, " + sample + ")" : "F.Update(" + sample + ")";
    std::string script = "Saida(" + index + ") = " + call + "\n";
    if (mode == FilterMode::Batch) script = "F.UpdateLote(Entrada(), Saida(), " + std::to_string(count) + ")\n";
    else if (count > 1) script = "Dim I As Long\nFor I = 0 To " + last + "\n" + script + "Next\n";
    const auto plan = pie::prepareIncludes(init);
    auto program = pie::compileSources(script, source, &plan.initialization, {}, noDevice,
        pie::loadSpxLibraries(plan, (root / "Library").u8string()));
    if (mode != FilterMode::Integrated) program.nativeServices = pie::windowsNativeServices();
    auto vm = std::make_unique<pie::Runtime>(std::move(program));
    vm->initialize(pie::InputFrame{{}, {}, pie::InputClock::now()});
    return vm;
}

void benchmarkFilter(int count, const fs::path& root, const Fixture& fixture) {
    const auto create = fixture.entry<std::int64_t (*)()>("bench_smooth_create");
    struct NativeState {
        std::int64_t handle;
        void (*destroy)(std::int64_t);
        ~NativeState() { if (handle) destroy(handle); }
    } native{create(),fixture.entry<void (*)(std::int64_t)>("bench_smooth_destroy")};
    if (!native.handle) throw std::runtime_error("Could not create benchmark filter state");
    std::unique_ptr<pie::Runtime> variants[filterModes];
    std::vector<double> timings[filterModes];
    for (int mode = 0; mode < filterModes; ++mode) variants[mode] = filterRuntime(static_cast<FilterMode>(mode), count, root, native.handle);
    std::vector<double> input(static_cast<std::size_t>(count)), expected(input.size());
    std::mt19937_64 rng(0x534d4f4f5448ULL + static_cast<unsigned>(count));
    double previous = 0;
    bool ready = false;
    constexpr double factor = 0.20;
    for (int round = 0; round < warmup + samples; ++round) {
        for (std::size_t n = 0; n < input.size(); ++n) {
            input[n] = static_cast<double>(static_cast<int>(rng() % 4001) - 2000) / 16.0;
            const long double old = previous, x = input[n];
            previous = ready ? static_cast<double>(old + factor * (x - old)) : input[n];
            ready = true;
            expected[n] = previous;
        }
        for (int i = 0; i < filterModes; ++i) {
            const int mode = (i + round) % filterModes;
            auto& vm = *variants[mode];
            auto checkShape = [&](std::size_t size, std::size_t stride, const std::string& type) {
                if (size != input.size() || stride != sizeof(double) || type != "double") throw std::runtime_error("Unexpected filter array layout");
            };
            vm.withNativeBuffer("Entrada", [&](void* data, std::size_t size, std::size_t stride, const std::string& type) {
                checkShape(size, stride, type);
                std::memcpy(data, input.data(), size * sizeof(double));
            });
            using clock = std::chrono::steady_clock;
            const auto start = clock::now();
            vm.cycle({});
            const auto us = std::chrono::duration<double, std::micro>(clock::now() - start).count();
            if (round >= warmup) timings[mode].push_back(us);
            vm.withNativeBuffer("Saida", [&](void* data, std::size_t size, std::size_t stride, const std::string& type) {
                checkShape(size, stride, type);
                const auto* got = static_cast<const double*>(data);
                for (std::size_t n = 0; n < size; ++n)
                    if (!std::isfinite(got[n]) || std::abs(got[n] - expected[n]) > 1e-12)
                        throw std::runtime_error(std::string(filterLabels[mode]) + " differs from the reference filter");
            });
        }
    }
    for (int i = 0; i < filterModes; ++i) {
        auto& times = timings[i];
        std::sort(times.begin(), times.end());
        const auto middle = times.size() / 2;
        const auto median = (times[middle - 1] + times[middle]) / 2;
        const auto p95 = times[(95 * times.size() + 99) / 100 - 1];
        std::cout << count << ',' << filterLabels[i] << ',' << times.size() << ',' << median << ',' << p95 << ",ok,\n";
    }
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: spx_sort_bench.exe <folder with Library and Include>");
        const auto root = fs::absolute(fs::u8path(argv[1]));
        const Fixture fixture(root / "Library" / "OrdenacaoBench.dll");
        std::cout << "n,caminho,amostras,mediana_us,p95_us,status,rodada_limite\n" << std::fixed << std::setprecision(3);
        for (int count : {8, 32, 64, 128, 256, 1024}) benchmark(count, root, fixture);
        for (int count : {1, 32}) benchmarkFilter(count, root, fixture);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
