#pragma once
#include "Debug.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <set>
namespace pie {
class DebugControl {
public:
    enum class Mode {Run,Line,Cycle,Over,Out};
    using Breakpoints=std::set<std::pair<int,int>>;
    void configure(const Program& program,Mode mode);
    void setBreakpoints(Breakpoints points);
    void setCycle(uint64_t cycle);
    void run();
    void line();
    void cycle();
    bool over();
    bool out();
    void cancel();
    bool paused()const{return paused_.load();}
    bool enabled()const{return enabled_.load();}
    DebugPoint point()const;
    void visit(const DebugPoint& point,const std::function<void()>& publish);
private:
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic_bool paused_{false},enabled_{false};
    bool stopped_=true;
    Mode mode_=Mode::Run;
    uint64_t currentCycle_=0,targetCycle_=1;
    size_t targetDepth_=0;
    DebugPoint point_;
    Breakpoints breakpoints_;
    std::map<std::pair<int,int>,int> firstColumns_;
    void updateEnabled();
};
}
