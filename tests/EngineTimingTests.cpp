#include "IDE/Engine.h"
#include "Platform.Windows/WindowsNative.h"
#include <QCoreApplication>
#include <algorithm>
#include <iostream>
#include <thread>
using Clock=std::chrono::steady_clock;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
class TimedBackend:public pie::Backend {
public:
    explicit TimedBackend(int work=0):workMs(work){}
    int workMs=0;std::atomic_int releases{0};mutable std::mutex mutex;
    std::vector<Clock::time_point> starts,ends;
    pie::NativeServices nativeServices()const override{return pie::windowsNativeServices();}
    bool resolve(const std::string& name,pie::PropertyInfo& info)const override{if(name=="keyboard.a"){info.type=pie::PropertyInfo::Boolean;info.temporal=true;return true;}return false;}
    pie::Properties snapshot(bool)override{return {{"keyboard.a",false}};}
    pie::InputFrame captureInput()override{auto at=Clock::now();{std::lock_guard lock(mutex);starts.push_back(at);}return {snapshot(true),{},at};}
    std::vector<pie::Device> devices()const override{return {};}
    void publish(const pie::Properties&)override{if(workMs)std::this_thread::sleep_for(std::chrono::milliseconds(workMs));std::lock_guard lock(mutex);ends.push_back(Clock::now());}
    void releaseAll()override{++releases;}
    bool waitFor(size_t count){auto until=Clock::now()+std::chrono::seconds(2);while(Clock::now()<until){{std::lock_guard lock(mutex);if(starts.size()>=count)return true;}std::this_thread::sleep_for(std::chrono::milliseconds(1));}return false;}
    void verifyPause(){
        std::lock_guard lock(mutex);require(starts.size()>=5&&ends.size()>=4,"enough timing samples");
        for(size_t i=1;i<starts.size()&&i<=ends.size();++i){require(starts[i]-ends[i-1]>=std::chrono::milliseconds(1),"minimum 1 ms rest after publication/work");require(starts[i]-starts[i-1]>=std::chrono::milliseconds(1),"start frequency bounded to at most 1000 Hz");}
    }
};
pie::Program program(TimedBackend& backend,const std::string& code="Dim n As Long\nn++\n"){return pie::compile(code,[&](const auto& name,auto& info){return backend.resolve(name,info);});}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    for(int work:{0,3}){
        TimedBackend backend(work);Engine engine(backend);std::atomic_bool failed{false};
        QObject::connect(&engine,&Engine::failed,&app,[&](int,int,const QString&,int,int){failed=true;},Qt::DirectConnection);
        engine.setFps(0);engine.start(program(backend));require(backend.waitFor(8),"unlimited engine advances");engine.stop();require(!failed,"timing script succeeds");backend.verifyPause();require(backend.releases==1,"stop releases backend ownership");
        auto monitor=engine.monitor();require(monitor.cycles>=5&&std::get<int64_t>(monitor.variables.at("n"))==int64_t(monitor.cycles),"cycle and persistent variable remain coherent");require(std::get<int64_t>(monitor.inputs.at("system.cycle"))==int64_t(monitor.cycles)-1,"System.Cycle is zero-based");require(std::get<double>(monitor.inputs.at("system.interval"))>=0.001,"System.Interval contains real start spacing");
    }
    TimedBackend changing;Engine engine(changing);engine.setFps(120);engine.start(program(changing));
    std::thread rates([&]{for(int i=0;i<30;++i){engine.setFps(i%2?0:120);std::this_thread::sleep_for(std::chrono::milliseconds(1));}});
    bool advanced=changing.waitFor(8);rates.join();engine.stop();require(advanced,"rate-change engine advances");changing.verifyPause();
    TimedBackend slow;Engine sleeping(slow);sleeping.setFps(1);sleeping.start(program(slow));require(slow.waitFor(1),"first slow cycle starts immediately");std::this_thread::sleep_for(std::chrono::milliseconds(30));auto begin=Clock::now();sleeping.stop();require(Clock::now()-begin<std::chrono::milliseconds(200),"stop interrupts long wait promptly");
    TimedBackend timers;Engine periodic(timers);periodic.setFps(0);periodic.start(program(timers,"Dim pulses As Long\nIf Every(0.02) Then pulses++\n"));std::this_thread::sleep_for(std::chrono::milliseconds(180));periodic.stop();auto monitor=periodic.monitor();require(monitor.cycles>2&&std::get<int64_t>(monitor.variables.at("pulses"))>=1,"Every follows wall clock in live engine without blocking");
    TimedBackend scripted;Engine hundred(scripted);hundred.setFps(30);
    hundred.start(program(scripted,"System.FPS = 100\nDim dt As Double\nDim selected As Long\ndt = System.DeltaTimer\nselected = System.FPS\n"));
    require(scripted.waitFor(12),"script configures custom 100 FPS");hundred.stop();scripted.verifyPause();
    auto configured=hundred.monitor();require(configured.cycles>=10&&std::get<int64_t>(configured.variables.at("selected"))==100,"script FPS readback and monitor");
    require(pie::number(configured.inputs.at("system.fps"))==100&&pie::number(configured.variables.at("dt"))>=10,"real milliseconds with target 100 FPS");
    {std::lock_guard lock(scripted.mutex);auto spacing=std::chrono::duration<double,std::milli>(scripted.starts.back()-scripted.starts.front()).count()/(scripted.starts.size()-1);require(spacing>=10&&spacing<20,"100 FPS target changes next wait, not old 30 FPS");}
    TimedBackend switched;Engine switching(switched);switching.setFps(1);switching.start(program(switched,"If System.Cycle = 0 Then System.FPS = 0\n"));require(switched.waitFor(6),"script FPS zero selects unlimited immediately");switching.stop();switched.verifyPause();
    TimedBackend native;Engine foreign(native);std::atomic_bool nativeFailure{false};
    QObject::connect(&foreign,&Engine::failed,&app,[&](int,int,const QString&,int,int){nativeFailure=true;},Qt::DirectConnection);
    auto dll=pie::compile("System.FPS = 100\nPause(25)\nDim done As Long\ndone++\n","Declare Sub Pause Lib \"kernel32.dll\" Alias \"Sleep\" (ByVal ms As Integer)\n",[&](const auto& name,auto& info){return native.resolve(name,info);});
    foreign.start(std::move(dll));require(native.waitFor(6),"native calls may exceed the interpreter time budget");foreign.stop();
    require(!nativeFailure&&foreign.monitor().cycles>=4,"long native calls do not generate script budget errors");native.verifyPause();
    std::cout<<"PASS: "<<checks<<" engine timing checks (1 ms minimum rest, native DLL budget exclusion, heavy work, rate-change wakes, monotonic clocks, stop, Every)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
