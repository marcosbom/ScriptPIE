#include "DebugControl.h"
namespace pie {
void DebugControl::updateEnabled(){enabled_=!stopped_&&(mode_!=Mode::Run||!breakpoints_.empty());}
void DebugControl::configure(const Program& program,Mode mode){
    std::lock_guard lock(mutex_);firstColumns_.clear();
    for(auto at:debugLocations(program)){auto key=std::make_pair(at.document,at.line);auto found=firstColumns_.find(key);if(found==firstColumns_.end()||at.column<found->second)firstColumns_[key]=at.column;}
    stopped_=false;paused_=false;mode_=mode;currentCycle_=0;targetCycle_=1;targetDepth_=0;point_={};updateEnabled();
}
void DebugControl::setBreakpoints(Breakpoints points){std::lock_guard lock(mutex_);breakpoints_=std::move(points);updateEnabled();}
void DebugControl::setCycle(uint64_t cycle){std::lock_guard lock(mutex_);currentCycle_=cycle;}
DebugPoint DebugControl::point()const{std::lock_guard lock(mutex_);return point_;}
void DebugControl::run(){std::lock_guard lock(mutex_);mode_=Mode::Run;paused_=false;updateEnabled();wake_.notify_all();}
void DebugControl::line(){std::lock_guard lock(mutex_);mode_=Mode::Line;paused_=false;updateEnabled();wake_.notify_all();}
void DebugControl::cycle(){std::lock_guard lock(mutex_);mode_=Mode::Cycle;targetCycle_=paused_&&point_.initializing?0:currentCycle_==UINT64_MAX?UINT64_MAX:currentCycle_+1;paused_=false;updateEnabled();wake_.notify_all();}
bool DebugControl::over(){
    std::lock_guard lock(mutex_);if(stopped_||!paused_)return false;
    targetDepth_=point_.depth;mode_=Mode::Over;paused_=false;updateEnabled();wake_.notify_all();return true;
}
bool DebugControl::out(){
    std::lock_guard lock(mutex_);if(stopped_||!paused_||point_.depth==0)return false;
    targetDepth_=point_.depth;mode_=Mode::Out;paused_=false;updateEnabled();wake_.notify_all();return true;
}
void DebugControl::cancel(){std::lock_guard lock(mutex_);stopped_=true;paused_=false;updateEnabled();wake_.notify_all();}
void DebugControl::visit(const DebugPoint& point,const std::function<void()>& publish){
    if(!enabled_.load())return;
    std::unique_lock lock(mutex_);currentCycle_=point.cycle;
    if(stopped_)return;
    auto key=std::make_pair(point.at.document,point.at.line);auto column=firstColumns_.find(key);
    bool breakpoint=breakpoints_.count(key)&&column!=firstColumns_.end()&&column->second==point.at.column;
    bool depthStep=(mode_==Mode::Over&&point.depth<=targetDepth_)||(mode_==Mode::Out&&point.depth<targetDepth_);
    if(mode_!=Mode::Line&&!(mode_==Mode::Cycle&&!point.initializing&&point.cycle>=targetCycle_)&&!depthStep&&!breakpoint)return;
    point_=point;paused_=true;lock.unlock();publish();lock.lock();
    wake_.wait(lock,[&]{return stopped_||!paused_.load();});
}
}
