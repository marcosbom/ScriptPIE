#include "Core/Debug.h"
#include "Core/DebugControl.h"
#include "Core/Temporal.h"
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}return false;}
InputFrame frame(int ms){return {{},{},InputClock::time_point{}+std::chrono::milliseconds(ms)};}
}
int main(){try{
    auto program=compile("Const K = 1\nDim x As Long = F()\nx++\nIf x > 0 Then\nx = F()\nEndIf\n","Function F() As Long\nDim local As Long = 3\nlocal++\nReturn local\nEnd Function\n",resolver);
    auto locations=debugLocations(program);for(auto at:locations)require(!(at.document==0&&(at.line==1||at.line==2||at.line==6))&&!(at.document==1&&(at.line==1||at.line==2||at.line==5)),"declarations and structural-only lines are not debugger stops");
    Runtime runtime(program);std::vector<DebugPoint> points;
    runtime.setDebugHook([&](Runtime& active,const DebugPoint& point){points.push_back(point);if(point.at.document==1){auto values=active.inspectedVariables(true);require(values.count("local")&&values.count("f"),"active local and function result slots are inspectable");require(active.arraySnapshots(true).empty(),"local snapshot supports no arrays");}});
    runtime.cycleFrame(frame(0));require(points.size()==5,"initializer routine is excluded from F8 with its declaration");
    require(points[0].at.document==0&&points[0].at.line==3&&points[1].at.line==4&&points[2].at.line==5,"main executable line sequence");require(points[3].at.document==1&&points[3].at.line==3&&points[3].depth==1&&points[4].at.line==4,"step into routine excludes header/local declaration");require(std::get<int64_t>(runtime.variables().at("x"))==4,"debugger preserves routine execution");
    auto loops=compile("Dim i As Long\nFor i = 1 To 2\nDebug.Print(i)\nNext i\nDebug.Print(9)\n",resolver);Runtime counted(loops);std::vector<int> lines;
    counted.setDebugHook([&](Runtime&,const DebugPoint& p){lines.push_back(p.at.line);});counted.cycleFrame(frame(0));require(lines==std::vector<int>({2,3,4,3,4,5}),"For stepping visits real Next, not synthetic tests");
    Runtime whileLoop(compile("Dim n As Long\nWhile n < 2\nn++\nWend\n",resolver));lines.clear();whileLoop.setDebugHook([&](Runtime&,const DebugPoint& p){lines.push_back(p.at.line);});whileLoop.cycleFrame(frame(0));require(lines==std::vector<int>({2,3,4,2,3,4,2}),"While/Wend debugger locations preserve loop control");
    Runtime doLoop(compile("Dim n As Long\nDo\nn++\nLoop Until n = 2\n",resolver));lines.clear();doLoop.setDebugHook([&](Runtime&,const DebugPoint& p){lines.push_back(p.at.line);});doLoop.cycleFrame(frame(0));require(lines==std::vector<int>({2,3,4,2,3,4}),"Do/Loop post-test points use actual closing line");
    Runtime select(compile("Dim n As Long\nSelect Case 2\nCase 1\nn = 1\nCase 2\nn = 2\nCase Else\nn = 3\nEnd Select\n",resolver));lines.clear();select.setDebugHook([&](Runtime&,const DebugPoint& p){lines.push_back(p.at.line);});select.cycleFrame(frame(0));require(lines==std::vector<int>({2,3,5,6}),"Select only visits evaluated cases and chosen body");
    Runtime budget(compile("Dim n As Long\nn++\nn++\n",resolver));budget.setDebugHook([&](Runtime& active,const DebugPoint& point){auto frozen=active.inputSnapshot();std::this_thread::sleep_for(std::chrono::milliseconds(30));for(const auto& entry:frozen)require(display(active.inputSnapshot().at(entry.first))==display(entry.second),"input and clock snapshot remain frozen during debugger wait");require(point.cycle==0,"initial debug cycle is zero-based");});budget.cycleFrame(frame(0));require(std::get<int64_t>(budget.variables().at("n"))==2,"debugger wait excluded from interpreter deadline");
    Runtime locals(compile("Dim value As Long = 99\nDim result As Long = F()\nresult = F()\n","Function F() As Long\nDim value As Long = 7\nDim a(0) As Short\na(0) = 3\nReturn value\nEnd Function\n",resolver));
    locals.setDebugHook([&](Runtime& active,const DebugPoint& point){if(point.at.document==1){auto values=active.inspectedVariables(true);require(std::get<int64_t>(values.at("value"))==7,"locals shadow globals in paused inspection");require(active.arraySnapshots(true).at("a").type=="short","local typed arrays are inspectable");}});locals.cycleFrame(frame(0));require(std::get<int64_t>(locals.variables().at("value"))==99,"inspection does not alter global shadowed variables");
    DebugControl control;control.setBreakpoints({{0,3}});control.configure(loops,DebugControl::Mode::Run);int pauses=0;
    Runtime breakpoints(loops);breakpoints.setDebugHook([&](Runtime&,const DebugPoint& point){control.visit(point,[&]{++pauses;require(control.paused(),"breakpoint state set before publication");control.run();});});breakpoints.cycleFrame(frame(0));require(pauses==2,"breakpoint re-hits on loop iterations without immediate resume trap");
    auto inlineCode=compile("Dim a As Long\nDim b As Long\na++ : b++\n",resolver);control.setBreakpoints({{0,3}});control.configure(inlineCode,DebugControl::Mode::Run);pauses=0;Runtime inlineRuntime(inlineCode);inlineRuntime.setDebugHook([&](Runtime&,const DebugPoint& point){control.visit(point,[&]{++pauses;control.run();});});inlineRuntime.cycleFrame(frame(0));require(pauses==1,"line breakpoint uses first executable column on colon line");
    control.setBreakpoints({});control.configure(inlineCode,DebugControl::Mode::Cycle);pauses=0;Runtime cycles(inlineCode);cycles.setDebugHook([&](Runtime&,const DebugPoint& point){control.visit(point,[&]{++pauses;require(point.cycle==1&&point.at.line==3,"bootstrap pauses at first executable line of second cycle");control.run();});});cycles.cycleFrame(frame(0));require(pauses==0,"first cycle executes completely before F8 startup stop");cycles.cycleFrame(frame(10));require(pauses==1,"cycle boundary stop occurs before second-cycle executable work");
    std::cout<<"PASS: "<<checks<<" debugger Core checks (declaration exclusion, real loop/case points, routine entry, local snapshots, frozen input, deadline exclusion and breakpoint control)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
