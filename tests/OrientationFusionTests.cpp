#include "Core/ProjectSource.h"
#include "Platform.Windows/WindowsNative.h"
#include <cmath>
#include <iostream>
#include <limits>

using namespace pie;
namespace {
constexpr double pi=3.14159265358979323846;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char* message){check(std::isfinite(a)&&std::abs(a-b)<=tolerance,message);}
bool resolver(const std::string& name,PropertyInfo&){return name.rfind("input.",0)==0;}

Runtime dspScript(const std::string& libs,const std::string& main,const std::string& initExtra={}){
    const auto plan=prepareIncludes(libs+initExtra);
    const auto decls=loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    auto p=compileSources(main,"",&plan.initialization,{},resolver,decls);
    p.nativeServices=windowsNativeServices();
    return Runtime(std::move(p));
}

void simulate(const std::string& kind){
    const std::string lib="#Library \""+kind+".spx\"\n";
    const double roll=0.35,heading=0.7;
    const double ax=0.0,ay=std::sin(roll),az=std::cos(roll);
    const double mx=std::cos(heading),my=-std::sin(heading)*std::cos(roll),mz=std::sin(heading)*std::sin(roll);

    auto rt=dspScript(lib,R"(Dim I As Long
Select Case Input.Phase
Case 0
    F.Update(0, 0, 0, 0, 0, 1, 1, 0, 0, 0)
    Dim ReadyZero As Boolean = F.Ready
Case 1
    For I = 1 To 100
        F.Update(0, 0, PI / 2, 0, 0, 1, 10)
    Next I
    Dim Yaw90 As Double = F.Yaw
    Dim Roll90 As Double = F.Roll
    Dim Norm90 As Double = F.W * F.W + F.X * F.X + F.Y * F.Y + F.Z * F.Z
    F.Reset()
Case 2
    For I = 1 To 100
        F.Update(0, 0, 0, Input.Ax, Input.Ay, Input.Az, Input.Mx, Input.My, Input.Mz, 10)
    Next I
    Dim MargRoll As Double = F.Roll
    Dim MargPitch As Double = F.Pitch
    Dim MargYaw As Double = F.Yaw
    Dim MargNorm As Double = F.W * F.W + F.X * F.X + F.Y * F.Y + F.Z * F.Z
Case 3
    F.Reset()
Case 4
    For I = 1 To 100
        F.Update(0, 0, 0, Input.Ax, Input.Ay, Input.Az, 0, 0, 0, 10)
    Next I
    Dim ImuRoll As Double = F.Roll
    Dim ImuYaw As Double = F.Yaw
Case 5
    Dim OldX As Double = F.X
    Dim OldCount As Long = F.Count
    On Error Resume Next
    F.Update(0, 0, Input.Inf, Input.Ax, Input.Ay, Input.Az, Input.Mx, Input.My, Input.Mz, 10)
    Dim InfErr As Long = Err.Number
    On Error GoTo 0
    Dim KeptState As Boolean = F.X = OldX And F.Count = OldCount
End Select
)","Public F As New "+kind+"\n");

    rt.cycle({{"input.phase",int64_t(0)}});
    check(!truth(rt.variables().at("readyzero")),"zero interval does not advance");

    rt.cycle({{"input.phase",int64_t(1)}});
    near(std::get<double>(rt.variables().at("yaw90")),pi/2,0.0001,"90-degree yaw after 1 second of gyro");
    near(std::get<double>(rt.variables().at("roll90")),0,1e-12,"no false roll from yaw");
    near(std::get<double>(rt.variables().at("norm90")),1,1e-12,"orientation remains normalized after gyro");

    Properties margProps{{"input.phase",int64_t(2)},{"input.ax",ax},{"input.ay",ay},{"input.az",az},{"input.mx",mx},{"input.my",my},{"input.mz",mz}};
    for(int batch=0;batch<18;++batch)rt.cycle(margProps);
    near(std::get<double>(rt.variables().at("margroll")),roll,0.012,"gravity corrects roll");
    near(std::get<double>(rt.variables().at("margpitch")),0,0.012,"MARG converges to expected pitch");
    near(std::get<double>(rt.variables().at("margyaw")),heading,0.012,"magnetometer corrects heading");
    near(std::get<double>(rt.variables().at("margnorm")),1,1e-12,"orientation remains normalized after MARG");

    rt.cycle({{"input.phase",int64_t(3)}});
    Properties imuProps{{"input.phase",int64_t(4)},{"input.ax",ax},{"input.ay",ay},{"input.az",az}};
    for(int batch=0;batch<18;++batch)rt.cycle(imuProps);
    near(std::get<double>(rt.variables().at("imuroll")),roll,0.012,"zero magnetometer falls back to IMU");
    near(std::get<double>(rt.variables().at("imuyaw")),0,1e-12,"IMU did not invent a heading");

    Properties infProps=margProps;
    infProps["input.phase"]=int64_t(5);
    infProps["input.inf"]=std::numeric_limits<double>::infinity();
    rt.cycle(infProps);
    check(std::get<int64_t>(rt.variables().at("inferr"))==5&&truth(rt.variables().at("keptstate")),"nonfinite input rejected without mutating state");
}

