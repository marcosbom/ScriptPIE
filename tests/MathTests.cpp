#include "Core/Script.h"
#include "Core/Math.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void close(double actual,double expected,const char* message,double tolerance=1e-12){
    if(!std::isfinite(actual)||std::abs(actual-expected)>tolerance*std::max(1.0,std::abs(expected))){std::cerr<<message<<": expected "<<expected<<", got "<<actual<<"\n";require(false,message);}else require(true,message);
}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="input.value"||name=="input.flag")return true;if(name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}return false;}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
double value(const std::string& expression){auto runtime=script("Dim result As Double = "+expression+"\n");runtime.cycle({});return number(runtime.variables().at("result"));}
void error(const std::function<void()>& action,int code,int document=0,int line=1){
    try{action();throw std::runtime_error("expected mathematics error");}catch(const Error& e){if(int(e.code)!=code||e.where.document!=document||e.where.line!=line)std::cerr<<"Expected "<<code<<" at "<<document<<":"<<line<<" got "<<int(e.code)<<" at "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";require(int(e.code)==code,"mathematics error number");require(e.where.document==document&&e.where.line==line,"mathematics diagnostic origin");}
}
}
int main(){try{
    close(value("pI"),3.14159265358979323846,"PI and case insensitive lookup");
    close(value("HALF_PI * 2"),value("PI"),"HALF_PI");close(value("TWO_PI / 2"),value("PI"),"TWO_PI");
    close(value("DEG_TO_RAD * 180"),value("PI"),"DEG_TO_RAD");close(value("RAD_TO_DEG * PI"),180,"RAD_TO_DEG");close(value("EULER"),2.71828182845904523536,"EULER is e");
    auto constants=script("Const Turn As Double = TWO_PI\nConst Quarter = HALF_PI\nDim result As Double = F()\n","Const Scale As Double = RAD_TO_DEG\nFunction F(Optional ByVal angle As Double = PI) As Double\nConst Half As Double = HALF_PI\nReturn angle * Scale + Half - Quarter\nEnd Function\n");constants.cycle({});close(number(constants.variables().at("result")),180,"constants and Optional across both documents/scopes");require(compile("Dim x As Double = PI\n",resolver).inputs.empty(),"mathematical constants are not device properties");
    for(const std::string name:{"PI","HALF_PI","TWO_PI","DEG_TO_RAD","RAD_TO_DEG","EULER"}){
        error([&]{script(name+" = 1\n");},5);error([&]{script("Dim "+name+" As Double\n");},5);error([&]{script("Const "+name+" = 1\n");},5);
    }
    close(value("Sin(0)"),0,"Sin zero");close(value("Sin(HALF_PI)"),1,"Sin quarter turn");close(value("Cos(PI)"),-1,"Cos half turn");close(value("Tan(PI / 4)"),1,"Tan 45 degrees");
    close(value("Asin(1)"),value("HALF_PI"),"Asin endpoint");close(value("Asin(-1)"),-value("HALF_PI"),"Asin negative endpoint");close(value("Acos(-1)"),value("PI"),"Acos endpoint");close(value("Atan(1)"),value("PI / 4"),"Atan radians");
    close(value("Degrees(Atan2(1, 1))"),45,"Atan2 quadrant I and y,x order");close(value("Degrees(Atan2(1, -1))"),135,"Atan2 quadrant II");close(value("Degrees(Atan2(-1, -1))"),-135,"Atan2 quadrant III");close(value("Degrees(Atan2(-1, 1))"),-45,"Atan2 quadrant IV");close(value("Degrees(Atan2(1, 0))"),90,"Atan2 vertical");
    close(value("Sqrt(9)"),3,"Sqrt");close(value("Sq(-3)"),9,"Sq");close(value("Pow(2, -3)"),0.125,"Pow negative exponent");close(value("Pow(-2, 3)"),-8,"Pow negative base integer exponent");close(value("Pow(0, 0)"),1,"Pow zero to zero convention");close(value("Pow(9, .5)"),3,"Pow fractional exponent");
    close(value("Exp(0)"),1,"Exp zero");close(value("Exp(1)"),value("EULER"),"Exp e");close(value("Log(EULER)"),1,"Log natural");close(value("Log10(1000)"),3,"Log10");close(value("Exp(-1000)"),0,"finite underflow is zero");
    close(value("Radians(180)"),value("PI"),"Radians");close(value("Degrees(HALF_PI)"),90,"Degrees");close(value("Hypot(3, 4)"),5,"Hypot 3-4-5");close(value("Hypot(0, 0)"),0,"Hypot zero");close(value("Hypot(1e308, 1e308)"),1.4142135623730951e308,"Hypot avoids intermediate square overflow");
    close(value("Floor(-1.2)"),-2,"Floor toward negative infinity");close(value("Ceil(-1.2)"),-1,"Ceil toward positive infinity");close(value("Trunc(-1.9)"),-1,"Trunc toward zero");close(value("Round(2.5)"),3,"Round positive half away from zero");close(value("Round(-2.5)"),-3,"Round negative half away from zero");close(value("Round(.5)"),1,"Round positive half");close(value("Round(-.5)"),-1,"Round negative half");close(value("Round(2.49)"),2,"Round below half");close(value("Round(-2.49)"),-2,"Round above negative half");
    auto types=script("Dim raw As Byte = 3\nDim real As Float = 4\nDim result As Double = Hypot((Double)raw, real)\nDim n As Long = (Long)Round(-2.5)\n");types.cycle({});close(number(types.variables().at("result")),5,"explicit Double cast for integer variable in math");require(std::get<int64_t>(types.variables().at("n"))==-3,"explicit Long cast after Round");
    error([]{script("Dim raw As Byte = 3\nDim real As Float = 4\nDim result As Double = Hypot(raw, real)\n");},13,0,3);
    error([]{script("Dim n As Long = Round(-2.5)\n");},13,0,1);
    close(value("Map(512, 0, 1024, -1, 1)"),0,"Map midpoint");close(value("Map(-1, 0, 100, -1, 1)"),-1,"Map default lower clamp");close(value("Map(150, 0, 100, -1, 1)"),1,"Map default upper clamp");close(value("Map(150, 0, 100, -1, 1, False)"),2,"Map optional extrapolation");close(value("Map(150, 0, 100, -1, 1,)"),1,"Map omitted Optional slot");close(value("Map(-50, 0, 100, -1, 1, False)"),-2,"Map negative extrapolation");close(value("Map(25, 100, 0, 0, 1)"),.75,"Map descending input");close(value("Map(150, 100, 0, 2, -2)"),2,"Map descending first clamp");close(value("Map(-50, 100, 0, 2, -2)"),-2,"Map descending second clamp");close(value("Map(25, 0, 100, 10, -10)"),5,"Map descending output");close(value("Map(50, 0, 100, 3, 3)"),3,"Map constant output range");close(value("Map(1, 0, 3, 0, 1)"),1.0/3,"Map uses real division for integer arguments");close(value("Map(0, -1e308, 1e308, -1, 1)"),0,"Map wide input range");close(value("Map(.5, 0, 1, -1e308, 1e308)"),0,"Map wide output range");
    close(value("Lerp(10, 20, .25)"),12.5,"Lerp interpolation");close(value("Lerp(10, 20, 2)"),30,"Lerp extrapolation");close(value("Lerp(-1e308, 1e308, .5)"),0,"Lerp avoids intermediate difference overflow");close(value("Lerp(1e308, -1e308, 0)"),1e308,"Lerp exact endpoint");
    close(value("Wrap(370, 0, 360)"),10,"Wrap above range");close(value("Wrap(-10, 0, 360)"),350,"Wrap below range");close(value("Wrap(360, 0, 360)"),0,"Wrap excludes upper endpoint");close(value("Wrap(180, -180, 180)"),-180,"Wrap signed angle half-open interval");close(value("Wrap(1000000, 0, 360)"),280,"Wrap multiple turns");close(value("Wrap(1e308, -1e308, 1e308)"),-1e308,"Wrap wide interval endpoint");
    close(value("WrapAngle(PI)"),-value("PI"),"WrapAngle maps PI to -PI");close(value("WrapAngle(-PI)"),-value("PI"),"WrapAngle includes -PI");close(value("Degrees(WrapAngle(Radians(540)))"),-180,"WrapAngle multiple turns");close(value("Degrees(AngleDelta(Radians(179), Radians(-179)))"),2,"AngleDelta shortest positive crossing");close(value("Degrees(AngleDelta(Radians(-179), Radians(179)))"),-2,"AngleDelta shortest negative crossing");close(value("Degrees(AngleDelta(0, PI))"),-180,"AngleDelta half turn tie is negative");close(value("AngleDelta(1e308, 1e308)"),0,"AngleDelta reduces before subtracting");
    auto sweep=script("Dim i As Long\nDim angle As Double\nDim identity As Double\nDim maxError As Double\nFor i = -180 To 180\nangle = Radians((Double)i)\nidentity = Sq(Sin(angle)) + Sq(Cos(angle))\nmaxError = Max(maxError, Abs(identity - 1))\nNext i\n");sweep.cycle({});require(number(sweep.variables().at("maxerror"))<1e-14,"trigonometric identity throughout full turn");
    for(const std::string expression:{"Sqrt(-1)","Asin(1.01)","Acos(-1.01)","Log(0)","Log(-1)","Log10(0)","Pow(-1, .5)","Pow(0, -1)","Atan2(0, 0)","Map(1, 2, 2, 3, 4)","Wrap(1, 2, 2)","Wrap(1, 3, 2)"})error([&]{value(expression);},5);
    for(const std::string expression:{"Exp(1000)","Pow(1e308, 2)","Sq(1e308)","Degrees(1e308)","Hypot(1.7e308, 1.7e308)","Lerp(1e308, -1e308, 2)","Map(2, 0, 1, 0, 1e308, False)"})error([&]{value(expression);},6);
    for(const std::string expression:{"Sin(True)","Cos(\"0\")","Map(1, 0, 2, 0, 1, 1)","Map(False, 0, 2, 0, 1)","Atan2(1, False)","WrapAngle(\"a\")"})error([&]{value(expression);},13);
    for(const std::string expression:{"Sin()","Sin(1, 2)","Pow(2)","Map(1, 2, 3, 4)","Map(1, 2, 3, 4, 5, True, True)","Map(1,,3,4,5)","Lerp(1,2,)","Atan2(,1)"})error([&]{value(expression);},5);
    auto dynamic=script("Dim result As Double = Sin(Input.Value)\n");error([&]{dynamic.cycle({{"input.value",true}});},13);error([&]{dynamic.cycle({{"input.value",std::numeric_limits<double>::infinity()}});},5);error([&]{dynamic.cycle({{"input.value",std::numeric_limits<double>::quiet_NaN()}});},5);
    auto flag=script("Dim result As Double = Map(2, 0, 1, 0, 10, Input.Flag)\n");error([&]{flag.cycle({{"input.flag",int64_t(1)}});},13);flag.cycle({{"input.flag",false}});close(number(flag.variables().at("result")),20,"runtime Boolean controls extrapolation");
    auto order=script("Dim calls As Long\nDim result As Double = Map(Arg(1), Arg(2), Arg(3), Arg(4), Arg(5), Flag())\n","Function Arg(ByVal n As Long) As Double\ncalls = calls * 10 + n\nReturn (Double)n\nEnd Function\nFunction Flag() As Boolean\ncalls = calls * 10 + 6\nReturn True\nEnd Function\n");order.cycle({});require(std::get<int64_t>(order.variables().at("calls"))==123456,"arguments evaluated once left-to-right including Optional Boolean");
    auto custom=script("Dim result As Double = Map(2) + Sin(3)\n","Function Map(ByVal x As Double) As Double\nReturn x + 10\nEnd Function\nFunction Sin(ByVal x As Double) As Double\nReturn x + 20\nEnd Function\n");custom.cycle({});close(number(custom.variables().at("result")),35,"user routines may shadow mathematical functions");
    auto handled=script("Dim result As Double = 7\nOn Error Resume Next\nresult = Sqrt(-1)\nDim code As Long = Err.Number\nDim line As Long = Err.Line\n");handled.cycle({});require(std::get<int64_t>(handled.variables().at("code"))==5&&std::get<int64_t>(handled.variables().at("line"))==3,"domain error participates in On Error with source line");close(number(handled.variables().at("result")),7,"failed assignment preserves destination");
    auto failed=script("Keyboard.B = True\nDim result As Double = Sqrt(-1)\n");CycleResult output;error([&]{output=failed.cycle({});},5,0,2);require(output.outputs.empty(),"unhandled mathematics error discards cycle outputs");
    error([]{script("F()\n","Sub F()\nDebug.Print(Log(0))\nEnd Sub\n").cycle({});},5,1,2);
    auto byref=script("F(PI)\nDim result As Double = PI\n","Sub F(x As Double)\nx = 0\nEnd Sub\n");byref.cycle({});close(number(byref.variables().at("result")),3.14159265358979323846,"ByRef receives a temporary for mathematical constants");
    for(int i=-12;i<=12;++i){
        auto text=std::to_string(i);close(value("Degrees(Radians("+text+"))"),i,"angle conversion roundtrip");
        auto wrapped=value("Wrap("+text+", -2, 3)");require(wrapped>=-2&&wrapped<3,"Wrap half-open invariant");close(value("Wrap("+text+".0 + 50.0, -2, 3)"),wrapped,"Wrap periodic invariant");
        close(value("Lerp(0, 100, Map("+text+", -12, 12, 0, 1))"),(i+12)*100.0/24,"Map and Lerp composition");
    }
    std::cout<<"PASS: "<<checks<<" mathematics checks (constants, trig/quadrants, domains, rounding, Map optionals/reversed ranges, angular wrapping, numerical limits, purity and diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
