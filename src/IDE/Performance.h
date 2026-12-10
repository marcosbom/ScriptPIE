#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
struct PerformanceSnapshot {
    uint64_t samples=0,noSlack=0;
    int targetFps=0;
    double workMs=0,meanMs=0,maxMs=0,p95Ms=0,inputMs=0,scriptMs=0,outputMs=0,monitorMs=0,waitMs=0,pauseMs=0;
};
class ExecutionPerformance {
    PerformanceSnapshot data_;
    std::array<double,256> history_{};
    size_t size_=0,next_=0;
public:
    void record(double work,double input,double script,double output,double monitor,int fps){
        ++data_.samples;data_.workMs=work;data_.meanMs+=(work-data_.meanMs)/double(data_.samples);data_.maxMs=std::max(data_.maxMs,work);
        data_.inputMs=input;data_.scriptMs=script;data_.outputMs=output;data_.monitorMs=monitor;data_.targetFps=fps;
        if(fps>0&&work+1.0>1000.0/fps)++data_.noSlack;
        history_[next_]=work;next_=(next_+1)%history_.size();size_=std::min(size_+1,history_.size());
        if(data_.samples==1)data_.p95Ms=work;
    }
    void pause(double ms){data_.pauseMs+=ms;}
    void waited(double ms){data_.waitMs=ms;}
    PerformanceSnapshot snapshot(bool percentile=false){
        if(percentile&&size_){auto sorted=history_;std::sort(sorted.begin(),sorted.begin()+size_);data_.p95Ms=sorted[size_t(std::ceil(size_*0.95))-1];}
        return data_;
    }
};
