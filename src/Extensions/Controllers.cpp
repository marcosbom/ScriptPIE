#include "NativeSpx.h"
#include "Devices/DualShock.h"
#include "Devices/XInput.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace {
using namespace pie;
using spx::Failure;

struct Output {
    int slot;
    double left=0,right=0;
    bool hasLed=false;
    uint8_t r=0,g=0,b=0;
};

struct XInputDevice {
    using Service=XInputService;
    using Snapshot=XInputSnapshot;
    using Slot=XInputSlotSnapshot;
    static constexpr auto serviceName=XInputServiceName;
    static constexpr auto name="XInput";
    static constexpr int buttons=XInputButtonCount;
    static auto buttonKey(int slot,int button){return xinputButtonKey(slot,button);}
    static const char* notice(const Slot&){return "";}
    static void publish(Service& service,const Output& work){service.applyVibration(work.slot,work.left,work.right);}
};
struct DualShockDevice {
    using Service=DualShockService;
    using Snapshot=DualShockSnapshot;
    using Slot=DualShockSlotSnapshot;
    static constexpr auto serviceName=DualShockServiceName;
    static constexpr auto name="DualShock";
    static constexpr int buttons=DualShockButtonCount;
    static auto buttonKey(int slot,int button){return dualShockButtonKey(slot,button);}
    static const char* notice(const Slot& state){return state.needsDriver?state.driverNotice.c_str():"";}
    static void publish(Service& service,const Output& work){
        service.applyOutput(work.slot,work.left,work.right,work.hasLed,work.r,work.g,work.b);
    }
};

struct Binding {
    int64_t id;
    int slot;
};
struct Staged {
    std::map<int64_t,Output> outputs;
    std::set<int> releases;
};
template<class Device>
struct ControllerSession {
    using Service=typename Device::Service;
    using Slot=typename Device::Slot;
    explicit ControllerSession(Service* service):service(service){}
    Service* service;
    typename Device::Snapshot snapshot;
    Slot neutral{};
    int64_t nextInstance=0;
    std::map<int64_t,Binding> instances;
    Staged staged;
    std::optional<Staged> atCapture;
    std::map<uint64_t,Staged> checkpoints;
    std::map<int,Output> prepared;
    std::string error;

