// Manual acceptance test for the external DEVICE_TEST/1 fixture. Not part of unattended CTest.
#include "Platform.Windows/WindowsBackend.h"
#include "Platform.Windows/WindowsSerial.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <set>
#include <thread>
using namespace pie;
namespace {
int checks=0,keyDown=0,keyUp=0;
void require(bool ok,const std::string& message){++checks;if(!ok)throw std::runtime_error(message);}
LRESULT CALLBACK keyboard(int code,WPARAM message,LPARAM value){if(code==HC_ACTION){auto key=reinterpret_cast<KBDLLHOOKSTRUCT*>(value);if(key->vkCode==VK_F24&&(key->flags&LLKHF_INJECTED)){if(message==WM_KEYDOWN)++keyDown;if(message==WM_KEYUP)++keyUp;}}return CallNextHookEx(nullptr,code,message,value);}
struct Test {
    WindowsBackend backend;
    std::shared_ptr<SerialPort> serial;
    std::string input;
    std::vector<std::string> paths;
    std::chrono::steady_clock::time_point nextPoll{};
    HHOOK hook=nullptr;
    explicit Test(const std::string& port){backend.beginExecution();SerialConfig config;config.port=port;config.baud=115200;serial=windowsSerialServices().open(config,{});hook=SetWindowsHookExW(WH_KEYBOARD_LL,keyboard,GetModuleHandleW(nullptr),0);require(hook!=nullptr,"keyboard observer hook");}
    ~Test(){try{if(serial&&serial->connected())command("NEUTRAL");}catch(...){}if(serial)serial->close();backend.endExecution();if(hook)UnhookWindowsHookEx(hook);}
    void pump(int ms){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);do{MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}auto now=std::chrono::steady_clock::now();if(now>=nextPoll){backend.updateControllers();nextPoll=now+std::chrono::milliseconds(16);}std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<end);}
    std::string line(int timeout=2500){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);while(std::chrono::steady_clock::now()<end){auto pos=input.find('\n');if(pos!=std::string::npos){auto result=input.substr(0,pos+1);input.erase(0,pos+1);return result;}uint8_t bytes[512];auto count=serial->read(bytes,sizeof(bytes),{});input.append(reinterpret_cast<char*>(bytes),count);pump(1);}throw std::runtime_error("fixture response timeout: "+input);}
    std::string command(const std::string& command){auto wire=command+"\n";require(serial->write(reinterpret_cast<const uint8_t*>(wire.data()),wire.size(),{})==wire.size(),"fixture command queued");auto result=line();require(result.rfind("ERR",0)!=0,"fixture rejected "+command+": "+result);return result;}
    JoystickSnapshot controllers(){return backend.joystickSnapshot(false);}
    const JoystickDeviceSnapshot* findByPath(const JoystickSnapshot& snap,const std::string& path)const{for(const auto& d:snap.devices)if(d.normalizedPath==path)return &d;return nullptr;}
    void pad(int slot,uint64_t mask,int x=0,int y=0,int z=0){require(command("PAD "+std::to_string(slot)+" "+std::to_string(mask)+" "+std::to_string(x)+" "+std::to_string(y)+" "+std::to_string(z)).rfind("ACK PAD",0)==0,"simple report acknowledged");}
    void extended(int slot,uint64_t mask,int x=0,int y=0,int z=0,int rx=0,int ry=0,int rz=0,int hat=0){require(command("EPAD "+std::to_string(slot)+" "+std::to_string(mask)+" "+std::to_string(x)+" "+std::to_string(y)+" "+std::to_string(z)+" "+std::to_string(rx)+" "+std::to_string(ry)+" "+std::to_string(rz)+" "+std::to_string(hat)).rfind("ACK EPAD",0)==0,"extended report acknowledged");}
    void neutral(){require(command("NEUTRAL").rfind("ACK NEUTRAL",0)==0,"neutral acknowledged");pump(50);}
    void identify(){
        neutral();pump(200);auto snap=controllers();require(snap.devices.size()==4,"four physical HID controls enumerated");
        for(size_t i=0;i<snap.devices.size();++i)std::cout<<"Joystick #"<<(i+1)<<" | "<<snap.devices[i].name<<" | SDL id "<<snap.devices[i].deviceKey<<"\n";
        for(int slot=0;slot<4;++slot){neutral();int button=slot<2?slot+1:slot==2?17:32;uint64_t mask=uint64_t(1)<<(button-1);if(slot<2)pad(slot,mask);else extended(slot,mask);pump(40);auto state=controllers();std::vector<std::string> matches;
            for(const auto& dev:state.devices){if(size_t(button)<=dev.buttons.size()&&dev.buttons[size_t(button-1)])matches.push_back(dev.normalizedPath);}
            require(matches.size()==1,"unique fixture collection identified by physical report");paths.push_back(matches.front());std::cout<<"Fixture slot "<<slot<<" = "<<paths.back()<<"\n";
        }
        require(std::set<std::string>(paths.begin(),paths.end()).size()==4,"collections independent");neutral();backend.joystickSnapshot(true);backend.captureInput();
    }
};
void checkNear(double actual,double expected,const std::string& label,double epsilon=.02){require(std::abs(actual-expected)<=epsilon,label+" actual="+std::to_string(actual)+" expected="+std::to_string(expected));}
}
int main(int argc,char** argv){try{
    require(argc==2,"Usage: pie_controller_hardware_tests.exe COM (DEVICE_TEST/1 required)");Test test(argv[1]);
    require(test.command("HELLO").find("DEVICE_TEST/1")!=std::string::npos,"external fixture identity");test.identify();
    for(int slot=0;slot<2;++slot){
        test.pad(slot,65535);auto state=test.controllers();const auto* dev=test.findByPath(state,test.paths[slot]);require(dev!=nullptr,"slot connected");for(int b=0;b<16;++b)require(dev->buttons[size_t(b)],"all 16 physical buttons");
        test.pad(slot,0);state=test.controllers();dev=test.findByPath(state,test.paths[slot]);for(int b=0;b<16;++b)require(!dev->buttons[size_t(b)],"all simple buttons released");
        for(int value:{-127,-64,0,64,127}){test.pad(slot,0,value,-value,value);state=test.controllers();dev=test.findByPath(state,test.paths[slot]);checkNear(dev->standardAxes[0],value/127.0,"simple X normalization");checkNear(dev->standardAxes[1],-value/127.0,"simple Y normalization");checkNear(dev->standardAxes[2],value/127.0,"simple Z normalization");}
    }
    for(int slot=2;slot<4;++slot){
        test.extended(slot,0xffffffffu);auto state=test.controllers();const auto* dev=test.findByPath(state,test.paths[slot]);for(int b=0;b<32;++b)require(dev->buttons[size_t(b)],"all 32 physical buttons");
        test.extended(slot,0);state=test.controllers();dev=test.findByPath(state,test.paths[slot]);for(int b=0;b<32;++b)require(!dev->buttons[size_t(b)],"all extended buttons released");
        test.extended(slot,0,-32768,32767,0,-128,127,0);state=test.controllers();dev=test.findByPath(state,test.paths[slot]);checkNear(dev->standardAxes[0],-1,"16-bit X minimum");checkNear(dev->standardAxes[1],1,"16-bit Y maximum");checkNear(dev->standardAxes[2],0,"16-bit Z neutral");checkNear(dev->standardAxes[3],-1,"Rx minimum");checkNear(dev->standardAxes[4],1,"Ry maximum");checkNear(dev->standardAxes[5],0,"Rz neutral");
        const int hats[]={0,1,3,2,6,4,12,8,9};for(int hat=0;hat<=8;++hat){test.extended(slot,0,0,0,0,0,0,0,hat);state=test.controllers();dev=test.findByPath(state,test.paths[slot]);require(int(dev->pov)==hats[hat],"physical hat directions and neutral");}
    }
    test.neutral();test.backend.joystickSnapshot(true);test.backend.captureInput();
    const std::string initPath="Public Pad As New Joystick\nPad.AttachByPath(\""+test.paths[0]+"\")\n";
    auto p=compile("Dim presses As Long\nDim releases As Long\nDim down As Boolean\nDim held As Double\nDim edge As Boolean\npresses=presses+PressCount(Pad.Button1)\nreleases=releases+ReleaseCount(Pad.Button1)\ndown=Pad.Button1\nheld=HeldTime(Pad.Button1)\nedge=Pressed(Pad.Button1)\n","",initPath,[&](const auto& n,auto& info){return test.backend.resolve(n,info);});
    p.joystickService=test.backend.joystickService();
    Runtime runtime(std::move(p));runtime.cycleFrame(test.backend.captureInput());
    test.pad(0,1);test.pump(100);for(int i=0;i<20;++i)test.backend.snapshot(false);runtime.cycleFrame(test.backend.captureInput());require(std::get<int64_t>(runtime.variables().at("presses"))==1&&truth(runtime.variables().at("edge")),"physical PressCount/Pressed survive UI snapshots");require(number(runtime.variables().at("held"))>.08,"physical HeldTime monotonic");
    test.pad(0,0);runtime.cycleFrame(test.backend.captureInput());require(std::get<int64_t>(runtime.variables().at("releases"))==1&&!truth(runtime.variables().at("down")),"physical release captured");
    require(test.command("PULSE 0 1 12 25 55 80").rfind("ACK PULSE",0)==0,"fixture pulse sequence scheduled");auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(1200),next=std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now()<end){test.pump(1);if(std::chrono::steady_clock::now()>=next){runtime.cycleFrame(test.backend.captureInput());next=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);}}
    runtime.cycleFrame(test.backend.captureInput());auto event=test.line();require(event.rfind("EVENT PULSES 12",0)==0,"fixture completed 12 pulses");require(std::get<int64_t>(runtime.variables().at("presses"))==13&&std::get<int64_t>(runtime.variables().at("releases"))==13&&!truth(runtime.variables().at("down")),"12 physical pulses retained between 10 Hz BASIC snapshots");
    std::cout<<"Temporal physical pulses: presses="<<display(runtime.variables().at("presses"))<<" releases="<<display(runtime.variables().at("releases"))<<"\n";
    test.pad(0,1);auto mapping=compile("Keyboard.F24=Pad.Button1\n","",initPath,[&](const auto& n,auto& info){return test.backend.resolve(n,info);});mapping.joystickService=test.backend.joystickService();Runtime map(std::move(mapping));test.backend.publish(map.cycleFrame(test.backend.captureInput()).outputs);test.pump(40);require(keyDown==1&&keyUp==0,"physical joystick maps to injected F24");require(!truth(test.backend.snapshot(false).at("keyboard.f24")),"injected output excluded from physical keyboard input");
    auto generation=test.backend.joystickDisconnectGeneration();test.serial->close();SerialConfig reset;reset.port=argv[1];reset.baud=1200;test.serial=windowsSerialServices().open(reset,{});test.pump(150);test.serial->line(true,false,{});
    auto gone=std::chrono::steady_clock::now()+std::chrono::seconds(4);while(test.backend.joystickDisconnectGeneration()==generation&&std::chrono::steady_clock::now()<gone)test.pump(1);
    require(test.backend.joystickDisconnectGeneration()>generation,"physical USB reset detected as disconnect");auto state=test.controllers();for(const auto& path:test.paths)require(test.findByPath(state,path)==nullptr,"disconnected physical collection absent");
    test.backend.publish(map.cycleFrame(test.backend.captureInput()).outputs);test.pump(40);require(keyUp==1,"physical disconnect releases owned keyboard output");test.serial->close();
    auto back=std::chrono::steady_clock::now()+std::chrono::seconds(12);while(test.controllers().devices.size()!=4&&std::chrono::steady_clock::now()<back)test.pump(1);require(test.controllers().devices.size()==4,"four physical controls reconnected after bootloader timeout");
    std::set<std::string> returned;for(const auto& dev:test.controllers().devices){returned.insert(dev.normalizedPath);std::cout<<"Reconnected "<<dev.name<<" | SDL id "<<dev.deviceKey<<"\n";}
    require(returned==std::set<std::string>(test.paths.begin(),test.paths.end()),"physical controller paths preserved after reconnection");
    SerialConfig config;config.port=argv[1];config.baud=115200;test.serial=windowsSerialServices().open(config,{});test.input.clear();test.neutral();runtime.cycleFrame(test.backend.captureInput());require(std::get<int64_t>(runtime.variables().at("presses"))==13&&std::get<int64_t>(runtime.variables().at("releases"))==13,"hotplug does not fabricate button transitions");
    std::cout<<"PASS: "<<checks<<" physical controller checks (four collections, widths, axes, hats, temporal counters, SendInput filtering, disconnect and AttachByPath reconnection)\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<"\n";return 1;}}
