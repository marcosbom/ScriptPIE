#include "Core/ProjectSource.h"
#include "Core/Temporal.h"
#include "Platform.Windows/WindowsNative.h"
#include <atomic>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>

using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void near(double actual,double expected,const char* message){
    if(!std::isfinite(actual)||std::abs(actual-expected)>1e-10*std::max(1.0,std::abs(expected))){
        std::cerr<<message<<": expected "<<expected<<", got "<<actual<<"\n";
        require(false,message);
    }else require(true,message);
}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="keyboard.b"){info.type=PropertyInfo::Boolean;info.writable=true;return true;}
    return name.rfind("input.",0)==0;
}
Runtime coreScript(const std::string& source,const std::string& functions={}){
    return Runtime(compile(source,functions,resolver));
}
Runtime filterScript(const std::string& source,const std::string& functions={},const std::string& initExtra={}){
    const std::string rawInit="#Library \"Filter.spx\"\n"+initExtra;
    const auto plan=prepareIncludes(rawInit);
    const auto decls=loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    auto p=compileSources(source,functions,&plan.initialization,{},resolver,decls);
    p.nativeServices=windowsNativeServices();
    return Runtime(std::move(p));
}
InputFrame frame(double ms,Properties values={}){
    return {std::move(values),{},InputClock::time_point{}+std::chrono::duration_cast<InputClock::duration>(std::chrono::duration<double,std::milli>(ms))};
}
double get(const Runtime& runtime,const std::string& name="result"){return number(runtime.variables().at(name));}
void error(const std::function<void()>& action,int code,int document=0,int line=1){
    try{action();throw std::runtime_error("expected filter/FPS error");}
    catch(const Error& e){
        if(int(e.code)!=code||e.where.document!=document||e.where.line!=line)
            std::cerr<<"Expected "<<code<<" at "<<document<<":"<<line<<" got "<<int(e.code)<<" at "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";
        require(int(e.code)==code,"filter/FPS error code");
        require(e.where.document==document&&e.where.line==line,"filter/FPS source location");
    }
}
void objectSequence(const std::string& mode,const std::string& setup,const std::vector<double>& input,const std::vector<double>& expected,const std::string& dt={}){
    auto rt=filterScript("Dim Result As Double = Eixo.Update(Input.Value"+dt+")\n","",
                         "Public Eixo As New Filter\nEixo.Mode = FilterMode."+mode+"\n"+setup);
    for(size_t i=0;i<input.size();++i){
        rt.cycleFrame(frame(double(i*i*293),{{"input.value",input[i]}}));
        near(get(rt),expected.at(i),mode.c_str());
    }
    const auto watch=rt.inspectedVariables();
    require(truth(watch.at("eixo.ready"))&&std::get<int64_t>(watch.at("eixo.count"))==int64_t(input.size()),"Filter Watch exposes ready and count");
    near(number(watch.at("eixo.lastinput")),input.back(),"Filter records last raw sample");
    near(number(watch.at("eixo.value")),expected.back(),"Filter Watch exposes filtered output");
}
void filterObjects(){
    // Without #Library "Filter.spx", Filter and FilterMode must not exist in Core.
    for(const auto* missing:{"Dim F As New Filter\n","Dim M As Long = FilterMode.Smooth\n","Filter.Update(1)\n"}){
        bool rejected=false;try{compile(missing,resolver);}catch(const Error&){rejected=true;}
        require(rejected,missing);
    }

    objectSequence("Delta","",{3,10,4},{0,7,-6});
    objectSequence("Smooth","Eixo.Factor = .5\n",{0,10,10},{0,5,7.5});
    const double pi=std::acos(-1.0);
    objectSequence("SmoothAngle","Eixo.Factor = .5\n",{179*pi/180,-179*pi/180},{179*pi/180,-pi});
    objectSequence("MovingAverage","Eixo.Window = 2\n",{1,2,3,4},{1,1.5,2.5,3.5});
    objectSequence("Median","Eixo.Window = 3\n",{1,100,2,3},{1,50.5,2,3});
    objectSequence("RateLimit","Eixo.MaxStep = 10\n",{0,100,100,-100},{0,10,20,10});
    objectSequence("RejectSpike","Eixo.Threshold = 20\n",{0,10,50},{0,10,10});
    objectSequence("Derivative","",{0,10,30},{0,1000,2000},", 10");
    objectSequence("Integrate","",{0,10,20},{0,.05,.2},", 10");

    // Default Filter instance + With Filter + independent As New Filter
    auto defRt=filterScript(R"(With Filter
    .Mode = FilterMode.Smooth
    .Factor = 0.5
    Dim V1 As Double = .Update(2)
    Dim V2 As Double = .Update(8)
End With
Dim Local As New Filter
Local.Update(100)
Dim Separate As Boolean = Local.Value = 100 And Filter.Count = 2
Dim SameRef As Boolean = Ref Is Filter
Ref.Reset()
Dim ReadyAfter As Boolean = Filter.Ready
)","",R"(Public Ref As Filter
Set Ref = Filter
)");
    defRt.cycleFrame(frame(0));
    near(get(defRt,"v2"),5,"default Filter Smooth result");
    require(truth(defRt.variables().at("separate"))&&truth(defRt.variables().at("sameref"))&&!truth(defRt.variables().at("readyafter")),
            "default Filter instance works with With, Set/Is and Reset independently of As New Filter");

    auto isolated=filterScript(R"(Dim Aval As Double
Dim Bval As Double
Dim Zval As Double
Aval = Push(A, Input.Value)
Aval = Push(A, Input.Value + 10)
Bval = Push(B, Input.Value + 100)
Zval = Push(Z, Input.Value - 50)
)",R"(Function Push(ByVal Canal As Filter, ByVal Amostra As Double) As Double
    Return Canal.Update(Amostra)
End Function
)",R"(Public A As New Filter
Public B As New Filter
Public Z As Filter
Set Z = New Filter
A.Factor = .5
B.Factor = .5
Z.Factor = 1
)");
    isolated.cycleFrame(frame(0,{{"input.value",0.0}}));near(get(isolated,"aval"),5,"two updates at one call site before end of cycle");
    isolated.cycleFrame(frame(10,{{"input.value",20.0}}));near(get(isolated,"aval"),21.25,"object history persists between cycles");
    near(get(isolated,"bval"),110,"second instance has its own history");near(get(isolated,"zval"),-30,"bare declaration can receive a new instance later");
    const auto watch=isolated.inspectedVariables();
    require(std::get<int64_t>(watch.at("a.count"))==4&&std::get<int64_t>(watch.at("b.count"))==2&&std::get<int64_t>(watch.at("z.count"))==2,"updates counted by object");

    auto changes=filterScript(R"(Dim F As New Filter
F.Mode = FilterMode.MovingAverage
F.Update(2)
F.Window = 2
Dim Cleared As Boolean = Not F.Ready And F.Count = 0 And F.Value = 0 And F.LastInput = 0
F.Update(4)
F.Update(8)
Dim Mean As Double = F.Value
F.Mode = FilterMode.Smooth
Dim ModeCleared As Boolean = Not F.Ready
F.Update(10)
F.Factor = .5
F.Window = 3
Dim Smoothed As Double = F.Update(20)
F.Reset()
Dim ClearedAgain As Boolean = Not F.Ready And F.Count = 0 And F.Factor = .5 And F.Mode = FilterMode.Smooth
)");
    changes.cycleFrame(frame(0));
    for(const auto* key:{"cleared","modecleared","clearedagain"})require(truth(changes.variables().at(key)),key);
    near(get(changes,"mean"),6,"new window starts empty");near(get(changes,"smoothed"),15,"parameter and inactive Window changes preserve history");

    error([]{filterScript("Dim F As Filter\nF.Update(1)\n").cycleFrame(frame(0));},91,0,2);
    for(const auto* call:{"F.Update()","F.Reset(1)","F.Ready = True","F.Value = 1","Dim X As Long = F.Reset()"})
        error([&]{filterScript(std::string("Dim F As New Filter\n")+call+"\n");},5,0,2);
    for(const auto* call:{"F.Update(True)","F.Factor = \"1\"","F.Window = 1.5"})
        error([&]{filterScript(std::string("Dim F As New Filter\n")+call+"\n");},13,0,2);
    for(const auto* call:{"F.Mode = 99","F.Factor = 2","F.MaxStep = -1","F.Window = 0","F.Update(1,-1)"})
        error([&]{filterScript(std::string("Dim F As New Filter\n")+call+"\n").cycleFrame(frame(0));},5,0,2);

    auto invalid=filterScript("Static F As New Filter\nF.Mode = FilterMode.Derivative\nF.Update(-1e308,0)\nOn Error Resume Next\nF.Update(1)\nDim Missing As Long = Err.Number\nF.Update(1e308,1)\nDim Overflow As Long = Err.Number\nDim Resultado As Double = F.Update(-1e308,1)\n");
    invalid.cycleFrame(frame(0));
    require(get(invalid,"missing")==5&&get(invalid,"overflow")==6,"explicit time and overflow are validated");
    near(get(invalid,"resultado"),0,"failed Update never advances the input");
    require(number(invalid.inspectedVariables().at("f.count"))==2,"failed Update never advances the count");

    // Quota exhaustion (1003) and Reset freeing quota through dsp.dll
    defRt.finishObjects();
    isolated.finishObjects();
    changes.finishObjects();
    invalid.finishObjects();
    std::string quotaInit;
    for(int i=0;i<17;++i){
        quotaInit+="Public Q"+std::to_string(i)+" As New Filter\n";
        quotaInit+="Q"+std::to_string(i)+".Mode = FilterMode.MovingAverage\n";
        quotaInit+="Q"+std::to_string(i)+".Window = 4096\n";
    }
    std::string quotaLoop="Dim I As Long\nSelect Case Input.Idx\n";
    for(int i=0;i<16;++i){
        quotaLoop+="Case "+std::to_string(i)+"\n    For I = 1 To 256\n        Q"+std::to_string(i)+".Update(1.0)\n    Next I\n";
    }
    quotaLoop+="Case 16\n    Q16.Update(1.0)\n";
    quotaLoop+="Case 17\n    Q0.Reset()\n    Dim Freed As Double = Q16.Update(3.0)\nEnd Select\n";
    auto quotaRt=filterScript(quotaLoop,"",quotaInit);
    for(int i=0;i<16;++i)for(int chunk=0;chunk<16;++chunk)quotaRt.cycleFrame(frame(0,{{"input.idx",int64_t(i)}}));
    bool quotaHit=false;try{quotaRt.cycleFrame(frame(0,{{"input.idx",int64_t(16)}}));}catch(const Error& e){quotaHit=int(e.code)==1003;}
    require(quotaHit,"DSP window sample quota triggers fatal error 1003");
    quotaRt.cycleFrame(frame(0,{{"input.idx",int64_t(17)}}));
    near(get(quotaRt,"freed"),3.0,"Reset frees DSP window quota");
}
}
int main(){try{
    filterObjects();
    for(const std::string name:{"Delta","Smooth","SmoothAngle","MovingAverage","Median","RateLimit","RejectSpike","Derivative","Integrate"})
        error([&]{coreScript("Dim R As Double = "+name+"(1, 2)\n");},5);
    objectSequence("Smooth","Eixo.Factor = 0\n",{3,10,4},{3,3,3});
    objectSequence("MovingAverage","Eixo.Window = 2\n",{1e308,1e308},{1e308,1e308});
    objectSequence("Median","Eixo.Window = 2\n",{1e308,1e308},{1e308,1e308});
    objectSequence("Derivative","",{1,2,3},{0,0,0},", 0");
    objectSequence("Integrate","",{1,2,3},{0,0,0},", 0");
    auto nonfinite=filterScript("Dim F As New Filter\nF.Update(Input.Value)\n");
    error([&]{nonfinite.cycleFrame(frame(0,{{"input.value",std::numeric_limits<double>::quiet_NaN()}}));},5,0,2);
    error([&]{nonfinite.cycleFrame(frame(0,{{"input.value",std::numeric_limits<double>::infinity()}}));},5,0,2);
    auto fps=coreScript("System.FPS = 100\nDim result As Long\nresult = System.FPS\n");auto configured=fps.cycleFrame(frame(0));require(configured.fps==100&&configured.outputs.empty(),"FPS is configuration, never a physical output");near(get(fps),100,"FPS write/read in same cycle");near(number(fps.inputSnapshot().at("system.fps")),100,"configured FPS in monitor snapshot");
    auto sticky=coreScript("If System.Cycle = 0 Then System.FPS = 100\nDim result As Long\nresult = System.FPS\n");require(sticky.cycleFrame(frame(0)).fps==100,"first conditional FPS request");require(!sticky.cycleFrame(frame(10)).fps,"omitting assignment emits no new request");near(get(sticky),100,"omitted assignment retains configured rate");sticky.cycleFrame(frame(20,{{"system.fps",int64_t(60)}}));near(get(sticky),60,"engine may supply external FPS selection");
    for(const std::string rate:{"-1","1001"})error([&]{coreScript("System.FPS = "+rate+"\n").cycleFrame(frame(0));},5);
    for(const std::string rate:{"True","\"100\"","1.5","100.0"})error([&]{coreScript("System.FPS = "+rate+"\n");},13);
    auto zero=coreScript("System.FPS = 0\nSystem.FPS = 1000\nSystem.FPS = (Long)100.0\n");require(zero.cycleFrame(frame(0)).fps==100,"FPS limits, explicit cast and last assignment wins");
    auto rollback=coreScript("System.FPS = 100\nOn Error Resume Next\nF()\nDim result As Long\nresult = System.FPS\n","Sub F()\nSystem.FPS = 30\nDebug.Print(1 / 0)\nEnd Sub\n");auto reverted=rollback.cycleFrame(frame(0));require(reverted.fps==100,"failed routine rolls back its FPS assignments");near(get(rollback),100,"FPS read reflects rollback");
    auto fail=coreScript("System.FPS = 100\nDebug.Print(1 / 0)\n");CycleResult discarded;error([&]{discarded=fail.cycleFrame(frame(0));},11,0,2);require(!discarded.fps,"unhandled cycle failure discards FPS request");
    auto clock=coreScript("Dim result As Double\nresult = System.DeltaTimer\n");clock.cycleFrame(frame(0));near(get(clock),0,"DeltaTimer first cycle zero");clock.cycleFrame(frame(10.25));near(get(clock),10.25,"DeltaTimer preserves fractional milliseconds");near(number(clock.inputSnapshot().at("system.interval")),.01025,"System.Interval keeps seconds");clock.cycleFrame(frame(15.5));near(get(clock),5.25,"DeltaTimer actual spacing, not target period");error([]{coreScript("System.DeltaTimer = 1\n");},5);
    auto explicitTime=filterScript("Dim result As Double\nresult = F.Update(Input.Value, System.DeltaTimer)\n","",
                                   "Public F As New Filter\nF.Mode = FilterMode.Derivative\n");
    explicitTime.cycleFrame(frame(0,{{"input.value",0.0}}));explicitTime.cycleFrame(frame(20,{{"input.value",10.0}}));near(get(explicitTime),500,"derivative uses explicitly supplied real ms");
    std::cout<<"PASS: "<<checks<<" Filter SPX object/FPS checks (independent instances, default instance, modes, reset, explicit dt, limits and Core isolation)\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