void scriptAndIsolation(){
    // Without #Library, Mahony and Madgwick must not exist in Core.
    for(const auto* missing:{"Dim A As New Mahony\n","Dim B As New Madgwick\n","Mahony.Reset()\n","Madgwick.Reset()\n"}){
        bool rejected=false;try{compile(missing,resolver);}catch(const Error&){rejected=true;}
        check(rejected,missing);
    }

    const std::string libs="#Library \"Mahony.spx\"\n#Library \"Madgwick.spx\"\n";
    auto runtime=dspScript(libs,R"(Static A As New Mahony
Static B As New Madgwick
Dim Ref As Mahony
Dim InitiallyEmpty As Boolean = Ref Is Nothing
Set Ref = A
Dim Same As Boolean = Ref Is A
A.Kp = 0.7
A.Ki = 0.02
B.Beta = 0.4
Ref.Update(0, 0, 1, 0, 0, 1, 10)
B.Update(0, 0, 0, 0, 0, 1, 1, 0, 0, 10)
Mahony.Update(0, 0, 0, 0, 0, 1, 10)
Madgwick.Reset()
Dim Valid As Boolean = A.Ready And B.Ready And Mahony.Ready And Not Madgwick.Ready
Dim Angle As Double = A.Yaw
On Error Resume Next
A.Update(0, 0, 0, 0, 0, 1, -1)
Dim BadTime As Long = Err.Number
Err.Clear()
A.Kp = -2
Dim BadGain As Long = Err.Number
Err.Clear()
A.Update(0, 0, 0, 0, 0, 1, 1, 10)
Dim BadArg8 As Long = Err.Number
Err.Clear()
B.Update(0, 0, 0, 0, 0, 1, 1, 0, 10)
Dim BadArg9 As Long = Err.Number
On Error GoTo 0
A.Reset()
Dim ResetOk As Boolean = Not A.Ready And A.Count = 0 And A.W = 1 And A.Kp = 0.7 And A.Ki = 0.02
)");
    runtime.cycle({});
    const auto& vars=runtime.variables();
    for(auto name:{"initiallyempty","same","valid","resetok"})check(truth(vars.at(name)),name);
    near(std::get<double>(vars.at("angle")),0.01,1e-6,"script uses radians and milliseconds");
    for(auto name:{"badtime","badgain","badarg8","badarg9"})check(std::get<int64_t>(vars.at(name))==5,name);
    const auto watch=runtime.inspectedVariables();
    check(std::get<int64_t>(watch.at("b.count"))==1&&std::get<int64_t>(watch.at("mahony.count"))==1,"Watch snapshots independent state");
    check(watch.count("a.kp")&&!watch.count("b.kp")&&!watch.count("a.beta"),"Watch exposes gains of the right type");

    const auto plan=prepareIncludes(libs);
    const auto decls=loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    for(auto invalid:{"Mahony.Beta = 1\n","Madgwick.Ki = 1\n","Madgwick.W = 1\n","Mahony.Update(0, 0, 0)\n",
                      "Madgwick.Update(0, 0, 0, 0, 0, True, 1)\n","Mahony.Update(0, 0, 0, 0, , 0, 1)\n",
                      "Dim A As Mahony\nSet A = New Madgwick\n","Dim X As Double = Mahony.Update(0, 0, 0, 0, 0, 1, 1)\n"}){
        bool rejected=false;
        try{compileSources(invalid,"",&plan.initialization,{},resolver,decls);}
        catch(const Error&){rejected=true;}
        check(rejected,invalid);
    }
}

void explicitDsp(){
    const auto plan=prepareIncludes("#Library \"Filter.spx\"\n#Library \"Mahony.spx\"\n#Library \"Madgwick.spx\"\n");
    const auto imports=loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    check(imports.size()==4,"FilterMode enum plus three DSP objects");
    for(const auto& import:imports)check(import.binaryPath==imports.front().binaryPath,"all manifests use the same DSP binary");
    const char* script=R"(Filter.Factor = 0.5
Filter.Update(2)
Dim Resultado As Double = Filter.Update(8)
Dim Local As New Filter
Local.Update(100)
Dim EstadoSeparado As Boolean = Local.Value = 100 And Filter.Count = 2
Mahony.Update(0,0,1,0,0,1,10)
Madgwick.Update(0,0,1,0,0,1,1,0,0,10)
Dim Pronto As Boolean = Mahony.Ready And Madgwick.Ready
Dim Q As Double = Mahony.W
)";
    auto p=compileSources(script,"",&plan.initialization,{},resolver,imports);
    p.nativeServices=windowsNativeServices();
    Runtime runtime(std::move(p));runtime.cycle({});
    const auto& vars=runtime.variables();
    near(std::get<double>(vars.at("resultado")),5,1e-12,"Filter DSP produces the expected stateful result");
    check(truth(vars.at("estadoseparado"))&&truth(vars.at("pronto")),"explicit standard objects have independent instances and accept both fusion forms");
    check(std::get<double>(vars.at("q"))>0.99,"fusion via the explicit manifest reached the DSP");
}
}
int main(){try{
    simulate("Mahony");
    simulate("Madgwick");
    scriptAndIsolation();
    explicitDsp();
    std::cout<<"PASS: Mahony and Madgwick SPX IMU/MARG, normalized orientations, validation, BASIC, Watch and Core isolation\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
