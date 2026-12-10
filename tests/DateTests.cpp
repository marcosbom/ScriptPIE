#include "Core/Date.h"
#include "Core/StringEncoding.h"
#include "Core/ValueOps.h"
#include "Core/BinaryStorage.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#ifdef SCRIPTPIE_DATE_WINDOWS
#include "Platform.Windows/WindowsNative.h"
#include <windows.h>
#include <oleauto.h>
#endif
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected Date error");}
bool resolver(const std::string& name,PropertyInfo&){return name=="input.text"||name=="input.order";}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
DateValue date(const Runtime& r,const char* name){return std::get<DateValue>(r.variables().at(name));}
int64_t integer(const Runtime& r,const char* name){return std::get<int64_t>(r.variables().at(name));}
struct Case {int y,m,d,h,n,s,ms;int64_t day;double ole;};
const Case cases[]={
#include "fixtures/DateCases.inc"
};
DateValue parse(const std::string& s,int64_t order,StringCode code){return std::get<DateValue>(detail::dateFunction("datetime",{encodeString(s,code),order},{}));}
}
int main(){try{
 static_assert(sizeof(DateValue)==8,"Date is a special 64-bit Double");
 for(const auto& c:cases){auto value=makeDate(c.y,c.m,c.d,c.h,c.n,c.s,c.ms);auto parts=dateParts(value);require(std::abs(value.serial-c.ole)<1e-9,"Gregorian/OLE conversion agrees with independent Python datetime");require(parts.year==c.y&&parts.month==c.m&&parts.day==c.d&&parts.hour==c.h&&parts.minute==c.n&&parts.second==c.s&&parts.millisecond==c.ms,"all civil/time components round trip including milliseconds across full range");require(std::abs(dateLinear(value)-(double(c.day)+double(((c.h*60+c.n)*60+c.s)*1000+c.ms)/86400000))<1e-9,"chronological day coordinate, including dates before epoch");}
 for(int y=100;y<=9999;++y){bool leap=y%4==0&&(y%100!=0||y%400==0);if(leap){auto v=makeDate(y,2,29);require(dateParts(v).day==29,"Gregorian leap year");}else error([&]{makeDate(y,2,29);},5);}
 for(const auto& c:std::vector<DateParts>{{9999,2,31},{2012,4,31},{1900,2,29},{2100,2,29},{99,1,1},{10000,1,1},{2012,0,1},{2012,13,1},{2012,1,0},{2012,1,32},{2012,1,1,24},{2012,1,1,-1},{2012,1,1,0,60},{2012,1,1,0,0,60},{2012,1,1,0,0,0,1000}})error([&]{makeDate(c.year,c.month,c.day,c.hour,c.minute,c.second,c.millisecond);},5);
 require(makeDate(1899,12,30).serial==0&&makeDate(1899,12,29,12).serial==-1.5&&makeDate(1899,12,30,12).serial==.5,"OLE epoch and absolute negative fractions");
 require(dateDisplay(dateFromSerial(-.5))=="1899-12-30 12:00:00"&&truth(detail::binary("=",DateValue{-.5},DateValue{.5},{})),"two OLE encodings of epoch time compare chronologically");
 require(dateDisplay(dateFromSerial(std::nextafter(2958466.0,0.0))).substr(0,10)=="9999-12-31","upper representable OLE instant never formats year 10000");
 for(double n:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-657435.0,2958466.0})error([&]{dateFromSerial(n);},5);
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    auto a=parse("12/11/2012 15:15:15",0,code),b=parse("11/12/2012 15:15:15",1,code),c=parse("2012/11/12 15:15:15",2,code);require(a.serial==b.serial&&a.serial==c.serial&&dateDisplay(a)=="2012-11-12 15:15:15","three explicit date orders resolve ambiguity without locale guessing");
    require(dateDisplay(parse("12/12/2012",0,code))=="2012-12-12 00:00:00"&&dateDisplay(parse(" 2012-12-12T15:15:15.123 \t",2,code))=="2012-12-12 15:15:15.123"&&dateDisplay(parse("12.12.2012 15:15",0,code))=="2012-12-12 15:15:00","date-only, consistent separators, whitespace, ISO T and milliseconds");
    for(const auto& text:{"31/02/9999","29/02/1900","12/12/12","2012/12/12","12/12-2012","12 /12/2012","","12/12/2012 lixo","12/12/2012 24:00:00","12/12/2012 15:60:00","12/12/2012 15:15:60","12/12/2012 15:15:15.1234","12/12/2012 15:15:15Z","12/12/2012 15:15:15+01:00","+12/12/2012"})error([&]{parse(text,0,code);},5);
    error([&]{parse(std::string("12/12/2012\0garbage",18),0,code);},5);error([&]{parse("12/12/2012",3,code);},5);
    std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto runtime=script(option+"Dim D As Date=DateTime(\"12/12/2012 15:15:15\",vbDayFirst)\nDim Y As Long=Year(D)\nDim M As Long=Month(D)\nDim Dia As Long=Day(D)\nDim H As Long=Hour(D)\nDim N As Long=Minute(D)\nDim S As Long=Second(D)\nDim Composto As Date=DateSerial(2012,12,12)+TimeSerial(15,15,15)\nDim Igual As Boolean=D=Composto\nDim Amanha As Date=D+1\nDim Diferenca As Double=Amanha-D\nDim Raw As Double=(Double)D\nDim Volta As Date=(Date)Raw\nDim Texto As String=(String)D\nOn Error Resume Next\nD=DateTime(\"31/02/9999\",vbDayFirst)\nDim Codigo As Long=Err.Number\n");runtime.cycle({});require(integer(runtime,"y")==2012&&integer(runtime,"m")==12&&integer(runtime,"dia")==12&&integer(runtime,"h")==15&&integer(runtime,"n")==15&&integer(runtime,"s")==15&&truth(runtime.variables().at("igual"))&&number(runtime.variables().at("diferenca"))==1&&integer(runtime,"codigo")==5&&date(runtime,"d").serial==date(runtime,"volta").serial&&display(runtime.variables().at("texto"))=="2012-12-12 15:15:15","BASIC Date construction/components/chronological arithmetic/casts and failed assignment recovery");
    auto negative=script(option+"Dim D As Date=DateSerial(1899,12,29)+TimeSerial(12,0,0)\nD=D+0.5\nDim Texto As String=(String)D\nDim Span As Double=DateSerial(1899,12,30)-DateSerial(1899,12,29)\n");negative.cycle({});require(display(negative.variables().at("texto"))=="1899-12-30 00:00:00"&&number(negative.variables().at("span"))==1,"negative OLE arithmetic crosses epoch in chronological direction");
    auto references=script(option+"Dim D As Date=DateSerial(2012,12,12)\nCopy(D)\nDim Unchanged As Long=Day(D)\nChange(D)\nDim Changed As Long=Day(D)\nDim A As Date=Persistent()\nDim B As Date=Persistent()\n","Sub Copy(ByVal D As Date)\nD=D+1\nEnd Sub\nSub Change(ByRef D As Date)\nD=D+1\nEnd Sub\nFunction Persistent() As Date\nStatic D As Date=(Date)0\nD=D+1\nReturn D\nEnd Function\n");references.cycle({});require(integer(references,"unchanged")==12&&integer(references,"changed")==13&&date(references,"a").serial==1&&date(references,"b").serial==2,"Date references/copies, Static, locals and return values");
    auto constants=script(option+"Const Inicio=(Date)0\nDim D As Date=F()\n","Function F(Optional ByVal D As Date=(Date)1) As Date\nReturn D\nEnd Function\n");constants.cycle({});require(std::holds_alternative<DateValue>(constants.variables().at("inicio"))&&date(constants,"d").serial==1,"Date Const inference and Optional defaults");
    auto storage=script(option+"Type Stamp\nTag As Byte\nD As Date\nEnd Type\nDim P As Stamp\nDim Back As Stamp\nDim Buffer(8) As Byte\nP.Tag=42\nP.D=DateTime(\"2012-12-12 15:15:15\",vbYearFirst)\nWriteBytes(P,Buffer())\nReadBytes(Buffer(),Back)\nDim Igual As Boolean=P.D=Back.D\nDim Size As Long=SizeOf(Stamp)\nDim Offset As Long=OffsetOf(Stamp,\"D\")\nDim Datas(-1 To 1) As Date\nDatas(-1)=P.D\nDim Saved As Date=Datas(-1)\nChange(Datas(-1))\nDim Shift As Double=Datas(-1)-Saved\n","Sub Change(ByRef D As Date)\nD=D+1\nEnd Sub\n");storage.cycle({});require(integer(storage,"size")==9&&integer(storage,"offset")==1&&truth(storage.variables().at("igual"))&&number(storage.variables().at("shift"))==1&&storage.inspectedVariables().count("p.d"),"Date is eight packed bytes in Type/arrays and ByRef array elements");storage.withNativeBuffer("datas",[&](void* data,size_t n,size_t stride,const std::string& type){require(n==3&&stride==8&&type=="date","Date arrays are physical contiguous doubles");double raw;std::memcpy(&raw,data,8);require(raw==date(storage,"saved").serial+1,"native Date storage is OLE double");});
    auto endian=compile("Dim D As Date=(Date)-1.5\nDim B(7) As Byte\nWriteBytes(D,B(),True)\nDim Copy As Date\nReadBytes(B(),Copy,True)\n",resolver);Runtime er(std::move(endian));er.cycle({});require(date(er,"copy").serial==-1.5&&std::get<int64_t>(er.arraySnapshots().at("b").elements[0])==0xBF,"Date endian serialization preserves the OLE double bits");
    size_t calls=0;auto program=compile(option+"Dim A As Date\nDim B As Date\nA=Now()\nB=Now()\n",resolver);program.dateServices.now=[&](Location){++calls;return makeDate(2012,12,12,15,15,int(calls));};Runtime clock(std::move(program));clock.cycle({});require(calls==2&&dateParts(date(clock,"a")).second==1&&dateParts(date(clock,"b")).second==2,"Now uses injectable local wall clock at each call");
    auto typed=script(option+"Dim D As Date=DateTime(input.text,input.order)\n");error([&]{typed.cycle({{"input.text",StringValue("12/12/2012")},{"input.order",1.0}});},13);
    for(const auto& source:{"DateTime(1,vbDayFirst)","DateTime(\"12/12/2012\",True)","DateSerial(2012.0,12,12)","Year(0)","Dim D As Date\nDim X As Double=D*2","Dim D As Date\nDim X As Boolean=D=0","Dim D As Date=(Date)\"12/12/2012\""})error([&]{compile(option+source,resolver);},13);
    for(const auto& source:{"DateTime(\"12/12/2012\")","DateTime(\"12/12/2012\",)","DateSerial(2012,12)","Now(1)"})error([&]{compile(option+source,resolver);},5);
    error([&]{script(option+"Dim D As Date=1.0\n");},13);
    size_t pulses=0;error([&]{detail::dateFunction("datetime",{encodeString(std::string(8192,' ')+"12/12/2012",code),int64_t(0)},{},[&]{if(++pulses==3)throw Error({},"stop",ErrorCode::Cancelled);});},1002);
 }
