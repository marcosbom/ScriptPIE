#include "WindowsBluetooth.h"
#include <bluetoothapis.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <set>
#include <vector>

namespace pie {
namespace {

// {00001124-0000-1000-8000-00805F9B34FB} — HumanInterfaceDeviceServiceClass_UUID
constexpr GUID HidServiceGuid = {
    0x00001124, 0x0000, 0x1000, {0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB}
};

constexpr DWORD ServiceEnableFlag = 0x01; // BLUETOOTH_SERVICE_ENABLE

std::string wideToUtf8(const wchar_t* text) {
    if (!text || !text[0]) return {};
    const int len = int(std::wcslen(text));
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, len, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) return {};
    std::string out(size_t(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, len, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::string winErrorText(DWORD code) {
    if (code == 0) return {};
    wchar_t* msg = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD n = FormatMessageW(flags, nullptr, code, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::string text;
    if (n > 0 && msg) {
        text = wideToUtf8(msg);
        while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ')) {
            text.pop_back();
        }
        LocalFree(msg);
    }
    if (text.empty()) return "Windows " + std::to_string(code);
    return text + " (Windows " + std::to_string(code) + ")";
}

std::array<uint8_t, 6> toRgArray(const BLUETOOTH_ADDRESS& addr) noexcept {
    std::array<uint8_t, 6> out{};
    std::memcpy(out.data(), addr.rgBytes, 6);
    return out;
}

BLUETOOTH_ADDRESS fromRgArray(const std::array<uint8_t, 6>& rg) noexcept {
    BLUETOOTH_ADDRESS addr{};
    std::memcpy(addr.rgBytes, rg.data(), 6);
    return addr;
}

struct RadioHandle {
    HANDLE value = nullptr;
    ~RadioHandle() {
        if (value) CloseHandle(value);
    }
    explicit operator bool() const noexcept { return value != nullptr; }
};

} // namespace

struct WindowsBluetoothManager::Api {
    HMODULE module = nullptr;

    using FnFindFirstRadio = HBLUETOOTH_RADIO_FIND(WINAPI*)(BLUETOOTH_FIND_RADIO_PARAMS*, HANDLE*);
    using FnFindRadioClose = WINBOOL(WINAPI*)(HBLUETOOTH_RADIO_FIND);
    using FnGetRadioInfo = DWORD(WINAPI*)(HANDLE, PBLUETOOTH_RADIO_INFO);
    using FnFindFirstDevice = HBLUETOOTH_DEVICE_FIND(WINAPI*)(BLUETOOTH_DEVICE_SEARCH_PARAMS*, BLUETOOTH_DEVICE_INFO*);
    using FnFindNextDevice = WINBOOL(WINAPI*)(HBLUETOOTH_DEVICE_FIND, BLUETOOTH_DEVICE_INFO*);
    using FnFindDeviceClose = WINBOOL(WINAPI*)(HBLUETOOTH_DEVICE_FIND);
    using FnGetDeviceInfo = DWORD(WINAPI*)(HANDLE, BLUETOOTH_DEVICE_INFO*);
    using FnRemoveDevice = DWORD(WINAPI*)(BLUETOOTH_ADDRESS*);
    using FnSetServiceState = DWORD(WINAPI*)(HANDLE, const BLUETOOTH_DEVICE_INFO*, const GUID*, DWORD);
    using FnRegisterAuthEx = DWORD(WINAPI*)(const BLUETOOTH_DEVICE_INFO*, HBLUETOOTH_AUTHENTICATION_REGISTRATION*, PFN_AUTHENTICATION_CALLBACK_EX, PVOID);
    using FnUnregisterAuth = WINBOOL(WINAPI*)(HBLUETOOTH_AUTHENTICATION_REGISTRATION);
    using FnSendAuthResponseEx = DWORD(WINAPI*)(HANDLE, PBLUETOOTH_AUTHENTICATE_RESPONSE);
    using FnAuthenticateDevice = DWORD(WINAPI*)(HWND, HANDLE, BLUETOOTH_DEVICE_INFO*, PWSTR, ULONG);
    using FnAuthenticateDeviceEx = DWORD(WINAPI*)(HWND, HANDLE, BLUETOOTH_DEVICE_INFO*, PBLUETOOTH_OOB_DATA_INFO, BLUETOOTH_AUTHENTICATION_REQUIREMENTS);

    FnFindFirstRadio findFirstRadio = nullptr;
    FnFindRadioClose findRadioClose = nullptr;
    FnGetRadioInfo getRadioInfo = nullptr;
    FnFindFirstDevice findFirstDevice = nullptr;
    FnFindNextDevice findNextDevice = nullptr;
    FnFindDeviceClose findDeviceClose = nullptr;
    FnGetDeviceInfo getDeviceInfo = nullptr;
    FnRemoveDevice removeDevice = nullptr;
    FnSetServiceState setServiceState = nullptr;
    FnRegisterAuthEx registerAuthEx = nullptr;
    FnUnregisterAuth unregisterAuth = nullptr;
    FnSendAuthResponseEx sendAuthResponseEx = nullptr;
    FnAuthenticateDevice authenticateDevice = nullptr;
    FnAuthenticateDeviceEx authenticateDeviceEx = nullptr;

    Api() {
        module = LoadLibraryW(L"bthprops.cpl");
        if (!module) return;
        auto load = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::decay_t<decltype(fn)>>(GetProcAddress(module, name));
        };
        load(findFirstRadio, "BluetoothFindFirstRadio");
        load(findRadioClose, "BluetoothFindRadioClose");
        load(getRadioInfo, "BluetoothGetRadioInfo");
        load(findFirstDevice, "BluetoothFindFirstDevice");
        load(findNextDevice, "BluetoothFindNextDevice");
        load(findDeviceClose, "BluetoothFindDeviceClose");
        load(getDeviceInfo, "BluetoothGetDeviceInfo");
        load(removeDevice, "BluetoothRemoveDevice");
        load(setServiceState, "BluetoothSetServiceState");
        load(registerAuthEx, "BluetoothRegisterForAuthenticationEx");
        load(unregisterAuth, "BluetoothUnregisterAuthentication");
        load(sendAuthResponseEx, "BluetoothSendAuthenticationResponseEx");
        load(authenticateDevice, "BluetoothAuthenticateDevice");
        load(authenticateDeviceEx, "BluetoothAuthenticateDeviceEx");
    }

    ~Api() {
        if (module) FreeLibrary(module);
    }

    bool ready() const noexcept {
        return module && findFirstRadio && findRadioClose && getRadioInfo &&
               findFirstDevice && findNextDevice && findDeviceClose &&
               removeDevice && setServiceState;
    }

    bool canAuthenticate() const noexcept {
        return ready() && (authenticateDevice != nullptr || (registerAuthEx && unregisterAuth && sendAuthResponseEx && authenticateDeviceEx));
    }

    bool openPrimaryRadio(RadioHandle& radio, BLUETOOTH_RADIO_INFO& info) const {
        if (!ready()) return false;
        BLUETOOTH_FIND_RADIO_PARAMS params{};
        params.dwSize = sizeof(params);
        HANDLE h = nullptr;
        HBLUETOOTH_RADIO_FIND finder = findFirstRadio(&params, &h);
        if (!finder) return false;
        findRadioClose(finder);
        if (!h) return false;
        radio.value = h;
        info = {};
        info.dwSize = sizeof(info);
        if (getRadioInfo(radio.value, &info) != ERROR_SUCCESS) {
            return false;
        }
        return true;
    }

    std::vector<BLUETOOTH_DEVICE_INFO> queryDevices(HANDLE radio, bool issueInquiry, uint8_t multiplier) const {
        std::vector<BLUETOOTH_DEVICE_INFO> out;
        if (!ready()) return out;
        BLUETOOTH_DEVICE_SEARCH_PARAMS sp{};
        sp.dwSize = sizeof(sp);
        sp.fReturnAuthenticated = TRUE;
        sp.fReturnRemembered = TRUE;
        sp.fReturnUnknown = issueInquiry ? TRUE : FALSE;
        sp.fReturnConnected = TRUE;
        sp.fIssueInquiry = issueInquiry ? TRUE : FALSE;
        sp.cTimeoutMultiplier = issueInquiry ? multiplier : 0;
        sp.hRadio = radio;

        BLUETOOTH_DEVICE_INFO di{};
        di.dwSize = sizeof(di);
        HBLUETOOTH_DEVICE_FIND finder = findFirstDevice(&sp, &di);
        if (!finder) return out;
        do {
            out.push_back(di);
            di = {};
            di.dwSize = sizeof(di);
        } while (findNextDevice(finder, &di));
        findDeviceClose(finder);
        return out;
    }

    // Live radio inquiry ONLY: excludes remembered/authenticated/connected cache entries so offline
    // previously-paired Wiimotes never hijack scans or mask other controllers in pairing mode.
    std::vector<BLUETOOTH_DEVICE_INFO> queryUnknownAdvertisingDevices(HANDLE radio, uint8_t multiplier) const {
        std::vector<BLUETOOTH_DEVICE_INFO> out;
        if (!ready()) return out;
        BLUETOOTH_DEVICE_SEARCH_PARAMS sp{};
        sp.dwSize = sizeof(sp);
        sp.fReturnAuthenticated = FALSE;
        sp.fReturnRemembered = FALSE;
        sp.fReturnUnknown = TRUE;
        sp.fReturnConnected = FALSE;
        sp.fIssueInquiry = TRUE;
        sp.cTimeoutMultiplier = multiplier;
        sp.hRadio = radio;

        BLUETOOTH_DEVICE_INFO di{};
        di.dwSize = sizeof(di);
        HBLUETOOTH_DEVICE_FIND finder = findFirstDevice(&sp, &di);
        if (!finder) return out;
        do {
            out.push_back(di);
            di = {};
            di.dwSize = sizeof(di);
        } while (findNextDevice(finder, &di));
        findDeviceClose(finder);
        return out;
    }

    bool isDeviceConnectedNow(HANDLE radio, BTH_ADDR addr, BLUETOOTH_DEVICE_INFO* outInfo = nullptr) const {
        if (!ready()) return false;
        if (getDeviceInfo) {
            BLUETOOTH_DEVICE_INFO info{};
            info.dwSize = sizeof(info);
            info.Address.ullLong = addr;
            if (getDeviceInfo(radio, &info) == ERROR_SUCCESS) {
                if (outInfo) *outInfo = info;
                return info.fConnected != FALSE;
            }
        }
        const auto known = queryDevices(radio, false, 0);
        for (const auto& d : known) {
            if (d.Address.ullLong == addr) {
                if (outInfo) *outInfo = d;
                return d.fConnected != FALSE;
            }
        }
        return false;
    }

    bool waitUntilConnected(HANDLE radio, BLUETOOTH_DEVICE_INFO& dev, int maxMs, const std::atomic<bool>& cancel) const {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxMs);
        while (!cancel.load() && std::chrono::steady_clock::now() < deadline) {
            if (isDeviceConnectedNow(radio, dev.Address.ullLong, &dev)) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return !cancel.load() && isDeviceConnectedNow(radio, dev.Address.ullLong, &dev);
    }

    struct AuthContext {
        const Api* api = nullptr;
        HANDLE radio = nullptr;
        BTH_ADDR targetAddr = 0;
        std::array<uint8_t, BTH_MAX_PIN_SIZE> pin{};
        uint8_t pinLength = 0;
        bool callbackInvoked = false;
        DWORD responseStatus = ERROR_SUCCESS;
    };

    static WINBOOL CALLBACK authCallback(LPVOID pvParam, PBLUETOOTH_AUTHENTICATION_CALLBACK_PARAMS params) {
        auto* ctx = static_cast<AuthContext*>(pvParam);
        if (!ctx || !ctx->api || !params) return FALSE;
        if (ctx->targetAddr != 0 && params->deviceInfo.Address.ullLong != ctx->targetAddr) return FALSE;
        ctx->callbackInvoked = true;
        BLUETOOTH_AUTHENTICATE_RESPONSE resp{};
        resp.bthAddressRemote = params->deviceInfo.Address;
        resp.authMethod = params->authenticationMethod;
        if (params->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_LEGACY) {
            resp.pinInfo.pinLength = ctx->pinLength;
            if (ctx->pinLength > 0) {
                std::memcpy(resp.pinInfo.pin, ctx->pin.data(), ctx->pinLength);
            }
        } else if (params->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_NUMERIC_COMPARISON) {
            resp.numericCompInfo.NumericValue = params->Numeric_Value;
        } else if (params->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_PASSKEY) {
            resp.passkeyInfo.passkey = params->Passkey;
        }
        resp.negativeResponse = FALSE;
        ctx->responseStatus = ctx->api->sendAuthResponseEx(nullptr, &resp);
        return TRUE;
    }

    DWORD authenticateBinaryPin(HANDLE radio, BLUETOOTH_DEVICE_INFO& dev, const uint8_t* pin, size_t pinLen) const {
        if (!canAuthenticate()) return ERROR_NOT_SUPPORTED;
        // Prefer legacy transparent BluetoothAuthenticateDevice for binary Wiimote PINs (Dolphin IOWin pattern):
        // it passes the exact ulPasskeyLength (supporting embedded 0x00 bytes) without hanging on Win10 SSP UI.
        if (authenticateDevice && pin && pinLen > 0 && pinLen <= BTH_MAX_PIN_SIZE) {
            std::array<WCHAR, BTH_MAX_PIN_SIZE> widePin{};
            for (size_t i = 0; i < pinLen; ++i) widePin[i] = static_cast<WCHAR>(pin[i]);
            const DWORD err = authenticateDevice(nullptr, radio, &dev, widePin.data(), DWORD(pinLen));
            if (err == ERROR_NO_MORE_ITEMS) return ERROR_SUCCESS;
            if (err != ERROR_NOT_SUPPORTED && err != ERROR_INVALID_PARAMETER) return err;
        }
        if (!registerAuthEx || !unregisterAuth || !sendAuthResponseEx || !authenticateDeviceEx) {
            return ERROR_NOT_SUPPORTED;
        }
        AuthContext ctx{};
        ctx.api = this;
        ctx.radio = radio;
        ctx.targetAddr = dev.Address.ullLong;
        ctx.pinLength = static_cast<uint8_t>(std::min<size_t>(pinLen, BTH_MAX_PIN_SIZE));
        if (ctx.pinLength > 0 && pin) {
            std::memcpy(ctx.pin.data(), pin, ctx.pinLength);
        }

        HBLUETOOTH_AUTHENTICATION_REGISTRATION reg = nullptr;
        const DWORD regErr = registerAuthEx(nullptr, &reg, &Api::authCallback, &ctx);
        if (regErr != ERROR_SUCCESS) return regErr;

        const DWORD authErr = authenticateDeviceEx(nullptr, radio, &dev, nullptr, MITMProtectionNotRequired);
        unregisterAuth(reg);

        if (authErr == ERROR_NO_MORE_ITEMS) return ERROR_SUCCESS;
        return authErr;
    }

    DWORD enableHidServiceWithRetry(HANDLE radio, BLUETOOTH_DEVICE_INFO& dev, const std::atomic<bool>& cancel) const {
        if (!ready()) return ERROR_NOT_SUPPORTED;
        DWORD lastErr = ERROR_SUCCESS;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (cancel.load()) return ERROR_CANCELLED;
            lastErr = setServiceState(radio, &dev, &HidServiceGuid, ServiceEnableFlag);
            if (lastErr == ERROR_SUCCESS || lastErr == ERROR_SERVICE_ALREADY_RUNNING) {
                return ERROR_SUCCESS;
            }
            if (attempt < 2) {
                for (int step = 0; step < 5 && !cancel.load(); ++step) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
            }
        }
        return lastErr;
    }
};

WindowsBluetoothManager::WindowsBluetoothManager() : api_(std::make_unique<Api>()) {
    refresh();
}

WindowsBluetoothManager::~WindowsBluetoothManager() {
    cancelAll();
}

bool WindowsBluetoothManager::apiLoaded() const noexcept {
    return api_ && api_->ready();
}

BluetoothSnapshot WindowsBluetoothManager::snapshot() const {
    std::lock_guard lock(stateMutex_);
    return state_;
}

void WindowsBluetoothManager::stopWorkerLocked() noexcept {
    cancel_.store(true);
    if (worker_.joinable()) {
        worker_.join();
    }
    cancel_.store(false);
}

void WindowsBluetoothManager::cancelAll() noexcept {
    std::lock_guard wlock(workerMutex_);
    stopWorkerLocked();
    std::lock_guard slock(stateMutex_);
    if (state_.busy) {
        state_.busy = false;
        state_.status = state_.available ? "Idle" : "Unavailable";
    }
}

void WindowsBluetoothManager::refreshLocked(bool issueInquiry, uint8_t inquiryMultiplier) {
    RadioHandle radio;
    BLUETOOTH_RADIO_INFO radioInfo{};
    if (!api_ || !api_->openPrimaryRadio(radio, radioInfo)) {
        std::lock_guard lock(stateMutex_);
        state_.available = false;
        state_.radioName.clear();
        state_.radioAddress.clear();
        state_.devices.clear();
        if (!state_.busy) {
            state_.status = "Unavailable";
            state_.lastMessage = "Nenhum radio Bluetooth ativo encontrado.";
        }
        return;
    }

    const auto rawDevices = api_->queryDevices(radio.value, issueInquiry, inquiryMultiplier);
    std::vector<BluetoothDeviceSnapshot> list;
    list.reserve(rawDevices.size());
    for (const auto& d : rawDevices) {
        BluetoothDeviceSnapshot item;
        item.name = wideToUtf8(d.szName);
        item.address = formatBluetoothAddress(toRgArray(d.Address));
        if (item.name.empty()) item.name = item.address;
        item.connected = d.fConnected != FALSE;
        item.remembered = d.fRemembered != FALSE;
        item.authenticated = d.fAuthenticated != FALSE;
        item.classOfDevice = int64_t(d.ulClassofDevice);
        list.push_back(std::move(item));
    }
    std::sort(list.begin(), list.end(), [](const BluetoothDeviceSnapshot& a, const BluetoothDeviceSnapshot& b) {
        if (a.connected != b.connected) return a.connected > b.connected;
        return a.address < b.address;
    });

    std::lock_guard lock(stateMutex_);
    state_.available = true;
    state_.radioName = wideToUtf8(radioInfo.szName);
    state_.radioAddress = formatBluetoothAddress(toRgArray(radioInfo.address));
    state_.devices = std::move(list);
    if (!state_.busy && state_.status == "Unavailable") {
        state_.status = "Idle";
    }
}

void WindowsBluetoothManager::refresh() {
    refreshLocked(false, 0);
}

bool WindowsBluetoothManager::startScan(int timeoutSeconds) {
    std::lock_guard wlock(workerMutex_);
    stopWorkerLocked();
    refreshLocked(false, 0);
    {
        std::lock_guard slock(stateMutex_);
        if (!state_.available) {
            state_.status = "Unavailable";
            state_.lastError = "Radio Bluetooth indisponivel.";
            return false;
        }
        state_.busy = true;
        state_.status = "Scanning";
        state_.lastError.clear();
        state_.lastMessage = "Buscando dispositivos Bluetooth...";
    }
    worker_ = std::thread([this, timeoutSeconds] { runScan(timeoutSeconds); });
    return true;
}

void WindowsBluetoothManager::stopScan() {
    // Never block the 60 FPS Loop waiting for an in-flight Bluetooth HCI call; signal cancellation immediately.
    cancel_.store(true);
    std::lock_guard slock(stateMutex_);
    if (state_.busy) {
        state_.lastMessage = "Cancelando operacao Bluetooth...";
    } else {
        state_.status = state_.available ? "Idle" : "Unavailable";
        state_.lastMessage = "Operacao Bluetooth cancelada.";
    }
}

void WindowsBluetoothManager::runScan(int timeoutSeconds) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);
    while (!cancel_.load() && std::chrono::steady_clock::now() < deadline) {
        refreshLocked(true, 2); // ~2.56s inquiry step
    }
    std::lock_guard slock(stateMutex_);
    state_.busy = false;
    if (cancel_.load()) {
        state_.status = state_.available ? "Idle" : "Unavailable";
        state_.lastMessage = "Busca cancelada.";
    } else {
        state_.status = state_.available ? "Done" : "Unavailable";
        state_.lastMessage = "Busca concluida (" + std::to_string(state_.devices.size()) + " dispositivo(s)).";
    }
}

