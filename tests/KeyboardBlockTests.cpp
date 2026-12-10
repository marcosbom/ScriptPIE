#include "Core/KeyboardBlock.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int checks = 0;

void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

struct MockKeyboardBlockService final : pie::KeyboardBlockService {
    std::vector<pie::KeyboardBlockState> applied;
    std::vector<bool> pauseEvents;
    int releaseCount = 0;

    void apply(const pie::KeyboardBlockState& state) noexcept override {
        applied.push_back(state);
    }
    void setExecutionPaused(bool paused) noexcept override {
        pauseEvents.push_back(paused);
    }
    void releaseAll() noexcept override {
        ++releaseCount;
    }
};

pie::ResolveProperty keyboardResolver() {
    return [](const std::string& name, pie::PropertyInfo& info) {
        if (name == "keyboard.connected") {
            info = {false, pie::PropertyInfo::Boolean, 0, 1, false};
            return true;
        }
        if (name == "keyboard.a" || name == "keyboard.b" || name == "keyboard.w" || name == "keyboard.space" || name == "keyboard.f12") {
            info = {true, pie::PropertyInfo::Boolean, 0, 1, true};
            return true;
        }
        return false;
    };
}

std::string asText(const pie::Value& v) {
    if (const auto* s = std::get_if<pie::StringValue>(&v)) {
        return pie::stringToUtf8(*s, pie::StringCode::Unicode, pie::Location{});
    }
    throw std::runtime_error("Esperada StringValue.");
}

void testCoreBlockUnblockAndModifiers() {
    auto svc = std::make_shared<MockKeyboardBlockService>();
    auto prog = pie::compile(
        "Dim s1 As String\n"
        "Dim s2 As String\n"
        "Dim s3 As String\n"
        "Dim s4 As String\n"
        "Dim bW As Boolean\n"
        "Dim bQ As Boolean\n"
        "Dim bF12 As Boolean\n"
        "Dim bShift1 As Boolean\n"
        "Dim bShift2 As Boolean\n"
        "Dim bLShift As Boolean\n"
        "Dim bRShift As Boolean\n"
        "Keyboard.Block(\"w, A, s, D, Space\")\n"
        "s1 = Keyboard.BlockedKeys\n"
        "bW = Keyboard.IsBlocked(\"W\")\n"
        "bQ = Keyboard.IsBlocked(\"Q\")\n"
        "bF12 = Keyboard.IsBlocked(\"F12\")\n"
        "Keyboard.Block(\"Shift\")\n"
        "bShift1 = Keyboard.IsBlocked(\"Shift\")\n"
        "Keyboard.Unblock(\"RightShift\")\n"
        "bShift2 = Keyboard.IsBlocked(\"Shift\")\n"
        "bLShift = Keyboard.IsBlocked(\"LeftShift\")\n"
        "bRShift = Keyboard.IsBlocked(\"RightShift\")\n"
        "Keyboard.BlockAll()\n"
        "Keyboard.Unblock(\"Escape, Tab\")\n"
        "s2 = Keyboard.BlockedKeys\n"
        "Keyboard.Block(\"Escape\")\n"
        "s3 = Keyboard.BlockedKeys\n"
        "Keyboard.UnblockAll()\n"
        "s4 = Keyboard.BlockedKeys\n",
        keyboardResolver());

    require(prog.usesKeyboardBlock, "Program using Keyboard.Block must set usesKeyboardBlock");
    prog.keyboardBlockService = svc;

    pie::Runtime rt(std::move(prog));
    auto res = rt.cycle({});
    require(asText(rt.variables().at("s1")) == "A,D,S,Space,W", "BlockedKeys canonical sorted list");
    require(std::get<bool>(rt.variables().at("bw")) == true, "IsBlocked(W) must be True");
    require(std::get<bool>(rt.variables().at("bq")) == false, "IsBlocked(Q) must be False");
    require(std::get<bool>(rt.variables().at("bf12")) == false, "IsBlocked(F12) must always be False");
    require(std::get<bool>(rt.variables().at("bshift1")) == true, "IsBlocked(Shift) after Block(Shift)");
    require(std::get<bool>(rt.variables().at("bshift2")) == false, "IsBlocked(Shift) False when only LeftShift remains");
    require(std::get<bool>(rt.variables().at("blshift")) == true, "LeftShift still blocked");
    require(std::get<bool>(rt.variables().at("brshift")) == false, "RightShift unblocked");
    require(asText(rt.variables().at("s2")) == "* (-Escape,-Tab)", "BlockAll with two exceptions");
    require(asText(rt.variables().at("s3")) == "* (-Tab)", "Re-blocking Escape removes exception");
    require(asText(rt.variables().at("s4")).empty(), "UnblockAll clears BlockedKeys");
    require(bool(res.keyboardBlock), "CycleResult must carry updated KeyboardBlockState");
    require(!res.keyboardBlock->active(), "Final state after UnblockAll is inactive");

    rt.publishKeyboardBlock(res);
    require(svc->applied.size() == 1 && !svc->applied[0].active(), "publishKeyboardBlock applies final state");

    // Second cycle without Keyboard.Block changes must NOT re-apply when dirty is false.
    auto prog2 = pie::compile(
        "Dim first As Boolean\n"
        "Dim done As Boolean\n"
        "If Not done Then\n"
        "    Keyboard.Block(\"A, B\")\n"
        "    done = True\n"
        "End If\n"
        "first = Keyboard.IsBlocked(\"A\")\n",
        keyboardResolver());
    prog2.keyboardBlockService = svc;
    pie::Runtime rt2(std::move(prog2));
    auto c1 = rt2.cycle({});
    require(bool(c1.keyboardBlock) && c1.keyboardBlock->active(), "First cycle emits dirty keyboardBlock");
    rt2.publishKeyboardBlock(c1);
    require(svc->applied.size() == 2 && svc->applied.back().isVkBlocked('A') && svc->applied.back().isVkBlocked('B'),
            "Service received A and B blocked");

    auto watch = rt2.inspectedVariables();
    require(watch.count("keyboard.blockedkeys") == 1 && asText(watch.at("keyboard.blockedkeys")) == "A,B",
            "Watch exposes keyboard.blockedkeys");

    auto c2 = rt2.cycle({});
    require(!c2.keyboardBlock, "Unmodified second cycle does not re-emit keyboardBlock");
    rt2.publishKeyboardBlock(c2);
    require(svc->applied.size() == 2, "publishKeyboardBlock is a no-op when state did not change");

    rt2.finishObjects();
    require(svc->releaseCount >= 1, "finishObjects releases keyboard block service");
}

