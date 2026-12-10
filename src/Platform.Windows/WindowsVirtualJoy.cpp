#include "Core/VirtualJoy.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>

namespace pie {
namespace {
using Clock=std::chrono::steady_clock;
constexpr uint32_t HidWriteReport=0xB000F,HidSetFeature=0xB0191;
// Public vJoy 2.x SDK ABI (JOYSTICK_POSITION_V2). No SDK DLL is bundled.
struct Position {
    BYTE device;
    LONG throttle,rudder,aileron,axes[VirtualJoyAxes],velocity[6];
    DWORD buttons0,hats[VirtualJoyPovs],buttonsEx[3];
};
static_assert(sizeof(Position)==108&&offsetof(Position,axes)==16&&offsetof(Position,hats)==80&&offsetof(Position,buttonsEx)==96,"vJoy position ABI");
struct SdkPacket {ULONG size,command;const uint8_t* data;};
static_assert(offsetof(SdkPacket,data)==8,"vJoy callback ABI");
struct Packet {uint32_t command=0;size_t size=0;std::array<uint8_t,92> bytes{};Clock::time_point at;};
VjEvent decode(const Packet& packet){
    auto b=[&](size_t n){return unsigned(packet.bytes[n]);};
    auto w=[&](size_t n){return b(n)|(b(n+1)<<8);};
    auto dw=[&](size_t n){return uint32_t(w(n))|(uint32_t(w(n+2))<<16);};
    auto sign16=[&](size_t n){const auto word=int(w(n));return (word>=0x8000?word-0x10000:word);};
    auto sign8=[&](size_t n){const auto byte=int(b(n));return byte>=128?byte-256:byte;};
    auto signedLevel=[&](size_t n){return std::clamp(sign16(n)/10000.0,-1.0,1.0);};
    auto unsignedLevel=[&](size_t n){return std::min(w(n)/10000.0,1.0);};
    VjEvent e;e.at=packet.at;
    if(packet.size<2){e.kind=VjEvent::Lost;return e;}
    e.block=int(b(1));
    auto require=[&](size_t n){if(packet.size>=n)return true;e.kind=VjEvent::Lost;return false;};
    if(packet.command!=HidWriteReport){e.kind=VjEvent::Unsupported;return e;}
    switch(b(0)&15){
    case 1:
        if(require(14)){
            e.kind=VjEvent::Effect;e.code=int(b(2));e.data["duration"]=int64_t(w(3)==65535?-1:int(w(3)));e.data["gain"]=b(9)/255.0;
            if(b(11)&4)e.data["direction"]=b(12)*360.0/256.0;
            else if(const int x=sign8(12),y=sign8(13);x||y)e.data["direction"]=std::fmod(std::atan2(double(x),-double(y))*180.0/3.141592653589793+360.0,360.0);
        }break;
    case 2:
        if(require(14)){
            e.kind=VjEvent::Parameters;
            e.data={{"envelope",bool(dw(6)||dw(10))},{"attacklevel",unsignedLevel(2)},{"fadelevel",unsignedLevel(4)},{"attacktime",int64_t(dw(6))},{"fadetime",int64_t(dw(10))}};
        }break;
    case 3:
        if(require(15)){
            e.kind=VjEvent::Condition;e.code=int(b(2)&15);
            if(e.code>1){e.kind=VjEvent::Unsupported;break;}
            e.data={{"centeroffset",signedLevel(3)},{"positivecoefficient",signedLevel(5)},{"negativecoefficient",signedLevel(7)},
                {"positivesaturation",unsignedLevel(9)},{"negativesaturation",unsignedLevel(11)},{"deadband",unsignedLevel(13)}};
        }break;
    case 4:
        if(require(12)){e.kind=VjEvent::Parameters;e.data={{"magnitude",unsignedLevel(2)},{"offset",signedLevel(4)},{"phase",w(6)/100.0},{"period",int64_t(dw(8))}};}break;
    case 5:
        if(require(4)){e.kind=VjEvent::Parameters;e.data["magnitude"]=signedLevel(2);}break;
    case 6:
        if(require(6)){e.kind=VjEvent::Parameters;e.data={{"startmagnitude",signedLevel(2)},{"endmagnitude",signedLevel(4)}};}break;
    case 10:
        if(require(4)){
            e.code=int(b(3));
            switch(b(2)){case 1:e.kind=VjEvent::Start;break;case 2:e.kind=VjEvent::Solo;break;case 3:e.kind=VjEvent::Stop;break;default:e.kind=VjEvent::Lost;}
        }break;
    case 11:e.kind=VjEvent::Free;break;
    case 12:e.kind=VjEvent::Control;e.code=int(b(1));break;
    case 13:e.kind=VjEvent::Gain;e.data["gain"]=b(1)/255.0;break;
    default:e.kind=VjEvent::Unsupported;break;
    }
    return e;
}
std::string version(WORD v){
    if(!v)return {};
    return std::to_string((v>>8)&15)+"."+std::to_string((v>>4)&15)+"."+std::to_string(v&15);
}
VjDevice fromSdk(int state){
    switch(state){case 0:return VjDevice::Owned;case 1:return VjDevice::Free;case 2:return VjDevice::Busy;case 3:return VjDevice::Missing;default:return VjDevice::Unknown;}
}
class WindowsVirtualJoy final:public VirtualJoyService {
public:
    VjInventory inventory() override;
    bool acquire(int id,VjCaps& caps,std::string& error) override;
    bool publish(int id,const VjFrame& frame,std::string& error) override;
    VjFeedback feedback(int id,Clock::time_point at) override;
    void release(int id) noexcept override;
private:
    using Callback=void(CALLBACK*)(void*,void*);
    HMODULE module_=nullptr;
    BOOL (*enabled_)()=nullptr;
    BOOL (*match_)(WORD*,WORD*)=nullptr;
    int (*status_)(UINT)=nullptr;
    BOOL (*exists_)(UINT)=nullptr;
    BOOL (*maxDevices_)(int*)=nullptr;
    BOOL (*deviceCount_)(int*)=nullptr;
    BOOL (*acquire_)(UINT)=nullptr;
    void (*release_)(UINT)=nullptr;
    BOOL (*update_)(UINT,void*)=nullptr;
    BOOL (*axis_)(UINT,UINT)=nullptr;
    BOOL (*axisMin_)(UINT,UINT,LONG*)=nullptr;
    BOOL (*axisMax_)(UINT,UINT,LONG*)=nullptr;
    int (*buttons_)(UINT)=nullptr;
    int (*discrete_)(UINT)=nullptr;
    int (*continuous_)(UINT)=nullptr;
    BOOL (*ffb_)(UINT)=nullptr;
    BOOL (*effect_)(UINT,UINT)=nullptr;
    void (*register_)(Callback,void*)=nullptr;
    struct Session {
        VjCaps caps;
        std::array<LONG,VirtualJoyAxes> min{},max{};
        VirtualJoyFeedbackModel model;
    };
    struct Feed {bool receiving=false,lost=false;std::deque<Packet> packets;};
    std::mutex sdkMutex_,queueMutex_;
    std::array<Feed,VirtualJoyIds+1> feeds_;
    std::map<int,Session> sessions_;
    std::string load();
    static void CALLBACK callback(void* raw,void* self) noexcept;
};
std::string WindowsVirtualJoy::load(){
    if(module_)return {};
    wchar_t folder[MAX_PATH]{};DWORD bytes=sizeof(folder);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion",L"ProgramFilesDir",RRF_RT_REG_SZ|RRF_SUBKEY_WOW6464KEY,nullptr,folder,&bytes)!=ERROR_SUCCESS)return "DllMissing";
    std::wstring path=std::wstring(folder)+L"\\vJoy\\x64\\vJoyInterface.dll";
    if(path.size()<3||path[1]!=L':'||path[2]!=L'\\')return "DllMissing";
    auto attrs=GetFileAttributesW(path.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES||attrs&FILE_ATTRIBUTE_DIRECTORY)return "DllMissing";
    auto dll=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return "DllInvalid";
    auto bind=[&](auto& function,const char* symbol){
        auto value=GetProcAddress(dll,symbol);static_assert(sizeof(value)==sizeof(function));
        std::memcpy(&function,&value,sizeof(function));return function!=nullptr;
    };
    if(!(bind(enabled_,"vJoyEnabled")&&bind(match_,"DriverMatch")&&bind(status_,"GetVJDStatus")&&
         bind(acquire_,"AcquireVJD")&&bind(release_,"RelinquishVJD")&&bind(update_,"UpdateVJD")&&
         bind(axis_,"GetVJDAxisExist")&&bind(axisMin_,"GetVJDAxisMin")&&bind(axisMax_,"GetVJDAxisMax")&&
         bind(buttons_,"GetVJDButtonNumber")&&bind(discrete_,"GetVJDDiscPovNumber")&&bind(continuous_,"GetVJDContPovNumber"))){
        FreeLibrary(dll);return "DllInvalid";
    }
    bind(exists_,"isVJDExists");bind(maxDevices_,"GetvJoyMaxDevices");bind(deviceCount_,"GetNumberExistingVJD");
    bind(ffb_,"IsDeviceFfb");bind(effect_,"IsDeviceFfbEffect");bind(register_,"FfbRegisterGenCB");
    // The SDK keeps process-wide windows and worker threads. Retain the module for process lifetime.
    module_=dll;
    if(register_)register_(&callback,this);
    return {};
}
VjInventory WindowsVirtualJoy::inventory(){
    std::lock_guard lock(sdkMutex_);
    VjInventory result;HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Services\\vjoy",0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS){result.installed=true;RegCloseKey(key);}
    if(auto error=load();!error.empty()){if(result.installed||error!="DllMissing")result.status=std::move(error);return result;}
    WORD dll=0,driver=0;const bool match=match_(&dll,&driver)!=FALSE;
    result.dllVersion=version(dll);result.driverVersion=version(driver);
    if(!enabled_()){result.status=result.installed?"DriverUnavailable":"NotInstalled";return result;}
    result.installed=true;
    int limit=VirtualJoyIds,configured=-1;
    if(maxDevices_){int maximum=0;if(maxDevices_(&maximum)&&maximum>=1&&maximum<=VirtualJoyIds)limit=maximum;}
    if(deviceCount_)deviceCount_(&configured);
    if(!match&&!(driver==0&&configured==0)){result.status=driver?"VersionMismatch":"ProbeFailed";return result;}
    result.available=true;result.status="Ready";
    bool uncertain=false;
    for(int i=1;i<=limit;++i){
        auto state=fromSdk(status_(i));
        if(state==VjDevice::Unknown){uncertain=true;if(!exists_||!exists_(i))continue;}
        if(state!=VjDevice::Missing)result.devices.emplace(i,state);
    }
    if(uncertain||(configured>=0&&size_t(configured)!=result.devices.size()))result.status="ProbeFailed";
    return result;
}
bool WindowsVirtualJoy::acquire(int id,VjCaps& caps,std::string& error){
    if(id<1||id>VirtualJoyIds){error="ID vJoy invalido.";return false;}
    std::lock_guard lock(sdkMutex_);
    if(auto problem=load();!problem.empty()){error=std::move(problem);return false;}
    if(!enabled_()||!match_(nullptr,nullptr)){error="Driver indisponivel ou incompativel com a DLL vJoy.";return false;}
    auto state=fromSdk(status_(id));
    if(sessions_.count(id)||state==VjDevice::Busy||state==VjDevice::Owned){error="ID vJoy ocupado.";return false;}
    if(state!=VjDevice::Free){error=state==VjDevice::Missing?"ID vJoy nao configurado.":"Status do ID vJoy desconhecido.";return false;}
    Session s;
    for(size_t axis=0;axis<VirtualJoyAxes;++axis){
        auto usage=UINT(0x30+axis);
        if(axis_(id,usage)&&axisMin_(id,usage,&s.min[axis])&&axisMax_(id,usage,&s.max[axis])&&s.max[axis]>s.min[axis])s.caps.axes[axis]=true;
    }
    s.caps.buttons=std::clamp(buttons_(id),0,VirtualJoyButtons);
    const auto discrete=std::clamp(discrete_(id),0,VirtualJoyPovs),continuous=std::clamp(continuous_(id),0,VirtualJoyPovs);
    if(discrete&&continuous){error="Configuracao mista de POV vJoy nao suportada.";return false;}
    for(int i=0;i<discrete+continuous;++i)s.caps.povs[size_t(i)]=discrete?VjPov::Discrete:VjPov::Continuous;
    s.caps.ffb=id<=15&&register_&&ffb_&&ffb_(id);
    if(s.caps.ffb&&effect_){
        constexpr unsigned usages[]={0,0x26,0x27,0x30,0x31,0x32,0x33,0x34,0x40,0x41,0x42,0x43,0x28};
        for(size_t i=1;i<std::size(usages);++i)s.caps.effects[i]=effect_(id,usages[i])!=FALSE;
    }
    {std::lock_guard queue(queueMutex_);feeds_[id]={};feeds_[id].receiving=s.caps.ffb;}
    if(!acquire_(id)){
        std::lock_guard queue(queueMutex_);feeds_[id]={};error="AcquireVJD falhou.";return false;
    }
    caps=s.caps;sessions_.emplace(id,std::move(s));return true;
}
bool WindowsVirtualJoy::publish(int id,const VjFrame& frame,std::string& error){
    std::lock_guard lock(sdkMutex_);
    auto item=sessions_.find(id);if(item==sessions_.end()){error="ID vJoy nao adquirido.";return false;}
    const auto& s=item->second;Position position{};position.device=BYTE(id);
    for(size_t i=0;i<VirtualJoyAxes;++i)if(s.caps.axes[i])position.axes[i]=LONG(std::llround(s.min[i]+(s.max[i]-double(s.min[i]))*(frame.axes[i]+1.0)/2.0));
    DWORD buttons[4]{};
    for(int i=0;i<s.caps.buttons;++i)if(frame.buttons[size_t(i)])buttons[i/32]|=DWORD(1)<<(i%32);
    position.buttons0=buttons[0];std::copy(buttons+1,buttons+4,position.buttonsEx);
    std::fill(std::begin(position.hats),std::end(position.hats),DWORD(-1));
    for(size_t i=0;i<VirtualJoyPovs;++i){
        const auto value=frame.povs[i];if(value<0)continue;
        if(s.caps.povs[i]==VjPov::Discrete){
            const auto shift=i*4;position.hats[0]=(position.hats[0]&~(DWORD(15)<<shift))|(DWORD(value/90)<<shift);
        }else if(s.caps.povs[i]==VjPov::Continuous)position.hats[i]=DWORD(std::min(35999LL,std::llround(value*100)));
    }
    if(update_(id,&position))return true;
    error="UpdateVJD falhou; dispositivo indisponivel ou posse perdida.";return false;
}
void WindowsVirtualJoy::release(int id) noexcept{
    std::lock_guard lock(sdkMutex_);
    if(!sessions_.erase(id))return;
    {std::lock_guard queue(queueMutex_);feeds_[id]={};}
    release_(id);
}
void CALLBACK WindowsVirtualJoy::callback(void* raw,void* self) noexcept{
    if(!raw||!self)return;
    const auto& sdk=*static_cast<const SdkPacket*>(raw);
    if(!sdk.data||sdk.size<9||sdk.size>100)return;
    const auto id=sdk.data[0]>>4;if(!id)return;
    auto& backend=*static_cast<WindowsVirtualJoy*>(self);
    if(sdk.command==HidSetFeature)return; // Create New Effect has no block ID; Set Effect supplies it.
    std::lock_guard lock(backend.queueMutex_);
    auto& feed=backend.feeds_[id];if(!feed.receiving)return;
    if(feed.packets.size()>=256){feed.packets.clear();feed.lost=true;}
    try{
        Packet p;p.command=sdk.command;p.size=sdk.size-8;p.at=Clock::now();
        std::copy_n(sdk.data,p.size,p.bytes.begin());feed.packets.push_back(p);
    }catch(...){feed.lost=true;}
}
VjFeedback WindowsVirtualJoy::feedback(int id,Clock::time_point at){
    std::lock_guard lock(sdkMutex_);
    auto item=sessions_.find(id);if(item==sessions_.end())return {};
    auto& model=item->second.model;
    std::vector<Packet> packets;bool lost=false;
    {std::lock_guard queue(queueMutex_);auto& feed=feeds_[id];lost=feed.lost;feed.lost=false;
        while(!feed.packets.empty()&&feed.packets.front().at<=at){packets.push_back(feed.packets.front());feed.packets.pop_front();}}
    if(lost){VjEvent e;e.kind=VjEvent::Lost;e.at=at;model.apply(e);}
    for(const auto& packet:packets)model.apply(decode(packet));
    return model.snapshot(at);
}
}
std::shared_ptr<VirtualJoyService> windowsVirtualJoyService(){
    // The SDK callback is process-global and may outlive a particular engine execution.
    static auto* service=new std::shared_ptr<VirtualJoyService>(std::make_shared<WindowsVirtualJoy>());
    return *service;
}
}
