#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "AppBundle.h"
#include "Common/MiniJson.h"
#include "RuntimeApi.h"
#include "VersionGenerated.h"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr UINT WM_TRAYICON = WM_APP + 101;
constexpr UINT WM_RUNTIME_STATE = WM_APP + 102;
constexpr UINT WM_IDE_DOWNLOAD_DONE = WM_APP + 103;
constexpr UINT_PTR POLL_TIMER_ID = 1;
constexpr int HOTKEY_EMERGENCY_STOP = 1;

constexpr UINT IDM_STATUS = 1001;
constexpr UINT IDM_PAUSE_RESUME = 1002;
constexpr UINT IDM_VIEW_LOG = 1003;
constexpr UINT IDM_OPEN_FOLDER = 1004;
constexpr UINT IDM_DEBUG_IDE = 1005;
constexpr UINT IDM_EXIT = 1006;

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

std::string currentTimestamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

class DiskLogger {
    std::mutex mutex_;
    std::filesystem::path path_;
public:
    void setPath(const std::filesystem::path& p) {
        std::lock_guard lock(mutex_);
        path_ = p;
        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
    }

    const std::filesystem::path& path() const { return path_; }

    void write(const std::string& line) {
        std::lock_guard lock(mutex_);
        if (path_.empty()) return;
        std::ofstream out(path_, std::ios::binary | std::ios::app);
        if (!out) return;
        out << "[" << currentTimestamp() << "] " << line << "\r\n";
        out.flush();
    }
};

struct RuntimeDll {
    HMODULE mod = nullptr;
    decltype(&pie_runtime_create) create = nullptr;
    decltype(&pie_runtime_start) start = nullptr;
    decltype(&pie_runtime_set_paused) setPaused = nullptr;
    decltype(&pie_runtime_is_paused) isPaused = nullptr;
    decltype(&pie_runtime_is_running) isRunning = nullptr;
    decltype(&pie_runtime_get_status) getStatus = nullptr;
    decltype(&pie_runtime_poll_devices) pollDevices = nullptr;
    decltype(&pie_runtime_stop) stop = nullptr;
    decltype(&pie_runtime_destroy) destroy = nullptr;
    decltype(&pie_runtime_run_cycles_sync) runCyclesSync = nullptr;

    bool load(const std::filesystem::path& dllPath, std::string& error) {
        mod = LoadLibraryW(dllPath.c_str());
        if (!mod) {
            error = "Nao foi possivel carregar " + dllPath.u8string()
                + " (Win32 " + std::to_string(GetLastError()) + ").";
            return false;
        }
        auto resolve = [&](auto& fn, const char* name) -> bool {
            fn = reinterpret_cast<std::decay_t<decltype(fn)>>(reinterpret_cast<void*>(GetProcAddress(mod, name)));
            if (!fn) {
                error = std::string("Simbolo ausente em pie_runtime.dll: ") + name;
                return false;
            }
            return true;
        };
        return resolve(create, "pie_runtime_create")
            && resolve(start, "pie_runtime_start")
            && resolve(setPaused, "pie_runtime_set_paused")
            && resolve(isPaused, "pie_runtime_is_paused")
            && resolve(isRunning, "pie_runtime_is_running")
            && resolve(getStatus, "pie_runtime_get_status")
            && resolve(pollDevices, "pie_runtime_poll_devices")
            && resolve(stop, "pie_runtime_stop")
            && resolve(destroy, "pie_runtime_destroy")
            && resolve(runCyclesSync, "pie_runtime_run_cycles_sync");
    }

    ~RuntimeDll() {
        if (mod) FreeLibrary(mod);
    }
};

std::filesystem::path getLocalAppDataIdeDir() {
    PWSTR known = nullptr;
    std::filesystem::path base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &known)) && known) {
        base = known;
        CoTaskMemFree(known);
    } else {
        wchar_t buf[MAX_PATH]{};
        if (GetTempPathW(MAX_PATH, buf)) base = buf;
    }
    return base / L"ScriptPIE" / L"IDE";
}