    const Slot& slot(int64_t index)const{
        if(index>=1&&index<=int64_t(snapshot.controllers.size())){
            const auto& device=snapshot.controllers[size_t(index-1)];
            if(device.connected)return device;
        }
        return neutral;
    }
    bool connected(const Binding& instance)const{return slot(instance.slot).connected;}
    int64_t create(bool standard){
        const auto id=++nextInstance;
        instances.emplace(id,Binding{id,standard?1:0});
        return id;
    }
    int64_t count()const{
        return std::count_if(snapshot.controllers.begin(),snapshot.controllers.end(),[](const auto& device){return device.connected;});
    }
    bool attach(Binding& instance,int64_t index){
        if(index<1||index>int64_t(snapshot.controllers.size()))
            throw Failure{5,"Slot "+std::string(Device::name)+" requer valor entre 1 e 4."};
        if(instance.slot!=index){
            detach(instance);
            instance.slot=int(index);
        }
        return connected(instance);
    }
    void detach(Binding& instance){
        const auto previous=instance.slot;
        instance.slot=0;
        if(!staged.outputs.erase(instance.id))return;
        const auto other=std::any_of(staged.outputs.begin(),staged.outputs.end(),
            [&](const auto& entry){return entry.second.slot==previous;});
        if(!other&&previous>0){
            staged.releases.insert(previous);
            if(service)service->releaseSlot(previous);
        }
    }
    const char* lastError(const Binding& instance){
        if(!instance.slot)return "";
        if(connected(instance))return Device::notice(slot(instance.slot));
        error="Controle "+std::string(Device::name)+" "+std::to_string(instance.slot)+" nao conectado.";
        return error.c_str();
    }
    const Output& output(const Binding& instance)const{
        static const Output none{};
        auto found=staged.outputs.find(instance.id);
        return connected(instance)&&found!=staged.outputs.end()&&found->second.slot==instance.slot?found->second:none;
    }
    Output* editOutput(const Binding& instance){
        if(!connected(instance))return nullptr;
        auto& output=staged.outputs.try_emplace(instance.id,Output{instance.slot}).first->second;
        output.slot=instance.slot;
        return &output;
    }
    double motor(double value)const{
        if(!std::isfinite(value))throw Failure{5,"Motor "+std::string(Device::name)+" requer numero finito."};
        return std::clamp(value,0.0,1.0);
    }
    void setVibration(const Binding& instance,double left,double right){
        left=motor(left);right=motor(right);
        if(auto* work=editOutput(instance)){work->left=left;work->right=right;}
    }
    static int64_t buttonId(int slot,int button){return int64_t(slot-1)*Device::buttons+button+1;}
    int32_t capture(const PieSpxCycleEvent& event){
        snapshot=service?service->snapshot(true):typename Device::Snapshot{};
        for(auto it=staged.outputs.begin();it!=staged.outputs.end();){
            if(slot(it->second.slot).connected){++it;continue;}
            staged.releases.insert(it->second.slot);
            it=staged.outputs.erase(it);
        }
        atCapture=staged;
        const auto now=InputClock::now();
        for(size_t index=0;index<snapshot.controllers.size();++index){
            const int slotIndex=int(index)+1;
            const auto& device=snapshot.controllers[index];
            for(int button=0;button<Device::buttons;++button){
                PieSpxButton sample{};
                sample.id=buttonId(slotIndex,button);
                auto found=snapshot.buttonSamples.find(Device::buttonKey(slotIndex,button));
                if(found!=snapshot.buttonSamples.end()){
                    const auto& source=found->second;
                    sample.down=source.down;
                    sample.generation=source.generation;
                    sample.presses=source.presses;
                    sample.releases=source.releases;
                    if(source.down&&source.downSince){
                        sample.has_held_ns=1;
                        sample.held_ns=uint64_t(std::max<int64_t>(0,std::chrono::duration_cast<std::chrono::nanoseconds>(now-*source.downSince).count()));
                    }
                }else if(device.connected){
                    sample.down=device.buttons[size_t(button)];
                    sample.generation=device.generation?device.generation:uint64_t(slotIndex);
                }else continue;
                if(auto status=event.add_button(event.host,&sample))return status;
            }
        }
        return 0;
    }
    int32_t event(const PieSpxCycleEvent& event){
        switch(event.phase){
        case PIE_SPX_CAPTURE:
            return capture(event);
        case PIE_SPX_CHECKPOINT:
            checkpoints.emplace(event.checkpoint,staged);
            break;
        case PIE_SPX_ROLLBACK: {
            auto saved=checkpoints.extract(event.checkpoint);
            if(saved.empty())return 1004;
            staged=std::move(saved.mapped());
            break;
        }
        case PIE_SPX_ACCEPT:
            if(!checkpoints.erase(event.checkpoint))return 1004;
            break;
        case PIE_SPX_AFTER_TIMERS:
            prepared.clear();
            for(const auto& [id,work]:staged.outputs)
                if(slot(work.slot).connected)prepared.insert_or_assign(work.slot,work);
            break;
        case PIE_SPX_PUBLISH:
            if(service){
                for(int index:staged.releases)
                    if(!prepared.count(index))service->releaseSlot(index);
                for(const auto& [index,work]:prepared)Device::publish(*service,work);
            }
            staged.releases.clear();
            atCapture.reset();
            break;
        case PIE_SPX_ABORT:
            if(atCapture)staged=std::move(*atCapture);
            for(auto it=staged.outputs.begin();it!=staged.outputs.end();){
                auto object=instances.find(it->first);
                if(object==instances.end()||object->second.slot!=it->second.slot)
                    it=staged.outputs.erase(it);
                else ++it;
            }
            atCapture.reset();
            checkpoints.clear();
            prepared.clear();
            break;
        case PIE_SPX_PAUSE:
        case PIE_SPX_RESUME:
            if(service)service->setExecutionPaused(event.phase==PIE_SPX_PAUSE);
            break;
        default:
            return 5;
        }
        return 0;
    }
};

using Xi=ControllerSession<XInputDevice>;
using Ds=ControllerSession<DualShockDevice>;

