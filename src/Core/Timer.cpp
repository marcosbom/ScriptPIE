#include "Timer.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace pie {
bool timerMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return owner=="timer"||detail::symbolType(program,scope,owner)=="timer";
}
const char* timerProperty(std::string_view member){
    if(member=="interval"||member=="count"||member=="id"||member=="lastreturn")return "long";
    if(member=="elapsed")return "double";
    if(member=="running")return "boolean";
    return nullptr;
}
bool timerMethod(std::string_view member){return member=="start"||member=="reset"||member=="stop";}

double TimerState::elapsed(Clock::time_point now)const{
    return running_?std::chrono::duration<double,std::milli>(now-started_).count():frozen_;
}
Value TimerState::get(std::string_view member,Clock::time_point now,Location at)const{
    if(member=="interval")return interval_;
    if(member=="count")return count_;
    if(member=="lastreturn")return lastReturn_;
    if(member=="id")return id;
    if(member=="elapsed")return elapsed(now);
    if(member=="running")return running_;
    throw Error(at,"Propriedade Timer nao legivel: "+std::string(member));
}
void TimerState::start(Clock::time_point now){
    started_=now;frozen_=0;count_=0;lastReturn_=0;next_=double(interval_);running_=true;
}
void TimerState::stop(Clock::time_point now){
    frozen_=elapsed(now);running_=false;
}
void TimerState::setInterval(int64_t value,Clock::time_point now){
    if(value==interval_)return;
    interval_=value;next_=elapsed(now)+double(interval_);
}
bool TimerState::fireIfDue(Clock::time_point now){
    if(!running_||interval_<=0)return false;
    const auto time=elapsed(now);
    if(time<next_)return false;
    // Preserve the phase but skip missed intervals, without a catch-up loop.
    const auto period=double(interval_);
    next_=time+(period-std::fmod(time-next_,period));
    if(count_<std::numeric_limits<int64_t>::max())++count_;
    return true;
}
void TimerState::complete(int64_t result,Clock::time_point now){
    lastReturn_=result;
    if(result==TimerCancel)stop(now);
}

TimerInstance Runtime::newTimer(Location at,bool standard){
    timers_.erase(std::remove_if(timers_.begin(),timers_.end(),[](const auto& item){return item.expired();}),timers_.end());
    if(timers_.size()>=64||(!standard&&nextTimerId_==std::numeric_limits<int64_t>::max()))
        throw Error(at,"Limite de instancias Timer excedido.",ErrorCode::ResourceLimit);
    auto timer=std::make_shared<TimerState>(standard?0:nextTimerId_++);
    timers_.push_back(timer);return timer;
}
TimerInstance Runtime::timerState(const std::string& owner,Location at){
    if(owner=="timer"){if(!timer_)timer_=newTimer(at,true);return timer_;}
    auto value=read(owner,at);
    if(auto timer=std::get_if<TimerInstance>(&value);timer&&*timer)return *timer;
    throw Error(at,"Instancia Timer ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
Value Runtime::timerCall(const std::string& owner,const std::string& member,Location at){
    auto timer=timerState(owner,at);
    if(member=="stop")timer->stop(timerClock_);
    else if(member=="start"||member=="reset")timer->start(timerClock_);
    else throw Error(at,"Metodo Timer desconhecido: "+member);
    return int64_t(0);
}
bool Runtime::assignTimerCallback(const Statement& statement){
    const auto& name=statement.name;
    if(name.size()<9||name.compare(name.size()-8,8,".execute")!=0)return false;
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    std::string owner,member;
    if(!timerMember(name,program_,scope,owner,member))return false;
    auto state=timerState(owner,statement.at);
    const auto& expr=statement.expression;
    state->callback=expr->kind==Expr::AddressOf?expr->text:std::string();
    state->callbackAt=expr->at;
    return true;
}
void Runtime::dispatchTimers(){
    if(timers_.empty())return;
    // Copy weak references: callbacks may create or release other timers.
    const auto scheduled=timers_;
    for(const auto& weak:scheduled){
        auto state=weak.lock();
        if(!state||!state->fireIfDue(timerClock_)||state->callback.empty())continue;
        const auto at=state->callbackAt;
        tick(at,true);
        const auto& routine=program_.routines.at(state->callback);
        auto argument=std::make_shared<Expr>();argument->at=at;argument->value=state->id;
        state->complete(std::get<int64_t>(invokeRoutine(routine,{argument},at,nullptr,{})),timerClock_);
    }
}
void Runtime::stopTimers()noexcept{
    for(const auto& weak:timers_)if(auto state=weak.lock())state->stop(timerClock_);
}
}
