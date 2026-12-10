#include "WindowsBackend.h"
#include "WindowsUdp.h"
#include "WindowsClipboard.h"
#include "WindowsDesktop.h"
#include "WindowsControls.h"
#include "WindowsProcesses.h"
#include "WindowsGui.h"
#include "WindowsDialog.h"
#include "Core/Date.h"
#include "Core/VirtualJoy.h"
#include "Core/Wiimote.h"
#include "WindowsSerial.h"
#include "WindowsHid.h"
#include "WindowsWiimote.h"
#include "WindowsFfb.h"
#include "WindowsXInput.h"
#include "WindowsDualShock.h"
#include "WindowsKeyboardBlock.h"
#include "WindowsBluetooth.h"
#include "WindowsAudio.h"
#include "WindowsNative.h"
#include <algorithm>
#include <mmsystem.h>
#include <cmath>
#include <cstring>

namespace pie {
struct WindowsBackend::JoystickServiceAdapter final : JoystickService {
    std::mutex mutex;
    WindowsBackend* owner = nullptr;
    explicit JoystickServiceAdapter(WindowsBackend* backend) : owner(backend) {}
    JoystickSnapshot snapshot() override {
        std::lock_guard lock(mutex);
        return owner ? owner->joystickSnapshot(true) : JoystickSnapshot{};
    }
};
namespace {
constexpr ULONG_PTR marker = 0x50494531;
LONG primaryExtent(int metric){return std::max(1,GetSystemMetrics(metric));}
double cursorNormalized(LONG pixel,LONG extent){
    if(extent<=1)return 0.0;
    const double t=double(std::clamp(pixel,LONG(0),extent-1))/double(extent-1);
    return t*2.0-1.0;
}
LONG normalizedToPixel(double coordinate,LONG extent){
    if(extent<=1)return 0;
    const double t=(std::clamp(coordinate,-1.0,1.0)+1.0)*0.5;
    return std::clamp(LONG(std::llround(t*double(extent-1))),LONG(0),extent-1);
}
LONG absoluteInputUnit(LONG pixel,LONG extent){
    // SendInput divides the primary display into 65536 steps. Sample the center of the desired pixel.
    pixel=std::clamp(pixel,LONG(0),extent-1);
    return LONG((int64_t(pixel)*65536+32768)/extent);
}
const char* mouseNames[] = {"leftbutton","rightbutton","middlebutton","button4","button5"};
const DWORD mouseDown[] = {MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_MIDDLEDOWN,MOUSEEVENTF_XDOWN,MOUSEEVENTF_XDOWN};
const DWORD mouseUp[] = {MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
INPUT keyEvent(int key,bool down) {
    INPUT input{}; input.type=INPUT_KEYBOARD; input.ki.wVk=WORD(key); input.ki.dwExtraInfo=marker;
    UINT scan=MapVirtualKeyW(UINT(key),MAPVK_VK_TO_VSC_EX);
    if(scan && key!=VK_PAUSE) { input.ki.wScan=WORD(scan & 255); input.ki.dwFlags=KEYEVENTF_SCANCODE | ((scan & 0xFF00) == 0xE000 ? KEYEVENTF_EXTENDEDKEY : 0); }
    if(!down) input.ki.dwFlags |= KEYEVENTF_KEYUP;
    return input;
}
INPUT buttonEvent(int index,bool down) {
    INPUT input{}; input.type=INPUT_MOUSE; input.mi.dwExtraInfo=marker;
    input.mi.dwFlags=down ? mouseDown[index] : mouseUp[index];
    if(index>=3) input.mi.mouseData=index==3 ? XBUTTON1 : XBUTTON2;
    return input;
}
}
const std::map<std::string,int>& WindowsBackend::keyNames() {
    static const auto names=[] {
        std::map<std::string,int> m{{"space",VK_SPACE},{"enter",VK_RETURN},{"escape",VK_ESCAPE},{"tab",VK_TAB},{"backspace",VK_BACK},
        {"left",VK_LEFT},{"right",VK_RIGHT},{"up",VK_UP},{"down",VK_DOWN},{"insert",VK_INSERT},{"delete",VK_DELETE},{"home",VK_HOME},{"end",VK_END},
        {"pageup",VK_PRIOR},{"pagedown",VK_NEXT},{"leftshift",VK_LSHIFT},{"rightshift",VK_RSHIFT},{"leftctrl",VK_LCONTROL},{"rightctrl",VK_RCONTROL},
        {"leftalt",VK_LMENU},{"rightalt",VK_RMENU},{"leftwin",VK_LWIN},{"rightwin",VK_RWIN},{"capslock",VK_CAPITAL},{"numlock",VK_NUMLOCK},
        {"scrolllock",VK_SCROLL},{"printscreen",VK_SNAPSHOT},{"pause",VK_PAUSE},{"minus",VK_OEM_MINUS},{"equal",VK_OEM_PLUS},{"comma",VK_OEM_COMMA},
        {"period",VK_OEM_PERIOD},{"slash",VK_OEM_2},{"semicolon",VK_OEM_1},{"quote",VK_OEM_7},{"leftbracket",VK_OEM_4},{"rightbracket",VK_OEM_6},
        {"backslash",VK_OEM_5},{"grave",VK_OEM_3},{"numpadadd",VK_ADD},{"numpadsubtract",VK_SUBTRACT},{"numpadmultiply",VK_MULTIPLY},{"numpaddivide",VK_DIVIDE},{"numpaddecimal",VK_DECIMAL}};
        for(char c='a';c<='z';++c) m[std::string(1,c)]=c-'a'+'A';
        for(int i=0;i<10;++i) { m[std::to_string(i)]='0'+i; m["numpad"+std::to_string(i)]=VK_NUMPAD0+i; }
        for(int i=1;i<=24;++i) m["f"+std::to_string(i)]=VK_F1+i-1;
        return m;
    }(); return names;
}
DateServices WindowsBackend::dateServices() const {DateServices services;services.now=[](Location at){SYSTEMTIME now{};GetLocalTime(&now);return makeDate(now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds,at);};return services;}
HidServices WindowsBackend::hidServices() const {return windowsHidServices();}
WiimoteServices WindowsBackend::wiimoteServices() const {return wiimotes_?wiimotes_->services():WiimoteServices{};}
SerialServices WindowsBackend::serialServices() const {return windowsSerialServices();}
WindowsBackend::WindowsBackend() {
    initializeWindowsStringEncoding();
    WNDCLASSW cls{}; cls.lpfnWndProc=windowProc; cls.hInstance=GetModuleHandleW(nullptr); cls.lpszClassName=L"ScriptPIE.Input";
    if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) throw std::runtime_error("Nao foi possivel registrar a janela de entrada.");
    window_=CreateWindowExW(0,cls.lpszClassName,L"ScriptPIE Input",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,this);
    if(!window_) throw std::runtime_error("Nao foi possivel criar o coletor de entrada.");
    RAWINPUTDEVICE devices[2]={{1,6,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,window_},{1,2,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,window_}};
    if(!RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE))) { DestroyWindow(window_); window_=nullptr; throw std::runtime_error("Falha ao registrar teclado/mouse Raw Input."); }
    UINT count=0;
    if(GetRawInputDeviceList(nullptr,&count,sizeof(RAWINPUTDEVICELIST))==0&&count){
        std::vector<RAWINPUTDEVICELIST> list(count);
        if(const UINT found=GetRawInputDeviceList(list.data(),&count,sizeof(RAWINPUTDEVICELIST));found!=UINT(-1)){
            for(UINT i=0;i<found;++i)trackRawDevice(list[i].hDevice,list[i].dwType);
        }
    }
    synchronizeRaw(InputClock::now());
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS,"1");
    if(!SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) { DestroyWindow(window_); window_=nullptr; throw std::runtime_error(std::string("SDL: ")+SDL_GetError()); }
    wiimotes_=std::make_unique<WindowsWiimoteManager>();
    ffb_=std::make_shared<WindowsFfbManager>();
    xinput_=std::make_shared<WindowsXInputManager>();
    dualShock_=std::make_shared<WindowsDualShockManager>();
    keyboardBlock_=std::make_shared<WindowsKeyboardBlockManager>();
    bluetooth_=std::make_shared<WindowsBluetoothManager>();
    audio_=std::make_shared<WindowsAudioManager>();
    joystickService_=std::make_shared<JoystickServiceAdapter>(this);
    updateControllers();
}
std::shared_ptr<const UdpServices> WindowsBackend::udpServices()const{return windowsUdpServices();}
std::shared_ptr<const ClipboardService> WindowsBackend::clipboardService()const{return windowsClipboardService(window_);}
std::shared_ptr<const WindowService> WindowsBackend::windowService()const{return windowsWindowService();}
std::shared_ptr<const ControlService> WindowsBackend::controlService()const{return windowsControlService();}
std::shared_ptr<const ProcessService> WindowsBackend::processService()const{return windowsProcessService();}
std::shared_ptr<const GuiService> WindowsBackend::guiService()const{
    if(!gui_)gui_=windowsGuiService();
    return gui_;
}
std::shared_ptr<const DialogService> WindowsBackend::dialogService()const{return windowsDialogService();}
std::shared_ptr<VirtualJoyService> windowsVirtualJoyService();
std::shared_ptr<VirtualJoyService> WindowsBackend::virtualJoyService()const{return windowsVirtualJoyService();}
std::shared_ptr<FfbOutputService> WindowsBackend::ffbOutputService()const{return ffb_;}
std::shared_ptr<JoystickService> WindowsBackend::joystickService()const{return joystickService_;}
NativeServices WindowsBackend::nativeServices()const{
    auto services=windowsNativeServices();
    services.providerService=[xi=xinput_,ds=dualShock_](std::string_view name)->void*{
        if(name==XInputServiceName)return static_cast<XInputService*>(xi.get());
        if(name==DualShockServiceName)return static_cast<DualShockService*>(ds.get());
        return nullptr;
    };
    return services;
}
std::shared_ptr<KeyboardBlockService> WindowsBackend::keyboardBlockService()const{return keyboardBlock_;}
std::shared_ptr<BluetoothService> WindowsBackend::bluetoothService()const{return bluetooth_;}
std::shared_ptr<AudioService> WindowsBackend::audioService()const{return audio_;}
void WindowsBackend::setEmergencyStopTarget(HWND hwnd) noexcept { if(keyboardBlock_) keyboardBlock_->setEmergencyStopTarget(hwnd); }
WindowsBackend::~WindowsBackend() {
    try { endExecution(); } catch(...) {}
    if(joystickService_){std::lock_guard lock(joystickService_->mutex);joystickService_->owner=nullptr;}
    wiimotes_.reset();
    ffb_.reset();
    xinput_.reset();
    if(dualShock_) { dualShock_->shutdown(); dualShock_.reset(); }
    keyboardBlock_.reset();
    bluetooth_.reset();
    audio_.reset();
    for(auto& c:controllers_) if(c.handle) SDL_CloseJoystick(c.handle);
    SDL_Quit();
    if(cycleTimer_)CloseHandle(cycleTimer_);
    if(wakeEvent_)CloseHandle(wakeEvent_);
    RAWINPUTDEVICE devices[2]={{1,6,RIDEV_REMOVE,nullptr},{1,2,RIDEV_REMOVE,nullptr}};
    RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE));
    if(window_) DestroyWindow(window_);
}
void WindowsBackend::beginExecution() {
    std::lock_guard lock(timingMutex_);
    if(!cycleTimer_)cycleTimer_=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS);
    if(!cycleTimer_)cycleTimer_=CreateWaitableTimerW(nullptr,FALSE,nullptr);
    if(!wakeEvent_)wakeEvent_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!cycleTimer_||!wakeEvent_)throw std::runtime_error("Nao foi possivel criar o temporizador de ciclos.");
    ResetEvent(wakeEvent_);
    if(!preciseTimer_) {
        if(timeBeginPeriod(1)!=TIMERR_NOERROR)throw std::runtime_error("Nao foi possivel configurar a precisao do temporizador Windows.");
        preciseTimer_=true;
    }
}
void WindowsBackend::endExecution() {
    try { releaseAll(); } catch(...) {
        if(preciseTimer_){timeEndPeriod(1);preciseTimer_=false;}
        throw;
    }
    if(preciseTimer_){timeEndPeriod(1);preciseTimer_=false;}
}
bool WindowsBackend::waitUntil(std::chrono::steady_clock::time_point deadline) {
    auto remaining=deadline-std::chrono::steady_clock::now();
    if(remaining<=std::chrono::steady_clock::duration::zero())return true;
    using Unit=std::chrono::duration<long long,std::ratio<1,10000000>>;
    LARGE_INTEGER due;due.QuadPart=-std::max(1LL,std::chrono::duration_cast<Unit>(remaining).count());
    if(!SetWaitableTimer(cycleTimer_,&due,0,nullptr,nullptr,FALSE))throw std::runtime_error("Falha ao agendar o proximo ciclo.");
    HANDLE handles[]={wakeEvent_,cycleTimer_};
    DWORD result=WaitForMultipleObjects(2,handles,FALSE,INFINITE);
    if(result!=WAIT_OBJECT_0&&result!=WAIT_OBJECT_0+1)throw std::runtime_error("Falha ao aguardar o proximo ciclo.");
    return true;
}
void WindowsBackend::interruptWait() {
    std::lock_guard lock(timingMutex_);
    if(wakeEvent_)SetEvent(wakeEvent_);
}
LRESULT CALLBACK WindowsBackend::windowProc(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_NCCREATE) SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self=reinterpret_cast<WindowsBackend*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(self && message==WM_INPUT) self->rawInput(reinterpret_cast<HRAWINPUT>(l));
    if(self&&message==WM_INPUT_DEVICE_CHANGE){
        const auto device=reinterpret_cast<HANDLE>(l);
        std::lock_guard lock(self->inputMutex_);
        if(w==GIDC_ARRIVAL){
            RID_DEVICE_INFO info{};info.cbSize=sizeof(info);UINT size=sizeof(info);
            if(GetRawInputDeviceInfoW(device,RIDI_DEVICEINFO,&info,&size)!=UINT(-1))self->trackRawDevice(device,info.dwType);
        }else if(w==GIDC_REMOVAL){
            const bool keyboard=self->keyboards_.erase(device)>0,mouse=self->mice_.erase(device)>0;
            if(mouse&&self->mice_.empty())self->dx_=self->dy_=self->wheel_=0;
            if(keyboard||mouse){
                self->synchronizeRaw(InputClock::now(),keyboard,mouse);
                ++self->disconnects_;
            }
        }
    }
    return DefWindowProcW(hwnd,message,w,l);
}
bool WindowsBackend::keyboardHeld(UINT key) const {for(const auto& [handle,keys]:keyboards_)if(keys[key])return true;return false;}
bool WindowsBackend::mouseHeld(int button) const {for(const auto& [handle,buttons]:mice_)if(buttons[button])return true;return false;}
void WindowsBackend::recordKey(UINT key,InputClock::time_point at){
    for(const auto& [name,vk]:keyNames())if(UINT(vk)==key)inputButtons_.update("keyboard."+name,keyboardHeld(key),at);
    if(key==VK_LSHIFT||key==VK_RSHIFT)inputButtons_.update("keyboard.shift",keyboardHeld(VK_LSHIFT)||keyboardHeld(VK_RSHIFT),at);
    if(key==VK_LCONTROL||key==VK_RCONTROL)inputButtons_.update("keyboard.ctrl",keyboardHeld(VK_LCONTROL)||keyboardHeld(VK_RCONTROL),at);
    if(key==VK_LMENU||key==VK_RMENU)inputButtons_.update("keyboard.alt",keyboardHeld(VK_LMENU)||keyboardHeld(VK_RMENU),at);
}
void WindowsBackend::trackRawDevice(HANDLE device,DWORD type){
    if(!device)return;
    if(type==RIM_TYPEKEYBOARD)keyboards_.try_emplace(device);
    else if(type==RIM_TYPEMOUSE)mice_.try_emplace(device);
}
void WindowsBackend::synchronizeRaw(InputClock::time_point at,bool keyboard,bool mouse){
    if(keyboard){
        for(const auto& [name,key]:keyNames())inputButtons_.baseline("keyboard."+name,keyboardHeld(key),at);
        inputButtons_.baseline("keyboard.shift",keyboardHeld(VK_LSHIFT)||keyboardHeld(VK_RSHIFT),at);
        inputButtons_.baseline("keyboard.ctrl",keyboardHeld(VK_LCONTROL)||keyboardHeld(VK_RCONTROL),at);
        inputButtons_.baseline("keyboard.alt",keyboardHeld(VK_LMENU)||keyboardHeld(VK_RMENU),at);
    }
    if(mouse)for(int i=0;i<5;++i)inputButtons_.baseline("mouse."+std::string(mouseNames[i]),mouseHeld(i),at);
}
void WindowsBackend::rawInput(HRAWINPUT handle) {
    UINT bytes=0;
    if(GetRawInputData(handle,RID_INPUT,nullptr,&bytes,sizeof(RAWINPUTHEADER))!=0 || bytes>65536) return;
    std::vector<BYTE> data(bytes);
    if(GetRawInputData(handle,RID_INPUT,data.data(),&bytes,sizeof(RAWINPUTHEADER))!=bytes) return;
    auto& raw=*reinterpret_cast<RAWINPUT*>(data.data());
    if(!raw.header.hDevice) return; // Synthetic events have no physical device.
    std::lock_guard lock(inputMutex_);
    if(raw.header.dwType==RIM_TYPEKEYBOARD) {
        auto k=raw.data.keyboard; if(k.ExtraInformation==marker || k.VKey==255) return;
        UINT vk=k.VKey;
        if(vk==VK_SHIFT) vk=MapVirtualKeyW(k.MakeCode,MAPVK_VSC_TO_VK_EX);
        if(vk==VK_CONTROL) vk=(k.Flags&RI_KEY_E0) ? VK_RCONTROL : VK_LCONTROL;
        if(vk==VK_MENU) vk=(k.Flags&RI_KEY_E0) ? VK_RMENU : VK_LMENU;
        if(vk<256) {keyboards_[raw.header.hDevice][vk]=(k.Flags&RI_KEY_BREAK)==0;recordKey(vk,InputClock::now());}
    } else if(raw.header.dwType==RIM_TYPEMOUSE) {
        const auto& m=raw.data.mouse; if(m.ulExtraInformation==marker) return;
        auto& buttons=mice_[raw.header.hDevice];
        for(int i=0;i<5;++i) {
            if(m.usButtonFlags & (1 << (2*i))) {buttons[i]=true;inputButtons_.update("mouse."+std::string(mouseNames[i]),mouseHeld(i),InputClock::now());}
            if(m.usButtonFlags & (2 << (2*i))) {buttons[i]=false;inputButtons_.update("mouse."+std::string(mouseNames[i]),mouseHeld(i),InputClock::now());}
        }
        if(!(m.usFlags&MOUSE_MOVE_ABSOLUTE)) { dx_+=m.lLastX; dy_+=m.lLastY; }
        if(m.usButtonFlags&RI_MOUSE_WHEEL) wheel_+=SHORT(m.usButtonData);
    }
}
void WindowsBackend::updateControllers() {
    SDL_PumpEvents();SDL_UpdateJoysticks();SDL_UpdateGamepads();SDL_Event event;std::vector<SDL_JoyButtonEvent> transitions;
    while(SDL_PollEvent(&event))if(event.type==SDL_EVENT_JOYSTICK_BUTTON_DOWN||event.type==SDL_EVENT_JOYSTICK_BUTTON_UP)transitions.push_back(event.jbutton);
    int count=0; auto ids=SDL_GetJoysticks(&count);
    if(ids) {
    std::lock_guard lock(inputMutex_);
    std::set<SDL_JoystickID> present(ids,ids+count); SDL_free(ids);
    for(auto it=controllers_.begin();it!=controllers_.end();) {
        if(!it->handle || !present.count(it->id) || !SDL_JoystickConnected(it->handle)) {
            if(it->handle) SDL_CloseJoystick(it->handle);
            if(ffb_) ffb_->syncSlot(int(it->id),false,{},0,0);
            joystickButtons_.erasePrefix("@joy:"+std::to_string(it->id)+".");
            ++disconnects_;
            it=controllers_.erase(it);
        } else {
            ++it;
        }
    }
    std::set<SDL_JoystickID> added;
    for(auto id:present) {
        if(std::any_of(controllers_.begin(),controllers_.end(),[&](const auto& c){return c.id==id;})) continue;
        const auto idVid=SDL_GetJoystickVendorForID(id),idPid=SDL_GetJoystickProductForID(id);
        if(isWiimoteHardware(idVid,idPid)||isVJoyHardware(idVid,idPid)) continue;
        auto* handle=SDL_OpenJoystick(id); if(!handle) continue;
        const auto handleVid=SDL_GetJoystickVendor(handle),handlePid=SDL_GetJoystickProduct(handle);
        if(isWiimoteHardware(handleVid,handlePid)||isVJoyHardware(handleVid,handlePid)) { SDL_CloseJoystick(handle); continue; }
        auto path=SDL_GetJoystickPath(handle);
        auto name=SDL_GetJoystickName(handle);
        auto serial=SDL_GetJoystickSerial(handle);
        const int axisCount=std::max(0,SDL_GetNumJoystickAxes(handle));
        const int buttonCount=std::max(0,SDL_GetNumJoystickButtons(handle));
        Controller c;
        c.id=id;
        c.handle=handle;
        c.state.deviceKey=uint64_t(id);
        c.state.ffbSlot=int(id);
        c.state.name=name?name:"";
        c.state.vid=int64_t(handleVid);
        c.state.pid=int64_t(handlePid);
        c.state.path=path?path:"";
        c.state.normalizedPath=lower(c.state.path);
        c.state.serialNumber=serial?serial:"";
        const auto ffbCaps=ffb_?ffb_->syncSlot(c.state.ffbSlot,true,c.state.normalizedPath,handleVid,handlePid):FfbCaps{};
        c.state.hasFfb=ffbCaps.supported;
        c.state.axisCount=axisCount;
        c.state.buttonCount=buttonCount;
        c.state.axes.assign(size_t(axisCount),0.0);
        c.state.buttons.assign(size_t(buttonCount),false);
        c.properties={"connected","hasffb","index","name","vid","pid","path","serialnumber","x","y","z","rx","ry","rz","pov"};
        for(int a=0;a<axisCount;++a) c.properties.push_back("axis"+std::to_string(a+1));
        for(int b=0;b<buttonCount;++b) c.properties.push_back("button"+std::to_string(b+1));
        const auto now=InputClock::now();
        for(int b=0;b<buttonCount;++b){
            bool down=SDL_GetJoystickButton(handle,b);
            c.state.buttons[size_t(b)]=down;
            joystickButtons_.baseline(joystickButtonKey(c.state.deviceKey,b+1),down,now);
        }
        added.insert(id);
        controllers_.push_back(std::move(c));
    }
    for(const auto& change:transitions)for(auto& c:controllers_)if(c.handle&&c.id==change.which&&!added.count(c.id)&&change.button<SDL_GetNumJoystickButtons(c.handle)){
        const int btn1=int(change.button)+1;
        bool down=change.type==SDL_EVENT_JOYSTICK_BUTTON_DOWN;
        auto now=InputClock::now();auto ticks=SDL_GetTicksNS();
        auto age=change.timestamp&&change.timestamp<ticks?ticks-change.timestamp:0;
        auto at=now-std::chrono::duration_cast<InputClock::duration>(std::chrono::nanoseconds(std::min(age,uint64_t(INT64_MAX))));
        if(size_t(btn1)<=c.state.buttons.size())c.state.buttons[size_t(btn1-1)]=down;
        joystickButtons_.update(joystickButtonKey(c.state.deviceKey,btn1),down,at);
    }
    for(auto& c:controllers_) {
        if(!c.handle) continue;
        const int axisCount=std::max(0,SDL_GetNumJoystickAxes(c.handle));
        const int buttonCount=std::max(0,SDL_GetNumJoystickButtons(c.handle));
        if(int(c.state.axes.size())!=axisCount)c.state.axes.assign(size_t(axisCount),0.0);
        if(int(c.state.buttons.size())!=buttonCount)c.state.buttons.assign(size_t(buttonCount),false);
        c.state.axisCount=axisCount;c.state.buttonCount=buttonCount;
        for(int a=0;a<std::max(axisCount,6);++a) {
            auto raw=a<axisCount ? SDL_GetJoystickAxis(c.handle,a) : 0;
            double normalized=raw<0 ? raw/32768.0 : raw/32767.0;
            if(a<6) c.state.standardAxes[size_t(a)]=normalized;
            if(a<axisCount) c.state.axes[size_t(a)]=normalized;
        }
        const auto now=InputClock::now();
        for(int b=0;b<buttonCount;++b){
            bool down=SDL_GetJoystickButton(c.handle,b);
            c.state.buttons[size_t(b)]=down;
            joystickButtons_.update(joystickButtonKey(c.state.deviceKey,b+1),down,now);
        }
        c.state.pov=int64_t(SDL_GetNumJoystickHats(c.handle)>0 ? SDL_GetJoystickHat(c.handle,0) : 0);
    }
    }
    if(wiimotes_) wiimotes_->pollDevices();
    if(xinput_) xinput_->poll();
    if(dualShock_) dualShock_->poll();
}
JoystickSnapshot WindowsBackend::joystickSnapshot(bool consumeButtons) {
    std::lock_guard lock(inputMutex_);
    JoystickSnapshot snap;
    snap.devices.reserve(controllers_.size());
    for(const auto& c:controllers_) snap.devices.push_back(c.state);
    if(consumeButtons) snap.buttonSamples=joystickButtons_.capture();
    return snap;
}
XInputSnapshot WindowsBackend::xinputSnapshot(bool consumeButtons) {
    return xinput_ ? xinput_->snapshot(consumeButtons) : XInputSnapshot{};
}
DualShockSnapshot WindowsDualShockSnapshotHelper(const std::shared_ptr<WindowsDualShockManager>& ds, bool consumeButtons) {
    return ds ? ds->snapshot(consumeButtons) : DualShockSnapshot{};
}
DualShockSnapshot WindowsBackend::dualShockSnapshot(bool consumeButtons) {
    return WindowsDualShockSnapshotHelper(dualShock_, consumeButtons);
}
uint64_t WindowsBackend::joystickDisconnectGeneration() const { std::lock_guard lock(inputMutex_); return disconnects_; }
uint64_t WindowsBackend::wiimoteDisconnectGeneration() const { return wiimotes_?wiimotes_->disconnectCount():0; }
bool WindowsBackend::resolve(const std::string& name,PropertyInfo& info) const {
    if(name=="keyboard.connected"||name=="mouse.connected"){info.type=PropertyInfo::Boolean;info.writable=false;info.temporal=false;return true;}
    if(name.rfind("keyboard.",0)==0) {
        auto key=name.substr(9);
        if(key=="shift" || key=="ctrl" || key=="alt") {info.writable=false;info.type=PropertyInfo::Boolean;info.temporal=true;return true;}
        info.writable=true; info.type=PropertyInfo::Boolean;info.temporal=true;return keyNames().count(key)>0;
    }
    if(name.rfind("mouse.",0)==0) {
        auto key=name.substr(6); info.writable=true;
        if(key=="x"||key=="y"){
            info.type=PropertyInfo::Number;info.temporal=false;return true;
        }
        if(key=="cursorposx"||key=="cursorposy"){
            info.type=PropertyInfo::Integer;info.temporal=false;return true;
        }
        if(key=="wheelup"||key=="wheeldown"){
            info.type=PropertyInfo::Boolean;info.temporal=false;return true;
        }
        info.type=(key=="deltax"||key=="deltay"||key=="wheel") ? PropertyInfo::Number : PropertyInfo::Boolean;
        info.temporal=info.type==PropertyInfo::Boolean;
        info.maximum=key=="wheel" ? 32767.0/WHEEL_DELTA : 32767.0;info.minimum=-info.maximum;
        return key=="deltax" || key=="deltay" || key=="wheel" || std::find(std::begin(mouseNames),std::end(mouseNames),key)!=std::end(mouseNames);
    }
    info.writable=false;
    if(name=="system.fps"){info.writable=true;info.type=PropertyInfo::Number;info.minimum=0;info.maximum=1000;return true;}
    if(name=="system.elapsed" || name=="system.interval" || name=="system.cycle" || name=="system.deltatimer") {info.type=PropertyInfo::Number;return true;}
    return false;
}
Properties WindowsBackend::snapshot(bool consumeMotion) {
    std::lock_guard lock(inputMutex_);return snapshotLocked(consumeMotion);
}
InputFrame WindowsBackend::captureInput(){
    std::lock_guard lock(inputMutex_);
    auto buttons=inputButtons_.capture();
    auto state=snapshotLocked(true,&buttons);
    return {std::move(state),std::move(buttons),InputClock::now()};
}
Properties WindowsBackend::snapshotLocked(bool consumeMotion, ButtonSamples* buttons) {
    Properties state;
    state["keyboard.connected"]=!keyboards_.empty();
    state["mouse.connected"]=!mice_.empty();
    for(const auto& [name,vk]:keyNames()) { bool held=false; for(const auto& [handle,keys]:keyboards_) held=held || keys[vk]; state["keyboard."+name]=held; }
    state["keyboard.shift"]=truth(state["keyboard.leftshift"]) || truth(state["keyboard.rightshift"]);
    state["keyboard.ctrl"]=truth(state["keyboard.leftctrl"]) || truth(state["keyboard.rightctrl"]);
    state["keyboard.alt"]=truth(state["keyboard.leftalt"]) || truth(state["keyboard.rightalt"]);
    for(int i=0;i<5;++i){ bool held=false; for(const auto& [handle,buttons]:mice_) held=held || buttons[i]; state["mouse."+std::string(mouseNames[i])]=held; }
    state["mouse.deltax"]=double(dx_); state["mouse.deltay"]=double(dy_);
    state["mouse.wheel"]=wheel_/double(WHEEL_DELTA);
    state["mouse.wheelup"]=wheel_>0;
    state["mouse.wheeldown"]=wheel_<0;
    POINT cursor{};
    const bool cursorAvailable=GetCursorPos(&cursor)!=FALSE;
    if(buttons)cycleCursor_=cursorAvailable?std::optional<POINT>(cursor):std::nullopt;
    const auto width=primaryExtent(SM_CXSCREEN),height=primaryExtent(SM_CYSCREEN);
    state["mouse.x"]=cursorNormalized(cursor.x,width);
    state["mouse.y"]=cursorNormalized(cursor.y,height);
    state["mouse.cursorposx"]=int64_t(std::clamp(cursor.x,LONG(0),width-1));
    state["mouse.cursorposy"]=int64_t(std::clamp(cursor.y,LONG(0),height-1));
    if(consumeMotion) dx_=dy_=wheel_=0;
    if(wiimotes_) wiimotes_->snapshotInto(state,buttons);
    return state;
}
std::vector<Device> WindowsBackend::devices() const {
    std::vector<Device> devices;
    {
        std::lock_guard lock(inputMutex_);
        Device keyboard{"keyboard","Teclado (Keyboard)","keyboard",!keyboards_.empty(),{"connected","space","enter","escape","leftshift","leftctrl","a","s","d","w"}};
        Device mouse{"mouse","Mouse","mouse",!mice_.empty(),{"connected","x","y","cursorposx","cursorposy","deltax","deltay","wheel","wheelup","wheeldown","leftbutton","rightbutton","middlebutton","button4","button5"}};
        devices={keyboard,mouse};
        for(size_t i=0;i<controllers_.size();++i) {
            const auto& c=controllers_[i];
            Device d;
            d.id=std::to_string(c.id);
            d.name=c.state.name.empty()?"Controle":c.state.name;
            d.object=i==0?"joystick":"joystick#"+std::to_string(i+1);
            d.connected=true;
            d.properties=c.properties;
            devices.push_back(std::move(d));
        }
    }
    if(xinput_) { auto xi=xinput_->devices(); devices.insert(devices.end(),std::make_move_iterator(xi.begin()),std::make_move_iterator(xi.end())); }
    if(dualShock_) { auto ds=dualShock_->devices(); devices.insert(devices.end(),std::make_move_iterator(ds.begin()),std::make_move_iterator(ds.end())); }
    if(wiimotes_) { auto w=wiimotes_->devices(); devices.insert(devices.end(),std::make_move_iterator(w.begin()),std::make_move_iterator(w.end())); }
    return devices;
}
void WindowsBackend::send(std::vector<INPUT>& events) {
    if(!events.empty() && SendInput(UINT(events.size()),events.data(),sizeof(INPUT))!=events.size()) throw std::runtime_error("SendInput nao publicou todos os eventos. Verifique o nivel de privilegio do aplicativo de destino.");
}
void WindowsBackend::publish(const Properties& desired) {
    std::set<int> nextKeys,nextButtons; double dx=0,dy=0,wheel=0;
    bool nextWheelUp=false,nextWheelDown=false;
    std::optional<LONG> absPixelX,absPixelY;
    const auto width=primaryExtent(SM_CXSCREEN),height=primaryExtent(SM_CYSCREEN);
    auto normalizedAxis=[](const Value& value,LONG extent){
        const auto n=number(value);
        if(!std::isfinite(n))throw std::runtime_error("Posicao absoluta do mouse requer numero finito.");
        return normalizedToPixel(n,extent);
    };
    auto pixelAxis=[](const Value& value,LONG extent){
        const auto n=number(value);
        if(!std::isfinite(n)||std::trunc(n)!=n)throw std::runtime_error("CursorPos requer inteiro.");
        const double clamped=std::clamp(n,0.0,double(extent-1));
        return LONG(std::llround(clamped));
    };
    for(const auto& [name,value]:desired) {
        if(name.rfind("keyboard.",0)==0) { if(truth(value)) nextKeys.insert(keyNames().at(name.substr(9))); }
        else if(name=="mouse.deltax") dx=number(value);
        else if(name=="mouse.deltay") dy=number(value);
        else if(name=="mouse.wheel") wheel=number(value)*WHEEL_DELTA;
        else if(name=="mouse.wheelup") nextWheelUp=truth(value);
        else if(name=="mouse.wheeldown") nextWheelDown=truth(value);
        else if(name=="mouse.x") absPixelX=normalizedAxis(value,width);
        else if(name=="mouse.y") absPixelY=normalizedAxis(value,height);
        else if(name=="mouse.cursorposx") absPixelX=pixelAxis(value,width);
        else if(name=="mouse.cursorposy") absPixelY=pixelAxis(value,height);
        else if(name.rfind("mouse.",0)==0) { auto it=std::find(std::begin(mouseNames),std::end(mouseNames),name.substr(6)); if(it!=std::end(mouseNames) && truth(value)) nextButtons.insert(int(it-std::begin(mouseNames))); }
    }
    if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(wheel)||std::abs(dx)>32767||std::abs(dy)>32767||std::abs(wheel)>32767) throw std::runtime_error("Movimento/rolagem fora dos limites (-32767 a 32767 unidades por ciclo).");
    std::optional<INPUT> absoluteMove;
    if(absPixelX||absPixelY){
        POINT origin{};
        if(!absPixelX||!absPixelY){
            std::optional<POINT> captured;
            {std::lock_guard inputLock(inputMutex_);captured=cycleCursor_;}
            if(captured)origin=*captured;
            else if(!GetCursorPos(&origin))throw std::runtime_error("Nao foi possivel ler a posicao do cursor.");
        }
        INPUT move{};move.type=INPUT_MOUSE;
        move.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE;
        move.mi.dx=absoluteInputUnit(absPixelX?*absPixelX:origin.x,width);
        move.mi.dy=absoluteInputUnit(absPixelY?*absPixelY:origin.y,height);
        move.mi.dwExtraInfo=marker;
        absoluteMove=move;
    }
    std::lock_guard lock(outputMutex_); std::vector<INPUT> events;
    for(int key:heldKeys_) if(!nextKeys.count(key)) events.push_back(keyEvent(key,false));
    if(absoluteMove){
        events.push_back(*absoluteMove);
        remainderX_=remainderY_=0;
    }
    if(nextWheelUp&&!heldWheelUp_) wheel+=double(WHEEL_DELTA);
    if(nextWheelDown&&!heldWheelDown_) wheel-=double(WHEEL_DELTA);
    double x=dx+remainderX_,y=dy+remainderY_,w=wheel+remainderWheel_;
    LONG ix=LONG(std::lround(x)),iy=LONG(std::lround(y)),iw=LONG(std::lround(w));
    for(int key:nextKeys) if(!heldKeys_.count(key)) events.push_back(keyEvent(key,true));
    for(int button:heldButtons_) if(!nextButtons.count(button)) events.push_back(buttonEvent(button,false));
    for(int button:nextButtons) if(!heldButtons_.count(button)) events.push_back(buttonEvent(button,true));
    if(ix || iy){ INPUT i{};i.type=INPUT_MOUSE;i.mi.dwFlags=MOUSEEVENTF_MOVE;i.mi.dx=ix;i.mi.dy=iy;i.mi.dwExtraInfo=marker;events.push_back(i); }
    if(iw){ INPUT i{};i.type=INPUT_MOUSE;i.mi.dwFlags=MOUSEEVENTF_WHEEL;i.mi.mouseData=DWORD(iw);i.mi.dwExtraInfo=marker;events.push_back(i); }
    // Keep the union until publication succeeds, so a partial SendInput can be released.
    heldKeys_.insert(nextKeys.begin(),nextKeys.end()); heldButtons_.insert(nextButtons.begin(),nextButtons.end());
    send(events); heldKeys_=std::move(nextKeys);heldButtons_=std::move(nextButtons);
    heldWheelUp_=nextWheelUp;heldWheelDown_=nextWheelDown;
    remainderX_=x-ix;remainderY_=y-iy;remainderWheel_=w-iw;
    if(wiimotes_) wiimotes_->publish(desired);
}
void WindowsBackend::releaseAll() {
    if(wiimotes_) wiimotes_->releaseAll();
    if(ffb_) ffb_->releaseAll();
    if(xinput_) xinput_->releaseAll();
    if(dualShock_) dualShock_->releaseAll();
    if(keyboardBlock_) keyboardBlock_->releaseAll();
    if(bluetooth_) bluetooth_->cancelAll();
    if(audio_) { audio_->setExecutionPaused(false); audio_->stopAll(); }
    std::lock_guard lock(outputMutex_); std::vector<INPUT> events;
    for(int key:heldKeys_) events.push_back(keyEvent(key,false));
    for(int button:heldButtons_) events.push_back(buttonEvent(button,false));
    send(events);heldKeys_.clear();heldButtons_.clear();
    heldWheelUp_=heldWheelDown_=false;
    remainderX_=remainderY_=remainderWheel_=0;
}
}