#ifdef SCRIPTPIE_DATE_WINDOWS
 for(size_t i=0;i<1800;i+=7){const auto& c=cases[i];SYSTEMTIME in{};in.wYear=WORD(c.y);in.wMonth=WORD(c.m);in.wDay=WORD(c.d);in.wHour=WORD(c.h);in.wMinute=WORD(c.n);in.wSecond=WORD(c.s);double ole=0;require(SystemTimeToVariantTime(&in,&ole)!=0&&std::abs(ole-makeDate(c.y,c.m,c.d,c.h,c.n,c.s).serial)<1e-9,"independent Windows OLE Automation oracle for native ABI");}
 auto native=compile("Dim D As Date=DateTime(\"12/12/2012 15:15:15\",vbDayFirst)\nDim Echo As Date=EchoDate(D)\nDim LastError As Long=Err.LastDllError\nAdvance(D,D)\nDim Delta As Double=D-Echo\n",std::string("Declare Function EchoDate Lib \"")+SCRIPTPIE_DATE_PROBE+"\" Alias \"ProbeDateEcho\" (ByVal D As Date) As Date\nDeclare Sub Advance Lib \""+SCRIPTPIE_DATE_PROBE+"\" Alias \"ProbeDateAdvance\" (ByRef A As Date,ByRef B As Date)\n",resolver);native.nativeServices=windowsNativeServices();Runtime nr(std::move(native));nr.cycle({});require(number(nr.variables().at("delta"))==1.25&&integer(nr,"lasterror")==1234,"Date DLL double ByVal/return/ByRef aliases and LastDllError capture");
#endif
 std::cout<<"PASS: "<<checks<<" Date checks (Python/Windows OLE oracles, strict Gregorian parsing/orders, negative serials, milliseconds, arithmetic, scope, packed/arrays, DLL and Stop)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
