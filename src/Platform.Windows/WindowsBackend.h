#pragma once
#include "Devices/Backend.h"
#include "Core/Joystick.h"
#include "Devices/XInput.h"
#include "Devices/DualShock.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <mutex>
#include <set>

namespace pie {
class WindowsWiimoteManager;
class WindowsFfbManager;
class WindowsXInputManager;
class WindowsDualShockManager;
class WindowsKeyboardBlockManager;
class WindowsBluetoothManager;
class WindowsAudioManager;
class WindowsBackend final : public Backend {
public:
    WindowsBackend();
    ~WindowsBackend() override;
    void beginExecution() override;
    void endExecution() override;
    bool waitUntil(std::chrono::steady_clock::time_point deadline) override;
    void interruptWait() override;
    DateServices dateServices() const override;
    TextServices textServices() const override;
    NativeServices nativeServices() const override;
    SerialServices serialServices() const override;
    HidServices hidServices() const override;
    WiimoteServices wiimoteServices() const override;
    std::shared_ptr<const UdpServices> udpServices() const override;
    std::shared_ptr<const ClipboardService> clipboardService() const override;
    std::shared_ptr<const WindowService> windowService() const override;
    std::shared_ptr<const ControlService> controlService() const override;
    std::shared_ptr<const ProcessService> processService() const override;
    std::shared_ptr<const GuiService> guiService() const override;
    std::shared_ptr<const DialogService> dialogService() const override;
    std::shared_ptr<VirtualJoyService> virtualJoyService() const override;
    std::shared_ptr<FfbOutputService> ffbOutputService() const override;
    std::shared_ptr<JoystickService> joystickService() const override;
    std::shared_ptr<KeyboardBlockService> keyboardBlockService() const override;
    std::shared_ptr<BluetoothService> bluetoothService() const override;
    std::shared_ptr<AudioService> audioService() const override;
    void setEmergencyStopTarget(HWND hwnd) noexcept;
    void updateControllers(); // SDL runs on the GUI thread; snapshots are thread-safe.
    uint64_t joystickDisconnectGeneration() const;
    uint64_t wiimoteDisconnectGeneration() const;
    JoystickSnapshot joystickSnapshot(bool consumeButtons);
    XInputSnapshot xinputSnapshot(bool consumeButtons);
    DualShockSnapshot dualShockSnapshot(bool consumeButtons);
    bool resolve(const std::string& name, PropertyInfo& info) const override;
    Properties snapshot(bool consumeMotion) override;
    InputFrame captureInput() override;
    std::vector<Device> devices() const override;
    void publish(const Properties& desired) override;
    void releaseAll() override;
    static const std::map<std::string,int>& keyNames();
private:
    struct Controller { SDL_JoystickID id=0; SDL_Joystick* handle=nullptr; JoystickDeviceSnapshot state; std::vector<std::string> properties; };
    struct JoystickServiceAdapter;
    mutable std::shared_ptr<const GuiService> gui_;
    HWND window_ = nullptr;
    mutable std::mutex inputMutex_;
    std::mutex outputMutex_;
    std::map<HANDLE,std::array<bool,256>> keyboards_;
    std::map<HANDLE,std::array<bool,5>> mice_;
    InputAccumulator inputButtons_;
    InputAccumulator joystickButtons_;
    int64_t dx_=0,dy_=0,wheel_=0;
    std::optional<POINT> cycleCursor_;
    std::vector<Controller> controllers_;
    std::set<int> heldKeys_, heldButtons_;
    double remainderX_=0,remainderY_=0,remainderWheel_=0;
    bool heldWheelUp_=false,heldWheelDown_=false;
    bool preciseTimer_=false;
    HANDLE cycleTimer_=nullptr,wakeEvent_=nullptr;
    std::mutex timingMutex_;
    uint64_t disconnects_=0;
    std::unique_ptr<WindowsWiimoteManager> wiimotes_;
    std::shared_ptr<WindowsFfbManager> ffb_;
    std::shared_ptr<WindowsXInputManager> xinput_;
    std::shared_ptr<WindowsDualShockManager> dualShock_;
    std::shared_ptr<WindowsKeyboardBlockManager> keyboardBlock_;
    std::shared_ptr<WindowsBluetoothManager> bluetooth_;
    std::shared_ptr<WindowsAudioManager> audio_;
    std::shared_ptr<JoystickServiceAdapter> joystickService_;
    static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);
    void rawInput(HRAWINPUT handle);
    bool keyboardHeld(UINT key) const;
    bool mouseHeld(int button) const;
    void recordKey(UINT key,InputClock::time_point at);
    void trackRawDevice(HANDLE device,DWORD type);
    void synchronizeRaw(InputClock::time_point at,bool keyboard=true,bool mouse=true);
    Properties snapshotLocked(bool consumeMotion, ButtonSamples* buttons = nullptr);
    void send(std::vector<INPUT>& events);
};
}
