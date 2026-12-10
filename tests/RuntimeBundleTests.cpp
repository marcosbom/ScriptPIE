#include "Runtime/AppBundle.h"
#include "Platform.Windows/WindowsProjectHash.h"
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int checks = 0;

bool fail(const std::string& msg) {
    std::cout << "FAIL after " << checks << " checks: " << msg << "\n";
    return false;
}

bool expect(bool cond, const std::string& msg) {
    if (!cond) return fail(msg);
    ++checks;
    return true;
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string fingerprintFields(const fs::path& path) {
    const auto hash = pie::projectFingerprint(path.u8string());
    return "\"size\":" + std::to_string(hash.size) + ",\"modified\":\"" + hash.modified +
           "\",\"sha256\":\"" + hash.sha256 + "\"";
}

bool writeText(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
    return bool(out);
}

int runProcess(const fs::path& exe, const std::wstring& args, const fs::path& cwd) {
    std::wstring cmd = L"\"" + exe.wstring() + L"\" " + args;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi)) {
        return -1;
    }
    const DWORD waitRes = WaitForSingleObject(pi.hProcess, 30000);
    DWORD exitCode = 99;
    if (waitRes == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    } else {
        TerminateProcess(pi.hProcess, 98);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return int(exitCode);
}

fs::path findUpward(const fs::path& start, const fs::path& rel) {
    fs::path cur = start;
    for (int i = 0; i < 6; ++i) {
        std::error_code ec;
        if (fs::is_regular_file(cur / rel, ec)) return cur / rel;
        if (!cur.has_parent_path() || cur.parent_path() == cur) break;
        cur = cur.parent_path();
    }
    return {};
}

} // namespace