bool WindowsBluetoothManager::pairWiimote(const std::string& mode, int timeoutSeconds) {
    std::lock_guard wlock(workerMutex_);
    stopWorkerLocked();
    refreshLocked(false, 0);
    {
        std::lock_guard slock(stateMutex_);
        if (!state_.available || !api_->canAuthenticate()) {
            state_.status = "Unavailable";
            state_.lastError = "Radio Bluetooth ou API de autenticacao indisponivel.";
            return false;
        }
        state_.busy = true;
        state_.status = "Scanning";
        state_.lastError.clear();
        if (mode == "sync") {
            state_.lastMessage = "Procurando Wiimote... Aperte o botao vermelho SYNC.";
        } else if (mode == "1+2") {
            state_.lastMessage = "Procurando Wiimote... Segure os botoes 1 + 2.";
        } else {
            state_.lastMessage = "Procurando Wiimote... Aperte SYNC (permanente) ou 1+2 (temporario).";
        }
    }
    worker_ = std::thread([this, mode, timeoutSeconds] { runPairWiimote(mode, timeoutSeconds); });
    return true;
}

void WindowsBluetoothManager::runPairWiimote(std::string mode, int timeoutSeconds) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);
    RadioHandle radio;
    BLUETOOTH_RADIO_INFO radioInfo{};
    if (!api_ || !api_->openPrimaryRadio(radio, radioInfo)) {
        std::lock_guard slock(stateMutex_);
        state_.busy = false;
        state_.available = false;
        state_.status = "Error";
        state_.lastError = "Radio Bluetooth nao disponivel.";
        state_.lastMessage = state_.lastError;
        return;
    }

    const auto hostRg = toRgArray(radioInfo.address);
    const auto hostPin = wiimotePinFromRgBytes(hostRg);
    bool paired = false;
    std::string finalMsg;
    std::string finalErr;

    // Record Wiimotes already connected before this scan, and purge stale offline unauthenticated
    // remnants (left over from previous temporary 1+2 sessions) so they neither hijack scans nor
    // leave dead BTHENUM HID nodes occupying the first Wii Remote slot.
    std::set<BTH_ADDR> connectedBefore;
    {
        const auto initialKnown = api_->queryDevices(radio.value, false, 0);
        for (auto d : initialKnown) {
            const std::string name = wideToUtf8(d.szName);
            if (!isWiimoteBluetoothName(name, d.ulClassofDevice)) continue;
            if (d.fConnected != FALSE) {
                connectedBefore.insert(d.Address.ullLong);
            } else if (d.fRemembered != FALSE && d.fAuthenticated == FALSE) {
                api_->removeDevice(&d.Address);
            }
        }
    }
    refreshLocked(false, 0);

    std::set<BTH_ADDR> attemptedFailed;

    while (!cancel_.load() && std::chrono::steady_clock::now() < deadline) {
        // 1) Check whether a previously-bonded offline Wiimote just reconnected (e.g., user pressed A).
        {
            const auto knownNow = api_->queryDevices(radio.value, false, 0);
            for (auto d : knownNow) {
                const std::string name = wideToUtf8(d.szName);
                if (!isWiimoteBluetoothName(name, d.ulClassofDevice)) continue;
                if (d.fConnected != FALSE && !connectedBefore.count(d.Address.ullLong)) {
                    api_->enableHidServiceWithRetry(radio.value, d, cancel_);
                    if (api_->isDeviceConnectedNow(radio.value, d.Address.ullLong, &d)) {
                        paired = true;
                        finalMsg = "Wiimote conectado: " + name + " (" + formatBluetoothAddress(toRgArray(d.Address)) + ")";
                        break;
                    }
                }
            }
            if (paired) break;
        }

        // 2) Issue a LIVE-ONLY inquiry for unknown advertising Wiimotes (flashing SYNC or 1+2).
        const auto unknown = api_->queryUnknownAdvertisingDevices(radio.value, 2);
        if (cancel_.load()) break;

        const BLUETOOTH_DEVICE_INFO* candidate = nullptr;
        for (const auto& d : unknown) {
            const std::string name = wideToUtf8(d.szName);
            if (!isWiimoteBluetoothName(name, d.ulClassofDevice)) continue;
            if (!attemptedFailed.count(d.Address.ullLong)) {
                candidate = &d;
                break;
            }
        }
        if (!candidate) {
            // If only previously-failed advertising Wiimote(s) are visible, allow retrying them.
            for (const auto& d : unknown) {
                const std::string name = wideToUtf8(d.szName);
                if (!isWiimoteBluetoothName(name, d.ulClassofDevice)) continue;
                candidate = &d;
                break;
            }
        }
        if (!candidate) continue;

        BLUETOOTH_DEVICE_INFO target = *candidate;
        const std::string devName = wideToUtf8(target.szName);
        const auto devRg = toRgArray(target.Address);
        const std::string devMac = formatBluetoothAddress(devRg);
        // Per WiiBrew / Dolphin:
        // - Red SYNC button (permanent bond): PIN = local PC Bluetooth adapter MAC reversed (hostPin).
        // - 1 + 2 buttons (temporary): PIN = Wiimote's own MAC reversed (devPin).
        const auto devPin = wiimotePinFromRgBytes(devRg);

        {
            std::lock_guard slock(stateMutex_);
            state_.status = "Pairing";
            state_.lastMessage = "Encontrado " + devName + " (" + devMac + "). Autenticando...";
        }

        DWORD syncErr = ERROR_GEN_FAILURE;
        DWORD oneTwoErr = ERROR_GEN_FAILURE;
        DWORD authErr = ERROR_GEN_FAILURE;
        std::string usedMode;

        if (mode == "sync" || mode == "auto") {
            {
                std::lock_guard slock(stateMutex_);
                state_.lastMessage = "Autenticando " + devName + " (SYNC)...";
            }
            syncErr = api_->authenticateBinaryPin(radio.value, target, hostPin.data(), hostPin.size());
            if (syncErr == ERROR_SUCCESS) {
                authErr = ERROR_SUCCESS;
                usedMode = "SYNC";
            }
        }

        if (authErr != ERROR_SUCCESS && !cancel_.load() && (mode == "1+2" || mode == "auto")) {
            if (mode == "auto") {
                std::lock_guard slock(stateMutex_);
                state_.lastMessage = "SYNC falhou (" + std::to_string(syncErr) + "); tentando 1+2 em " + devName + "...";
            } else {
                std::lock_guard slock(stateMutex_);
                state_.lastMessage = "Autenticando " + devName + " (1+2)...";
            }
            api_->removeDevice(&target.Address);
            target.fRemembered = FALSE;
            target.fAuthenticated = FALSE;
            oneTwoErr = api_->authenticateBinaryPin(radio.value, target, devPin.data(), devPin.size());
            if (oneTwoErr == ERROR_SUCCESS) {
                authErr = ERROR_SUCCESS;
                usedMode = "1+2";
            }
        }

        if (cancel_.load()) break;

        if (authErr == ERROR_SUCCESS) {
            {
                std::lock_guard slock(stateMutex_);
                state_.lastMessage = "Ativando driver HID em " + devName + "...";
            }
            const DWORD hidErr = api_->enableHidServiceWithRetry(radio.value, target, cancel_);
            if (hidErr == ERROR_SUCCESS) {
                const bool liveConnected = api_->waitUntilConnected(radio.value, target, 3500, cancel_);
                paired = true;
                if (liveConnected) {
                    finalMsg = "Wiimote conectado (" + usedMode + "): " + devName + " (" + devMac + ")";
                } else {
                    finalMsg = "Wiimote pareado (" + usedMode + "): " + devName + " (" + devMac + "). Aperte um botao para ligar.";
                }
                break;
            }
            finalErr = "Autenticado (" + usedMode + "), mas falhou ao ativar HID: " + winErrorText(hidErr);
            attemptedFailed.insert(target.Address.ullLong);
        } else {
            // Final fallback for 1+2 mode on stacks/clones that connect HID without legacy bonding.
            // IMPORTANT: BluetoothSetServiceState often returns ERROR_SUCCESS even for offline devices,
            // so we MUST verify fConnected == TRUE via BluetoothGetDeviceInfo before reporting success.
            if (mode == "1+2" || mode == "auto") {
                {
                    std::lock_guard slock(stateMutex_);
                    state_.lastMessage = "Tentando conexao HID direta em " + devName + "...";
                }
                api_->removeDevice(&target.Address);
                target.fRemembered = FALSE;
                target.fAuthenticated = FALSE;
                const DWORD hidErr = api_->enableHidServiceWithRetry(radio.value, target, cancel_);
                if (hidErr == ERROR_SUCCESS) {
                    {
                        std::lock_guard slock(stateMutex_);
                        state_.lastMessage = "Aguardando resposta HID de " + devName + "...";
                    }
                    if (api_->waitUntilConnected(radio.value, target, 3500, cancel_)) {
                        paired = true;
                        finalMsg = "Wiimote conectado (HID direto): " + devName + " (" + devMac + ")";
                        break;
                    }
                    // Do not leave a dead unauthenticated HID ghost behind when the controller never connected.
                    api_->removeDevice(&target.Address);
                    finalErr = "Wiimote " + devName + " (" + devMac + ") nao conectou (SYNC=" + std::to_string(syncErr) +
                               ", 1+2=" + std::to_string(oneTwoErr) + ", HID sem resposta).";
                } else {
                    finalErr = "Falha em " + devName + " (" + devMac + "): SYNC=" + std::to_string(syncErr) +
                               ", 1+2=" + std::to_string(oneTwoErr) + ", HID=" + std::to_string(hidErr) + ".";
                }
            } else {
                finalErr = "Falha ao autenticar " + devName + " (" + devMac + ") em SYNC: " + winErrorText(syncErr);
            }
            attemptedFailed.insert(target.Address.ullLong);
        }
    }

    refreshLocked(false, 0);
    std::lock_guard slock(stateMutex_);
    state_.busy = false;
    if (cancel_.load()) {
        state_.status = "Idle";
        state_.lastMessage = "Pareamento cancelado.";
    } else if (paired) {
        state_.status = "Done";
        state_.lastError.clear();
        state_.lastMessage = finalMsg;
    } else if (!finalErr.empty()) {
        state_.status = "Error";
        state_.lastError = finalErr;
        state_.lastMessage = finalErr;
    } else {
        state_.status = "Idle";
        state_.lastError.clear();
        state_.lastMessage = "Nenhum Wiimote encontrado. Aperte SYNC ou 1+2 e tente novamente.";
    }
}

