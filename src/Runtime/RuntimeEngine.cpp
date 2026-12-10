#define PIE_RUNTIME_EXPORTS
#include "RuntimeApi.h"
#include "Common/MiniJson.h"

#include "Core/Audio.h"
#include "Core/Bluetooth.h"
#include "Core/Ffb.h"
#include "Core/KeyboardBlock.h"
#include "Core/ProjectSource.h"
#include "Core/StringEncoding.h"
#include "Core/Script.h"
#include "Core/Version.h"
#include "Platform.Windows/BundledSpx.h"
#include "Platform.Windows/WindowsBackend.h"
#include "Platform.Windows/WindowsProjectHash.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int MinimumPauseMs = 1;

void copyError(char* dst, int cap, const std::string& msg) {
    if (!dst || cap <= 0) return;
    const size_t n = std::min(msg.size(), static_cast<size_t>(cap - 1));
    std::memcpy(dst, msg.data(), n);
    dst[n] = '\0';
}

std::string ensureTrailingSlash(std::string dir) {
    for (char& c : dir) if (c == '/') c = '\\';
    if (!dir.empty() && dir.back() != '\\') dir.push_back('\\');
    return dir;
}

bool readFileUtf8(const std::filesystem::path& path, std::string& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "Nao foi possivel abrir o arquivo: " + path.u8string();
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff sz = in.tellg();
    if (sz < 0 || sz > 4 * 1024 * 1024) {
        error = "Arquivo invalido ou excede 4 MiB: " + path.u8string();
        return false;
    }
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    if (sz > 0) in.read(out.data(), sz);
    if (!in) {
        error = "Falha ao ler arquivo: " + path.u8string();
        return false;
    }
    return true;
}

struct LoadedSpie {
    std::string loop;
    std::string functions;
    std::string initialization;
    std::vector<pie::ProjectDependency> dependencies;
    int fps = 60;
};

bool loadSpieFile(const std::filesystem::path& spiePath, LoadedSpie& out, std::string& error) {
    std::string raw;
    if (!readFileUtf8(spiePath, raw, error)) return false;
    try { pie::validateUtf8(raw); }
    catch (const pie::Error&) { error = "O projeto deve estar codificado em UTF-8 válido."; return false; }

    pie::minijson::Value root;
    if (!pie::minijson::parse(raw, root, error) || !root.isObject()) {
        error = "Projeto .spie invalido: " + error;
        return false;
    }
    if (root.getString("format") != "ScriptPIE") {
        error = "Formato de projeto diferente de ScriptPIE.";
        return false;
    }
    const auto* version = root.get("version");
    if (!version || !version->isNumber() || version->number != pie::ProjectFileVersion) {
        error = "Versão de projeto não suportada; esperado .spie v3.";
        return false;
    }
    const auto* loopVal = root.get("loop");
    const auto* fnVal = root.get("functions");
    const auto* initVal = root.get("initialization");
    if (!loopVal || !loopVal->isString() || !fnVal || !fnVal->isString() || !initVal || !initVal->isString()) {
        error = "O arquivo .spie deve conter os textos loop, functions e initialization.";
        return false;
    }
    out = {};
    out.loop = loopVal->str;
    out.functions = fnVal->str;
    out.initialization = initVal->str;
    if (const auto* props = root.get("properties")) {
        if (!pie::parseProjectProperties(*props, out.dependencies, error)) return false;
    }
    if (const auto* fps = root.get("fps")) {
        if (!fps->isNumber() || fps->number < 0 || fps->number > 1000 || std::trunc(fps->number) != fps->number) {
            error = "fps deve ser um inteiro de 0 a 1000.";
            return false;
        }
        out.fps = static_cast<int>(fps->number);
    }
    return true;
}

