#include "Core/Format.h"
#include "Core/TypeInfo.h"
#include "Core/Date.h"
#include "Core/StringEncoding.h"
#include <cmath>
#include <iostream>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& f,int code){bool caught=false;try{f();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected Format/Any error");}
bool resolver(const std::string& n,PropertyInfo&){return n=="input.value";}
Runtime script(const std::string& s,const std::string& f={}){return Runtime(compile(s,f,resolver));}
struct Case {double value;const char* output;};const Case cases[]={
#include "fixtures/FormatCases.inc"
};
}
int main(){try{
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    auto fmt=[&](Value v,const std::string& mask,const std::string& type="double"){return display(detail::formatValue(v,type,encodeString(mask,code),code));};
    for(const auto& c:cases)require(fmt(c.value,"#.###,00")==c.output,"independent Decimal rounding/grouping oracle");
    for(const auto& c:std::vector<std::pair<std::string,std::string>>{{"#.###,00","1.234,50"},{"#,###.00","1,234.50"},{"0.00","1234.50"},{"000000.0#","001234.5"},{"0.##","1234.5"},{"'R$ ' #.###,00","R$  1.234,50"},{"#.###,","1.235"},{"#.###","1.235"}})require(fmt(1234.5,c.first)==c.second,"numeric mandatory/optional digits, padding, literals and grouped integer rounding");
    require(fmt(0.0,"#.###,00")=="0,00"&&fmt(-.001,"0.00")=="0.00"&&fmt(2.675,"0.00")=="2.68"&&fmt(-1.005,"0.00")=="-1.01","decimal half-away rounding and zero sign");
    require(fmt(.1265,"0.00%")=="12.65%"&&fmt(-12.5,"0.00;(0.00);'zero'")=="(12.50)"&&fmt(0.0,"0.00;(0.00);'zero'")=="zero","percent and positive/negative/zero sections");
    require(fmt(int64_t(INT64_MAX),"#.###,00","long")=="9.223.372.036.854.775.807,00"&&fmt(int64_t(INT64_MIN),"#,###.00","long")=="-9,223,372,036,854,775,808.00","Format Long never rounds through Double");
    require(fmt(double(float(.1)),"0.##########","float")=="0.1","Float shortest decimal uses the concrete 32-bit type");
    auto d=makeDate(2012,12,31,15,5,9,123);require(fmt(d,"dd/mm/yyyy hh:nn")=="31/12/2012 15:05"&&fmt(d,"yyyy-mm-dd'T'hh:nn:ss.fff")=="2012-12-31T15:05:09.123"&&fmt(d,"d/m/yy h:n:s")=="31/12/12 15:5:9","date calendar/time masks, explicit minutes and milliseconds");
    require(fmt(makeDate(1899,12,29,12),"yyyy/mm/dd hh:nn")=="1899/12/29 12:00"&&fmt(d,"'Data: 'dd/mm/yyyy")=="Data: 31/12/2012","negative OLE date and quoted literal");
    for(const auto& mask:{"ddd/mm/yyyy","dd/mmm/yyyy","yyyyy","dd/mm/yyyy;hh:nn","#"})error([&]{fmt(d,mask);},5);
    for(const auto& mask:{"0.00.00","0,00,00","0.0#x0","0.00% %","0.0000000000000000000000000000000","0.00;'unclosed"})error([&]{fmt(1.25,mask);},5);
    error([&]{fmt(true,"0");},13);error([&]{fmt(encodeString("12",code),"0");},13);
    size_t pulses=0;error([&]{detail::formatValue(d,"date",encodeString(std::string(4096,'d'),code),code,{},[&]{if(++pulses==3)throw Error({},"stop",ErrorCode::Cancelled);});},1002);
    std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto r=script(option+"Dim B As Byte=12\nDim S As Short=12\nDim I As Integer=12\nDim L As Long=12\nDim F As Float=.1\nDim D As Double=.1\nDim T As Date=DateSerial(2012,12,31)+TimeSerial(15,5,0)\nDim A As String=Render(T)\nDim N As String=Render((Long)1234)\nDim Texto As String=Render(\"abc\")\nDim Codes As Long=Kind(B)*10000+Kind(S)*100+Kind(I)\nDim LongCode As Long=Kind(L)\nDim FloatCode As Long=Kind(F)\nDim DoubleCode As Long=Kind(D)\nDim CastCode As Long=Kind((Byte)1)\nDim ReturnCode As Long=Kind(MakeFloat())\nDim Forwarded As Long=Forward(F)\nDim Nome As String=TypeName(T)\n", "Function Kind(ByVal X As Any) As Long\nReturn VarType(X)\nEnd Function\nFunction Forward(ByVal X As Any) As Long\nReturn Kind(X)\nEnd Function\nFunction MakeFloat() As Float\nReturn .1\nEnd Function\nFunction Render(ByVal X As Any) As String\nSelect Case VarType(X)\nCase vbDate\nReturn Format(X,\"dd/mm/yyyy hh:nn\")\nCase vbByte,vbShort,vbInteger,vbLong,vbFloat,vbDouble\nReturn Format(X,\"#.###,00\")\nCase vbString\nReturn \"Texto: \" & (String)X\nEnd Select\nReturn TypeName(X)\nEnd Function\n");r.cycle({});require(display(r.variables().at("a"))=="31/12/2012 15:05"&&display(r.variables().at("n"))=="1.234,00"&&display(r.variables().at("texto"))=="Texto: abc","external BASIC Any dispatch and Format inside Select Case");require(number(r.variables().at("codes"))==171602&&number(r.variables().at("longcode"))==3&&number(r.variables().at("floatcode"))==4&&number(r.variables().at("doublecode"))==5&&number(r.variables().at("castcode"))==17&&number(r.variables().at("returncode"))==4&&number(r.variables().at("forwarded"))==4&&display(r.variables().at("nome"))=="Date","Any/VarType preserve scalar widths, casts, declared returns and forwarding");
    auto once=script(option+"Dim Calls As Long\nDim A(1) As Byte\nDim K As Long=VarType(A(Index()))\nDim J As Long=Kind(A(Index()))\n", "Function Index() As Long\nCalls++\nReturn 0\nEnd Function\nFunction Kind(ByVal X As Any) As Long\nReturn VarType(X)\nEnd Function\n");once.cycle({});require(number(once.variables().at("calls"))==2&&number(once.variables().at("k"))==17&&number(once.variables().at("j"))==17,"typed inspection evaluates each indexed argument once");
    auto aliases=script(option+"Dim I As Integer=7\nCopy(I)\nDim Before As Integer=I\nChange(I)\nDim After As Integer=I\n", "Sub Copy(ByVal X As Any)\nTyped(X)\nEnd Sub\nSub Change(ByRef X As Any)\nTyped(X)\nEnd Sub\nSub Typed(ByRef X As Integer)\nX++\nEnd Sub\n");aliases.cycle({});require(number(aliases.variables().at("before"))==7&&number(aliases.variables().at("after"))==8,"Any ByVal copy, ByRef alias and runtime concrete ByRef binding");
    auto wrong=script(option+"Dim D As Double=1\nChange(D)\n", "Sub Change(ByRef X As Any)\nTyped(X)\nEnd Sub\nSub Typed(ByRef X As Integer)\nX++\nEnd Sub\n");error([&]{wrong.cycle({});},13);
    auto record=script(option+"Type Point\nX As Integer\nEnd Type\nDim P As Point\nDim R As Long=Kind(P)\nDim Obj As New Split\nDim O As Long=Kind(Obj)\nDim B As Long=Kind(True)\n", "Function Kind(ByVal X As Any) As Long\nReturn VarType(X)\nEnd Function\n");record.cycle({});require(number(record.variables().at("r"))==36&&number(record.variables().at("o"))==9&&number(record.variables().at("b"))==11,"records/objects/Boolean introspection");
    auto recovery=script(option+"Dim Out As String=\"saved\"\nDim Mask As String=\"ddd\"\nOn Error Resume Next\nOut=Format(DateSerial(2012,12,12),Mask)\nDim Code As Long=Err.Number\n");recovery.cycle({});require(display(recovery.variables().at("out"))=="saved"&&number(recovery.variables().at("code"))==5,"invalid mask preserves target and follows On Error");
    for(const auto& s:{"Format(True,\"0\")","Format(1,2)","Dim A(1) As Long\nVarType(A())"})error([&]{compile(option+s,resolver);},13);
    for(const auto& s:{"Format(1)","VarType()","TypeName(1,2)","Dim V As Any"})error([&]{compile(option+s,resolver);},5);
    error([&]{compile("","Sub F(Optional ByVal X As Any=1)\nEnd Sub",resolver);},13);
    error([&]{compile("","Declare Sub F Lib \"x\" (ByVal X As Any)",resolver);},5);
 }
 std::cout<<"PASS: "<<checks<<" Format/Any checks (Decimal oracle, numeric/date masks, precision, concrete types, external dispatch, references and errors)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
