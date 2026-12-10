#include "Platform.Windows/WindowsBackend.h"
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <cmath>
#include <map>

int down=0,up=0;bool last=false;
int secondDown=0,secondUp=0;bool secondHeld=false;
int mouseMoves=0;
int wheelUpCount=0,wheelDownCount=0;
LRESULT CALLBACK mouse(int code,WPARAM message,LPARAM param){
    if(code==HC_ACTION){
        auto* m=reinterpret_cast<MSLLHOOKSTRUCT*>(param);
        if(message==WM_MOUSEMOVE&&(m->flags&LLMHF_INJECTED))++mouseMoves;
        if(message==WM_MOUSEWHEEL&&(m->flags&LLMHF_INJECTED)){const short delta=short(HIWORD(m->mouseData));if(delta>0)++wheelUpCount;else if(delta<0)++wheelDownCount;}
    }
    return CallNextHookEx(nullptr,code,message,param);
}
LRESULT CALLBACK keyboard(int code,WPARAM message,LPARAM param){
    if(code==HC_ACTION){
        auto* key=reinterpret_cast<KBDLLHOOKSTRUCT*>(param);
        if(key->flags&LLKHF_INJECTED){
            if(key->vkCode==VK_F24){if(message==WM_KEYDOWN){++down;last=true;}if(message==WM_KEYUP){++up;last=false;}}
            if(key->vkCode==VK_F23){if(message==WM_KEYDOWN){++secondDown;secondHeld=true;}if(message==WM_KEYUP){++secondUp;secondHeld=false;}}
        }
    }
    return CallNextHookEx(nullptr,code,message,param);
}
void pump(){auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(40);do{MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(1);}while(std::chrono::steady_clock::now()<until);}
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){HHOOK hook=nullptr,mouseHook=nullptr;POINT original{};GetCursorPos(&original);try{
    pie::WindowsBackend backend;
    if(argc==2&&std::string(argv[1])=="--absolute-mouse"){
        const auto width=GetSystemMetrics(SM_CXSCREEN),height=GetSystemMetrics(SM_CYSCREEN);
        require(width>128&&height>128,"test needs a primary screen");
        auto position=[] {POINT point{};require(GetCursorPos(&point)!=FALSE,"read Windows cursor");return point;};
        auto resolver=[&](const auto& n,auto& i){return backend.resolve(n,i);};
        require(SetCursorPos(width/3,height/3)!=FALSE,"set initial cursor");
        auto frame=backend.captureInput();
        const auto origin=position();
        pie::PropertyInfo removedAbs;
        require(!backend.resolve("mouse.absx",removedAbs)&&!backend.resolve("mouse.absy",removedAbs),"AbsX/AbsY removed");
        pie::Runtime script(pie::compile("Dim Before As Double = Mouse.X\nMouse.X = 1.0\nDim After As Double = Mouse.X\n",resolver));
        auto result=script.cycleFrame(frame);
        require(std::abs(std::get<double>(script.variables().at("before"))-std::get<double>(frame.values.at("mouse.x")))<1e-9&&std::get<double>(script.variables().at("after"))==std::get<double>(script.variables().at("before")),"absolute reads are frozen and independent of pending writes");
        require(position().x==origin.x,"evaluating BASIC does not move the cursor yet");
        require(SetCursorPos(width/2,height/2)!=FALSE,"move after capture");
        backend.snapshot(false); // IDE monitor must not replace the captured origin.
        backend.publish(result.outputs);pump();
        require(position().x==width-1&&position().y==origin.y,"publishing Mouse.X preserves the Y pixel captured for that cycle");
        backend.publish({{"mouse.x",-1.5},{"mouse.y",2.0}});pump();
        require(position().x==0&&position().y==height-1,"out-of-range Mouse.X/Y auto-clamp to opposite edges");
        auto edges=backend.captureInput().values;
        require(std::abs(std::get<double>(edges.at("mouse.x"))+1.0)<1e-6&&std::abs(std::get<double>(edges.at("mouse.y"))-1.0)<1e-6,"edge positions read back as -1..+1");
        require(std::get<int64_t>(edges.at("mouse.cursorposx"))==0&&std::get<int64_t>(edges.at("mouse.cursorposy"))==height-1,"CursorPosX/Y read exact pixels");
        backend.publish({{"mouse.x",0.0},{"mouse.y",0.0}});pump();
        require(std::abs(position().x-width/2)<=1&&std::abs(position().y-height/2)<=1,"0,0 reaches the center");
        // Exact pixel writes & auto-clamp
        backend.publish({{"mouse.cursorposx",int64_t(120)},{"mouse.cursorposy",int64_t(90)}});pump();
        require(position().x==120&&position().y==90,"CursorPosX/Y move to exact pixel");
        backend.publish({{"mouse.cursorposx",int64_t(-50)},{"mouse.cursorposy",int64_t(99999)}});pump();
        require(position().x==0&&position().y==height-1,"out-of-range CursorPosX/Y auto-clamp to screen bounds");
        // Last write wins across Mouse.X and Mouse.CursorPosX
        pie::Runtime lastWins(pie::compile("Mouse.X = 1.0\nMouse.CursorPosX = 42\nMouse.CursorPosY = 10\nMouse.Y = -1.0\n",resolver));
        backend.publish(lastWins.cycleFrame(backend.captureInput()).outputs);pump();
        require(position().x==42&&position().y==0,"last write wins between X/CursorPosX and Y/CursorPosY");
        // Fractional CursorPosX rejected
        bool rejected=false;
        try{pie::Runtime invalid(pie::compile("Mouse.CursorPosX = 12.5\n",resolver));invalid.cycleFrame(backend.captureInput());}
        catch(const pie::Error& e){rejected=e.code==pie::ErrorCode::InvalidArgument||e.code==pie::ErrorCode::TypeMismatch;}
        require(rejected,"fractional CursorPosX must be rejected");
        backend.releaseAll();SetCursorPos(original.x,original.y);
        std::cout<<"PASS: absolute Mouse.X/Y (-1..+1) and CursorPosX/Y (pixels), auto-clamp, last-write-wins and validation\n";
        return 0;
    }
    hook=SetWindowsHookExW(WH_KEYBOARD_LL,keyboard,GetModuleHandleW(nullptr),0);require(hook,"keyboard observer hook");
    backend.publish({{"keyboard.f24",true}});pump();require(down==1&&last,"SendInput key down observed");
    backend.publish({{"keyboard.f24",true}});pump();require(down==1,"unchanged output not reinjected");
    auto physical=backend.snapshot(true);require(!std::get<bool>(physical.at("keyboard.f24")),"synthetic output excluded from physical input");
    auto synthetic=backend.captureInput();require(synthetic.buttons.at("keyboard.f24").presses==0&&synthetic.buttons.at("keyboard.f24").releases==0,"synthetic output excluded from temporal edges");
    backend.publish({});pump();require(up==1&&!last,"unassigned output released");
    backend.publish({{"keyboard.f24",true}});pump();backend.releaseAll();pump();require(down==2&&up==2&&!last,"stop releases owned outputs");
    mouseHook=SetWindowsHookExW(WH_MOUSE_LL,mouse,GetModuleHandleW(nullptr),0);require(mouseHook,"mouse observer hook");
    for(int i=0;i<10;++i){backend.publish({{"mouse.deltax",0.1}});pump();}
    require(mouseMoves==1,"fractional relative mouse movement accumulated");
    // WheelUp / WheelDown rising edge: 1 notch per False->True transition
    backend.publish({{"mouse.wheelup",true}});pump();
    backend.publish({{"mouse.wheelup",true}});pump();
    require(wheelUpCount==1,"WheelUp fires once on rising edge while held True");
    backend.publish({{"mouse.wheelup",false}});pump();
    backend.publish({{"mouse.wheelup",true}});pump();
    require(wheelUpCount==2,"WheelUp fires again after returning to False");
    backend.publish({{"mouse.wheeldown",true}});pump();
    backend.publish({{"mouse.wheeldown",true}});pump();
    require(wheelDownCount==1,"WheelDown fires once on rising edge while held True");
    backend.releaseAll();SetCursorPos(original.x,original.y);
    UnhookWindowsHookEx(mouseHook);mouseHook=nullptr;
    SDL_VirtualJoystickDesc vjoyDesc;SDL_INIT_INTERFACE(&vjoyDesc);vjoyDesc.name="vJoy Device";vjoyDesc.type=SDL_JOYSTICK_TYPE_GAMEPAD;vjoyDesc.vendor_id=0x1234;vjoyDesc.product_id=0xBEAD;vjoyDesc.naxes=2;vjoyDesc.nbuttons=2;
    auto vjoyId=SDL_AttachVirtualJoystick(&vjoyDesc);require(vjoyId!=0,"attach vJoy-ID virtual controller for SDL filter test");backend.updateControllers();
    for(const auto& d:backend.devices())require(d.id!=std::to_string(vjoyId),"vJoy VID/PID (1234:BEAD) must be filtered from SDL3 enumeration");
    require(SDL_DetachVirtualJoystick(vjoyId),"detach vJoy-ID filter controller");backend.updateControllers();
    SDL_VirtualJoystickDesc desc;SDL_INIT_INTERFACE(&desc);desc.name="ScriptPIE Test Controller";desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.naxes=2;desc.nbuttons=2;
    auto id=SDL_AttachVirtualJoystick(&desc);require(id!=0,"attach SDL virtual test controller");backend.updateControllers();
    auto* joystick=SDL_OpenJoystick(id);require(joystick,"open virtual test controller");
    require(SDL_SetJoystickVirtualButton(joystick,0,true),"set virtual button");require(SDL_SetJoystickVirtualAxis(joystick,0,16384),"set virtual axis");backend.updateControllers();
    auto devices=backend.devices();std::string object;for(auto& d:devices)if(d.name==desc.name)object=d.object;require(!object.empty(),"controller enumerated");
    auto findIdx=[&](SDL_JoystickID targetId)->int{
        const auto snap=backend.joystickSnapshot(false);
        for(size_t i=0;i<snap.devices.size();++i)if(snap.devices[i].deviceKey==uint64_t(targetId))return int(i+1);
        return 0;
    };
    const int firstIdx=findIdx(id);
    require(firstIdx>0,"virtual controller present in joystickSnapshot");
    pie::PropertyInfo removedInfo;
    require(!backend.resolve("joystick1.button1",removedInfo),"legacy Joystick1 must not resolve");
    auto jSnap=backend.joystickSnapshot(false);
    require(jSnap.devices[size_t(firstIdx-1)].buttons[0],"SDL button snapshot");
    require(std::abs(jSnap.devices[size_t(firstIdx-1)].standardAxes[0]-0.5)<0.001,"axis normalized");
    auto program=pie::compile("Keyboard.F24 = Pad1.Button1\n","","Public Pad1 As New Joystick\nPad1.Attach("+std::to_string(firstIdx)+")\n",[&backend](auto& n,auto& i){return backend.resolve(n,i);});
    program.joystickService=backend.joystickService();
    pie::Runtime mapping(std::move(program));backend.publish(mapping.cycleFrame(backend.captureInput()).outputs);pump();
    require(down==3&&last,"joystick-to-keyboard script publishes key down");
    require(SDL_SetJoystickVirtualButton(joystick,0,false),"release button");backend.updateControllers();
    require(!backend.joystickSnapshot(false).devices[size_t(firstIdx-1)].buttons[0],"button release snapshot");
    backend.publish(mapping.cycleFrame(backend.captureInput()).outputs);pump();require(up==3&&!last,"joystick-to-keyboard script publishes key up");
    require(SDL_SetJoystickVirtualButton(joystick,0,true),"queue short down");SDL_UpdateJoysticks();
    require(SDL_SetJoystickVirtualButton(joystick,0,false),"queue short up");SDL_UpdateJoysticks();backend.updateControllers();
    backend.snapshot(true);backend.joystickSnapshot(false);
    const auto tapKey=pie::joystickButtonKey(uint64_t(id),1);
    auto tap=backend.joystickSnapshot(true);
    require(!tap.devices[size_t(firstIdx-1)].buttons[0]&&tap.buttonSamples.at(tapKey).presses==1&&tap.buttonSamples.at(tapKey).releases==1,"complete between-capture SDL tap retained atomically");
    auto drained=backend.joystickSnapshot(true);
    require(drained.buttonSamples.at(tapKey).presses==0&&drained.buttonSamples.at(tapKey).releases==0,"capture alone drains edges");
    // Same name and layout: each controller must have its own index and temporal state.
    auto heldId=SDL_AttachVirtualJoystick(&desc);require(heldId!=0,"attach second controller");
    auto* held=SDL_OpenJoystick(heldId);require(held,"open second controller");
    require(SDL_SetJoystickVirtualButton(held,0,true),"initial held button");
    require(SDL_SetJoystickVirtualAxis(held,0,-16384),"second controller axis");
    SDL_UpdateJoysticks();backend.updateControllers();
    const int secondIdx=findIdx(heldId);
    require(secondIdx>0&&secondIdx!=firstIdx,"same-name controllers have distinct indices");
    const auto firstButton=pie::joystickButtonKey(uint64_t(id),1),secondButton=pie::joystickButtonKey(uint64_t(heldId),1);
    auto initial=backend.joystickSnapshot(true);
    require(!initial.buttonSamples.at(firstButton).down&&initial.buttonSamples.at(secondButton).down&&initial.buttonSamples.at(secondButton).presses==0,"hotplug baseline does not invent or share pressed edge");
    require(std::abs(initial.devices[size_t(firstIdx-1)].standardAxes[0]-0.5)<0.001&&initial.devices[size_t(secondIdx-1)].standardAxes[0]==-0.5,"each controller keeps its own axis value");
    require(SDL_SetJoystickVirtualButton(joystick,0,true),"press only first controller");backend.updateControllers();
    auto both=backend.joystickSnapshot(true);
    require(both.buttonSamples.at(firstButton).presses==1&&both.buttonSamples.at(secondButton).presses==0,"first button edge belongs only to its own device");
    auto bothProg=pie::compile(
        "Keyboard.F24 = P1.Button1\nKeyboard.F23 = P2.Button1\n",
        "",
        "Public P1 As New Joystick\nPublic P2 As New Joystick\nP1.Attach("+std::to_string(firstIdx)+")\nP2.Attach("+std::to_string(secondIdx)+")\n",
        [&backend](auto& n,auto& i){return backend.resolve(n,i);});
    bothProg.joystickService=backend.joystickService();
    pie::Runtime bothMappings(std::move(bothProg));
    backend.publish(bothMappings.cycleFrame(backend.captureInput()).outputs);pump();
    require(down==4&&last&&secondDown==1&&secondHeld,"two controllers drive distinct synthetic key downs");
    auto mixed=backend.captureInput();
    for(auto key:{"keyboard.f23","keyboard.f24"})require(!std::get<bool>(mixed.values.at(key))&&mixed.buttons.at(key).presses==0&&mixed.buttons.at(key).releases==0,"both synthetic keys excluded from input and temporal edges");
    auto generation=backend.joystickDisconnectGeneration();SDL_CloseJoystick(joystick);require(SDL_DetachVirtualJoystick(id),"detach controller");backend.updateControllers();require(backend.joystickDisconnectGeneration()>generation,"disconnect detected");
    auto removed=backend.joystickSnapshot(true);
    require(findIdx(id)==0,"detached controller removed from connected list");
    require(!removed.buttonSamples.count(firstButton),"detached controller temporal key cleaned up");
    require(removed.buttonSamples.at(secondButton).down&&removed.buttonSamples.at(secondButton).releases==0,"other controller and its temporal state survive disconnect");
    // Now P2 (index secondIdx) is out of range (only 1 controller left at index firstIdx), while P1 dynamically picks up the remaining controller (button1=true)
    backend.publish(bothMappings.cycleFrame(backend.captureInput()).outputs);pump();
    require(secondUp==1&&!secondHeld,"disconnected second index releases its mapped key");
    require(SDL_SetJoystickVirtualButton(held,0,false),"release the remaining controller");backend.updateControllers();
    auto released=backend.joystickSnapshot(true);
    require(released.buttonSamples.at(secondButton).releases==1,"remaining button release belongs only to its own device");
    backend.publish(bothMappings.cycleFrame(backend.captureInput()).outputs);pump();
    require(up==4&&!last,"remaining controller release releases F24");
    SDL_CloseJoystick(held);require(SDL_DetachVirtualJoystick(heldId),"detach second controller");backend.updateControllers();
    UnhookWindowsHookEx(hook);std::cout<<"PASS: SendInput transitions/filtering/temporal exclusion, ownership release, fractional mouse, SDL axes/buttons/hotplug, accumulated short taps, atomic drain and resync, two same-name controllers and independent output release\n";return 0;
}catch(const std::exception& e){if(hook)UnhookWindowsHookEx(hook);if(mouseHook)UnhookWindowsHookEx(mouseHook);SetCursorPos(original.x,original.y);std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