bool compileSpieProject(const std::filesystem::path& spiePath,
                        const std::filesystem::path& localPath,
                        pie::WindowsBackend& backend,
                        pie::Program& outProgram,
                        int& outFps,
                        std::vector<std::string>& outDocNames,
                        std::vector<std::string>& notices,
                        std::string& error) {
    LoadedSpie spie;
    if (!loadSpieFile(spiePath, spie, error)) return false;

    const std::filesystem::path projectDir = std::filesystem::absolute(spiePath).parent_path();
    const std::filesystem::path absLocal = localPath.empty() ? projectDir : std::filesystem::absolute(localPath);

    pie::ProjectPaths paths;
    paths.projectDirectory = projectDir.u8string();
    paths.globalIncludeDir = (absLocal / "Include").u8string();
    paths.globalLibraryDir = (absLocal / "Library").u8string();
    paths.bundledLibraries = pie::windowsBundledSpx();

    outDocNames = {"Loop", "Funcoes", "Inicializacao"};

    try {
        auto plan = pie::prepareIncludes(spie.initialization);
        pie::applyProjectDependencies(plan, spie.dependencies);
        auto resources = pie::resolveProjectResources(plan, paths, spie.loop, spie.functions);
        std::vector<pie::SourceUnit> units;
        for (auto& include : resources.includes) {
            units.push_back({include.name, std::move(include.text), static_cast<int>(outDocNames.size())});
            outDocNames.push_back(include.name);
        }

        auto program = pie::compileSources(
            spie.loop,
            spie.functions,
            &plan.initialization,
            units,
            [&](const std::string& name, pie::PropertyInfo& info) { return backend.resolve(name, info); },
            resources.libraries);
        notices = pie::projectDependencyNotices(spie.dependencies, resources);

        program.filesAppPath = ensureTrailingSlash(projectDir.u8string());
        program.filesLocalPath = ensureTrailingSlash(absLocal.u8string());

        program.dateServices = backend.dateServices();
        program.textServices = backend.textServices();
        program.nativeServices = backend.nativeServices();
        program.serialServices = backend.serialServices();
        program.hidServices = backend.hidServices();
        program.wiimoteServices = backend.wiimoteServices();
        program.udpServices = backend.udpServices();
        program.clipboardService = backend.clipboardService();
        program.windowService = backend.windowService();
        program.processService = backend.processService();
        program.controlService = backend.controlService();
        program.guiService = backend.guiService();
        program.dialogService = backend.dialogService();
        if (program.usesVirtualJoy) program.virtualJoyService = backend.virtualJoyService();
        if (program.usesFfbOutput) program.ffbOutputService = backend.ffbOutputService();
        if (program.usesJoystick) program.joystickService = backend.joystickService();
        if (program.usesKeyboardBlock) program.keyboardBlockService = backend.keyboardBlockService();
        if (program.usesBluetooth) program.bluetoothService = backend.bluetoothService();
        if (program.usesAudio) program.audioService = backend.audioService();

        outProgram = std::move(program);
        outFps = spie.fps;
        return true;
    } catch (const pie::Error& err) {
        if (err.where.document == pie::ProjectDependencyDocument) {
            error = std::string("Propriedades → Dependências: ") + err.what();
            return false;
        }
        const std::string doc = (err.where.document >= 0 && static_cast<size_t>(err.where.document) < outDocNames.size())
            ? outDocNames[static_cast<size_t>(err.where.document)]
            : "Codigo";
        error = doc + " (linha " + std::to_string(err.where.line) + ", col " + std::to_string(err.where.column)
            + ", erro " + std::to_string(int(err.code)) + "): " + err.what();
        return false;
    } catch (const std::exception& err) {
        error = err.what();
        return false;
    }
}

void setServicesPaused(pie::WindowsBackend& backend, bool paused) {
    if (auto ffb = backend.ffbOutputService()) ffb->setExecutionPaused(paused);
    if (auto kb = backend.keyboardBlockService()) kb->setExecutionPaused(paused);
    if (auto au = backend.audioService()) au->setExecutionPaused(paused);
}

} // namespace

struct PieRuntimeHost {
    std::unique_ptr<pie::WindowsBackend> backend;
    PieRuntimeLogFn logFn = nullptr;
    PieRuntimeStateFn stateFn = nullptr;
    void* userData = nullptr;

    std::atomic<bool> cancel{false};
    std::atomic<bool> running{false};
    std::atomic<bool> paused{false};
    std::atomic<int> fps{60};

    std::mutex waitMutex;
    std::condition_variable wake;

