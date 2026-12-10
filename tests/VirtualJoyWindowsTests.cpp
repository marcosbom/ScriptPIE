#include "Core/VirtualJoy.h"
#include <windows.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace pie {std::shared_ptr<VirtualJoyService> windowsVirtualJoyService();}
namespace {
template<class T> struct Com {T* value=nullptr;~Com(){if(value)value->Release();}T* operator->()const{return value;}};
BOOL CALLBACK findVJoy(const DIDEVICEINSTANCEW* device,void* parameter){
    if(device->guidProduct.Data1!=0xBEAD1234)return DIENUM_CONTINUE;
    *static_cast<GUID*>(parameter)=device->guidInstance;return DIENUM_STOP;
}
bool verifyFeedback(pie::VirtualJoyService& service,int id){
    using Clock=std::chrono::steady_clock;
    using namespace std::chrono_literals;
    struct Window {HWND window=CreateWindowExW(0,L"STATIC",L"ScriptPIE vJoy FFB test",WS_OVERLAPPED,0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);~Window(){if(window)DestroyWindow(window);}} window;
    auto pass=[](HRESULT hr,const char* name){if(SUCCEEDED(hr))return true;std::cerr<<name<<" HRESULT="<<std::hex<<uint32_t(hr)<<std::dec<<'\n';return false;};
    Com<IDirectInput8W> input;
    if(!window.window||!pass(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,reinterpret_cast<void**>(&input.value),nullptr),"DirectInput8Create"))return false;
    GUID guid{};
    if(!pass(input->EnumDevices(DI8DEVCLASS_GAMECTRL,&findVJoy,&guid,DIEDFL_ATTACHEDONLY|DIEDFL_FORCEFEEDBACK),"EnumDevices")||!guid.Data1){std::cerr<<"vJoy FFB device absent in DirectInput.\n";return false;}
    Com<IDirectInputDevice8W> device;
    if(!pass(input->CreateDevice(guid,&device.value,nullptr),"CreateDevice")||!pass(device->SetDataFormat(&c_dfDIJoystick2),"SetDataFormat")||
       !pass(device->SetCooperativeLevel(window.window,DISCL_EXCLUSIVE|DISCL_BACKGROUND),"SetCooperativeLevel")||!pass(device->Acquire(),"DirectInput Acquire"))return false;
    if(!pass(device->SendForceFeedbackCommand(DISFFC_RESET),"FFB reset")||!pass(device->SendForceFeedbackCommand(DISFFC_SETACTUATORSON),"FFB actuators"))return false;
    DWORD axes[]{DIJOFS_X,DIJOFS_Y};LONG direction[]{0,-10000};DICONSTANTFORCE constant{4000};
    DIEFFECT spec{};spec.dwSize=sizeof(spec);spec.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS;
    spec.dwDuration=4000000;spec.dwGain=DI_FFNOMINALMAX;spec.dwTriggerButton=DIEB_NOTRIGGER;
    spec.cAxes=2;spec.rgdwAxes=axes;spec.rglDirection=direction;spec.cbTypeSpecificParams=sizeof(constant);spec.lpvTypeSpecificParams=&constant;
    Com<IDirectInputEffect> effect;
    if(!pass(device->CreateEffect(GUID_ConstantForce,&spec,&effect.value,nullptr),"CreateEffect")||!pass(effect->Start(1,0),"Effect Start"))return false;
    pie::VjFeedback state;
    auto deadline=Clock::now()+2s;
    do{state=service.feedback(id,Clock::now());if(state.active&&state.forceValid)break;std::this_thread::sleep_for(15ms);}while(Clock::now()<deadline);
    std::cout<<"FFB status="<<state.status<<" active="<<state.active<<" valid="<<state.forceValid<<" effects="<<state.effects.size()<<" magnitude="<<state.magnitude<<" direction="<<state.direction<<'\n';
    const bool start=state.active&&state.forceValid&&state.magnitude>=0.38&&state.magnitude<=0.42;
    if(!pass(effect->Stop(),"Effect Stop"))return false;
    deadline=Clock::now()+1s;
    do{state=service.feedback(id,Clock::now());if(!state.active)break;std::this_thread::sleep_for(15ms);}while(Clock::now()<deadline);
    return start&&!state.active;
}
}
int main(int argc,char** argv){
    using namespace pie;
    auto service=windowsVirtualJoyService();
    const auto inventory=service->inventory();
    std::cout<<"Installed="<<inventory.installed<<" Available="<<inventory.available<<" Status="<<inventory.status<<" Driver="<<inventory.driverVersion<<" DLL="<<inventory.dllVersion<<'\n';
    for(const auto& [id,state]:inventory.devices)std::cout<<"ID="<<id<<" status="<<int(state)<<'\n';
    if(argc<2)return inventory.available?0:1;
    const int id=std::atoi(argv[1]);
    const auto chosen=inventory.devices.find(id);
    if(chosen==inventory.devices.end()||chosen->second!=VjDevice::Free){std::cerr<<"Requested device is not free.\n";return 2;}
    VjCaps caps;std::string error;
    if(!service->acquire(id,caps,error)){std::cerr<<error<<'\n';return 3;}
    VjFrame frame;
    for(size_t axis=0;axis<caps.axes.size();++axis)if(caps.axes[axis])frame.axes[axis]=0.5;
    if(caps.buttons)frame.buttons[0]=true;
    for(size_t i=0;i<caps.povs.size();++i)if(caps.povs[i]!=VjPov::None)frame.povs[i]=90;
    std::cout<<"Axes:";for(size_t axis=0;axis<caps.axes.size();++axis)if(caps.axes[axis])std::cout<<' '<<axis;
    std::cout<<" Buttons="<<caps.buttons<<" FFB="<<caps.ffb<<" Effects="<<caps.effects<<"\n";
    const auto held=service->inventory();const auto heldId=held.devices.find(id);
    const bool owns=heldId!=held.devices.end()&&heldId->second==VjDevice::Owned;
    const auto published=service->publish(id,frame,error);if(!published)std::cerr<<error<<'\n';
    const bool testFfb=argc==3&&std::string(argv[2])=="--ffb";
    const bool feedback=!testFfb||(inventory.devices.size()==1&&caps.ffb&&verifyFeedback(*service,id));
    const auto neutral=service->publish(id,VjFrame{},error);if(!neutral)std::cerr<<error<<'\n';
    service->release(id);
    const auto final=service->inventory();auto now=final.devices.find(id);
    if(!owns||!published||!neutral||now==final.devices.end()||now->second!=VjDevice::Free)return 4;
    std::cout<<"PASS: vJoy SDK inventory, acquisition, confirmed virtual output, neutralization and release\n";
    if(!feedback){std::cerr<<"DirectInput FFB test failed or requires a single FFB-capable device.\n";return 5;}
    if(testFfb)std::cout<<"PASS: DirectInput constant effect received and stopped\n";
}