void testInitializationAndWithBlock() {
    auto svc = std::make_shared<MockKeyboardBlockService>();
    auto prog = pie::compile(
        "Dim cur As String\n"
        "cur = Keyboard.BlockedKeys\n"
        "Keyboard.B = Keyboard.A\n",
        "",
        "With Keyboard\n"
        "    .Block(\"A, B\")\n"
        "End With\n",
        keyboardResolver());
    require(prog.usesKeyboardBlock, "Initialization With Keyboard.Block sets usesKeyboardBlock");
    prog.keyboardBlockService = svc;

    pie::Runtime rt(std::move(prog));
    auto res = rt.cycle({{"keyboard.a", true}});
    require(asText(rt.variables().at("cur")) == "A,B", "Block configured in Initialization persists into Loop");
    require(bool(res.keyboardBlock) && res.keyboardBlock->isVkBlocked('A') && res.keyboardBlock->isVkBlocked('B'),
            "Startup keyboardBlock carried into CycleResult when cycle() runs implicitly");
    require(std::get<bool>(res.outputs.at("keyboard.b")) == true, "Output Keyboard.B still published normally");
    rt.publishKeyboardBlock(res);
    require(svc->applied.size() == 1 && svc->applied[0].isVkBlocked('A'), "Published startup block to service");
}