void saveIdePathToRegistry(const std::filesystem::path& ideExe) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\ScriptPIE", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        const std::wstring val = ideExe.wstring();
        RegSetValueExW(key, L"IdePath", 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(val.c_str()),
                       DWORD((val.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
}

std::filesystem::path readIdePathFromRegistry() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\ScriptPIE", 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    wchar_t buf[1024]{};
    DWORD bytes = sizeof(buf);
    DWORD type = 0;
    const LONG rc = RegQueryValueExW(key, L"IdePath", nullptr, &type, reinterpret_cast<BYTE*>(buf), &bytes);
    RegCloseKey(key);
    if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        return std::filesystem::path(buf);
    }
    return {};
}

std::filesystem::path findIdeInsideDir(const std::filesystem::path& root) {
    std::error_code ec;
    if (!std::filesystem::exists(root, ec)) return {};
    if (std::filesystem::is_regular_file(root / L"ScriptPIE.exe", ec)) return root / L"ScriptPIE.exe";
    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (entry.is_directory(ec)) {
            const auto candidate = entry.path() / L"ScriptPIE.exe";
            if (std::filesystem::is_regular_file(candidate, ec)) return candidate;
        }
    }
    return {};
}

std::filesystem::path findInstalledScriptPie(const std::filesystem::path& exeDir) {
    std::error_code ec;
    const std::vector<std::filesystem::path> direct{
        exeDir / L"ScriptPIE.exe",
        exeDir.parent_path() / L"ScriptPIE.exe",
        readIdePathFromRegistry()
    };
    for (const auto& p : direct) {
        if (!p.empty() && std::filesystem::is_regular_file(p, ec)) return p;
    }
    if (const auto localIde = findIdeInsideDir(getLocalAppDataIdeDir()); !localIde.empty()) {
        return localIde;
    }
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, L"ScriptPIE.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
        return std::filesystem::path(found);
    }
    return {};
}

bool winHttpGetToMemory(const std::wstring& url, std::string& outBody, std::string& error) {
    outBody.clear();
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        error = "URL invalida.";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"ScriptPIERuntime/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { error = "WinHttpOpen falhou."; return false; }

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); error = "WinHttpConnect falhou."; return false; }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        error = "WinHttpOpenRequest falhou.";
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";
    BOOL ok = WinHttpSendRequest(hRequest, headers, DWORD(wcslen(headers)), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
           && WinHttpReceiveResponse(hRequest, nullptr);
    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (ok) WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);

    if (!ok || status < 200 || status >= 300) {
        error = "Falha HTTP ao consultar GitHub (status " + std::to_string(status) + ").";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
        outBody.append(chunk.data(), read);
        if (outBody.size() > 8 * 1024 * 1024) break;
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return !outBody.empty();
}

bool winHttpDownloadFile(const std::wstring& url, const std::filesystem::path& destFile, std::string& error) {
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { error = "URL de download invalida."; return false; }

    HINTERNET hSession = WinHttpOpen(L"ScriptPIERuntime/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { error = "WinHttpOpen falhou."; return false; }

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); error = "WinHttpConnect falhou."; return false; }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        error = "WinHttpOpenRequest falhou.";
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
           && WinHttpReceiveResponse(hRequest, nullptr);
    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (ok) WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);

    if (!ok || status < 200 || status >= 300) {
        error = "Download do GitHub falhou (HTTP " + std::to_string(status) + ").";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    std::ofstream out(destFile, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "Nao foi possivel gravar arquivo temporario de download.";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    std::vector<char> buf(65536);
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        while (avail > 0) {
            const DWORD want = (avail < buf.size()) ? avail : DWORD(buf.size());
            DWORD read = 0;
            if (!WinHttpReadData(hRequest, buf.data(), want, &read) || read == 0) break;
            out.write(buf.data(), std::streamsize(read));
            avail -= read;
        }
    }
    out.close();
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return bool(out);
}

