#pragma once
#include "Script.h"
#include <array>
#include <bitset>

namespace pie {
inline constexpr uint16_t VJoyVendorId=0x1234, VJoyProductId=0xBEAD;
inline bool isVJoyHardware(uint16_t vid,uint16_t pid){return vid==VJoyVendorId&&pid==VJoyProductId;}
constexpr int VirtualJoyIds=16, VirtualJoyButtons=128, VirtualJoyPovs=4, VirtualJoyAxes=9;
enum class VjPov {None,Discrete,Continuous};
enum class VjDevice {Missing,Free,Busy,Owned,Unknown};
struct VjInventory {
    bool installed=false,available=false;
    std::string status="NotInstalled",driverVersion,dllVersion;
    std::map<int,VjDevice> devices;
};
struct VjCaps {
    std::array<bool,VirtualJoyAxes> axes{};
    int buttons=0;
    std::array<VjPov,VirtualJoyPovs> povs{};
    bool ffb=false;
    std::bitset<16> effects;
};
struct VjFrame {
    std::array<double,VirtualJoyAxes> axes{};
    std::bitset<VirtualJoyButtons> buttons;
    std::array<double,VirtualJoyPovs> povs{{-1,-1,-1,-1}};
};
struct VjEffect {
    int64_t type=0;
    bool playing=false;
    std::map<std::string,Value> data;
    std::array<std::map<std::string,Value>,2> conditions;
    std::chrono::steady_clock::time_point since{};
    uint32_t loops=1;
};
struct VjFeedback {
    bool synchronized=false,enabled=false,paused=false,forceValid=false,active=false;
    double gain=1,x=0,y=0,magnitude=0,direction=0;
    std::string status="NotAcquired";
    std::map<int,VjEffect> effects;
};
struct VjEvent {
    enum Kind {Effect,Parameters,Condition,Free,Start,Solo,Stop,Control,Gain,Lost,Unsupported};
    Kind kind=Unsupported;
    int block=0;
    int code=0;
    std::map<std::string,Value> data;
    std::chrono::steady_clock::time_point at{};
};
class VirtualJoyFeedbackModel {
public:
    void apply(const VjEvent& event);
    VjFeedback snapshot(std::chrono::steady_clock::time_point at);
private:
    VjFeedback state_;
    std::chrono::steady_clock::time_point pausedAt_{};
    bool complete_=true;
};
class VirtualJoyService {
public:
    virtual ~VirtualJoyService()=default;
    virtual VjInventory inventory()=0;
    virtual bool acquire(int id,VjCaps& caps,std::string& error)=0;
    virtual bool publish(int id,const VjFrame& frame,std::string& error)=0;
    virtual VjFeedback feedback(int id,std::chrono::steady_clock::time_point at)=0;
    virtual void release(int id) noexcept=0;
};
struct VirtualJoyBinding {
    int id=0;
    bool isDefault=false;
    bool autoAttach=false;
    VjCaps caps;
    VjFrame published;
    std::string error;
    std::shared_ptr<const VjFeedback> feedback;
};
struct VirtualJoyState {
    VjInventory inventory;
    bool refresh=true;
    std::map<int,std::weak_ptr<VirtualJoyBinding>> owners;
    std::map<int,std::chrono::steady_clock::time_point> retryAfter;
};
void installVirtualJoy(Program& program);
}