    mutable std::mutex statusMutex;
    PieRuntimeStatus status{};
    std::vector<std::string> docNames;
    std::thread worker;

    void emitLog(const std::string& msg) {
        if (logFn) logFn(userData, msg.c_str());
    }

    void setState(int st, const std::string& detail = {}) {
        {
            std::lock_guard lock(statusMutex);
            status.state = st;
            if (st == 3 && !detail.empty()) {
                copyError(status.lastError, sizeof(status.lastError), detail);
            } else if (st == 1) {
                status.lastError[0] = '\0';
            }
        }
        if (stateFn) stateFn(userData, st, detail.c_str());
    }

    void stop() {
        cancel = true;
        paused = false;
        if (backend) backend->interruptWait();
        wake.notify_all();
        if (worker.joinable()) worker.join();
        running = false;
        setState(0);
    }

    ~PieRuntimeHost() {
        stop();
        if (backend) backend->setEmergencyStopTarget(nullptr);
    }
};

extern "C" {

PIE_RT_API PieRuntimeHost* pie_runtime_create(
    void* emergencyStopHwnd,
    PieRuntimeLogFn logFn,
    PieRuntimeStateFn stateFn,
    void* userData) {
    try {
        auto host = std::make_unique<PieRuntimeHost>();
        host->backend = std::make_unique<pie::WindowsBackend>();
        if (emergencyStopHwnd) {
            host->backend->setEmergencyStopTarget(static_cast<HWND>(emergencyStopHwnd));
        }
        host->logFn = logFn;
        host->stateFn = stateFn;
        host->userData = userData;
        return host.release();
    } catch (...) {
        return nullptr;
    }
}

PIE_RT_API int pie_runtime_start(
    PieRuntimeHost* host,
    const char* spiePathUtf8,
    const char* localPathUtf8,
    char* errorOut,
    int errorOutCapacity) {
    if (!host || !host->backend || !spiePathUtf8) {
        copyError(errorOut, errorOutCapacity, "Parametros invalidos para pie_runtime_start.");
        return 0;
    }
    host->stop();

    pie::Program program;
    int initialFps = 60;
    std::vector<std::string> docNames;
    std::vector<std::string> notices;
    std::string err;
    const std::filesystem::path spiePath = std::filesystem::u8path(spiePathUtf8);
    const std::filesystem::path localPath = (localPathUtf8 && localPathUtf8[0])
        ? std::filesystem::u8path(localPathUtf8)
        : spiePath.parent_path();

    if (!compileSpieProject(spiePath, localPath, *host->backend, program, initialFps, docNames, notices, err)) {
        copyError(errorOut, errorOutCapacity, err);
        host->emitLog("ERRO de compilacao: " + err);
        host->setState(3, err);
        return 0;
    }
    for (const auto& notice : notices) host->emitLog("AVISO: " + notice);

    host->docNames = std::move(docNames);
    host->fps = std::clamp(initialFps, 0, 1000);
    host->cancel = false;
    host->paused = false;
    host->running = true;
    {
        std::lock_guard lock(host->statusMutex);
        host->status = {};
        host->status.state = 1;
        host->status.targetFps = host->fps.load();
    }
    host->setState(1, "Executando");

    host->worker = std::thread([host, program = std::move(program)]() mutable {
        using Clock = std::chrono::steady_clock;
        pie::Runtime runtime(std::move(program));

        auto lastStats = Clock::now();
        auto lastLog = lastStats;
        uint64_t cycles = 0;
        uint64_t statsCycles = 0;
        double measuredFps = 0.0;
        int logsInSec = 0;
        bool wasPaused = false;
        std::string failure;

        try {
            host->backend->beginExecution();

            auto capture = [&] {
                auto frame = host->backend->captureInput();
                frame.values["system.fps"] = int64_t(host->fps.load());
                return frame;
            };

            auto publish = [&](const pie::Properties& outputs) { host->backend->publish(outputs); };
            if (runtime.needsInitialization() && !host->cancel.load()) {
                auto initRes = runtime.initialize(runtime.captureCycleInput(capture, &host->cancel, true), &host->cancel);
                runtime.publishCycle(initRes, publish, true);
                if (initRes.fps) host->fps = std::clamp(*initRes.fps, 0, 1000);
                for (const auto& line : initRes.logs) host->emitLog(line);
                lastStats = lastLog = Clock::now();
            }

            while (!host->cancel.load()) {
                if (host->paused.load()) {
                    if (!wasPaused) {
                        wasPaused = true;
                        setServicesPaused(*host->backend, true);
                        runtime.setSpxPaused(true);
                        host->setState(2, "Pausado");
                    }
                    std::unique_lock lock(host->waitMutex);
                    host->wake.wait_for(lock, std::chrono::milliseconds(50), [host] {
                        return host->cancel.load() || !host->paused.load();
                    });
                    continue;
                }
                if (wasPaused) {
                    wasPaused = false;
                    setServicesPaused(*host->backend, false);
                    runtime.setSpxPaused(false);
                    lastStats = Clock::now();
                    statsCycles = 0;
                    host->setState(1, "Executando");
                }

                auto frame = runtime.captureCycleInput(capture, &host->cancel);
                const auto begin = frame.at;
                auto res = runtime.cycleFrame(frame, &host->cancel);
                if (host->cancel.load()) break;

                runtime.publishCycle(res, publish);
                if (res.fps) host->fps = std::clamp(*res.fps, 0, 1000);

                ++cycles;
                ++statsCycles;
                const auto now = Clock::now();
                if (now - lastStats >= std::chrono::milliseconds(500)) {
                    const double secs = std::chrono::duration<double>(now - lastStats).count();
                    measuredFps = secs > 0.0 ? (statsCycles / secs) : 0.0;
                    statsCycles = 0;
                    lastStats = now;
                    std::lock_guard lock(host->statusMutex);
                    host->status.cycles = cycles;
                    host->status.targetFps = host->fps.load();
                    host->status.measuredFps = measuredFps;
                }

                if (now - lastLog >= std::chrono::seconds(1)) {
                    logsInSec = 0;
                    lastLog = now;
                }
                for (const auto& line : res.logs) {
                    if (logsInSec++ < 100) host->emitLog(line);
                    else if (logsInSec == 101) host->emitLog("Log limitado a 100 mensagens/s.");
                }

                const auto earliest = Clock::now() + std::chrono::milliseconds(MinimumPauseMs);
                while (!host->cancel.load() && !host->paused.load()) {
                    const int rate = host->fps.load();
                    auto period = rate > 0
                        ? std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / rate))
                        : std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(MinimumPauseMs));
                    period = std::max(period, std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(MinimumPauseMs)));
                    const auto deadline = std::max(begin + period, earliest);
                    if (Clock::now() >= deadline) break;
                    if (!host->backend->waitUntil(deadline)) {
                        std::unique_lock lock(host->waitMutex);
                        host->wake.wait_until(lock, deadline, [host, rate] {
                            return host->cancel.load() || host->paused.load() || host->fps.load() != rate;
                        });
                    }
                }
            }
        } catch (const pie::Error& err) {
            if (!host->cancel.load()) {
                const std::string doc = (err.where.document >= 0 && static_cast<size_t>(err.where.document) < host->docNames.size())
                    ? host->docNames[static_cast<size_t>(err.where.document)]
                    : "Codigo";
                failure = doc + " (linha " + std::to_string(err.where.line) + ", col " + std::to_string(err.where.column)
                    + ", erro " + std::to_string(int(err.code)) + "): " + err.what();
            }
        } catch (const std::exception& err) {
            if (!host->cancel.load()) failure = err.what();
        }

        if (wasPaused) setServicesPaused(*host->backend, false);
        try { runtime.finishObjects(); } catch (const std::exception& e) {
            if (failure.empty()) failure = std::string("Terminate: ") + e.what();
        }
        runtime.closeSerialPorts();
        runtime.closeHidDevices();
        try { host->backend->endExecution(); } catch (...) {}

        {
            std::lock_guard lock(host->statusMutex);
            host->status.cycles = cycles;
            host->status.measuredFps = measuredFps;
        }
        host->running = false;
        if (!failure.empty()) {
            host->emitLog("ERRO em execucao: " + failure);
            host->setState(3, failure);
        } else {
            host->setState(0, "Parado");
        }
    });
    return 1;
}

