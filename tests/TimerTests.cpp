#include "Core/Debug.h"
#include "Core/Temporal.h"
#include <iostream>

using namespace pie;
namespace {
void check(bool condition,const char* description){if(!condition)throw std::runtime_error(description);}
bool resolve(const std::string& name,PropertyInfo& info){
    if(name!="keyboard.b")return false;
    info.type=PropertyInfo::Boolean;info.writable=true;return true;
}
InputFrame frame(int ms){return {{},{},InputClock::time_point{}+std::chrono::milliseconds(ms)};}
int64_t integer(const Properties& values,const char* name){return std::get<int64_t>(values.at(name));}
double elapsed(const Properties& values,const char* name){return std::get<double>(values.at(name));}
void reject(const std::string& loop,const std::string& code={}){
    try{compile(loop,code,resolve);}catch(const Error&){return;}
    throw std::runtime_error("expected Timer diagnostic: "+loop);
}
void testDispatch(){
    const std::string startup=R"(Public T As New Timer
Public NoCallback As New Timer
Public Loops As Long
Public LastLoop As Long
Public Caller As Long
Public Calls As Long
Public SeenReturn As Long
Timer.Interval = 100
Timer.Execute = AddressOf PiscaLEDs
Timer.Start
T.Interval = 75
T.Execute = AddressOf PiscaLEDs
T.Start()
NoCallback.Interval = 100
NoCallback.Start
)";
    const std::string loop=R"(Loops++
SeenReturn = Timer.LastReturn
Keyboard.B = False
If System.Cycle = 4 Then T.Stop
If System.Cycle = 5 Then Timer.Start
If System.Cycle = 6 Then Timer.Execute = Nothing
If System.Cycle = 7 Then NoCallback.Reset
If System.Cycle = 8 Then Timer.Interval = 0
)";
    const std::string code=R"(Function PiscaLEDs(ByVal Y As Long) As Long
    Calls++
    Caller = Y
    LastLoop = Loops
    Keyboard.B = True
    If Y = Timer.Id And Timer.Count = 2 Then Return vbTimerCancel
    If Y = Timer.Id Then Return 17
    Return -2