int main() {
    wchar_t selfBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, selfBuf, MAX_PATH);
    const fs::path selfDir = fs::path(selfBuf).parent_path();

    const fs::path stubExe = findUpward(selfDir, "bin/ScriptPIERuntime.exe").empty()
        ? findUpward(selfDir, "ScriptPIERuntime.exe")
        : findUpward(selfDir, "bin/ScriptPIERuntime.exe");
    const fs::path runtimeDll = findUpward(selfDir, "bin/Library/pie_runtime.dll").empty()
        ? findUpward(selfDir, "Library/pie_runtime.dll")
        : findUpward(selfDir, "bin/Library/pie_runtime.dll");
    const fs::path sdlDll = findUpward(selfDir, "bin/SDL3.dll").empty()
        ? findUpward(selfDir, "SDL3.dll")
        : findUpward(selfDir, "bin/SDL3.dll");

    if (!expect(!stubExe.empty(), "ScriptPIERuntime.exe located")) return 1;
    if (!expect(!runtimeDll.empty(), "pie_runtime.dll located")) return 1;
    if (!expect(!sdlDll.empty(), "SDL3.dll located")) return 1;
    const fs::path regexManifest = runtimeDll.parent_path() / "Regex.spx";
    const fs::path regexDll = runtimeDll.parent_path() / "regex.dll";
    if (!expect(fs::is_regular_file(regexManifest) && fs::is_regular_file(regexDll), "Regex extension located")) return 1;

    wchar_t tempBuf[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempBuf);
    const fs::path root = fs::path(tempBuf) / ("ScriptPIE_RuntimeBundleTest_" + std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "src", ec);
    fs::create_directories(root / "run", ec);

    const std::string utilSpi = "Function Dobrar(ByVal x As Long) As Long\n    Return x * 2\nEnd Function\n";
    const auto utilPath = root / "src" / "Util.spi";
    if (!expect(writeText(utilPath, utilSpi), "write source .spi")) return 1;
    const std::string spie = R"({
  "format": "ScriptPIE",
  "version": 3,
  "initialization": "Public Valor As Long = 21\n",
  "loop": "If System.Cycle = 0 Then\n    Debug.Print(\"Runtime OK: \" & (String)Dobrar(Valor))\n    Debug.Print(\"AppPath: \" & Files.AppPath)\n    Regex.Text = \"abc\"\n    If Regex.Matches(\"abc\") Then Debug.Print(\"Regex OK\")\n    If XInput.Attached And DualShock.Attached And Registry.KeyExists(\"HKCU\") Then Debug.Print(\"Bundled Windows SPX OK\")\nEnd If\n",
  "functions": "// Funcoes do teste\n",
  "fps": 60,
  "properties": {"dependencies":[{"kind":"spi","name":"Util.spi",)" + fingerprintFields(utilPath) +
    R"(},{"kind":"spx","name":"Regex.spx",)" + fingerprintFields(regexManifest) +
    R"(,"binary":{"name":"regex.dll",)" + fingerprintFields(regexDll) + R"(}}]}})";

    if (!expect(writeText(root / "src" / "TesteApp.spie", spie), "write source .spie")) return 1;

    const fs::path bundledExe = root / "run" / "TesteApp.exe";
    std::string err;
    std::vector<pie::bundle::BundleEntryInput> entries{
        {"TesteApp.spie", root / "src" / "TesteApp.spie"},
        {"Include/Util.spi", root / "src" / "Util.spi"},
        {pie::bundle::RuntimeLibraryEntry, runtimeDll},
        {"Library/SDL3.dll", sdlDll},
        {"Library/Regex.spx", regexManifest},
        {"Library/regex.dll", regexDll},
    };
    for(const char* name:{"XInput.spx","DualShock.spx","Registry.spx","controllers.dll","registry.dll"}){
        const auto path=runtimeDll.parent_path()/name;
        if(!expect(fs::is_regular_file(path),std::string("Windows SPX dependency located: ")+name))return 1;
        entries.push_back({std::string("Library/")+name,path});
    }
    for(const char* name:{"libgcc_s_seh-1.dll","libstdc++-6.dll","libwinpthread-1.dll"}){
        const auto dll=findUpward(selfDir,name);
        if (!expect(!dll.empty(), std::string("SPX runtime dependency located: ")+name)) return 1;
        entries.push_back({std::string("Library/")+name,dll});
    }
    const bool packed = pie::bundle::writeSelfExtractingBundle(
        stubExe, bundledExe, "TesteApp", "TesteApp.spie", "example/ScriptPIE", entries, err);
    if (!expect(packed, "writeSelfExtractingBundle: " + err)) return 1;

    // Inspect manifest round-trip
    pie::bundle::BundleManifest manifest;
    if (!expect(pie::bundle::readBundleManifest(bundledExe, manifest, err), "readBundleManifest: " + err)) return 1;
    if (!expect(manifest.appName == "TesteApp" && manifest.entrySpie == "TesteApp.spie" && manifest.githubRepo == "example/ScriptPIE",
                "manifest metadata preserved")) return 1;
    if (!expect(manifest.entries.size() == entries.size(), "all dependencies in the manifest")) return 1;

    // 1st run: extracts into .\TesteApp\ and runs 3 cycles headless
    const fs::path appDir = root / "run" / "TesteApp";
    const fs::path oldDll = appDir / "Library" / "pie_runtime.dll";
    if (!expect(writeText(oldDll, "old extraction"), "simulate existing old runtime DLL")) return 1;
    const int rc1 = runProcess(bundledExe, L"--headless-cycles 3", root / "run");
    if (!expect(rc1 == 0, "1st headless run exit_code == 0 (got " + std::to_string(rc1) + ", log=" + readText(appDir / "TesteApp.log") + ")")) return 1;

    if (!expect(fs::is_regular_file(appDir / "TesteApp.spie"), "extracted TesteApp.spie in subfolder")) return 1;
    if (!expect(fs::is_regular_file(appDir / "Include" / "Util.spi"), "extracted Include/Util.spi")) return 1;
    if (!expect(fs::is_regular_file(appDir / pie::bundle::RuntimeLibraryEntry), "extracted runtime for v3")) return 1;
    if (!expect(readText(oldDll) == "old extraction", "old DLL left in place and unused")) return 1;
    if (!expect(fs::is_regular_file(appDir / "TesteApp.log"), "created TesteApp.log on disk")) return 1;

    const std::string log1 = readText(appDir / "TesteApp.log");
    if (!expect(log1.find("Runtime OK: 42") != std::string::npos, "log contains Runtime OK: 42")) return 1;
    if (!expect(log1.find("Regex OK") != std::string::npos, "SPX loaded from properties without directive")) return 1;
    if (!expect(log1.find("Bundled Windows SPX OK") != std::string::npos, "bundled Windows SPX loaded without directives")) return 1;
    if (!expect(log1.find("AVISO:") == std::string::npos, "unchanged packed dependencies have no warning")) return 1;
    if (!expect(log1.find("AppPath:") != std::string::npos && log1.find("TesteApp") != std::string::npos,
                "Files.AppPath points to extracted subfolder")) return 1;

    // Edit extracted .spie locally and run again: local edit MUST be preserved!
    std::string editedSpie = readText(appDir / "TesteApp.spie");
    const size_t pos21 = editedSpie.find("21");
    if (!expect(pos21 != std::string::npos, "locate 21 in extracted .spie")) return 1;
    editedSpie.replace(pos21, 2, "50");
    if (!expect(writeText(appDir / "TesteApp.spie", editedSpie), "save locally edited .spie")) return 1;

    const int rc2 = runProcess(bundledExe, L"--headless-cycles 2", root / "run");
    if (!expect(rc2 == 0, "2nd headless run exit_code == 0")) return 1;
    const std::string log2 = readText(appDir / "TesteApp.log");
    if (!expect(log2.find("Runtime OK: 100") != std::string::npos, "2nd run preserved local edit (Runtime OK: 100)")) return 1;
    const auto localInclude = appDir / "Include" / "Util.spi";
    const auto time = fs::last_write_time(localInclude);
    auto changedInclude=utilSpi;
    changedInclude[changedInclude.find("* 2")+2]='3';
    if (!expect(writeText(localInclude,changedInclude),"write same-size local override")) return 1;
    fs::last_write_time(localInclude,time);
    const int changed = runProcess(bundledExe, L"--headless-cycles 1", root / "run");
    const auto changedLog = readText(appDir / "TesteApp.log");
    if (!expect(changed == 0 && changedLog.find("Runtime OK: 150") != std::string::npos &&
                changedLog.find("AVISO: Dependência Util.spi") != std::string::npos,
                "changed equal-size and equal-time SPI triggers warning and runs")) return 1;

    // --reset --extract-only restores original bundled .spie
    const int rc3 = runProcess(bundledExe, L"--reset --extract-only", root / "run");
    if (!expect(rc3 == 0, "--reset --extract-only exit_code == 0")) return 1;
    const std::string restored = readText(appDir / "TesteApp.spie");
    if (!expect(restored == spie && readText(localInclude) == utilSpi,
                "--reset restored original project and include")) return 1;
    const auto sample = root / "sha.bin";
    if (!expect(writeText(sample,"abc") && pie::projectFingerprint(sample.u8string()).sha256 ==
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                "SHA-256 known answer")) return 1;
    fs::resize_file(sample,pie::MaximumFingerprintBytes);
    if (!expect(pie::projectFingerprint(sample.u8string()).size == pie::MaximumFingerprintBytes,
                "SHA-256 accepts exactly 10 MB")) return 1;
    fs::resize_file(sample,pie::MaximumFingerprintBytes+1);
    bool tooLarge=false;
    try{pie::projectFingerprint(sample.u8string());}catch(const std::runtime_error&){tooLarge=true;}
    if (!expect(tooLarge,"SHA-256 rejects 10 MB plus one byte")) return 1;

    fs::remove_all(root, ec);
    std::cout << "PASS: " << checks << " standalone runtime & single-EXE bundle checks\n";
    return 0;
}