template<class Session>
Session& session(int64_t value){return *reinterpret_cast<Session*>(value);}

template<class Device>
int32_t dispatch(int64_t* cookie,const PieSpxCycleEvent* event) noexcept {
    using Session=ControllerSession<Device>;
    if(event->abi!=PIE_SPX_CYCLE_ABI||event->size<sizeof(*event))return 5;
    try{
        if(event->phase==PIE_SPX_START){
            auto service=event->service?event->service(event->host,Device::serviceName):nullptr;
            *cookie=reinterpret_cast<int64_t>(new Session(static_cast<typename Device::Service*>(service)));
        }else if(event->phase==PIE_SPX_STOP){
            std::unique_ptr<Session> owner(&session<Session>(*cookie));
            if(owner->service)owner->service->releaseAll();
        }else return session<Session>(*cookie).event(*event);
        return 0;
    }catch(const std::bad_alloc&){return 1003;}
    catch(...){return 1004;}
}

template<class Session,class Result,class Method>
Result onObject(int64_t cookie,int64_t id,const Method& method){
    return spx::call<Result>([&]{
        auto& state=session<Session>(cookie);
        return method(state,state.instances.at(id));
    });
}
uint8_t color(int64_t value){return uint8_t(std::clamp<int64_t>(value,0,255));}
}

PIE_SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {return pie::spx::lastError(message);}
PIE_SPX_EXPORT int32_t xi_cycle(int64_t* cookie,const PieSpxCycleEvent* event) noexcept {return dispatch<XInputDevice>(cookie,event);}
PIE_SPX_EXPORT int32_t ds_cycle(int64_t* cookie,const PieSpxCycleEvent* event) noexcept {return dispatch<DualShockDevice>(cookie,event);}

// These wrappers keep native export names and types in sync with the SPX manifests.
#define PROPERTY(Session, Type, Export, Value) \
    PIE_SPX_EXPORT Type Export(int64_t cookie,int64_t object) noexcept { \
        return onObject<Session,Type>(cookie,object,[](auto& state,const auto& instance){return (Value);}); \
    }
#define SLOT_PROPERTY(Session, Type, Export, Field) \
    PROPERTY(Session, Type, Export, state.slot(instance.slot).Field)