bool WindowsBluetoothManager::pair(const std::string& address, const std::string& pin) {
    std::lock_guard wlock(workerMutex_);
    stopWorkerLocked();
    refreshLocked(false, 0);
    {
        std::lock_guard slock(stateMutex_);
        if (!state_.available || !api_->canAuthenticate()) {
            state_.status = "Unavailable";
            state_.lastError = "Radio Bluetooth ou API de autenticacao indisponivel.";
            return false;
        }
        state_.busy = true;
        state_.status = "Pairing";
        state_.lastError.clear();
        state_.lastMessage = "Pareando " + address + "...";
    }
    worker_ = std::thread([this, address, pin] { runPairGeneric(address, pin); });
    return true;
}

void WindowsBluetoothManager::runPairGeneric(std::string address, std::string pin) {
    RadioHandle radio;
    BLUETOOTH_RADIO_INFO radioInfo{};
    std::array<uint8_t, 6> rg{};
    std::string formatted;
    if (!parseBluetoothAddress(address, rg, formatted) || !api_ || !api_->openPrimaryRadio(radio, radioInfo)) {
        std::lock_guard slock(stateMutex_);
        state_.busy = false;
        state_.status = "Error";
        state_.lastError = "Radio Bluetooth ou endereco MAC invalido.";
        state_.lastMessage = state_.lastError;
        return;
    }

    BLUETOOTH_DEVICE_INFO dev{};
    dev.dwSize = sizeof(dev);
    dev.Address = fromRgArray(rg);
    if (api_->getDeviceInfo) {
        api_->getDeviceInfo(radio.value, &dev);
    }

    const uint8_t* pinPtr = pin.empty() ? nullptr : reinterpret_cast<const uint8_t*>(pin.data());
    const DWORD authErr = api_->authenticateBinaryPin(radio.value, dev, pinPtr, pin.size());

    refreshLocked(false, 0);
    std::lock_guard slock(stateMutex_);
    state_.busy = false;
    if (cancel_.load()) {
        state_.status = "Idle";
        state_.lastMessage = "Pareamento cancelado.";
    } else if (authErr == ERROR_SUCCESS) {
        state_.status = "Done";
        state_.lastError.clear();
        state_.lastMessage = "Dispositivo pareado: " + formatted;
    } else {
        state_.status = "Error";
        state_.lastError = "Falha ao parear " + formatted + ": " + winErrorText(authErr);
        state_.lastMessage = state_.lastError;
    }
}

