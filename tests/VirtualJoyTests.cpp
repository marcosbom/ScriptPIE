#include "Core/VirtualJoy.h"
#include "Core/Temporal.h"
#include <cmath>
#include <iostream>

using namespace pie;
using Clock=std::chrono::steady_clock;
namespace {
void check(bool passed,const char* reason){if(!passed)throw std::runtime_error(reason);}
struct Backend:VirtualJoyService {
    std::map<int,VjFrame> confirmed;
    std::vector<int> releases;
    bool fail=false;
    bool busy=false;
    int attempts=0;
    VjFeedback ffb;
    size_t publications=0,scans=0;
    VjInventory inventory()override{
        ++scans;return {true,true,"Ready","2.1.9","2.1.9",{{1,VjDevice::Free},{2,VjDevice::Free},{7,VjDevice::Busy}}};
    }
    bool acquire(int id,VjCaps& caps,std::string&)override{
        ++attempts;
        if(busy)return false;
        if(id<1||id>2||confirmed.count(id))return false;
        caps.axes[0]=true;caps.buttons=2;caps.povs[0]=VjPov::Discrete;caps.ffb=true;caps.effects[1]=true;
        confirmed[id]={};return true;
    }
    bool publish(int id,const VjFrame& frame,std::string& error)override{
        ++publications;if(fail){error="Lost vJoy device";return false;}confirmed.at(id)=frame;return true;
    }
    VjFeedback feedback(int,Clock::time_point)override{return ffb;}
    void release(int id)noexcept override{releases.push_back(id);}
};
VjEvent event(VjEvent::Kind kind,int block,int code,Clock::time_point at,std::map<std::string,Value> data={}){
    return {kind,block,code,std::move(data),at};
}
VjFeedback testFeedback(){
    using namespace std::chrono_literals;
    VirtualJoyFeedbackModel model;
    const auto t=Clock::now();
    check(!model.snapshot(t).forceValid,"initial FFB must be unsynchronized");
    model.apply(event(VjEvent::Control,0,4,t));
    model.apply(event(VjEvent::Gain,0,0,t,{{"gain",0.5}}));
    model.apply(event(VjEvent::Effect,3,1,t,{{"gain",0.8},{"duration",int64_t(200)},{"direction",90.0}}));
    model.apply(event(VjEvent::Parameters,3,0,t,{{"magnitude",0.5}}));
    model.apply(event(VjEvent::Start,3,1,t));
    model.apply(event(VjEvent::Effect,9,8,t,{{"gain",1.0},{"duration",int64_t(-1)}}));
    model.apply(event(VjEvent::Condition,9,1,t,{{"deadband",0.3},{"positivecoefficient",0.7}}));
    const auto snapshot=model.snapshot(t);
    check(snapshot.forceValid&&snapshot.active&&std::abs(snapshot.x-0.2)<1e-12&&std::abs(snapshot.y)<1e-12,"constant direction, effect gain and device gain");
    model.apply(event(VjEvent::Control,0,5,t+100ms));
    const auto paused=model.snapshot(t+500ms);
    check(paused.paused&&paused.forceValid&&!paused.active&&paused.effects.at(3).playing,"pause freezes logical playback and has no active output");
    model.apply(event(VjEvent::Control,0,6,t+500ms));
    check(model.snapshot(t+550ms).active&&!model.snapshot(t+650ms).active,"duration excludes pause and expires");
    model.apply(event(VjEvent::Solo,9,1,t+700ms));
    check(model.snapshot(t+700ms).active&&!model.snapshot(t+700ms).forceValid,"conditional effect is inspected but not estimated");
    model.apply(event(VjEvent::Free,9,0,t+750ms));
    check(model.snapshot(t+750ms).effects.size()==1,"free removes sparse effect");
    model.apply(event(VjEvent::Lost,0,0,t+751ms));
    check(!model.snapshot(t+751ms).synchronized&&!model.snapshot(t+751ms).forceValid,"overflow invalidates state");
    model.apply(event(VjEvent::Control,0,4,t+800ms));
    check(model.snapshot(t+800ms).forceValid&&model.snapshot(t+800ms).effects.empty(),"reset reestablishes valid zero");
    return snapshot;
}
void testScript(VjFeedback feedback){
    auto backend=std::make_shared<Backend>();backend->ffb=std::move(feedback);
    auto program=compile(R"(
    If A.Attached Then
        A.X = 0.75
        A.Rz = 1
        A.Button2 = True
        A.Button8 = True
        A.SetPov(1, 90)
        A.SetPov(4, 90)
        A.SetAxis(VirtualJoyAxis.Rz, -1)
        A.SetButton(8, True)
        On Error Resume Next
        Falha()
        FalhaValor()
        On Error GoTo 0
        B.SetAxis(VirtualJoyAxis.X, -0.5)
        OptionalMissing = Not A.HasButton(8) And Not A.HasPov(4) And Not A.HasAxis(VirtualJoyAxis.Rz)
        Force = A.FFB.ForceX
        Cond = A.FFB.Effect(9).Condition(FfbAxis.Y).DeadBand
        Kind = A.FFB.Effect(3).Type
        Missing = Not A.FFB.Effect(1).Exists
        Param = A.FFB.Effect(3).HasParameter("magnitude")
        FfbCap = A.FFB.Supports(FfbEffectKind.Constant)
        Second = A.FFB.EffectId(2)
    End If
    )",R"(
    Sub Falha()
        A.Reset()
        A.X = 0.25
        Dim Zero As Long
        Dim Valor As Long = 1 / Zero
    End Sub
    Sub FalhaValor()
        A.X = 2
    End Sub
    )",R"(
    Public A As New VirtualJoy
    Public B As New VirtualJoy
    Public Duplicate As Boolean
    Public Saved As Boolean
    Public OptionalMissing As Boolean
    Public Force As Double
    Public Cond As Double
    Public Kind As Long
    Public Second As Long
    Public Missing As Boolean
    Public Param As Boolean
    Public FfbCap As Boolean
    Public Ids() As Long
    Ids = VirtualJoy.Devices()
    Saved = A.Attach(1) And B.Attach(2)
    Duplicate = VirtualJoy.Attach(1)
    )",{});
    program.virtualJoyService=backend;
    Runtime runtime(std::move(program));
    const auto cycle=runtime.cycle({});
    check(backend->scans==1&&backend->publications==0,"acquire before cycle, defer all updates");
    const auto values=runtime.inspectedVariables();
    check(truth(values.at("saved"))&&!truth(values.at("duplicate")),"multiple independent acquisitions and conflict");
    check(truth(values.at("optionalmissing")),"optional capabilities");
    check(runtime.arraySnapshots().at("ids").elements.size()==3,"configured IDs include occupied");
    check(std::abs(number(values.at("force"))-0.2)<1e-12,"FFB visible in script");
    check(number(values.at("cond"))==0.3&&number(values.at("kind"))==1&&number(values.at("second"))==9&&truth(values.at("missing"))&&truth(values.at("param"))&&truth(values.at("ffbcap")),"typed effect, nested methods, sparse IDs and probing");
    check(std::abs(number(values.at("a.ffb.forcex"))-0.2)<1e-12,"FFB Watch snapshot");
    check(cycle.outputs.empty(),"virtual outputs must not leak to keyboard/mouse");
    runtime.publishVirtualJoy(cycle);
    check(backend->publications==2&&backend->confirmed[1].axes[0]==0.75&&backend->confirmed[1].axes[5]==0&&backend->confirmed[1].buttons[1]&&!backend->confirmed[1].buttons[7]&&backend->confirmed[1].povs[0]==90&&backend->confirmed[2].axes[0]==-0.5,"one report per ID, unsupported silently ignored, instruction rollback");
    check(number(runtime.inspectedVariables().at("a.x"))==0.75,"confirmed output in Watch");
    runtime.finishObjects();
    check(backend->releases.size()==2&&backend->confirmed[1].axes[0]==0&&backend->confirmed[1].buttons.none()&&backend->confirmed[1].povs[0]==-1,"Stop neutralizes and releases");
}
void testReacquireInsideLoop(){
    using namespace std::chrono_literals;
    auto backend=std::make_shared<Backend>();
    auto program=compile(R"(
        If Not Out.Attached Then Out.Attach(1)
        If Out.Connected Then
            Out.X = 0.5
            If System.Cycle = 0 Then Out.Button1 = True
        End If
    )", "", "Public Out As New VirtualJoy", {});
    program.virtualJoyService=backend;
    Runtime runtime(std::move(program));
    const auto start=Clock::now();
    auto run=[&](auto elapsed){auto result=runtime.cycleFrame({{},{},start+elapsed});runtime.publishVirtualJoy(result);};
    auto connected=[&]{return truth(runtime.inspectedVariables().at("out.connected"));};

    run(0ms);
    check(connected()&&backend->attempts==1&&backend->confirmed.at(1).buttons[0],"initial acquisition during Loop publishes the current cycle");
    backend->fail=true;run(16ms);
    check(!connected()&&backend->releases.size()==1,"publication failure invalidates acquisition and releases ownership");
    backend->confirmed.erase(1); // Model removal of the old native session.
    backend->fail=false;backend->busy=true;
    run(32ms);
    check(!connected()&&backend->attempts==2,"failed reacquisition does not stop the Loop");
    run(48ms);run(100ms);
    check(backend->attempts==2,"retries are throttled during consecutive cycles");
    backend->busy=false;run(282ms);
    const auto& frame=backend->confirmed.at(1);
    check(connected()&&backend->attempts==3&&frame.axes[0]==0.5&&frame.buttons.none(),"reacquisition publishes new state without replaying old buttons");
}
void testDefaultAutoAttach(){
    auto backend=std::make_shared<Backend>();
    auto program=compile(R"(
        If System.Cycle = 0 Then
            AutoAttached = VirtualJoy.Attached
            AutoId = VirtualJoy.Id
            VirtualJoy.X = 0.5
        ElseIf System.Cycle = 1 Then
            Switched = VirtualJoy.Attach(2)
            SwitchedId = VirtualJoy.Id
            VirtualJoy.X = -0.25
        ElseIf System.Cycle = 2 Then
            VirtualJoy.Detach()
        ElseIf System.Cycle = 3 Then
            AfterDetach = VirtualJoy.Attached
        End If
    )", "", "Public AutoAttached As Boolean\nPublic AutoId As Long\nPublic Switched As Boolean\nPublic SwitchedId As Long\nPublic AfterDetach As Boolean\n", {});
    program.virtualJoyService=backend;
    Runtime runtime(std::move(program));
    runtime.publishVirtualJoy(runtime.cycle({}));
    auto v=runtime.inspectedVariables();
    check(truth(v.at("autoattached"))&&std::get<int64_t>(v.at("autoid"))==1&&backend->confirmed.at(1).axes[0]==0.5,"default VirtualJoy auto-attaches to ID 1");
    runtime.publishVirtualJoy(runtime.cycle({}));
    v=runtime.inspectedVariables();
    check(truth(v.at("switched"))&&std::get<int64_t>(v.at("switchedid"))==2&&backend->confirmed.at(2).axes[0]==-0.25,"Attach(2) switches default VirtualJoy cleanly");
    runtime.publishVirtualJoy(runtime.cycle({}));
    runtime.publishVirtualJoy(runtime.cycle({}));
    v=runtime.inspectedVariables();
    check(!truth(v.at("afterdetach")),"Detach disables auto-attach on default VirtualJoy");
    runtime.finishObjects();
}
void testUnavailable(){
    Runtime runtime(compile("", "", "Public Ready As Boolean = VirtualJoy.Available\nPublic Found As Long = VirtualJoy.Count",{}));
    runtime.cycle({});
    const auto values=runtime.inspectedVariables();
    check(!truth(values.at("ready"))&&number(values.at("found"))==0,"graceful without driver");
}
}
int main(){try{testUnavailable();testScript(testFeedback());testReacquireInsideLoop();testDefaultAutoAttach();std::cout<<"PASS: VirtualJoy inventory, default auto-attach, Attach/Detach/Attached, optional outputs, cycle commit, rollback, cleanup and FFB snapshots\n";return 0;}
catch(const Error& e){std::cerr<<e.where.document<<":"<<e.where.line<<":"<<e.where.column<<" "<<e.what()<<"\n";return 1;}
catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