End Function
)";
    Runtime rt(compile(loop,code,startup,resolve));
    bool visitedCallback=false;
    rt.setDebugHook([&](Runtime&,const DebugPoint& point){if(point.at.document==1&&point.at.line==2&&point.depth==1)visitedCallback=true;});
    rt.cycleFrame(frame(0));
    auto v=rt.inspectedVariables();const auto tId=integer(v,"t.id");
    check(integer(v,"timer.id")==0&&tId>0&&tId!=integer(v,"nocallback.id"),"independent stable timer IDs");
    check(integer(v,"timer.count")==0&&elapsed(v,"timer.elapsed")==0&&integer(v,"timer.lastreturn")==0,"no immediate callback at Start");
    const auto output=rt.cycleFrame(frame(75));v=rt.inspectedVariables();
    check(truth(output.outputs.at("keyboard.b"))&&visitedCallback,"callback participates in the same output cycle and debugger");
    check(integer(v,"calls")==1&&integer(v,"caller")==tId&&integer(v,"lastloop")==2,"timer callback runs after the Loop and gets the instance ID");
    check(integer(v,"t.count")==1&&integer(v,"t.lastreturn")==-2&&truth(v.at("t.running"))&&integer(v,"timer.count")==0,"independent return values; -2 does not stop the timer");
    rt.cycleFrame(frame(100));v=rt.inspectedVariables();
    check(integer(v,"caller")==0&&integer(v,"timer.count")==1&&integer(v,"nocallback.count")==1,"default and unbound timers both count their due events");
    check(integer(v,"timer.lastreturn")==17&&integer(v,"seenreturn")==0&&integer(v,"nocallback.lastreturn")==0,"callback result is written after the Loop; unbound timers have no result");
    rt.cycleFrame(frame(610));v=rt.inspectedVariables();
    check(integer(v,"timer.count")==2&&integer(v,"t.count")==2&&integer(v,"nocallback.count")==2,"late cycle counts only one fire per timer");
    check(!truth(v.at("timer.running"))&&elapsed(v,"timer.elapsed")==610&&integer(v,"timer.lastreturn")==-1,"vbTimerCancel stops the timer and is stored as its last return");
    check(integer(v,"seenreturn")==17,"Loop reads the result of the previous callback");
    rt.cycleFrame(frame(700));v=rt.inspectedVariables();
    check(integer(v,"t.count")==2&&!truth(v.at("t.running"))&&elapsed(v,"timer.elapsed")==610,"Stop in the loop cancels the due event; elapsed stays frozen");
    check(integer(v,"seenreturn")==-1&&integer(v,"t.lastreturn")==-2,"Loop sees cancel code after stopping; manual stop preserves the last return");
    rt.cycleFrame(frame(800));v=rt.inspectedVariables();
    check(integer(v,"timer.count")==0&&elapsed(v,"timer.elapsed")==0&&integer(v,"timer.lastreturn")==0&&truth(v.at("timer.running")),"Start after cancel resets the elapsed, count and last return");
    const auto noCallback=rt.cycleFrame(frame(900));v=rt.inspectedVariables();
    check(!truth(noCallback.outputs.at("keyboard.b"))&&integer(v,"timer.count")==1,"Nothing clears the callback without disabling the counters");
    rt.cycleFrame(frame(1000));v=rt.inspectedVariables();
    check(integer(v,"nocallback.count")==0&&elapsed(v,"nocallback.elapsed")==0&&truth(v.at("nocallback.running")),"Reset clears elapsed and count and restarts");
    rt.cycleFrame(frame(1200));v=rt.inspectedVariables();
    check(integer(v,"timer.count")==2&&elapsed(v,"timer.elapsed")==400,"zero interval leaves elapsed running without counting more events");
    rt.finishObjects();check(!truth(rt.inspectedVariables().at("timer.running")),"execution shutdown stops live timers");
}
void testTimingAndValidation(){
    Runtime implicit(compile(R"(If System.Cycle = 0 Then
    Timer.Execute = AddressOf Callback
    Timer.Interval = 100
    Timer.Start
End If
If System.Cycle = 4 Then Timer.Execute = Nothing
If System.Cycle = 5 Then Timer.Reset
)",R"(Function Callback(ByVal Id As Long) As Long
    If Timer.Count = 1 Then Return 42
    If Timer.Count = 3 Then Return 99
End Function
)",resolve));
    implicit.cycleFrame(frame(0));implicit.cycleFrame(frame(100));
    check(integer(implicit.inspectedVariables(),"timer.lastreturn")==42,"last return is set before the next Loop");
    implicit.cycleFrame(frame(200));
    auto returned=implicit.inspectedVariables();
    check(integer(returned,"timer.lastreturn")==0&&truth(returned.at("timer.running")),"implicit zero result is stored without stopping");
    implicit.cycleFrame(frame(300));implicit.cycleFrame(frame(400));
    returned=implicit.inspectedVariables();
    check(integer(returned,"timer.lastreturn")==99&&integer(returned,"timer.count")==4,"a fire without a callback preserves the last actual return");
    implicit.cycleFrame(frame(500));
    check(integer(implicit.inspectedVariables(),"timer.lastreturn")==0,"Reset clears the last return");
    reject("Timer.LastReturn = 1\n");
    reject("vbTimerCancel = 1\n");

    Runtime rt(compile(R"(If System.Cycle = 0 Then Timer.Reset
If System.Cycle = 1 Then Timer.Stop()
If System.Cycle = 2 Then Timer.Interval = 100
If System.Cycle = 3 Then Timer.Start()
If System.Cycle = 4 Then Timer.Interval = -1
)",resolve));
    rt.cycleFrame(frame(10));rt.cycleFrame(frame(35));rt.cycleFrame(frame(110));
    auto v=rt.inspectedVariables();
    check(elapsed(v,"timer.elapsed")==25&&!truth(v.at("timer.running"))&&integer(v,"timer.count")==0,"Reset from stopped acts as a stopwatch and Stop freezes it");
    rt.cycleFrame(frame(200));rt.cycleFrame(frame(350));v=rt.inspectedVariables();
    check(integer(v,"timer.interval")==-1&&integer(v,"timer.count")==0&&elapsed(v,"timer.elapsed")==150,"negative interval only disables dispatch");
    reject("Timer.Execute = 42\n");
    reject("Timer.Execute = AddressOf Missing\n");
    reject("Timer.Execute = AddressOf Bad\n","Function Bad(Y As Long) As Long\nReturn 1\nEnd Function\n");
    reject("Timer.Execute = AddressOf Bad\n","Function Bad(ByVal Y As Integer) As Long\nReturn 1\nEnd Function\n");
    reject("Timer.Execute = AddressOf Bad\n","Sub Bad(ByVal Y As Long)\nEnd Sub\n");
    reject("Timer.Count = 0\n");
    reject("Timer.Interval = 1.5\n");
    reject("Timer.Start(1)\n");
    reject("Dim Num As Long = Timer.Start()\n");
    reject("Dim Num As Long = Timer.Execute\n");
    reject("Dim T As New Thread\nT.Execute = AddressOf Work\n","Function Work(ByVal Y As Long) As Long\nTimer.Start\nReturn 1\nEnd Function\n");
    Runtime uninitialized(compile("Dim T As Timer\nT.Start\n",resolve));
    try{uninitialized.cycleFrame(frame(0));}catch(const Error& error){
        check(error.code==ErrorCode::Uninitialized,"Timer declarations without New raise a runtime error on use");return;
    }
    throw std::runtime_error("expected uninitialized Timer error");
}
}
int main(){try{
    testDispatch();testTimingAndValidation();
    std::cout<<"PASS: Timer lifecycle, callbacks after Loop, backpressure, IDs, debugger, counters and type validation\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
