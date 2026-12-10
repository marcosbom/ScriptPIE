#include "Core/ProjectSource.h"
#include "Core/Temporal.h"
#include "Platform.Windows/WindowsNative.h"
#include <algorithm>
#include <iostream>

using namespace pie;
namespace {
void check(bool ok, const char* description) {
    if (!ok) throw std::runtime_error(description);
}
int64_t observed(const Runtime& runtime, const char* name) {
    return std::get<int64_t>(runtime.inspectedVariables().at(name));
}
void run() {
    const auto plan = prepareIncludes(R"(#Library "SpxCyclePad.spx"
Public Pad2 As New CyclePad
Public FirstSnapshot As Boolean
Public Count2 As Long
Public Released2 As Boolean
Public Held1 As Boolean
Public Caught As Long
FirstSnapshot = CyclePad.A
Pad2.Attach(2)
CyclePad.Stage(7)
Timer.Interval = 100
Timer.Execute = AddressOf FirstTimer
Timer.Start
Public Last As New Timer
Last.Interval = 100
Last.Execute = AddressOf LastTimer
Last.Start
)");
    const auto libraries = loadSpxLibraries(plan, SCRIPTPIE_SPX_CYCLE_FIXTURE);
    auto program = compileSources(R"(With Pad2
    Count2 = PressCount(.A)
    Released2 = Released(.A)
End With
Held1 = HeldDown(CyclePad.A, 0.05)
CyclePad.Stage(10)
On Error Resume Next
StageAndFail
Caught = Err.Number
On Error GoTo 0
)", R"(
Sub StageAndFail()
    CyclePad.Stage(999)
    Dim Zero As Long
    Dim Bad As Long = 1 / Zero
End Sub
Function FirstTimer(ByVal Id As Long) As Long
    Pad2.Stage(20)
    Return vbTimerCancel
End Function
Function LastTimer(ByVal Id As Long) As Long
    Pad2.Stage(30)
    Return vbTimerCancel
End Function
)", &plan.initialization, {}, [](const std::string&, PropertyInfo&) { return false; }, libraries);
    program.nativeServices = windowsNativeServices();
    auto nativeProvider = program.nativeServices.cycleProvider;
    std::vector<uint32_t> phases;
    bool phaseFailed = false;
    program.nativeServices.cycleProvider = [&](const auto& binary, const auto& entry, auto& session,
                                               const auto& event, auto at) {
        phases.push_back(event.phase);
        const auto status = nativeProvider(binary, entry, session, event, at);
        phaseFailed |= status != 0;
        return status;
    };
    Runtime runtime(std::move(program));
    std::atomic_bool stop{false};
    int ms = 0;
    auto capture = [&] {
        check(phases.back() == PIE_SPX_CAPTURE, "provider runs before host capture");
        return InputFrame{{}, {}, InputClock::time_point{} + std::chrono::milliseconds(ms)};
    };
    int published = 0;
    auto publish = [&](const Properties&) {
        check(phases.back() == PIE_SPX_AFTER_TIMERS, "provider prepares before host publication");
        ++published;
    };
    auto initial = runtime.initialize(runtime.captureCycleInput(capture, &stop, true), &stop);
    check(truth(runtime.inspectedVariables().at("firstsnapshot")), "first snapshot before default instance creation");
    check(observed(runtime, "cyclepad.published") == 0, "initial outputs staged");
    runtime.publishCycle(initial, publish, true);
    check(observed(runtime, "cyclepad.published") == 7, "initial outputs published");

    auto cycle = [&] { return runtime.cycleFrame(runtime.captureCycleInput(capture, &stop), &stop); };
    runtime.publishCycle(cycle(), publish);
    check(observed(runtime, "cyclepad.published") == 10 && observed(runtime, "caught") == 11,
          "recoverable error rolled back nested output write");
    check(observed(runtime, "pad2.published") == 0, "independent default and explicit instances");
    check(std::find(phases.begin(), phases.end(), PIE_SPX_ROLLBACK) != phases.end(), "rollback hook dispatched");

    ms = 100;
    const auto timed = cycle();
    const auto values = runtime.inspectedVariables();
    check(observed(runtime, "count2") == 2 && truth(values.at("released2")) && truth(values.at("held1")),
          "captured edge counts and held duration are visible through temporal functions");
    check(observed(runtime, "pad2.published") == 0, "timer output is still staged");
    runtime.publishCycle(timed, publish);
    check(observed(runtime, "pad2.published") == 30, "last timer write wins in the same frame");
    bool duplicateRejected = false;
    try { runtime.publishCycle(timed, publish); }
    catch (const Error&) { duplicateRejected = true; }
    check(duplicateRejected, "completed frame cannot be published twice");

    ms = 200;
    runtime.publishCycle(cycle(), publish);
    check(observed(runtime, "count2") == 0 && !truth(runtime.inspectedVariables().at("released2")) &&
          observed(runtime, "pad2.published") == 0, "disconnect clears output and does not synthesize edges");
    runtime.setSpxPaused(true);
    check(observed(runtime, "cyclepad.published") == 0, "pause releases confirmed output");
    runtime.setSpxPaused(false);

    ms = 300;
    const auto cancelled = cycle();
    check(observed(runtime, "count2") == 0 && truth(runtime.inspectedVariables().at("pad2.a")),
          "reconnected held button starts with a neutral edge history");
    stop = true;
    runtime.publishCycle(cancelled, publish);
    check(published == 3 && phases.back() == PIE_SPX_ABORT &&
          observed(runtime, "cyclepad.published") == 0, "cancelled frame discarded without publication");
    runtime.finishObjects();
    check(phases.back() == PIE_SPX_STOP && !phaseFailed, "Stop cleans up after destroying the instances");
}
}

int main() {
    try {
        run();
        std::cout << "PASS: native SPX provider capture, temporal edges, timer outputs, rollback, pause and Stop\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
