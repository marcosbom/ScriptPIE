#include "IDE/Engine.h"
#include "Platform.Windows/WindowsNative.h"
#include <QCoreApplication>
#include <thread>
#include <iostream>
#include <stdexcept>
int checks=0;void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
using Clock=std::chrono::steady_clock;
class Backend:public pie::Backend {
public:
    int inputDelay=0,outputDelay=0;bool failOutput=false;std::atomic_int published{0},released{0};
    bool resolve(const std::string&,pie::PropertyInfo&)const override{return false;}
    pie::Properties snapshot(bool)override{return {};}
    pie::InputFrame captureInput()override{auto begin=Clock::now();if(inputDelay)std::this_thread::sleep_for(std::chrono::milliseconds(inputDelay));return {{},{},begin};}
    std::vector<pie::Device> devices()const override{return {};}
    void publish(const pie::Properties&)override{if(outputDelay)std::this_thread::sleep_for(std::chrono::milliseconds(outputDelay));if(failOutput)throw std::runtime_error("output probe");++published;}
    void releaseAll()override{++released;}
    pie::NativeServices nativeServices()const override{return pie::windowsNativeServices();}
};
bool until(const std::function<bool()>& condition){auto end=Clock::now()+std::chrono::seconds(3);while(Clock::now()<end){if(condition())return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return false;}
pie::Program program(Backend& backend,const std::string& code="Dim n As Long\nn++\n",const std::string& routines={}){return pie::compile(code,routines,[&](const auto& name,auto& info){return backend.resolve(name,info);});}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    ExecutionPerformance accumulator;for(int i=1;i<=100;++i)accumulator.record(i,1,2,3,4,0);auto stats=accumulator.snapshot(true);require(stats.samples==100&&stats.meanMs==50.5&&stats.maxMs==100&&stats.p95Ms==95,"deterministic mean max and nearest-rank P95");require(stats.noSlack==0,"Maximum has no fixed deadline counter");accumulator.pause(120);accumulator.waited(3);stats=accumulator.snapshot();require(stats.pauseMs==120&&stats.waitMs==3&&stats.meanMs==50.5,"pause/wait do not alter work cost");
    ExecutionPerformance ring;for(int i=1;i<=300;++i)ring.record(i,0,0,0,0,60);stats=ring.snapshot(true);require(stats.p95Ms==288&&stats.meanMs==150.5&&stats.noSlack==285,"rolling 256-sample P95 and target slack");
    Backend timed;timed.inputDelay=3;timed.outputDelay=5;Engine engine(timed);engine.setFps(1000);engine.start(program(timed));require(until([&]{return engine.monitor().cycles>=7;}),"timed engine advances");engine.stop();auto m=engine.monitor();
    require(m.performance.samples==m.cycles&&m.performance.samples>=7,"performance and completed cycles coherent");require(m.performance.inputMs>=2&&m.performance.outputMs>=4,"input and output stages measured");require(m.performance.workMs>=7&&m.performance.maxMs>=m.performance.meanMs&&m.performance.p95Ms>0,"total work and aggregates measured");require(m.performance.noSlack==m.performance.samples,"heavy work leaves no slack for 1000 FPS");require(m.performance.waitMs>=0&&std::isfinite(m.performance.waitMs),"actual wait including interrupted final wait measured");require(timed.released==1,"stop releases output ownership");
    Backend paused;Engine debug(paused);debug.setFps(60);debug.start(program(paused),pie::DebugControl::Mode::Cycle);require(until([&]{return debug.paused()&&debug.monitor().paused;}),"debugger pauses");auto before=debug.monitor();std::this_thread::sleep_for(std::chrono::milliseconds(120));auto frozen=debug.monitor();require(frozen.performance.pauseMs>=100&&frozen.performance.samples==before.performance.samples,"live pause duration with frozen completed samples");require(frozen.performance.maxMs<80,"manual pause excluded from work max");auto sequence=frozen.point.sequence;debug.debugLine();require(until([&]{auto s=debug.monitor();return debug.paused()&&s.paused&&s.point.sequence>sequence;}),"resume one instruction and pause again");auto resumed=debug.monitor();require(pie::number(resumed.inputs.at("system.deltatimer"))>=100,"script DeltaTimer still includes real pause");debug.stop();require(debug.monitor().performance.pauseMs>=100&&debug.monitor().performance.maxMs<80,"final statistics exclude pause without losing duration");
    Backend native;Engine dll(native);dll.setFps(100);dll.start(program(native,"Pause(20)\nDim n As Long\nn++\n","Declare Sub Pause Lib \"kernel32.dll\" Alias \"Sleep\" (ByVal ms As Integer)\n"));require(until([&]{return dll.monitor().cycles>=4;}),"long native calls remain valid");dll.stop();auto foreign=dll.monitor();require(foreign.performance.scriptMs>=18&&foreign.performance.noSlack>0&&foreign.failureStage.isEmpty(),"native time measured but not treated as interpreter budget failure");
    Backend failure;failure.failOutput=true;Engine broken(failure);broken.start(program(failure));require(until([&]{return !broken.running();}),"publication failure terminates");broken.stop();auto failed=broken.monitor();require(failed.failureStage=="publicação"&&failed.failureMessage=="output probe"&&failed.performance.samples==0,"failure stage retained without counting incomplete cycle");require(failure.released==1,"failure releases backend ownership");
    std::cout<<"PASS: "<<checks<<" performance checks (stages, aggregates/P95, slack, real rest, paused snapshots, native cost and failure phase)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