bool extractZipViaTar(const std::filesystem::path& zipFile, const std::filesystem::path& destDir, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(destDir, ec);
    std::wstring cmd = L"tar.exe -xf \"" + zipFile.wstring() + L"\" -C \"" + destDir.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        error = "Falha ao executar tar.exe para descompactar o ScriptPIE IDE.";
        return false;
    }
    WaitForSingleObject(pi.hProcess, 180000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exitCode != 0) {
        error = "tar.exe falhou ao extrair o pacote do ScriptPIE IDE.";
        return false;
    }
    return true;
}

bool downloadScriptPieFromGithub(const std::string& repo, std::filesystem::path& outIdeExe, std::string& error) {
    const std::wstring apiUrl = L"https://api.github.com/repos/" + utf8ToWide(repo) + L"/releases/latest";
    std::string body;
    if (!winHttpGetToMemory(apiUrl, body, error)) return false;

    pie::minijson::Value root;
    if (!pie::minijson::parse(body, root, error) || !root.isObject()) {
        error = "Resposta JSON inesperada da API do GitHub.";
        return false;
    }
    const auto* assets = root.get("assets");
    if (!assets || !assets->isArray()) {
        error = "Nenhum pacote de release encontrado em github.com/" + repo;
        return false;
    }

    std::string downloadUrl;
    for (const auto& item : assets->arr) {
        if (!item.isObject()) continue;
        const std::string name = item.getString("name");
        const std::string url = item.getString("browser_download_url");
        if (name.size() < 4 || name.substr(name.size() - 4) != ".zip") continue;
        if (name.find("-src-") != std::string::npos || name.find("-speech-") != std::string::npos) continue;
        if (name.find("win-x64") != std::string::npos || downloadUrl.empty()) {
            downloadUrl = url;
            if (name.find("win-x64") != std::string::npos) break;
        }
    }
    if (downloadUrl.empty()) {
        error = "Nenhum arquivo ZIP portatil Windows x64 encontrado na ultima release de github.com/" + repo;
        return false;
    }

    wchar_t tempBuf[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempBuf);
    const std::filesystem::path tempZip = std::filesystem::path(tempBuf) / L"ScriptPIE-IDE-download.zip";
    if (!winHttpDownloadFile(utf8ToWide(downloadUrl), tempZip, error)) return false;

    const std::filesystem::path ideRoot = getLocalAppDataIdeDir();
    const bool extracted = extractZipViaTar(tempZip, ideRoot, error);
    std::error_code ec;
    std::filesystem::remove(tempZip, ec);
    if (!extracted) return false;

    outIdeExe = findIdeInsideDir(ideRoot);
    if (outIdeExe.empty()) {
        error = "ScriptPIE.exe nao encontrado dentro do ZIP baixado.";
        return false;
    }
    saveIdePathToRegistry(outIdeExe);
    return true;
}

struct AppState {
    HWND hwnd = nullptr;
    HINSTANCE hInst = nullptr;
    NOTIFYICONDATAW nid{};
    bool trayAdded = false;

    std::filesystem::path exePath;
    std::filesystem::path exeDir;
    std::filesystem::path appDir;
    std::filesystem::path resourceRoot;
    std::filesystem::path spiePath;
    std::string appName;
    std::string githubRepo;

    DiskLogger logger;
    RuntimeDll dll;
    PieRuntimeHost* host = nullptr;

    std::atomic<int> lastState{0};
    std::atomic<bool> downloadingIde{false};
    std::mutex errorMutex;
    std::string lastErrorText;
    std::string downloadResultError;
    std::filesystem::path downloadedIdePath;
};

AppState* gApp = nullptr;

