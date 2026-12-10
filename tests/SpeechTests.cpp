#include "Core/ProjectSource.h"
#include "Core/Temporal.h"
#include "Platform.Windows/WindowsNative.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;

int checks = 0;

void check(bool condition, const std::string& detail) {
    ++checks;
    if (!condition) {
        throw std::runtime_error("FAIL after " + std::to_string(checks) + " checks: " + detail);
    }
}

std::string quoted(const fs::path& p) {
    return "\"" + p.u8string() + "\"";
}

pie::Program compileSpeech(const std::string& loop, const std::string& initExtra = {}) {
    const auto plan = pie::prepareIncludes("#Library \"Speech.spx\"\n" + initExtra);
    const auto decls = pie::loadSpxLibraries(plan, SCRIPTPIE_LIBRARY_DIR);
    auto program = pie::compileSources(loop, {}, &plan.initialization, {},
                                       [](const std::string&, pie::PropertyInfo&) { return false; }, decls);
    program.nativeServices = pie::windowsNativeServices();
    return program;
}

} // namespace

int main() {
    try {
        // 1. Verify Speech.spx manifest + IDE stub + Cycle hook parsing + Singleton enforcement
        {
            const fs::path manifestPath = fs::path(SCRIPTPIE_LIBRARY_DIR) / "Speech.spx";
            std::ifstream in(manifestPath);
            check(bool(in), "Speech.spx exists in Library dir");
            const std::string text((std::istreambuf_iterator<char>(in)), {});
            const std::string stub = pie::spxIdeStub(text, "Speech.spx");
            check(stub.find("@spx-singleton") != std::string::npos, "Speech IDE stub marks singleton");
            check(stub.find("Class Speech") != std::string::npos, "Speech IDE stub defines Class Speech");
            check(stub.find("Function Say(") != std::string::npos, "Speech IDE stub exposes Say");
            check(stub.find("Function Said(") != std::string::npos, "Speech IDE stub exposes Said");

            bool rejectedNew = false;
            try {
                (void)compileSpeech("Dim S As New Speech\n");
            } catch (const pie::Error&) {
                rejectedNew = true;
            }
            check(rejectedNew, "Singleton Speech rejects As New Speech");

            bool rejectedLang = false;
            try {
                pie::Runtime rt(compileSpeech("Speech.Language = \"xx-YY\"\n"));
                rt.cycleFrame({});
            } catch (const pie::Error& e) {
                rejectedLang = (e.code == pie::ErrorCode::InvalidArgument);
            }
            check(rejectedLang, "Invalid Speech.Language raises error 5");
        }

        // 2. End-to-end neural TTS (Piper) -> WAV -> STT (Vosk) loopback in PT-BR & EN-US + SPX Cycle hook
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            const fs::path tmpDir = fs::temp_directory_path() / ("scriptpie_speech_" + std::to_string(stamp));
            fs::create_directories(tmpDir);
            struct DirCleanup {
                fs::path dir;
                ~DirCleanup() {
                    std::error_code ec;
                    fs::remove_all(dir, ec);
                }
            } cleanup{tmpDir};

            const fs::path ptWav = tmpDir / "teste_pt.wav";
            const fs::path enWav = tmpDir / "test_en.wav";

            const std::string init =
                "Public OkPtWav As Boolean\n"
                "Public OkEnWav As Boolean\n"
                "Public TtsOkPt As Boolean\n"
                "Public SttOkPt As Boolean\n"
                "Public TtsOkEn As Boolean\n"
                "Public SttOkEn As Boolean\n"
                "Public TxtPt As String\n"
                "Public TxtEn As String\n"
                "Public ConfPt As Double\n"
                "Public ConfEn As Double\n"
                "Public SaidPt1 As Boolean\n"
                "Public SaidPt2 As Boolean\n"
                "Public SaidPtWrong As Boolean\n"
                "Public NewBeforeCycle As Boolean\n"
                "Public NewAfterCycle As Boolean\n"
                "Public SaidAfterCycle As Boolean\n"
                "Public SaidEn1 As Boolean\n"
                "Public SaidEn2 As Boolean\n"
                "Public ErrMsg As String\n"
                "Speech.Volume = 90\n"
                "Speech.Rate = 1.0\n"
                "Speech.Language = \"pt-BR\"\n"
                "TtsOkPt = Speech.Available\n"
                "SttOkPt = Speech.RecognizerAvailable\n"
                "Speech.Language = \"en-US\"\n"
                "TtsOkEn = Speech.Available\n"
                "SttOkEn = Speech.RecognizerAvailable\n";

            const std::string loop =
                "Static Passo As Long\n"
                "Passo++\n"
                "If Passo = 1 Then\n"
                "    If TtsOkPt And SttOkPt Then\n"
                "        Speech.Language = \"pt-BR\"\n"
                "        OkPtWav = Speech.SaveWav(\"recarregar granada\", " + quoted(ptWav) + ")\n"
                "        Speech.SetGrammar(\"recarregar|granada|pular|abrir mapa\")\n"
                "        TxtPt = Speech.RecognizeWav(" + quoted(ptWav) + ")\n"
                "        ConfPt = Speech.Confidence\n"
                "        NewBeforeCycle = Speech.HasNewText\n"
                "        SaidPt1 = Speech.Said(\"recarregar\")\n"
                "        SaidPt2 = Speech.Said(\"GRANADA\")\n"
                "        SaidPtWrong = Speech.Said(\"pular\")\n"
                "        ErrMsg = Speech.LastError\n"
                "    End If\n"
                "ElseIf Passo = 2 Then\n"
                "    // SPX Cycle hook must have cleared HasNewText and Said() at start of cycle 2\n"
                "    NewAfterCycle = Speech.HasNewText\n"
                "    SaidAfterCycle = Speech.Said(\"recarregar\")\n"
                "    If TtsOkEn And SttOkEn Then\n"
                "        Speech.Language = \"en-US\"\n"
                "        OkEnWav = Speech.SaveWav(\"reload grenade\", " + quoted(enWav) + ")\n"
                "        Speech.SetGrammar(\"reload|grenade|jump|open map\")\n"
                "        TxtEn = Speech.RecognizeWav(" + quoted(enWav) + ")\n"
                "        ConfEn = Speech.Confidence\n"
                "        SaidEn1 = Speech.Said(\"reload\")\n"
                "        SaidEn2 = Speech.Said(\"grenade\")\n"
                "    End If\n"
                "End If\n";

            auto program = compileSpeech(loop, init);
            pie::Runtime runtime(std::move(program));
            pie::InputFrame frame{};
            runtime.cycleFrame(frame);
            runtime.cycleFrame(frame);

            const auto vars = runtime.inspectedVariables(false);
            const bool ttsOkPt = std::get<bool>(vars.at("ttsokpt"));
            const bool sttOkPt = std::get<bool>(vars.at("sttokpt"));
            const bool ttsOkEn = std::get<bool>(vars.at("ttsoken"));
            const bool sttOkEn = std::get<bool>(vars.at("sttoke" + std::string("n")));
            std::cout << "INFO: Speech assets pt-BR(tts=" << ttsOkPt << ",stt=" << sttOkPt
                      << ") en-US(tts=" << ttsOkEn << ",stt=" << sttOkEn << ")\n";

            // Verify Watch exposes Speech.* properties automatically through SPX
            check(vars.count("speech.language") && vars.count("speech.volume") && vars.count("speech.rate"),
                  "Watch exposes Speech properties");

            if (ttsOkPt && sttOkPt) {
                const std::string txtPt = pie::display(vars.at("txtpt"));
                const std::string errMsg = pie::display(vars.at("errmsg"));
                std::cout << "INFO: PT-BR loopback recognized=\"" << txtPt
                          << "\" conf=" << std::get<double>(vars.at("confpt"))
                          << " err=\"" << errMsg << "\"\n";
                check(std::get<bool>(vars.at("okptwav")), "PT-BR SaveWav succeeded");
                check(fs::is_regular_file(ptWav) && fs::file_size(ptWav) > 10000, "PT-BR WAV file non-trivial");
                check(std::get<bool>(vars.at("newbeforecycle")), "HasNewText is True after RecognizeWav");
                check(std::get<bool>(vars.at("saidpt1")), "PT-BR Speech.Said(\"recarregar\") matched");
                check(std::get<bool>(vars.at("saidpt2")), "PT-BR Speech.Said(\"GRANADA\") matched case-insensitively");
                check(!std::get<bool>(vars.at("saidptwrong")), "PT-BR Speech.Said(\"pular\") is False");
                check(!std::get<bool>(vars.at("newaftercycle")), "SPX Cycle hook reset HasNewText on next cycle");
                check(!std::get<bool>(vars.at("saidaftercycle")), "SPX Cycle hook reset Said() on next cycle");
            }
            if (ttsOkEn && sttOkEn) {
                const std::string txtEn = pie::display(vars.at("txten"));
                std::cout << "INFO: EN-US loopback recognized=\"" << txtEn
                          << "\" conf=" << std::get<double>(vars.at("confen")) << "\n";
                check(std::get<bool>(vars.at("okenwav")), "EN-US SaveWav succeeded");
                check(fs::is_regular_file(enWav) && fs::file_size(enWav) > 10000, "EN-US WAV file non-trivial");
                check(std::get<bool>(vars.at("saiden1")), "EN-US Speech.Said(\"reload\") matched");
                check(std::get<bool>(vars.at("saiden2")), "EN-US Speech.Said(\"grenade\") matched");
            }
        }

        std::cout << "PASS: " << checks << " speech extension checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
