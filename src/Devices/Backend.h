#pragma once
#include "Core/Temporal.h"
#include <string>
#include <string_view>
#include <vector>

namespace pie {
class JoystickService;
class KeyboardBlockService;
class BluetoothService;
class AudioService;
struct Device {
    std::string id, name, object;
    bool connected = true;
    std::vector<std::string> properties;
};
class Backend {
public:
    virtual ~Backend() = default;
    virtual void beginExecution() {}
    virtual void endExecution() { releaseAll(); }
    virtual bool waitUntil(std::chrono::steady_clock::time_point) { return false; }
    virtual void interruptWait() {}
    virtual DateServices dateServices() const { return {}; }
    virtual TextServices textServices() const { return {}; }
    virtual NativeServices nativeServices() const { return {}; }
    virtual SerialServices serialServices() const { return {}; }
    virtual HidServices hidServices() const { return {}; }
    virtual WiimoteServices wiimoteServices() const { return {}; }
    virtual std::shared_ptr<const UdpServices> udpServices() const { return {}; }
    virtual std::shared_ptr<const ClipboardService> clipboardService() const { return {}; }
    virtual std::shared_ptr<const WindowService> windowService() const { return {}; }
    virtual std::shared_ptr<const ControlService> controlService() const { return {}; }
    virtual std::shared_ptr<const ProcessService> processService() const { return {}; }
    virtual std::shared_ptr<const GuiService> guiService() const { return {}; }
    virtual std::shared_ptr<const DialogService> dialogService() const { return {}; }
    virtual std::shared_ptr<VirtualJoyService> virtualJoyService() const { return {}; }
    virtual std::shared_ptr<FfbOutputService> ffbOutputService() const { return {}; }
    virtual std::shared_ptr<JoystickService> joystickService() const { return {}; }
    virtual std::shared_ptr<KeyboardBlockService> keyboardBlockService() const { return {}; }
    virtual std::shared_ptr<BluetoothService> bluetoothService() const { return {}; }
    virtual std::shared_ptr<AudioService> audioService() const { return {}; }
    virtual bool resolve(const std::string& name, PropertyInfo& info) const = 0;
    virtual Properties snapshot(bool consumeMotion) = 0;
    virtual InputFrame captureInput() { auto state=snapshot(true);return {std::move(state),{},InputClock::now()}; }
    virtual std::vector<Device> devices() const = 0;
    virtual void publish(const Properties& desired) = 0;
    virtual void releaseAll() = 0;
};
}