bool WindowsBluetoothManager::enableHid(const std::string& address) {
    RadioHandle radio;
    BLUETOOTH_RADIO_INFO radioInfo{};
    std::array<uint8_t, 6> rg{};
    std::string formatted;
    if (!parseBluetoothAddress(address, rg, formatted) || !api_ || !api_->openPrimaryRadio(radio, radioInfo)) {
        return false;
    }
    BLUETOOTH_DEVICE_INFO dev{};
    dev.dwSize = sizeof(dev);
    dev.Address = fromRgArray(rg);
    if (api_->getDeviceInfo) {
        api_->getDeviceInfo(radio.value, &dev);
    }
    std::atomic<bool> noCancel{false};
    const DWORD err = api_->enableHidServiceWithRetry(radio.value, dev, noCancel);
    refreshLocked(false, 0);
    if (err != ERROR_SUCCESS) {
        std::lock_guard slock(stateMutex_);
        state_.lastError = "Falha ao ativar HID em " + formatted + ": " + winErrorText(err);
        return false;
    }
    return true;
}

bool WindowsBluetoothManager::remove(const std::string& address) {
    std::array<uint8_t, 6> rg{};
    std::string formatted;
    if (!parseBluetoothAddress(address, rg, formatted) || !api_ || !api_->ready()) {
        return false;
    }
    BLUETOOTH_ADDRESS bthAddr = fromRgArray(rg);
    const DWORD err = api_->removeDevice(&bthAddr);
    refreshLocked(false, 0);
    if (err != ERROR_SUCCESS) {
        std::lock_guard slock(stateMutex_);
        state_.lastError = "Falha ao remover " + formatted + ": " + winErrorText(err);
        return false;
    }
    return true;
}

int64_t WindowsBluetoothManager::removeWiimotes() {
    RadioHandle radio;
    BLUETOOTH_RADIO_INFO radioInfo{};
    if (!api_ || !api_->openPrimaryRadio(radio, radioInfo)) {
        return 0;
    }
    const auto devices = api_->queryDevices(radio.value, false, 0);
    int64_t removed = 0;
    for (auto d : devices) {
        const std::string name = wideToUtf8(d.szName);
        if (!isWiimoteBluetoothName(name, d.ulClassofDevice)) continue;
        if (api_->removeDevice(&d.Address) == ERROR_SUCCESS) {
            ++removed;
        }
    }
    refreshLocked(false, 0);
    std::lock_guard slock(stateMutex_);
    state_.lastMessage = "Wiimotes removidos: " + std::to_string(removed);
    return removed;
}

} // namespace pie