#define BUTTON(Session, Export, EnumValue) \
    SLOT_PROPERTY(Session, uint8_t, Export, buttons[size_t(EnumValue)]) \
    PROPERTY(Session, int64_t, Export##_key, state.connected(instance)?Session::buttonId(instance.slot,int(EnumValue)):0)
#define COMMON_CONTROLLER(Session, Prefix) \
    PIE_SPX_EXPORT int64_t Prefix##_create(int64_t cookie,int64_t standard) noexcept { \
        return spx::call<int64_t>([&]{return session<Session>(cookie).create(standard!=0);}); \
    } \
    PIE_SPX_EXPORT void Prefix##_destroy(int64_t cookie,int64_t object) noexcept { \
        auto& state=session<Session>(cookie); \
        onObject<Session,int>(cookie,object,[](auto& s,auto& instance){s.detach(instance);return 0;}); \
        state.instances.erase(object); \
    } \
    PIE_SPX_EXPORT uint8_t Prefix##_attach(int64_t cookie,int64_t object,int64_t slot) noexcept { \
        return onObject<Session,uint8_t>(cookie,object,[&](auto& s,auto& instance){return s.attach(instance,slot);}); \
    } \
    PIE_SPX_EXPORT void Prefix##_detach(int64_t cookie,int64_t object) noexcept { \
        onObject<Session,int>(cookie,object,[](auto& s,auto& instance){s.detach(instance);return 0;}); \
    } \
    PIE_SPX_EXPORT uint8_t Prefix##_device_connected(int64_t cookie,int64_t,int64_t slot) noexcept { \
        return spx::call<uint8_t>([&]{return session<Session>(cookie).slot(slot).connected;}); \
    } \
    PIE_SPX_EXPORT void Prefix##_vibrate(int64_t cookie,int64_t object,double left,double right) noexcept { \
        onObject<Session,int>(cookie,object,[&](auto& s,const auto& instance){s.setVibration(instance,left,right);return 0;}); \
    } \
    PIE_SPX_EXPORT void Prefix##_stop_vibration(int64_t cookie,int64_t object) noexcept { Prefix##_vibrate(cookie,object,0,0); } \
    PROPERTY(Session, int64_t, Prefix##_count, (void(instance),state.count())) \
    PROPERTY(Session, int64_t, Prefix##_index, (void(state),instance.slot)) \
    PROPERTY(Session, uint8_t, Prefix##_attached, (void(state),instance.slot!=0)) \
    PROPERTY(Session, const char*, Prefix##_last_error, state.lastError(instance)) \
    PROPERTY(Session, double, Prefix##_left_motor, state.output(instance).left) \
    PROPERTY(Session, double, Prefix##_right_motor, state.output(instance).right) \
    SLOT_PROPERTY(Session, uint8_t, Prefix##_connected, connected) \
    SLOT_PROPERTY(Session, uint8_t, Prefix##_wireless, wireless) \
    SLOT_PROPERTY(Session, double, Prefix##_left_stick_x, leftStickX) \
    SLOT_PROPERTY(Session, double, Prefix##_left_stick_y, leftStickY) \
    SLOT_PROPERTY(Session, double, Prefix##_right_stick_x, rightStickX) \
    SLOT_PROPERTY(Session, double, Prefix##_right_stick_y, rightStickY)
#define SET_MOTOR(Session, Export, Side) \
    PIE_SPX_EXPORT void Export(int64_t cookie,int64_t object,double value) noexcept { \
        onObject<Session,int>(cookie,object,[&](auto& s,const auto& instance){ \
            const auto level=s.motor(value); \
            if(auto* work=s.editOutput(instance))work->Side=level; \
            return 0; \
        }); \
    }

COMMON_CONTROLLER(Xi, xi)
COMMON_CONTROLLER(Ds, ds)
SET_MOTOR(Xi, xi_set_left_motor, left)
SET_MOTOR(Xi, xi_set_right_motor, right)
SET_MOTOR(Ds, ds_set_left_motor, left)
SET_MOTOR(Ds, ds_set_right_motor, right)

PIE_SPX_EXPORT int64_t xi_device_subtype(int64_t cookie,int64_t,int64_t slot) noexcept {
    return spx::call<int64_t>([&]{return session<Xi>(cookie).slot(slot).subType;});
}
SLOT_PROPERTY(Xi, int64_t, xi_subtype, subType)
SLOT_PROPERTY(Xi, int64_t, xi_battery_type, batteryType)
SLOT_PROPERTY(Xi, int64_t, xi_battery_level, batteryLevel)
SLOT_PROPERTY(Xi, double, xi_left_trigger, leftTrigger)
SLOT_PROPERTY(Xi, double, xi_right_trigger, rightTrigger)
BUTTON(Xi, xi_a, XInputButton::A)
BUTTON(Xi, xi_b, XInputButton::B)
BUTTON(Xi, xi_x, XInputButton::X)
BUTTON(Xi, xi_y, XInputButton::Y)
BUTTON(Xi, xi_left_shoulder, XInputButton::LeftShoulder)
BUTTON(Xi, xi_right_shoulder, XInputButton::RightShoulder)
BUTTON(Xi, xi_left_thumb, XInputButton::LeftThumb)
BUTTON(Xi, xi_right_thumb, XInputButton::RightThumb)
BUTTON(Xi, xi_up, XInputButton::Up)
BUTTON(Xi, xi_down, XInputButton::Down)
BUTTON(Xi, xi_left, XInputButton::Left)
BUTTON(Xi, xi_right, XInputButton::Right)
BUTTON(Xi, xi_start, XInputButton::Start)
BUTTON(Xi, xi_back, XInputButton::Back)
BUTTON(Xi, xi_guide, XInputButton::Guide)

PIE_SPX_EXPORT int64_t ds_device_model(int64_t cookie,int64_t,int64_t slot) noexcept {
    return spx::call<int64_t>([&]{return session<Ds>(cookie).slot(slot).model;});
}
PROPERTY(Ds, const char*, ds_model_name, dualShockModelLabel(state.slot(instance.slot).model))
SLOT_PROPERTY(Ds, const char*, ds_name, name.c_str())
SLOT_PROPERTY(Ds, int64_t, ds_model, model)
SLOT_PROPERTY(Ds, int64_t, ds_vid, vid)
SLOT_PROPERTY(Ds, int64_t, ds_pid, pid)
SLOT_PROPERTY(Ds, int64_t, ds_battery, battery)
SLOT_PROPERTY(Ds, uint8_t, ds_charging, charging)
SLOT_PROPERTY(Ds, uint8_t, ds_has_sensors, hasSensors)
SLOT_PROPERTY(Ds, uint8_t, ds_has_touchpad, hasTouchpad)
SLOT_PROPERTY(Ds, uint8_t, ds_needs_driver, needsDriver)
SLOT_PROPERTY(Ds, double, ds_l2, l2)
SLOT_PROPERTY(Ds, double, ds_r2, r2)
SLOT_PROPERTY(Ds, double, ds_accel_x, accelX)
SLOT_PROPERTY(Ds, double, ds_accel_y, accelY)
SLOT_PROPERTY(Ds, double, ds_accel_z, accelZ)
SLOT_PROPERTY(Ds, double, ds_gyro_x, gyroX)
SLOT_PROPERTY(Ds, double, ds_gyro_y, gyroY)
SLOT_PROPERTY(Ds, double, ds_gyro_z, gyroZ)
SLOT_PROPERTY(Ds, uint8_t, ds_touch1_active, touch1Active)
SLOT_PROPERTY(Ds, double, ds_touch1_x, touch1X)
SLOT_PROPERTY(Ds, double, ds_touch1_y, touch1Y)
SLOT_PROPERTY(Ds, uint8_t, ds_touch2_active, touch2Active)
SLOT_PROPERTY(Ds, double, ds_touch2_x, touch2X)
SLOT_PROPERTY(Ds, double, ds_touch2_y, touch2Y)
BUTTON(Ds, ds_cross, DualShockButton::Cross)
BUTTON(Ds, ds_circle, DualShockButton::Circle)
BUTTON(Ds, ds_square, DualShockButton::Square)
BUTTON(Ds, ds_triangle, DualShockButton::Triangle)
BUTTON(Ds, ds_l1, DualShockButton::L1)
BUTTON(Ds, ds_r1, DualShockButton::R1)
BUTTON(Ds, ds_l2_button, DualShockButton::L2Button)
BUTTON(Ds, ds_r2_button, DualShockButton::R2Button)
BUTTON(Ds, ds_l3, DualShockButton::L3)
BUTTON(Ds, ds_r3, DualShockButton::R3)
BUTTON(Ds, ds_up, DualShockButton::Up)
BUTTON(Ds, ds_down, DualShockButton::Down)
BUTTON(Ds, ds_left, DualShockButton::Left)
BUTTON(Ds, ds_right, DualShockButton::Right)
BUTTON(Ds, ds_share, DualShockButton::Share)
BUTTON(Ds, ds_options, DualShockButton::Options)
BUTTON(Ds, ds_ps, DualShockButton::PS)
BUTTON(Ds, ds_touchpad, DualShockButton::Touchpad)
BUTTON(Ds, ds_mute, DualShockButton::Mute)

#define LED(Channel) \
    PROPERTY(Ds, int64_t, ds_led_##Channel, state.output(instance).Channel) \
    PIE_SPX_EXPORT void ds_set_led_##Channel(int64_t cookie,int64_t object,int64_t level) noexcept { \
        onObject<Ds,int>(cookie,object,[&](auto& s,const auto& instance){ \
            if(auto* work=s.editOutput(instance)){work->hasLed=true;work->Channel=color(level);} \
            return 0; \
        }); \
    }
LED(r)
LED(g)
LED(b)
PIE_SPX_EXPORT void ds_set_led(int64_t cookie,int64_t object,int64_t r,int64_t g,int64_t b) noexcept {
    onObject<Ds,int>(cookie,object,[&](auto& s,const auto& instance){
        if(auto* work=s.editOutput(instance)){
            work->hasLed=true;work->r=color(r);work->g=color(g);work->b=color(b);
        }
        return 0;
    });
}