void updateTrayTooltip(AppState& app) {
    if (!app.trayAdded) return;
    PieRuntimeStatus st{};
    if (app.host && app.dll.getStatus) app.dll.getStatus(app.host, &st);

    std::wstring tip = utf8ToWide(app.appName);
    if (app.downloadingIde.load()) {
        tip += L" — Baixando ScriptPIE IDE…";
    } else if (st.state == 1) {
        wchar_t fpsBuf[64]{};
        if (st.measuredFps > 0.5) std::swprintf(fpsBuf, 64, L" — Executando (%.0f FPS)", st.measuredFps);
        else std::swprintf(fpsBuf, 64, L" — Executando");
        tip += fpsBuf;
    } else if (st.state == 2) {
        tip += L" — Pausado";
    } else if (st.state == 3) {
        tip += L" — Erro (clique para Ver Log)";
    } else {
        tip += L" — Parado";
    }
    if (tip.size() >= 127) tip.resize(127);
    wcsncpy(app.nid.szTip, tip.c_str(), 127);
    app.nid.szTip[127] = L'\0';
    app.nid.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &app.nid);
}

void showTrayBalloon(AppState& app, const std::wstring& title, const std::wstring& text, DWORD infoFlags = NIIF_INFO) {
    if (!app.trayAdded) return;
    app.nid.uFlags = NIF_INFO;
    app.nid.dwInfoFlags = infoFlags;
    wcsncpy(app.nid.szInfoTitle, title.c_str(), 63);
    app.nid.szInfoTitle[63] = L'\0';
    wcsncpy(app.nid.szInfo, text.c_str(), 255);
    app.nid.szInfo[255] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &app.nid);
}

void launchIdeForSpie(AppState& app, const std::filesystem::path& ideExe) {
    if (app.host && app.dll.isRunning(app.host) && !app.dll.isPaused(app.host)) {
        app.dll.setPaused(app.host, 1);
        app.logger.write("Runtime pausado automaticamente para depuracao na IDE.");
    }
    app.logger.write("Abrindo projeto na IDE: " + ideExe.u8string());
    const std::wstring params = L"\"" + app.spiePath.wstring() + L"\"";
    ShellExecuteW(app.hwnd, L"open", ideExe.c_str(), params.c_str(), ideExe.parent_path().c_str(), SW_SHOWNORMAL);
    updateTrayTooltip(app);
}

void handleDebugInIde(AppState& app) {
    if (app.downloadingIde.load()) {
        MessageBoxW(app.hwnd, L"O download do ScriptPIE IDE ja esta em andamento. Aguarde a conclusao.",
                    L"ScriptPIE Runtime", MB_OK | MB_ICONINFORMATION);
        return;
    }

    const auto existingIde = findInstalledScriptPie(app.exeDir);
    if (!existingIde.empty()) {
        launchIdeForSpie(app, existingIde);
        return;
    }

    if (!app.githubRepo.empty()) {
        const std::wstring msg = L"O ScriptPIE IDE completo nao foi encontrado neste computador.\n\n"
            L"Deseja baixar automaticamente a ultima versao de:\nhttps://github.com/"
            + utf8ToWide(app.githubRepo) + L" ?";
        const int ans = MessageBoxW(app.hwnd, msg.c_str(), L"Depurar no ScriptPIE", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (ans == IDYES) {
            app.downloadingIde = true;
            app.logger.write("Iniciando download do ScriptPIE IDE de github.com/" + app.githubRepo);
            showTrayBalloon(app, L"ScriptPIE Runtime", L"Baixando o ScriptPIE IDE do GitHub…", NIIF_INFO);
            updateTrayTooltip(app);
            std::thread([&app] {
                std::filesystem::path ideExe;
                std::string err;
                const bool ok = downloadScriptPieFromGithub(app.githubRepo, ideExe, err);
                {
                    std::lock_guard lock(app.errorMutex);
                    app.downloadedIdePath = ok ? ideExe : std::filesystem::path();
                    app.downloadResultError = ok ? std::string() : err;
                }
                app.downloadingIde = false;
                PostMessageW(app.hwnd, WM_IDE_DOWNLOAD_DONE, ok ? 1 : 0, 0);
            }).detach();
            return;
        }
        if (ans == IDCANCEL) return;
    }

    // Fallback: let the user locate an existing ScriptPIE.exe manually
    const int pick = MessageBoxW(
        app.hwnd,
        app.githubRepo.empty()
            ? L"O ScriptPIE IDE nao foi encontrado automaticamente e nenhum repositorio GitHub foi configurado neste pacote.\n\nDeseja localizar o ScriptPIE.exe manualmente?"
            : L"Deseja localizar um ScriptPIE.exe ja existente neste computador?",
        L"Depurar no ScriptPIE",
        MB_YESNO | MB_ICONQUESTION);
    if (pick != IDYES) return;

    wchar_t fileBuf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app.hwnd;
    ofn.lpstrFilter = L"ScriptPIE IDE (ScriptPIE.exe)\0ScriptPIE.exe\0Executaveis (*.exe)\0*.exe\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Localizar ScriptPIE.exe";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        const std::filesystem::path chosen(fileBuf);
        saveIdePathToRegistry(chosen);
        launchIdeForSpie(app, chosen);
    }
}

