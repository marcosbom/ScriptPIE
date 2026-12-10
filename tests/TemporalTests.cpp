#include "Core/Temporal.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <thread>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void near(double a,double b,const char* message){require(std::abs(a-b)<1e-8,message);}
template<class T> InputClock::time_point time(T ms){return InputClock::time_point{}+std::chrono::milliseconds(ms);}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="keyboard.a"||name=="keyboard.b"||name=="keyboard.shift"||name=="mouse.leftbutton"){info.type=PropertyInfo::Boolean;info.temporal=true;info.writable=true;return true;}
    if(name=="mouse.x"){info.type=PropertyInfo::Number;return true;}
    return name=="input.period"||name=="input.duration";
}
Runtime script(const std::string& source,const std::string& functions={}){return Runtime(compile(source,functions,resolver));}
InputFrame capture(InputAccumulator& source,int64_t ms){auto buttons=source.capture();Properties values;for(const auto& [name,value]:buttons)values[name]=value.down;return {std::move(values),std::move(buttons),time(ms)};}
int64_t integer(const Runtime& runtime,const char* name){return std::get<int64_t>(runtime.variables().at(lower(name)));}
bool boolean(const Runtime& runtime,const char* name){return std::get<bool>(runtime.variables().at(lower(name)));}
void error(const std::function<void()>& action,int code,int document=0,int line=1){try{action();throw std::runtime_error("expected temporal error");}catch(const Error& e){if(int(e.code)!=code||e.where.document!=document||e.where.line!=line)std::cerr<<"Expected "<<code<<" at "<<document<<":"<<line<<" got "<<int(e.code)<<" at "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";require(int(e.code)==code,"temporal error code");require(e.where.document==document&&e.where.line==line,"temporal diagnostic source");}}
const std::string queries="Dim pressedNow As Boolean\nDim releasedNow As Boolean\nDim presses As Long\nDim releases As Long\nDim held As Double\nDim longHeld As Boolean\nDim again As Boolean\npressedNow = Pressed(Keyboard.A)\nreleasedNow = Released(Keyboard.A)\npresses = PressCount(Keyboard.A)\nreleases = ReleaseCount(Keyboard.A)\nheld = HeldTime(Keyboard.A)\nlongHeld = HeldDown(Keyboard.A, 0.5)\nagain = Pressed((Keyboard.A))\n";
void testCycleBudget(){
    using namespace std::chrono_literals;
    auto expectBudget=[](Runtime& rt,const char* reason){
        try{rt.cycle({});throw std::runtime_error("expected Budget error");}
        catch(const Error& e){require(e.code==ErrorCode::Budget&&std::string(e.what()).find(reason)!=std::string::npos,"specific Budget diagnostic");}
    };
    auto defaults=script("Dim Steps As Long = System.CycleInstructionLimit");
    defaults.cycle({});require(integer(defaults,"Steps")==50000,"default cycle instruction limit");

    auto slowProgram=compile("Dim T As Date = Now()\nDim Done As Long = 1", "", "", resolver);
    slowProgram.dateServices.now=[](Location){std::this_thread::sleep_for(25ms);return DateValue{};};
    Runtime slow(std::move(slowProgram));slow.cycle({});
    require(integer(slow,"Done")==1,"slow cycle does not fail on wall-clock timeout");

    Runtime steps(compile("Do\nLoop", "", "System.CycleInstructionLimit = 32", resolver));
    expectBudget(steps,"instrucoes excedido (32)");
    Runtime next(compile("System.CycleInstructionLimit = 1\nDim Seen As Long = System.CycleInstructionLimit", "", "", resolver));
    next.cycle({});require(integer(next,"Seen")==1,"new limit is immediately readable");expectBudget(next,"instrucoes excedido (1)");

    Runtime rollback(compile("On Error Resume Next\nFalha()\nDim Seen As Long = System.CycleInstructionLimit", "Sub Falha()\nSystem.CycleInstructionLimit = 1\nDim Divisor As Long\nDim V As Long = 3 / Divisor\nEnd Sub", "", resolver));
    rollback.cycle({});rollback.cycle({});require(integer(rollback,"Seen")==50000,"failed call rolls back pending limit");

    auto unbounded=compile("Dim Total As Long\nDim I As Long\nFor I = 1 To 16000\nTotal++\nNext\nDim T As Date = Now()", "", "System.CycleInstructionLimit = 0", resolver);
    std::atomic_bool cancel{false};bool requestStop=false;
    unbounded.dateServices.now=[&](Location){if(requestStop)cancel=true;return DateValue{};};
    Runtime free(std::move(unbounded));free.cycle({},&cancel);require(integer(free,"Total")==16000,"zero disables instruction limit");
    requestStop=true;
    try{free.cycle({},&cancel);throw std::runtime_error("expected cancellation with limits disabled");}
    catch(const Error& e){require(e.code==ErrorCode::Cancelled,"cancel remains active even with instruction limit off");}
    error([]{script("System.CycleInstructionLimit = -1").cycle({});},5);
    error([]{script("System.CycleInstructionLimit = 10000001").cycle({});},5);
    error([]{script("System.CycleInstructionLimit = 1.5").cycle({});},13);
    error([]{script("Dim Ms As Long = System.CycleTimeoutMs");},5);
    error([]{script("System.CycleTimeoutMs = 15");},5);
}
}
int main(){try{
    testCycleBudget();
    InputAccumulator source;source.baseline("keyboard.a",false,time(0));auto runtime=script(queries);runtime.cycleFrame(capture(source,0));
    require(!boolean(runtime,"pressedNow")&&!boolean(runtime,"releasedNow")&&integer(runtime,"presses")==0,"initial snapshot suppresses old edges");near(std::get<double>(runtime.variables().at("held")),0,"initial up held time zero");
    source.update("keyboard.a",true,time(10));source.update("keyboard.a",true,time(11));runtime.cycleFrame(capture(source,20));
    require(boolean(runtime,"pressedNow")&&boolean(runtime,"again")&&!boolean(runtime,"releasedNow")&&integer(runtime,"presses")==1,"down edge stable across queries; repeat does not create edge");near(std::get<double>(runtime.variables().at("held")),0.01,"HeldTime uses event timestamp");
    runtime.cycleFrame(capture(source,510));require(!boolean(runtime,"pressedNow")&&integer(runtime,"presses")==0&&boolean(runtime,"longHeld"),"capture drains counters, hold persists");near(std::get<double>(runtime.variables().at("held")),0.5,"hold independent of cycle count");
    source.update("keyboard.a",false,time(520));runtime.cycleFrame(capture(source,530));require(boolean(runtime,"releasedNow")&&integer(runtime,"releases")==1&&!boolean(runtime,"longHeld"),"release edge and hold reset");near(std::get<double>(runtime.variables().at("held")),0,"up hold zero");
    source.update("keyboard.a",true,time(540));source.update("keyboard.a",false,time(550));source.update("keyboard.a",true,time(560));source.update("keyboard.a",false,time(570));runtime.cycleFrame(capture(source,600));
    require(boolean(runtime,"pressedNow")&&boolean(runtime,"releasedNow")&&integer(runtime,"presses")==2&&integer(runtime,"releases")==2,"two complete taps between snapshots preserved");require(!truth(runtime.inputSnapshot().at("keyboard.a")),"latest status remains up after between-frame taps");
    runtime.cycleFrame(capture(source,610));require(!boolean(runtime,"pressedNow")&&!boolean(runtime,"releasedNow"),"edge flags do not replay in following cycle");
    source.update("keyboard.a",true,time(620));source.update("keyboard.a",false,time(630));source.update("keyboard.a",true,time(640));runtime.cycleFrame(capture(source,650));require(integer(runtime,"presses")==2&&integer(runtime,"releases")==1,"rapid transitions ending down retain both counts");near(std::get<double>(runtime.variables().at("held")),0.01,"hold restarts at most recent down");
    source.baseline("keyboard.a",true,time(660));runtime.cycleFrame(capture(source,670));require(!boolean(runtime,"pressedNow")&&integer(runtime,"presses")==0,"generation resynchronizes without fictional edge");near(std::get<double>(runtime.variables().at("held")),0,"resynchronization restarts observed hold");
    InputAccumulator old;old.baseline("keyboard.a",true,time(-5000));old.update("keyboard.a",false,time(-20));old.update("keyboard.a",true,time(-10));auto initial=script(queries);initial.cycleFrame(capture(old,0));require(integer(initial,"presses")==0&&integer(initial,"releases")==0,"first execution discards idle transition backlog");near(std::get<double>(initial.variables().at("held")),0,"held before Run starts timing at Run");initial.cycleFrame(capture(old,1000));near(std::get<double>(initial.variables().at("held")),1,"old physical down timestamp clamped to execution start");
    InputAccumulator boundary;boundary.baseline("keyboard.a",false,time(0));auto before=capture(boundary,0);boundary.update("keyboard.a",true,time(1));auto after=capture(boundary,2);require(before.buttons.at("keyboard.a").presses==0&&after.buttons.at("keyboard.a").presses==1,"events after capture remain for next snapshot");
    auto fallback=script(queries);fallback.cycleFrame({{{"keyboard.a",false}},{},time(0)});fallback.cycleFrame({{{"keyboard.a",true}},{},time(10)});require(integer(fallback,"presses")==1,"state-only backend still detects sampled edges");
    auto clock=script("Dim elapsed As Double\nDim interval As Double\nDim index As Long\nelapsed = System.Elapsed\ninterval = System.Interval\nindex = System.Cycle\n");clock.cycleFrame({{},{},time(2000)});near(std::get<double>(clock.variables().at("elapsed")),0,"elapsed first cycle zero");near(std::get<double>(clock.variables().at("interval")),0,"interval first cycle zero");require(integer(clock,"index")==0,"cycle starts at zero");clock.cycleFrame({{},{},time(2250)});near(std::get<double>(clock.variables().at("elapsed")),0.25,"elapsed uses monotonic time");near(std::get<double>(clock.variables().at("interval")),0.25,"interval is actual start spacing");require(integer(clock,"index")==1,"cycle counter advances once");clock.cycleFrame({{},{},time(2300)});near(std::get<double>(clock.variables().at("interval")),0.05,"interval is not configured FPS");
    TemporalState buffers;std::map<std::string,Location> refs{{"keyboard.a",{}}};buffers.begin(before,refs);buffers.finish();buffers.begin(after,refs);require(!truth(buffers.previous().at("keyboard.a"))&&truth(buffers.values().at("keyboard.a")),"primary and secondary frozen separately");buffers.finish();require(truth(buffers.previous().at("keyboard.a")),"secondary copied at end of completed cycle");
    auto periodic=script("Dim pulse As Boolean\npulse = Every(0.25)\n");
    for(const auto& test:std::vector<std::pair<int,bool>>{{0,false},{100,false},{250,true},{260,false},{500,true},{1510,true},{1520,false},{1750,true}}){periodic.cycleFrame({{},{},time(test.first)});require(boolean(periodic,"pulse")==test.second,"Every phase, first false and missed-period collapse");}
    auto decimal=script("Dim pulse As Boolean\npulse = Every(0.1)\n");for(int ms=0;ms<=1000;ms+=100){decimal.cycleFrame({{},{},time(ms)});require(boolean(decimal,"pulse")== (ms!=0),"decimal periods tolerate clock-resolution rounding");}
    auto repeated=script("Dim i As Long\nDim count As Long\nFor i = 1 To 20\nIf Every(0.25) Then count++\nNext i\n");repeated.cycleFrame({{},{},time(0)});repeated.cycleFrame({{},{},time(250)});require(integer(repeated,"count")==20,"same Every site result stable across repeated evaluation in one cycle");repeated.cycleFrame({{},{},time(260)});require(integer(repeated,"count")==20,"cached pulse does not leak into next cycle");
    auto sites=script("Dim a As Boolean\nDim b As Boolean\na = Every(0.1)\nb = Every(0.2)\n");sites.cycleFrame({{},{},time(0)});sites.cycleFrame({{},{},time(100)});require(boolean(sites,"a")&&!boolean(sites,"b"),"Every sites have independent histories");
    auto skipped=script("Dim enabled As Boolean\nDim pulse As Boolean\nenabled = Keyboard.B\nIf enabled Then pulse = Every(0.25)\n",{});skipped.cycleFrame({{{"keyboard.b",false}},{},time(0)});skipped.cycleFrame({{{"keyboard.b",true}},{},time(1000)});require(!boolean(skipped,"pulse"),"first evaluation starts timer even after skipped cycles");skipped.cycleFrame({{{"keyboard.b",false}},{},time(2000)});skipped.cycleFrame({{{"keyboard.b",true}},{},time(3000)});require(boolean(skipped,"pulse"),"conditional timer observes elapsed time on next evaluation without bursts");
    auto change=script("Dim pulse As Boolean\npulse = Every(Input.Period)\n");change.cycleFrame({{{"input.period",0.25}},{},time(0)});change.cycleFrame({{{"input.period",0.5}},{},time(250)});require(!boolean(change,"pulse"),"period change resets timer");change.cycleFrame({{{"input.period",0.5}},{},time(750)});require(boolean(change,"pulse"),"changed period elapses normally");
    auto routines=script("Dim p As Boolean\np = F()\n","Function F() As Boolean\nReturn Pressed(Keyboard.A)\nEnd Function\n");InputAccumulator key;key.baseline("keyboard.a",false,time(0));routines.cycleFrame(capture(key,0));key.update("keyboard.a",true,time(1));routines.cycleFrame(capture(key,2));require(boolean(routines,"p"),"property binding retained through routine body");
    auto guarded=script("Dim n As Long\nIf Keyboard.B Then\nIf Pressed(Keyboard.A) Then n++\nEndIf\n");InputAccumulator conditional;conditional.baseline("keyboard.a",false,time(0));conditional.baseline("keyboard.b",false,time(0));guarded.cycleFrame(capture(conditional,0));conditional.update("keyboard.a",true,time(1));guarded.cycleFrame(capture(conditional,2));conditional.update("keyboard.b",true,time(3));guarded.cycleFrame(capture(conditional,4));require(integer(guarded,"n")==0,"unqueried input edge is not deferred until branch executes");
    auto overrides=script("Dim n As Long = Every(3)\n","Function Every(ByVal n As Long) As Long\nReturn n + 1\nEnd Function\n");overrides.cycleFrame({{},{},time(0)});require(integer(overrides,"n")==4,"user routine can shadow intrinsic consistently");
    for(const std::string expression:{"Pressed(True)","Pressed(1)","Pressed(Keyboard.A And Keyboard.B)","Pressed(Mouse.X)","Pressed(Joystick.Connected)","Every(True)","HeldDown(Keyboard.A,\"1\")"})error([&]{script("Dim value As Boolean = "+expression+"\n");},13);
    error([]{script("Dim flag As Boolean\nDim p As Boolean = Pressed(flag)\n");},13,0,2);
    error([]{script("Pressed()\n");},5);error([]{script("Every()\n");},5);error([]{script("Every(1,2)\n");},5);error([]{script("Pressed(Keyboard.Unknown)\n");},5);
    error([]{script("System.Interval = 1\n");},5);
    for(double period:{0.0,-1.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})error([&]{script("Every(Input.Period)\n").cycleFrame({{{"input.period",period}},{},time(0)});},5);
    error([]{script("HeldDown(Keyboard.A,-1)\n").cycleFrame({{{"keyboard.a",true}},{},time(0)});},5);
    auto caught=script("On Error Resume Next\nDim pulse As Boolean = Every(0)\nDim code As Long = Err.Number\n");caught.cycleFrame({{},{},time(0)});require(integer(caught,"code")==5,"invalid timer participates in On Error");
    error([]{script("F()\n","Sub F()\nEvery(0)\nEnd Sub\n").cycleFrame({{},{},time(0)});},5,1,2);
    auto reset=script("Dim pulse As Boolean\npulse = Every(0.25)\n");reset.cycleFrame({{},{},time(0)});reset.cycleFrame({{},{},time(250)});auto restarted=script("Dim pulse As Boolean\npulse = Every(0.25)\n");restarted.cycleFrame({{},{},time(5000)});require(!boolean(restarted,"pulse"),"fresh execution resets timer history");
    error([&]{clock.cycleFrame({{},{},time(2200)});},1004);
    std::cout<<"PASS: "<<checks<<" temporal checks (accumulation, snapshots, binding, held timestamps, monotonic clocks, Every caching/phase/reset, errors)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
