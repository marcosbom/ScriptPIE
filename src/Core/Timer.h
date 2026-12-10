#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
inline constexpr int64_t TimerCancel=-1;
bool timerMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member);
const char* timerProperty(std::string_view member);
bool timerMethod(std::string_view member);

class TimerState {
public:
    using Clock=std::chrono::steady_clock;
    explicit TimerState(int64_t identifier):id(identifier){}
    Value get(std::string_view member,Clock::time_point now,Location at)const;
    void start(Clock::time_point now);
    void stop(Clock::time_point now);
    void setInterval(int64_t value,Clock::time_point now);
    bool fireIfDue(Clock::time_point now);
    void complete(int64_t result,Clock::time_point now);

    const int64_t id;
    std::string callback;
    Location callbackAt;
private:
    double elapsed(Clock::time_point now)const;
    Clock::time_point started_{};
    int64_t interval_=0,count_=0,lastReturn_=0;
    double frozen_=0,next_=0;
    bool running_=false;
};
}
