#include "IDE/Engine.h"
#include <QCoreApplication>
#include <iostream>
#include <thread>
using namespace pie;
using Clock=std::chrono::steady_clock;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
struct DebugBackend:pie::Backend {
    std::atomic_bool input{false};std::atomic_int releases{0};mutable std::mutex mutex;
    std::vector<Clock::time_point> starts,ends;std::vector<Properties> outputs;
    bool resolve(const std::string& name,PropertyInfo& info)const override{if(name=="keyboard.b"||name=="keyboard.a"){info.type=PropertyInfo::Boolean;info.writable=name=="keyboard.b";return true;}return false;}
    Properties snapshot(bool)override{return {{"keyboard.a",input.load()}};}
    InputFrame captureInput()override{auto now=Clock::now();{std::lock_guard lock(mutex);starts.push_back(now);}return {snapshot(true),{},now};}
    std::vector<Device> devices()const override{return {};}
    void publish(const Properties& value)override{std::lock_guard lock(mutex);outputs.push_back(value);ends.push_back(Clock::now());}
    void releaseAll()override{++releases;}
    size_t publications()const{std::lock_guard lock(mutex);return outputs.size();}
    void verifyRest(){std::lock_guard lock(mutex);for(size_t i=1;i<starts.size()&&i<=ends.size();++i)require(starts[i]-ends[i-1]>=std::chrono::milliseconds(1),"debugger transitions preserve real 1 ms rest after work");}
};
Program code(DebugBackend& backend,const std::string& main,const std::string& routines={}){return compile(main,routines,[&](const auto& name,auto& info){return backend.resolve(name,info);});}
Engine::Monitor waitPause(Engine& engine,int line,int document,uint64_t cycle,uint64_t after=0){
    auto deadline=Clock::now()+std::chrono::seconds(3);
    while(Clock::now()<deadline){auto monitor=engine.monitor();if(engine.paused()&&monitor.paused&&monitor.point.sequence>after&&monitor.point.at.line==line&&monitor.point.at.document==document&&monitor.point.cycle==cycle)return monitor;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    auto monitor=engine.monitor();std::cerr<<"Expected pause "<<cycle<<":"<<document<<":"<<line<<", got running="<<engine.running()<<" paused="<<engine.paused()<<" at "<<monitor.point.cycle<<":"<<monitor.point.at.document<<":"<<monitor.point.at.line<<"\n";throw std::runtime_error("debug pause timeout");
}
Engine::Monitor step(Engine& engine,int line,int document,uint64_t cycle){auto previous=engine.monitor().point.sequence;engine.debugLine();return waitPause(engine,line,document,cycle,previous);}
const std::string mainCode="Dim cycles As Long\nDim x As Long\ncycles++\nx = 1\nKeyboard.B = True\nx = F(x)\nx++\n";
const std::string routines="Function F(ByVal value As Long) As Long\nDim local As Long\nlocal = value + 10\nReturn local\nEnd Function\n";
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    DebugBackend backend;Engine engine(backend);std::atomic_bool failed{false};QObject::connect(&engine,&Engine::failed,&app,[&](int,int,const QString& text,int,int){std::cerr<<text.toStdString()<<"\n";failed=true;},Qt::DirectConnection);
    engine.setFps(0);engine.start(code(backend,mainCode,routines),DebugControl::Mode::Cycle);
    auto paused=waitPause(engine,3,0,1);require(paused.cycles==1&&std::get<int64_t>(paused.variables.at("cycles"))==1&&std::get<int64_t>(paused.variables.at("x"))==12,"F8 startup executes exactly first cycle and pauses before second");require(backend.publications()==1&&truth(paused.outputs.at("keyboard.b"))&&backend.releases==0,"pause keeps last completed cycle outputs owned");
    double frozen=number(paused.inputs.at("system.elapsed"));backend.input=true;std::this_thread::sleep_for(std::chrono::milliseconds(80));auto still=engine.monitor();require(number(still.inputs.at("system.elapsed"))==frozen&&!truth(still.inputs.at("keyboard.a"))&&backend.publications()==1,"paused cycle neither captures inputs nor advances clocks/publishes outputs");
    paused=step(engine,4,0,1);require(std::get<int64_t>(paused.variables.at("cycles"))==2,"F8 executes one statement");
    paused=step(engine,5,0,1);require(std::get<int64_t>(paused.variables.at("x"))==1,"assignment visible at next stop");
    paused=step(engine,6,0,1);require(backend.publications()==1,"mid-cycle output assignment remains pending");
    paused=step(engine,3,1,1);require(paused.point.depth==1&&paused.point.routine=="f"&&std::get<int64_t>(paused.variables.at("value"))==1&&std::get<int64_t>(paused.variables.at("local"))==0,"F8 enters routine body and exposes locals, skipping declaration");
    paused=step(engine,4,1,1);require(std::get<int64_t>(paused.variables.at("local"))==11,"routine local updates visible while paused");
    paused=step(engine,7,0,1);require(std::get<int64_t>(paused.variables.at("x"))==11&&!paused.variables.count("local"),"Return resumes caller and restores inspection scope");
    auto sequence=paused.point.sequence;engine.debugCycle();paused=waitPause(engine,3,0,2,sequence);require(paused.cycles==2&&backend.publications()==2&&truth(paused.inputs.at("keyboard.a")),"one-cycle command finishes current cycle and captures next snapshot");require(number(paused.inputs.at("system.interval"))>=.08,"real interval includes deliberate debugger wall time");backend.verifyRest();
    auto begin=Clock::now();engine.stop();require(Clock::now()-begin<std::chrono::milliseconds(200)&&backend.releases==1&&!engine.running()&&!engine.paused(),"F6 cancels debugger wait and releases outputs promptly");require(!failed,"stepping and long debugger pauses do not trigger interpreter errors");
    DebugBackend breaks;Engine breakpoint(breaks);breakpoint.setFps(0);breakpoint.setBreakpoints({{0,4}});breakpoint.start(code(breaks,mainCode,routines));paused=waitPause(breakpoint,4,0,0);require(paused.cycles==0&&breaks.publications()==0,"F9 breakpoint stops before statement in first cycle");sequence=paused.point.sequence;breakpoint.debugRun();paused=waitPause(breakpoint,4,0,1,sequence);require(paused.cycles==1,"F5 continues past current breakpoint then re-hits next visit");
    breakpoint.setBreakpoints({{0,7}});sequence=paused.point.sequence;breakpoint.debugCycle();paused=waitPause(breakpoint,7,0,1,sequence);require(paused.cycles==1,"advance cycle respects an intervening breakpoint");breakpoint.stop();breaks.verifyRest();
    DebugBackend alternating;Engine outputs(alternating);outputs.setFps(0);outputs.start(code(alternating,"Dim n As Long\nn++\nKeyboard.B = (n Mod 2 = 1)\n"),DebugControl::Mode::Cycle);paused=waitPause(outputs,2,0,1);require(truth(paused.outputs.at("keyboard.b")),"first published cycle down");paused=step(outputs,3,0,1);require(truth(paused.outputs.at("keyboard.b"))&&std::get<int64_t>(paused.variables.at("n"))==2,"step conserves old physical output while new cycle differs");sequence=paused.point.sequence;outputs.debugLine();paused=waitPause(outputs,2,0,2,sequence);require(!truth(paused.outputs.at("keyboard.b"))&&alternating.publications()==2,"output changes only at cycle completion");outputs.stop();
    DebugBackend declarations;Engine empty(declarations);empty.setFps(0);empty.start(code(declarations,"Const N = 7\nDim value As Long = N\n"),DebugControl::Mode::Cycle);paused=waitPause(empty,0,0,1);require(paused.cycles==1&&std::get<int64_t>(paused.variables.at("value"))==7,"declarations-only program can pause at boundary without declaration stops");empty.stop();
    std::cout<<"PASS: "<<checks<<" engine debugger checks (bootstrap/line/cycle, F9 resume, routine scope, frozen snapshots, atomic output publication, real pause and stop)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