PIE_RT_API void pie_runtime_set_paused(PieRuntimeHost* host, int paused) {
    if (!host || !host->running.load()) return;
    host->paused = (paused != 0);
    if (host->backend) host->backend->interruptWait();
    host->wake.notify_all();
}

PIE_RT_API int pie_runtime_is_paused(PieRuntimeHost* host) {
    return (host && host->paused.load()) ? 1 : 0;
}

PIE_RT_API int pie_runtime_is_running(PieRuntimeHost* host) {
    return (host && host->running.load()) ? 1 : 0;
}

PIE_RT_API void pie_runtime_get_status(PieRuntimeHost* host, PieRuntimeStatus* outStatus) {
    if (!host || !outStatus) return;
    std::lock_guard lock(host->statusMutex);
    *outStatus = host->status;
}

PIE_RT_API void pie_runtime_poll_devices(PieRuntimeHost* host) {
    if (host && host->backend) host->backend->updateControllers();
}

PIE_RT_API void pie_runtime_stop(PieRuntimeHost* host) {
    if (host) host->stop();
}

PIE_RT_API void pie_runtime_destroy(PieRuntimeHost* host) {
    delete host;
}

PIE_RT_API int pie_runtime_run_cycles_sync(
    const char* spiePathUtf8,
    const char* localPathUtf8,
    int maxCycles,
    PieRuntimeLogFn logFn,
    void* userData,
    char* errorOut,
    int errorOutCapacity) {
    if (!spiePathUtf8 || maxCycles < 1) {
        copyError(errorOut, errorOutCapacity, "Parametros invalidos.");
        return 0;
    }
    try {
        pie::WindowsBackend backend;
        pie::Program program;
        int initialFps = 60;
        std::vector<std::string> docNames;
        std::vector<std::string> notices;
        std::string err;
        const std::filesystem::path spiePath = std::filesystem::u8path(spiePathUtf8);
        const std::filesystem::path localPath = (localPathUtf8 && localPathUtf8[0])
            ? std::filesystem::u8path(localPathUtf8)
            : spiePath.parent_path();

        if (!compileSpieProject(spiePath, localPath, backend, program, initialFps, docNames, notices, err)) {
            copyError(errorOut, errorOutCapacity, err);
            if (logFn) logFn(userData, ("ERRO: " + err).c_str());
            return 0;
        }
        if (logFn) for (const auto& notice : notices) logFn(userData, ("AVISO: " + notice).c_str());

        std::atomic<bool> cancel{false};
        pie::Runtime runtime(std::move(program));
        backend.beginExecution();

        auto capture = [&] {
            auto frame = backend.captureInput();
            frame.values["system.fps"] = int64_t(initialFps);
            return frame;
        };

        auto publish = [&](const pie::Properties& outputs) { backend.publish(outputs); };
        if (runtime.needsInitialization()) {
            auto initRes = runtime.initialize(runtime.captureCycleInput(capture, &cancel, true), &cancel);
            runtime.publishCycle(initRes, publish, true);
            if (initRes.fps) initialFps = *initRes.fps;
            for (const auto& line : initRes.logs) {
                if (logFn) logFn(userData, line.c_str());
            }
        }
        for (int i = 0; i < maxCycles; ++i) {
            auto res = runtime.cycleFrame(runtime.captureCycleInput(capture, &cancel), &cancel);
            runtime.publishCycle(res, publish);
            if (res.fps) initialFps = *res.fps;
            for (const auto& line : res.logs) {
                if (logFn) logFn(userData, line.c_str());
            }
        }
        runtime.finishObjects();
        runtime.closeSerialPorts();
        runtime.closeHidDevices();
        backend.endExecution();
        return 1;
    } catch (const std::exception& e) {
        copyError(errorOut, errorOutCapacity, e.what());
        if (logFn) logFn(userData, (std::string("ERRO: ") + e.what()).c_str());
        return 0;
    }
}

} // extern "C"
