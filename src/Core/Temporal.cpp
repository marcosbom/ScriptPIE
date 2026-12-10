#include "Temporal.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace pie {
void InputAccumulator::baseline(const std::string& name,bool down,InputClock::time_point at){
    auto& value=live_[name];value.down=down;value.presses=value.releases=0;value.downSince=down?std::optional<InputClock::time_point>(at):std::nullopt;
    if(value.generation<UINT64_MAX)++value.generation;
}
void InputAccumulator::update(const std::string& name,bool down,InputClock::time_point at){
    auto found=live_.find(name);if(found==live_.end()){baseline(name,false,at);found=live_.find(name);}
    auto& value=found->second;if(value.down==down)return;
    value.down=down;
    if(down){if(value.presses<INT64_MAX)++value.presses;value.downSince=at;}
    else{if(value.releases<INT64_MAX)++value.releases;value.downSince.reset();}
}
void InputAccumulator::erasePrefix(const std::string& prefix){
    for(auto it=live_.lower_bound(prefix);it!=live_.end()&&it->first.rfind(prefix,0)==0;){
        it=live_.erase(it);
    }
}
ButtonSamples InputAccumulator::capture(){
    auto result=live_;for(auto& [name,value]:live_)value.presses=value.releases=0;return result;
}
void TemporalState::begin(const InputFrame& frame,const std::map<std::string,Location>& references){
    if(last_&&frame.at<*last_)throw Error({},"Relogio de entrada retrocedeu.",ErrorCode::Internal);
    bool first=!started_;if(first)started_=frame.at;
    now_=frame.at;elapsed_=std::chrono::duration<double>(now_-*started_).count();current_=frame.values;pending_.clear();observations_.clear();
    current_["system.elapsed"]=elapsed_;current_["system.interval"]=last_?std::chrono::duration<double>(now_-*last_).count():0.0;current_["system.cycle"]=int64_t(std::min(cycle_,uint64_t(INT64_MAX)));
    current_["system.deltatimer"]=last_?std::chrono::duration<double,std::milli>(now_-*last_).count():0.0;
    auto observed=references;
    for(const auto& [name,sample]:frame.buttons)observed.emplace(name,Location{});
    for(const auto& [name,at]:observed){
        auto source=frame.buttons.find(name);const ButtonSample* sample=source==frame.buttons.end()?nullptr:&source->second;
        bool down=false;
        if(name.rfind("@joy:",0)==0||name.rfind("@spx:",0)==0){
            down=sample?sample->down:false;
            if(sample&&(sample->presses<0||sample->releases<0))throw Error(at,"Snapshot temporal inconsistente.",ErrorCode::Internal);
        }else{
            auto input=current_.find(name);if(input!=current_.end())down=truth(input->second,at);
            if(sample&&(sample->down!=down||sample->presses<0||sample->releases<0))throw Error(at,"Snapshot temporal inconsistente.",ErrorCode::Internal);
        }
        auto previous=history_.find(name);bool before=previous!=history_.end()&&previous->second.down;
        uint64_t generation=sample?sample->generation:0;
        bool synchronize=first||previous==history_.end()||generation!=previous->second.generation;
        ButtonObservation observation;observation.down=down;
        History history;history.down=down;history.generation=generation;
        if(!synchronize){observation.presses=std::max(sample?sample->presses:0,down&&!before?int64_t(1):int64_t(0));observation.releases=std::max(sample?sample->releases:0,before&&!down?int64_t(1):int64_t(0));}
        if(down){
            if(synchronize)history.since=now_;
            else if(sample&&sample->downSince)history.since=std::max(*started_,std::min(now_,*sample->downSince));
            else if(observation.presses||!before)history.since=now_;
            else history.since=previous->second.since.value_or(now_);
            observation.held=std::max(0.0,std::chrono::duration<double>(now_-*history.since).count());
        }
        pending_[name]=history;observations_[name]=observation;
    }
}
void TemporalState::finish(){previous_=current_;history_=std::move(pending_);last_=now_;if(cycle_<UINT64_MAX)++cycle_;}
Value TemporalState::query(const std::string& function,const std::string& input,double threshold,Location at)const{
    auto found=observations_.find(input);if(found==observations_.end())throw Error(at,"Entrada temporal nao compilada: "+input,ErrorCode::Internal);
    const auto& value=found->second;
    if(function=="pressed")return value.presses>0;
    if(function=="released")return value.releases>0;
    if(function=="presscount")return value.presses;
    if(function=="releasecount")return value.releases;
    if(function=="heldtime")return value.held;
    if(function=="helddown"){
        if(!std::isfinite(threshold)||threshold<0)throw Error(at,"HeldDown requer duracao finita >= 0 segundos.");
        return value.down&&value.held>=threshold;
    }
    throw Error(at,"Funcao temporal desconhecida.",ErrorCode::Internal);
}
Value TemporalState::queryDynamic(const std::string& function,const std::string& input,double threshold,Location at)const{
    auto found=observations_.find(input);
    if(found==observations_.end())return queryNeutral(function,threshold,at);
    return query(function,input,threshold,at);
}
Value TemporalState::queryNeutral(const std::string& function,double threshold,Location at)const{
    if(function=="pressed"||function=="released")return false;
    if(function=="presscount"||function=="releasecount")return int64_t(0);
    if(function=="heldtime")return 0.0;
    if(function=="helddown"){
        if(!std::isfinite(threshold)||threshold<0)throw Error(at,"HeldDown requer duracao finita >= 0 segundos.");
        return false;
    }
    throw Error(at,"Funcao temporal desconhecida.",ErrorCode::Internal);
}
bool TemporalState::every(const Expr* point,double period,Location at){
    if(!point)throw Error(at,"Temporizador sem ponto de chamada.",ErrorCode::Internal);
    if(!std::isfinite(period)||period<=0)throw Error(at,"Every requer periodo finito > 0 segundos.");
    auto& timer=timers_[point];
    if(timer.evaluated&&timer.cycle==cycle_)return timer.result;
    if(!timer.evaluated||timer.period!=period){timer.period=period;timer.next=elapsed_+period;timer.result=false;}
    else if(elapsed_>=timer.next||timer.next-elapsed_<=std::chrono::duration<double>(InputClock::duration(1)).count()){timer.result=true;double remainder=std::fmod(std::max(0.0,elapsed_-timer.next),period);timer.next=elapsed_+(period-remainder);}
    else timer.result=false;
    timer.evaluated=true;timer.cycle=cycle_;return timer.result;
}
namespace detail {
bool temporalInputFunction(const std::string& name){static const std::set<std::string> names{"pressed","released","presscount","releasecount","heldtime","helddown"};return names.count(name)>0;}
bool temporalFunction(const std::string& name){return name=="every"||temporalInputFunction(name);}
const char* temporalResult(const std::string& name){return name=="presscount"||name=="releasecount"?"long":name=="heldtime"?"double":"boolean";}
bool temporalClock(const std::string& name){return name=="system.elapsed"||name=="system.interval"||name=="system.cycle"||name=="system.deltatimer";}
int checkedFps(const Value& value,Location at){
    double fps=number(value,at);
    if(!std::isfinite(fps)||fps<0||fps>1000||std::trunc(fps)!=fps)throw Error(at,"System.FPS requer inteiro de 0 a 1000 (0 = ilimitado).");
    return static_cast<int>(fps);
}
}
}