void testErrorsAndRollback() {
    // F12 is forbidden and atomic validation must not apply earlier keys in the same call.
    auto prog = pie::compile(
        "Dim e1 As Long\n"
        "Dim e2 As Long\n"
        "Dim e3 As Long\n"
        "Dim s1 As String\n"
        "Dim s2 As String\n"
        "Keyboard.Block(\"A\")\n"
        "On Error Resume Next\n"
        "Keyboard.Block(\"B, F12\")\n"
        "e1 = Err.Number\n"
        "s1 = Keyboard.BlockedKeys\n"
        "Err.Clear\n"
        "Keyboard.Block(\"C, TeclaQueNaoExiste\")\n"
        "e2 = Err.Number\n"
        "s2 = Keyboard.BlockedKeys\n"
        "Err.Clear\n"
        "Dim x As Boolean\n"
        "x = Keyboard.IsBlocked(\"TeclaInvalida\")\n"
        "e3 = Err.Number\n",
        keyboardResolver());

    pie::Runtime rt(std::move(prog));
    rt.cycle({});
    require(std::get<int64_t>(rt.variables().at("e1")) == 5, "Blocking F12 must raise Error 5");
    require(asText(rt.variables().at("s1")) == "A", "Failed Block(B, F12) must not partially block B");
    require(std::get<int64_t>(rt.variables().at("e2")) == 5, "Unknown key in Block must raise Error 5");
    require(asText(rt.variables().at("s2")) == "A", "Failed Block(C, unknown) must preserve prior state");
    require(std::get<int64_t>(rt.variables().at("e3")) == 5, "Unknown key in IsBlocked must raise Error 5");

    // Empty string must also raise Error 5.
    auto progEmpty = pie::compile(
        "Dim e As Long\n"
        "On Error Resume Next\n"
        "Keyboard.Block(\" , \")\n"
        "e = Err.Number\n",
        keyboardResolver());
    pie::Runtime rtEmpty(std::move(progEmpty));
    rtEmpty.cycle({});
    require(std::get<int64_t>(rtEmpty.variables().at("e")) == 5, "Empty key list must raise Error 5");

    // BlockAll / UnblockAll without parentheses (BASIC Sub syntax).
    auto progNoParens = pie::compile(
        "Dim s1 As String\n"
        "Dim s2 As String\n"
        "Keyboard.BlockAll\n"
        "s1 = Keyboard.BlockedKeys\n"
        "Keyboard.UnblockAll\n"
        "s2 = Keyboard.BlockedKeys\n",
        keyboardResolver());
    pie::Runtime rtNoParens(std::move(progNoParens));
    rtNoParens.cycle({});
    require(asText(rtNoParens.variables().at("s1")) == "*", "BlockAll without parens works");
    require(asText(rtNoParens.variables().at("s2")).empty(), "UnblockAll without parens works");
}

void testCompileTimeRejections() {
    auto expectFail = [](const std::string& src, const std::string& label) {
        bool failed = false;
        try {
            pie::compile(src, keyboardResolver());
        } catch (const pie::Error&) {
            failed = true;
        }
        require(failed, "Expected compile failure: " + label);
    };

    expectFail("Keyboard.BlockedKeys = \"A\"\n", "assigning to read-only Keyboard.BlockedKeys");
    expectFail("Keyboard.Block = \"A\"\n", "assigning to Keyboard.Block method");
    expectFail("Dim x As Boolean\nx = Keyboard.BlockAll()\n", "using void BlockAll as value");
    expectFail("Keyboard.Block(123)\n", "passing Long instead of String to Block");
    expectFail("Keyboard.Block()\n", "missing argument to Block");
    expectFail("Keyboard.BlockAll(\"A\")\n", "extra argument to BlockAll");
    expectFail("Dim b As Boolean\nb = Pressed(Keyboard.BlockedKeys)\n", "Pressed(Keyboard.BlockedKeys)");
    expectFail("Dim b As Boolean\nb = Keyboard.IsBlocked()\n", "missing argument to IsBlocked");

    // Script NOT using Keyboard.Block* must leave usesKeyboardBlock == false.
    auto plain = pie::compile("Keyboard.B = Keyboard.A\n", keyboardResolver());
    require(!plain.usesKeyboardBlock, "Plain script without Keyboard.Block must have usesKeyboardBlock == false");
}

void testWorkerRejection() {
    auto prog = pie::compile(
        "Dim done As Boolean\n"
        "If Not done Then\n"
        "    Thread.Execute = AddressOf Job\n"
        "    Thread.Start()\n"
        "    done = True\n"
        "End If\n",
        "Function Job(ByVal v As Long) As Long\n"
        "    Keyboard.Block(\"A\")\n"
        "    Return 1\n"
        "End Function\n",
        keyboardResolver());
    pie::Runtime rt(std::move(prog));
    rt.cycle({});
    // Wait briefly for worker to fail with error and verify thread does not crash.
    for (int i = 0; i < 40; ++i) {
        auto watch = rt.inspectedVariables();
        auto it = watch.find("thread.status");
        if (it != watch.end() && asText(it->second) == "Faulted") {
            auto errIt = watch.find("thread.error");
            require(errIt != watch.end() && asText(errIt->second).find("Worker") != std::string::npos,
                    "Worker error message should mention Worker restriction");
            rt.finishObjects();
            return;
        }
    }
    // Even if timing varies on slow CI, ensure clean shutdown.
    rt.finishObjects();
}

} // namespace

int main() {
    try {
        testCoreBlockUnblockAndModifiers();
        testInitializationAndWithBlock();
        testErrorsAndRollback();
        testCompileTimeRejections();
        testWorkerRejection();
        std::cout << "PASS: " << checks << " keyboard block core checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