void showTrayMenu(AppState& app) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    PieRuntimeStatus st{};
    if (app.host && app.dll.getStatus) app.dll.getStatus(app.host, &st);

    std::wstring statusText = utf8ToWide(app.spiePath.filename().u8string());
    if (st.state == 1) {
        wchar_t fpsBuf[48]{};
        if (st.measuredFps > 0.5) std::swprintf(fpsBuf, 48, L" — Executando (%.0f FPS)", st.measuredFps);
        else std::swprintf(fpsBuf, 48, L" — Executando");
        statusText += fpsBuf;
    } else if (st.state == 2) {
        statusText += L" — Pausado";
    } else if (st.state == 3) {
        statusText += L" — Erro";
    } else {
        statusText += L" — Parado";
    }

    AppendMenuW(menu, MF_STRING | MF_GRAYED, IDM_STATUS, statusText.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    if (st.state == 1) {
        AppendMenuW(menu, MF_STRING, IDM_PAUSE_RESUME, L"Pausar");
    } else if (st.state == 2) {
        AppendMenuW(menu, MF_STRING, IDM_PAUSE_RESUME, L"Continuar");
    } else {
        AppendMenuW(menu, MF_STRING, IDM_PAUSE_RESUME, L"Reiniciar");
    }

    const std::wstring logLabel = L"Ver Log (" + app.logger.path().filename().wstring() + L")";
    AppendMenuW(menu, MF_STRING, IDM_VIEW_LOG, logLabel.c_str());
    AppendMenuW(menu, MF_STRING, IDM_OPEN_FOLDER, L"Abrir pasta do aplicativo");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_DEBUG_IDE, L"Depurar no ScriptPIE…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Fechar");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(app.hwnd);
    const UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                    pt.x, pt.y, 0, app.hwnd, nullptr);
    DestroyMenu(menu);

    switch (cmd) {
        case IDM_PAUSE_RESUME:
            if (app.host) {
                if (app.dll.isRunning(app.host)) {
                    const bool nowPause = !app.dll.isPaused(app.host);
                    app.dll.setPaused(app.host, nowPause ? 1 : 0);
                    app.logger.write(nowPause ? "Execucao pausada pelo usuario." : "Execucao retomada pelo usuario.");
                } else {
                    char errBuf[512]{};
                    app.logger.write("Reiniciando execucao de " + app.spiePath.filename().u8string());
                    if (!app.dll.start(app.host, app.spiePath.u8string().c_str(), app.resourceRoot.u8string().c_str(), errBuf, sizeof(errBuf))) {
                        showTrayBalloon(app, L"Erro ao reiniciar", utf8ToWide(errBuf), NIIF_ERROR);
                    }
                }
                updateTrayTooltip(app);
            }
            break;
        case IDM_VIEW_LOG:
            if (!std::filesystem::exists(app.logger.path())) {
                app.logger.write("Arquivo de log aberto.");
            }
            ShellExecuteW(app.hwnd, L"open", app.logger.path().c_str(), nullptr, app.appDir.c_str(), SW_SHOWNORMAL);
            break;
        case IDM_OPEN_FOLDER:
            ShellExecuteW(app.hwnd, L"explore", app.appDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case IDM_DEBUG_IDE:
            handleDebugInIde(app);
            break;
        case IDM_EXIT:
            DestroyWindow(app.hwnd);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK trayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = gApp;
    switch (msg) {
        case WM_TIMER:
            if (wParam == POLL_TIMER_ID && app && app->host && app->dll.pollDevices) {
                app->dll.pollDevices(app->host);
                static int tickCount = 0;
                if (++tickCount >= 20) { // ~0.5s
                    tickCount = 0;
                    updateTrayTooltip(*app);
                }
            }
            return 0;

        case WM_HOTKEY:
            if (wParam == HOTKEY_EMERGENCY_STOP && app && app->host) {
                app->dll.stop(app->host);
                app->logger.write("Parada de emergencia global (Ctrl+Alt+F12) acionada.");
                showTrayBalloon(*app, L"ScriptPIE Runtime", L"Execucao interrompida por Ctrl+Alt+F12.", NIIF_WARNING);
                updateTrayTooltip(*app);
            }
            return 0;

        case WM_TRAYICON:
            if (!app) return 0;
            if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP || lParam == WM_CONTEXTMENU) {
                showTrayMenu(*app);
            } else if (lParam == WM_LBUTTONDBLCLK) {
                ShellExecuteW(hwnd, L"open", app->logger.path().c_str(), nullptr, app->appDir.c_str(), SW_SHOWNORMAL);
            }
            return 0;

        case WM_RUNTIME_STATE:
            if (app) {
                const int st = int(wParam);
                updateTrayTooltip(*app);
                if (st == 3) {
                    std::string errCopy;
                    {
                        std::lock_guard lock(app->errorMutex);
                        errCopy = app->lastErrorText;
                    }
                    showTrayBalloon(*app, utf8ToWide(app->appName + " — Erro"),
                                    utf8ToWide(errCopy.empty() ? "Veja o arquivo .log para detalhes." : errCopy),
                                    NIIF_ERROR);
                }
            }
            return 0;

        case WM_IDE_DOWNLOAD_DONE:
            if (app) {
                updateTrayTooltip(*app);
                if (wParam == 1) {
                    std::filesystem::path ideExe;
                    {
                        std::lock_guard lock(app->errorMutex);
                        ideExe = app->downloadedIdePath;
                    }
                    if (!ideExe.empty()) {
                        app->logger.write("ScriptPIE IDE baixado em: " + ideExe.u8string());
                        launchIdeForSpie(*app, ideExe);
                    }
                } else {
                    std::string err;
                    {
                        std::lock_guard lock(app->errorMutex);
                        err = app->downloadResultError;
                    }
                    app->logger.write("Falha ao baixar ScriptPIE IDE: " + err);
                    MessageBoxW(hwnd, utf8ToWide("Nao foi possivel baixar o ScriptPIE IDE:\n\n" + err).c_str(),
                                L"Depurar no ScriptPIE", MB_OK | MB_ICONERROR);
                }
            }
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void onRuntimeLog(void* userData, const char* utf8Msg) {
    auto* app = static_cast<AppState*>(userData);
    if (app && utf8Msg) app->logger.write(utf8Msg);
}

void onRuntimeState(void* userData, int state, const char* utf8Detail) {
    auto* app = static_cast<AppState*>(userData);
    if (!app) return;
    app->lastState = state;
    if (state == 3 && utf8Detail) {
        std::lock_guard lock(app->errorMutex);
        app->lastErrorText = utf8Detail;
    }
    if (app->hwnd) PostMessageW(app->hwnd, WM_RUNTIME_STATE, WPARAM(state), 0);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    AppState app;
    app.hInst = hInstance;
    gApp = &app;

    wchar_t exeBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    app.exePath = exeBuf;
    app.exeDir = app.exePath.parent_path();

    // Parse CLI arguments
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool resetExtract = false;
    bool extractOnly = false;
    int headlessCycles = 0;
    std::filesystem::path cliSpiePath;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--reset") {
            resetExtract = true;
        } else if (arg == L"--extract-only") {
            extractOnly = true;
        } else if (arg == L"--headless-cycles" && i + 1 < argc) {
            headlessCycles = _wtoi(argv[++i]);
        } else if (!arg.empty() && arg[0] != L'-' && cliSpiePath.empty()) {
            cliSpiePath = arg;
        }
    }
    if (argv) LocalFree(argv);

    // 1) Check for embedded PBND bundle
    pie::bundle::BundleManifest manifest;
    std::string bundleErr;
    const bool hasBundle = pie::bundle::readBundleManifest(app.exePath, manifest, bundleErr);
    if (!hasBundle && !bundleErr.empty()) {
        MessageBoxW(nullptr, utf8ToWide("Pacote corrompido: " + bundleErr).c_str(),
                    L"ScriptPIE Runtime", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (hasBundle) {
        app.appName = manifest.appName.empty() ? wideToUtf8(app.exePath.stem().wstring()) : manifest.appName;
        app.githubRepo = manifest.githubRepo;
        app.appDir = app.exeDir / utf8ToWide(app.appName);
        app.resourceRoot = app.appDir;
        app.spiePath = app.appDir / utf8ToWide(manifest.entrySpie);
        app.logger.setPath(app.appDir / utf8ToWide(app.appName + ".log"));

        pie::bundle::ExtractStats stats;
        std::string extractErr;
        if (!pie::bundle::extractBundleToFolder(app.exePath, manifest, app.appDir, resetExtract, stats, extractErr)) {
            MessageBoxW(nullptr, utf8ToWide("Falha ao extrair aplicativo:\n" + extractErr).c_str(),
                        L"ScriptPIE Runtime", MB_OK | MB_ICONERROR);
            return 1;
        }
        app.logger.write("ScriptPIE Runtime v" + std::string(SCRIPTPIE_VERSION_STRING)
            + " iniciado (extraidos=" + std::to_string(stats.extracted)
            + ", preservados=" + std::to_string(stats.skippedExisting) + ").");

        if (extractOnly) return 0;
    } else {
        if (cliSpiePath.empty()) {
            const auto sameNameSpie = app.exeDir / (app.exePath.stem().wstring() + L".spie");
            std::error_code ec;
            if (std::filesystem::is_regular_file(sameNameSpie, ec)) {
                cliSpiePath = sameNameSpie;
            } else {
                wchar_t pickBuf[MAX_PATH]{};
                OPENFILENAMEW ofn{};
                ofn.lStructSize = sizeof(ofn);
                ofn.lpstrFilter = L"Projeto ScriptPIE (*.spie)\0*.spie\0Todos os arquivos (*.*)\0*.*\0";
                ofn.lpstrFile = pickBuf;
                ofn.nMaxFile = MAX_PATH;
                ofn.lpstrTitle = L"Executar projeto ScriptPIE (.spie)";
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                if (!GetOpenFileNameW(&ofn)) return 0;
                cliSpiePath = pickBuf;
            }
        }
        app.spiePath = std::filesystem::absolute(cliSpiePath);
        app.appDir = app.spiePath.parent_path();
        app.resourceRoot = app.exeDir;
        app.appName = wideToUtf8(app.spiePath.stem().wstring());
        app.logger.setPath(app.appDir / utf8ToWide(app.appName + ".log"));
        app.logger.write("ScriptPIE Runtime v" + std::string(SCRIPTPIE_VERSION_STRING) + " iniciado em modo direto: " + app.spiePath.u8string());
    }

    // 2) Locate and load pie_runtime.dll
    std::error_code ec;
    const std::filesystem::path appLibDir = app.appDir / L"Library";
    const std::filesystem::path exeLibDir = app.exeDir / L"Library";
    std::filesystem::path runtimeDllPath;
    std::filesystem::path dllDir;

    if (hasBundle) {
        runtimeDllPath = app.appDir / std::filesystem::u8path(pie::bundle::RuntimeLibraryEntry);
        dllDir = appLibDir;
    } else if (std::filesystem::is_regular_file(exeLibDir / L"pie_runtime.dll", ec)) {
        runtimeDllPath = exeLibDir / L"pie_runtime.dll";
        dllDir = exeLibDir;
    } else if (std::filesystem::is_regular_file(app.exeDir / L"pie_runtime.dll", ec)) {
        runtimeDllPath = app.exeDir / L"pie_runtime.dll";
        dllDir = app.exeDir;
    } else {
        const std::string msg = "pie_runtime.dll nao encontrada em Library/.";
        app.logger.write("ERRO: " + msg);
        if (headlessCycles <= 0) MessageBoxW(nullptr, utf8ToWide(msg).c_str(), L"ScriptPIE Runtime", MB_OK | MB_ICONERROR);
        return 1;
    }

    SetDllDirectoryW(dllDir.c_str());
    std::string dllErr;
    if (!app.dll.load(runtimeDllPath, dllErr)) {
        app.logger.write("ERRO: " + dllErr);
        if (headlessCycles <= 0) MessageBoxW(nullptr, utf8ToWide(dllErr).c_str(), L"ScriptPIE Runtime", MB_OK | MB_ICONERROR);
        return 1;
    }

    // 3) Headless test mode (--headless-cycles N)
    if (headlessCycles > 0) {
        char errBuf[512]{};
        const int ok = app.dll.runCyclesSync(
            app.spiePath.u8string().c_str(),
            app.resourceRoot.u8string().c_str(),
            headlessCycles,
            &onRuntimeLog,
            &app,
            errBuf,
            sizeof(errBuf));
        if (!ok) {
            app.logger.write(std::string("ERRO headless: ") + errBuf);
            return 1;
        }
        app.logger.write("Execucao headless concluida (" + std::to_string(headlessCycles) + " ciclos).");
        return 0;
    }

    // 4) Create hidden Win32 window + System Tray icon + Ctrl+Alt+F12 emergency stop
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = trayWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"ScriptPIERuntimeTrayClass";
    RegisterClassExW(&wc);

    app.hwnd = CreateWindowExW(0, wc.lpszClassName, utf8ToWide(app.appName).c_str(),
                               0, 0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);
    if (!app.hwnd) return 1;

    RegisterHotKey(app.hwnd, HOTKEY_EMERGENCY_STOP, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F12);

    HICON hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(101));
    if (!hIcon) hIcon = LoadIconW(nullptr, IDI_APPLICATION);

    app.nid.cbSize = sizeof(app.nid);
    app.nid.hWnd = app.hwnd;
    app.nid.uID = 1;
    app.nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    app.nid.uCallbackMessage = WM_TRAYICON;
    app.nid.hIcon = hIcon;
    wcsncpy(app.nid.szTip, utf8ToWide(app.appName + " — Iniciando…").c_str(), 127);
    app.trayAdded = (Shell_NotifyIconW(NIM_ADD, &app.nid) != FALSE);

    app.host = app.dll.create(app.hwnd, &onRuntimeLog, &onRuntimeState, &app);
    if (!app.host) {
        app.logger.write("ERRO: Falha ao criar motor de execucao.");
        Shell_NotifyIconW(NIM_DELETE, &app.nid);
        return 1;
    }

    char errBuf[512]{};
    if (!app.dll.start(app.host, app.spiePath.u8string().c_str(), app.resourceRoot.u8string().c_str(), errBuf, sizeof(errBuf))) {
        showTrayBalloon(app, utf8ToWide(app.appName + " — Erro ao iniciar"), utf8ToWide(errBuf), NIIF_ERROR);
    }
    updateTrayTooltip(app);

    SetTimer(app.hwnd, POLL_TIMER_ID, 25, nullptr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    KillTimer(app.hwnd, POLL_TIMER_ID);
    UnregisterHotKey(app.hwnd, HOTKEY_EMERGENCY_STOP);
    if (app.host) {
        app.dll.stop(app.host);
        app.dll.destroy(app.host);
        app.host = nullptr;
    }
    if (app.trayAdded) {
        Shell_NotifyIconW(NIM_DELETE, &app.nid);
        app.trayAdded = false;
    }
    app.logger.write("ScriptPIE Runtime encerrado.");
    return 0;
}
