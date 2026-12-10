#include "IDE/Engine.h"
#include "Platform.Windows/WindowsNative.h"
#include <QCoreApplication>
#include <iostream>
#include <thread>
using Clock=std::chrono::steady_clock;
namespace {
int checks=0;void require(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
class Backend:public pie::Backend {
public:
    std::atomic_int published{0},released{0};
    bool resolve(const std::string&,pie::PropertyInfo&)const override{return false;}
    pie::Properties snapshot(bool)override{return {};}
    std::vector<pie::Device> devices()const override{return {};}
    void publish(const pie::Properties&)override{++published;}
    void releaseAll()override{++released;}
    pie::NativeServices nativeServices()const override{return pie::windowsNativeServices();}
};
pie::Program code(Backend& b,const std::string& main,const std::string& routines){return pie::compile(main,routines,[&](const auto& name,auto& info){return b.resolve(name,info);});}
Engine::Monitor pause(Engine& engine,int doc,int line,size_t depth,uint64_t after=0){
    auto end=Clock::now()+std::chrono::seconds(3);
    while(Clock::now()<end){auto m=engine.monitor();if(engine.paused()&&m.paused&&m.point.sequence>after&&m.point.at.document==doc&&m.point.at.line==line&&m.point.depth==depth)return m;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    auto m=engine.monitor();std::cerr<<"Expected "<<doc<<":"<<line<<" depth "<<depth<<", got "<<m.point.at.document<<":"<<m.point.at.line<<" depth "<<m.point.depth<<" running "<<engine.running()<<" paused "<<engine.paused()<<"\n";throw std::runtime_error("depth-step timeout");
}
Engine::Monitor line(Engine& e,int doc,int row,size_t depth){auto old=e.monitor().point.sequence;e.debugLine();return pause(e,doc,row,depth,old);}
Engine::Monitor over(Engine& e,int doc,int row,size_t depth){auto old=e.monitor().point.sequence;require(e.debugOver(),"over accepted while paused");return pause(e,doc,row,depth,old);}
Engine::Monitor out(Engine& e,int doc,int row,size_t depth){auto old=e.monitor().point.sequence;require(e.debugOut(),"out accepted inside paused routine");return pause(e,doc,row,depth,old);}
bool wait(const std::function<bool()>& condition){auto end=Clock::now()+std::chrono::seconds(3);while(Clock::now()<end){if(condition())return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return false;}
const std::string mainCode="Dim n As Long\nDim x As Long\nn++\nx = F(n)\nx++\n";
const std::string routines="Function F(ByVal value As Long) As Long\nDim local As Long\nlocal = G(value)\nReturn local + 10\nEnd Function\nFunction G(ByVal value As Long) As Long\nvalue++\nReturn value\nEnd Function\n";
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    Backend b;Engine e(b);e.setFps(0);require(!e.debugOver()&&!e.debugOut(),"modified steps do not start a stopped runtime");e.start(code(b,mainCode,routines),pie::DebugControl::Mode::Cycle);auto p=pause(e,0,3,0);
    require(p.cycles==1&&pie::number(p.variables.at("x"))==13,"bootstrap unchanged");p=over(e,0,4,0);require(pie::number(p.variables.at("n"))==2,"over ordinary statement");p=over(e,0,5,0);require(pie::number(p.variables.at("x"))==13&&!p.variables.count("local")&&b.published==1,"over nested F/G returns to next caller instruction without publication");
    auto seq=p.point.sequence;require(!e.debugOut()&&e.paused()&&e.monitor().point.sequence==seq,"out in main loop is a no-op");p=over(e,0,3,0);require(p.cycles==2&&b.published==2,"over last instruction crosses normal cycle boundary");
    p=line(e,0,4,0);p=line(e,1,3,1);require(p.point.routine=="f","ordinary F8 still enters routine");p=over(e,1,4,1);require(pie::number(p.variables.at("local"))==4&&p.point.routine=="f","over inside routine skips deeper G");p=out(e,0,5,0);require(pie::number(p.variables.at("x"))==14&&!p.variables.count("local"),"out completes F and restores caller scope");
    seq=p.point.sequence;e.debugCycle();p=pause(e,0,3,0,seq);p=line(e,0,4,0);p=line(e,1,3,1);p=line(e,1,7,2);p=line(e,1,8,2);p=out(e,1,4,1);require(pie::number(p.variables.at("local"))==5&&pie::number(p.variables.at("value"))==4,"out of G stops inside F with caller locals");p=out(e,0,5,0);
    e.setBreakpoints({{1,7}});seq=p.point.sequence;e.debugCycle();p=pause(e,0,3,0,seq);p=over(e,0,4,0);seq=p.point.sequence;require(e.debugOver(),"over with nested breakpoint");p=pause(e,1,7,2,seq);require(p.point.routine=="g","breakpoint wins over depth skipping");e.setBreakpoints({});p=out(e,1,4,1);p=out(e,0,5,0);
    seq=p.point.sequence;e.debugCycle();p=pause(e,0,3,0,seq);p=line(e,0,4,0);p=line(e,1,3,1);e.setBreakpoints({{1,8}});seq=p.point.sequence;require(e.debugOut(),"out with nested breakpoint");p=pause(e,1,8,2,seq);require(p.point.routine=="g","breakpoint also wins while finishing routine");e.setBreakpoints({});p=out(e,1,4,1);p=out(e,0,5,0);e.stop();require(b.released==1&&!e.running()&&!e.paused(),"stop releases depth debugger");
    Backend rec;Engine recursion(rec);recursion.setFps(0);std::string recursive="Function R(ByVal n As Long) As Long\nDim child As Long\nIf n = 0 Then Return 0\nchild = R(n - 1)\nReturn child + 1\nEnd Function\n";
    recursion.start(code(rec,"Dim x As Long\nx = R(3)\nx++\n",recursive),pie::DebugControl::Mode::Cycle);p=pause(recursion,0,2,0);p=over(recursion,0,3,0);require(pie::number(p.variables.at("x"))==3,"over recursive call uses depth, not routine name");p=over(recursion,0,2,0);p=line(recursion,1,3,1);p=line(recursion,1,4,1);p=line(recursion,1,3,2);p=out(recursion,1,5,1);require(pie::number(p.variables.at("n"))==3&&pie::number(p.variables.at("child"))==2,"recursive out selects parent frame of same routine");p=out(recursion,0,3,0);require(pie::number(p.variables.at("x"))==3,"recursive parent return completes normally");recursion.stop();
    Backend tail;Engine last(tail);last.setFps(0);last.start(code(tail,"Dim x As Long\nx = T(2)\nx++\n","Function T(ByVal n As Long) As Long\nIf n = 0 Then Return 0\nReturn T(n - 1) + 1\nEnd Function\n"),pie::DebugControl::Mode::Cycle);p=pause(last,0,2,0);p=line(last,1,2,1);p=line(last,1,3,1);p=line(last,1,2,2);p=out(last,0,3,0);require(pie::number(p.variables.at("x"))==2,"out skips callers that also finish in Return expression");last.stop();
    Backend exits;Engine early(exits);early.setFps(0);early.start(code(exits,"Dim x As Long\nx = F(2)\nx++\n","Function F(ByVal n As Long) As Long\nF = n + 7\nExit Function\nEnd Function\n"),pie::DebugControl::Mode::Cycle);p=pause(early,0,2,0);p=line(early,1,2,1);p=over(early,1,3,1);p=out(early,0,3,0);require(pie::number(p.variables.at("x"))==9,"Exit Function and assignment return supported");early.stop();
    Backend errors;Engine handled(errors);handled.setFps(0);handled.start(code(errors,"On Error Resume Next\nDim x As Long\nx = Bad()\nx++\n","Function Bad() As Long\nReturn 1 / 0\nEnd Function\n"),pie::DebugControl::Mode::Cycle);p=pause(handled,0,1,0);p=over(handled,0,3,0);p=over(handled,0,4,0);require(pie::number(p.variables.at("err.number"))==11&&handled.running(),"handled errors preserve next executable caller stop");handled.stop();
    Backend columns;Engine colon(columns);colon.setFps(0);colon.start(code(columns,"Dim x As Long\nx = F(1): x++\n","Function F(ByVal n As Long) As Long\nReturn n + 1\nEnd Function\n"),pie::DebugControl::Mode::Cycle);p=pause(colon,0,2,0);int firstColumn=p.point.at.column;p=over(colon,0,2,0);require(p.point.at.column>firstColumn&&pie::number(p.variables.at("x"))==2,"over stops at next instruction on same physical line");colon.stop();
    Backend native;Engine dll(native);dll.setFps(0);dll.start(code(native,"Dim n As Long\nPause(20)\nn++\n","Declare Sub Pause Lib \"kernel32.dll\" Alias \"Sleep\" (ByVal ms As Integer)\n"),pie::DebugControl::Mode::Cycle);p=pause(dll,0,2,0);auto begin=Clock::now();p=over(dll,0,3,0);require(Clock::now()-begin>=std::chrono::milliseconds(18)&&dll.running(),"native call is indivisible and budget exclusion preserved");dll.stop();
    Backend budget;Engine fatal(budget);std::atomic_int error{0};QObject::connect(&fatal,&Engine::failed,&app,[&](int,int,const QString&,int,int number){error=number;},Qt::DirectConnection);fatal.setBreakpoints({{1,2}});fatal.start(code(budget,"Looping()\n","Sub Looping()\nDo : Loop\nEnd Sub\n"));p=pause(fatal,1,2,1);fatal.setBreakpoints({});require(fatal.debugOut(),"out may run routine until its return");require(wait([&]{return !fatal.running();})&&error==1001,"finishing infinite routine remains budget limited");fatal.stop();require(budget.released==1,"fatal depth run releases outputs");
    Backend cancellation;Engine stopped(cancellation);stopped.setFps(0);stopped.start(code(cancellation,"Dim n As Long\nPause(50)\nn++\n","Declare Sub Pause Lib \"kernel32.dll\" Alias \"Sleep\" (ByVal ms As Integer)\n"),pie::DebugControl::Mode::Cycle);p=pause(stopped,0,2,0);require(stopped.debugOver(),"long over starts");std::this_thread::sleep_for(std::chrono::milliseconds(5));begin=Clock::now();stopped.stop();require(Clock::now()-begin<std::chrono::milliseconds(250)&&!stopped.running()&&cancellation.released==1,"Stop cancels depth mode after synchronous native return");
    std::cout<<"PASS: "<<checks<<" depth-step checks (over/out, nesting/recursion, returns, breakpoints, same-line statements, errors/native budgets and stop)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
