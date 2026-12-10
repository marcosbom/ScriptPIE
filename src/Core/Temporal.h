#pragma once
#include "Script.h"

namespace pie {
using InputClock=std::chrono::steady_clock;
struct ButtonSample {
    bool down=false;
    int64_t presses=0,releases=0;
    std::optional<InputClock::time_point> downSince;
    uint64_t generation=0;
};
using ButtonSamples=std::map<std::string,ButtonSample>;
struct InputFrame {Properties values;ButtonSamples buttons;InputClock::time_point at;};
// The owner locks both this accumulator and its live device values during update/capture.
class InputAccumulator {
public:
    void baseline(const std::string& name,bool down,InputClock::time_point at);
    void update(const std::string& name,bool down,InputClock::time_point at);
    void erasePrefix(const std::string& prefix);
    ButtonSamples capture();
private:
    ButtonSamples live_;
};
class TemporalState {
public:
    void begin(const InputFrame& frame,const std::map<std::string,Location>& references);
    void finish();
    void setFps(int fps){current_["system.fps"]=int64_t(fps);}
    Value query(const std::string& function,const std::string& input,double threshold,Location at)const;
    Value queryDynamic(const std::string& function,const std::string& input,double threshold,Location at)const;
    Value queryNeutral(const std::string& function,double threshold,Location at)const;
    bool every(const Expr* point,double period,Location at);
    const Properties& values()const{return current_;}
    const Properties& previous()const{return previous_;}
    const std::map<std::string,ButtonObservation>& observations()const{return observations_;}
private:
    struct History {bool down=false;uint64_t generation=0;std::optional<InputClock::time_point> since;};
    struct Timer {double period=0,next=0;uint64_t cycle=0;bool evaluated=false,result=false;};
    Properties current_,previous_;
    std::map<std::string,History> history_,pending_;
    std::map<std::string,ButtonObservation> observations_;
    std::map<const Expr*,Timer> timers_;
    std::optional<InputClock::time_point> started_,last_;
    InputClock::time_point now_{};
    uint64_t cycle_=0;
    double elapsed_=0;
};
namespace detail {
enum class CycleBudgetProperty { None, Instructions };
inline CycleBudgetProperty cycleBudgetProperty(const std::string& name){
    if(name=="system.cycleinstructionlimit")return CycleBudgetProperty::Instructions;
    return CycleBudgetProperty::None;
}
bool temporalInputFunction(const std::string& name);
bool temporalFunction(const std::string& name);
const char* temporalResult(const std::string& name);
bool temporalClock(const std::string& name);
int checkedFps(const Value& value,Location at);
}
}
