#include "Core/NumericText.h"
#include "Core/ValueOps.h"
#include "Core/StringEncoding.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <locale>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected numeric-text error");}
bool resolver(const std::string& name,PropertyInfo&){return name=="input.text";}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
struct CastCase {const char* text;const char* type;const char* expected;int code;};
const CastCase casts[]={
#include "fixtures/NumericCastCases.inc"
};
struct ValCase {const char* text;double expected;};
const ValCase money[]={
#include "fixtures/ValMoneyCases.inc"
};
struct Comma:std::numpunct<char>{char do_decimal_point()const override{return ',';}};
}
int main(){try{
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    auto text=[&](const std::string& s){return encodeString(s,code);};
    auto cast=[&](const std::string& s,const std::string& type){return detail::castNumericText(text(s),type);};
    auto val=[&](const std::string& s){return detail::valText(text(s));};
    for(const auto& test:casts){if(test.code)error([&]{cast(test.text,test.type);},test.code);else require(std::get<int64_t>(cast(test.text,test.type))==std::stoll(test.expected),"Decimal independent oracle: exact integer truncation and target bounds");}
    for(const auto& test:money)require(val(test.text)==test.expected,"monetary first-number extraction agrees with independent cents oracle");
    for(const auto& test:std::vector<std::pair<std::string,int64_t>>{{"9007199254740993",9007199254740993LL},{"9223372036854775807",INT64_MAX},{"-9223372036854775808",INT64_MIN},{"9223372036854775807.999",INT64_MAX},{"-9223372036854775808.999",INT64_MIN},{"+9.007199254740993e15",9007199254740993LL},{"1e-999999999999999",0},{"-0.9",0},{"0000000000000000000000000001.99e2",199}})require(std::get<int64_t>(cast(test.first,"long"))==test.second,"exact Long boundaries/exponents/fractions, no Double intermediate");
    for(const auto& s:{"9223372036854775808","-9223372036854775809","9.223372036854775808e18","1e999999999999999"})error([&]{cast(s,"long");},6);
    require(std::get<int64_t>(cast("-0.9","byte"))==0&&std::get<int64_t>(cast("255.999","byte"))==255,"truncate before destination range check");
    for(const auto& test:std::vector<std::pair<std::string,double>>{{"-123.45",-123.45},{" +.5 ",.5},{"5.",5},{"1.25E+2",125},{" \t-1.25e-2\r\n",-.0125},{"1e-999999999999999",0},{"0e999999999999999",0},{"1.7976931348623157e308",std::numeric_limits<double>::max()},{"4.9406564584124654e-324",std::numeric_limits<double>::denorm_min()}})require(number(cast(test.first,"double"))==test.second,"strict decimal/signed/exponent real conversion and IEEE limits");
    require(std::signbit(number(cast("-0e999999999999","double")))&&std::signbit(number(cast("-1e-99999","double"))),"negative zero preserved");
    require(number(cast("0.1","float"))==double(float(.1))&&number(cast("1.401298464324817e-45","float"))==double(std::numeric_limits<float>::denorm_min()),"Float parsed to target precision including subnormal");
    for(const auto& type:{"float","double"})error([&]{cast("1e999999999",type);},6);
    error([&]{cast("3.402824e38","float");},6);
    for(const auto& s:{""," ","+","-",".","1e","1e+","1 2","R$ 5,66","5,66","12kg","0xFF","0b10","NaN","Infinity","--1","1.2.3","1_000"})error([&]{cast(s,"double");},13);
    error([&]{cast(std::string("12\0junk",7),"long");},13);
    for(const auto& test:std::vector<std::pair<std::string,double>>{{"R$ 5,66",5.66},{"R$ 1.234,56",1234.56},{"$ 1,234.56",1234.56},{"R$ -1.234,56e2",-123456},{"abc +.75tail",.75},{"abc -,75tail",-.75},{"abc - 5,66",5.66},{"v2 build 99",2},{"12 e 34",12},{"1e+ next 2",1},{"R$ 5,66 e 10",5.66},{"1,234",1.234},{"1.234",1.234},{"1.234.567",1234567},{"1,234,567",1234567},{"1,2,3",1.2},{"1,2.3",1.2},{"12.34,56",12.34},{"1.234,56, outra 99",1234.56},{"1,234.56. outro 99",1234.56},{"1.234.567,89. mais 99",1234567.89},{"nada",0},{"",0},{"--+",0},{". , + -",0},{"abc 0 xyz 99",0},{"-0,0",-0.0}})require(val(test.first)==test.second,"Val first signed decimal/scientific token, grouping validation, stopping and no-number zero");
    require(val(std::string("x\0R$ 5,66",10))==5.66&&val(std::string("12\0 34",6))==12,"Val uses counted payload through NUL but never joins separated numbers");
    error([&]{val("first 1e9999 then 5");},6);
    auto original=text("R$ 5,66");auto bytes=original.str();require(detail::valText(original)==5.66&&original.str()==bytes,"Val never mutates its String input");
    size_t pulses=0;error([&]{detail::valText(text(std::string(8192,'x')+"1"),{},[&]{if(++pulses==3)throw Error({},"stop",ErrorCode::Cancelled);});},1002);require(pulses==3,"Val scan cooperates with Stop");
    pulses=0;error([&]{detail::castNumericText(text(std::string(8192,'0')+"1"),"long",{},[&]{if(++pulses==3)throw Error({},"budget",ErrorCode::Budget);});},1001);
    std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto basic=script(option+"Dim Texto As String=\"R$ 5,66\"\nDim Extraido As Double=Val(Texto)\nDim Puro As Double=(Double)\"-123.45\"\nDim Preciso As Long=(Long)\"9007199254740993\"\nDim Fracao As Long=(Long)\"-123.99\"\nDim RealDivision As Double=Val(\"5\")/2\nDim Antes As String=Texto\nOn Error Resume Next\nPuro=(Double)Texto\nDim Codigo As Long=Err.Number\n");basic.cycle({});require(number(basic.variables().at("extraido"))==5.66&&number(basic.variables().at("puro"))==-123.45&&std::get<int64_t>(basic.variables().at("preciso"))==9007199254740993LL&&std::get<int64_t>(basic.variables().at("fracao"))==-123&&number(basic.variables().at("realdivision"))==2.5&&std::get<int64_t>(basic.variables().at("codigo"))==13&&display(basic.variables().at("antes"))=="R$ 5,66","BASIC strict casts/Val types/precision and recoverable failure without assignment");
    auto constants=script(option+"Const Limite As Long=(Long)\"9223372036854775807\"\nDim N As Long=F()\n","Function F(Optional ByVal N As Long=(Long)\"9007199254740993\") As Long\nReturn N\nEnd Function\n");constants.cycle({});require(std::get<int64_t>(constants.variables().at("limite"))==INT64_MAX&&std::get<int64_t>(constants.variables().at("n"))==9007199254740993LL,"text casts support Const and Optional with exact values");
    error([&]{compile(option+"Const N As Long=(Long)\"garbage\"",resolver);},13);error([&]{compile(option+"Const N As Byte=(Byte)\"256\"",resolver);},6);
    auto once=script(option+"Dim Calls As Long\nDim A As Double=(Double)NextText()\nDim B As Double=Val(NextText())\n","Function NextText() As String\nCalls++\nReturn \"12.5\"\nEnd Function\n");once.cycle({});require(std::get<int64_t>(once.variables().at("calls"))==2,"cast and Val each evaluate operand once");
    auto temporary=script(option+"Dim Texto As String=\"12\"\nChange((Long)Texto)\n","Sub Change(ByRef N As Long)\nN=99\nEnd Sub\n");temporary.cycle({});require(display(temporary.variables().at("texto"))=="12","cast argument is a numeric temporary, never aliases String");
    auto dynamic=script(option+"Dim N As Double=Val(input.text)\n");error([&]{dynamic.cycle({{"input.text",int64_t(42)}});},13);
    auto dynamicCast=script(option+"Dim N As Double=(Double)input.text\n");dynamicCast.cycle({{"input.text",StringValue("1.25")}});require(number(dynamicCast.variables().at("n"))==1.25,"dynamic input cast accepts String at runtime");
    for(const auto& source:{"Dim N As Double=Val(12)","Dim N As Double=Val(True)","Dim B As Boolean=(Boolean)\"True\""})error([&]{compile(option+source,resolver);},13);
    for(const auto& source:{"Val()","Val(,)","Val(\"a\",\"b\")","Const N=Val(\"12\")"})error([&]{compile(option+source,resolver);},5);
    error([&]{script(option+"Dim N As Long=\"12\"\n");},13);
 }
 auto wide=StringValue::bytes(std::string("\x00\xD8\x31\x00\x2C\x00\x35\x00",8),StringCode::Unicode);require(detail::valText(wide)==1.5,"isolated UTF-16 surrogate is ordinary skipped prefix, no encoding conversion required");error([&]{detail::castNumericText(wide,"double");},13);
 auto previous=std::locale();std::locale::global(std::locale(previous,new Comma));require(number(detail::castNumericText(encodeString("1.25",StringCode::Unicode),"double"))==1.25&&detail::valText(encodeString("R$ 1.234,56",StringCode::Unicode))==1234.56,"numeric parsing independent of global locale");std::locale::global(previous);
 std::cout<<"PASS: "<<checks<<" numeric-text checks (Decimal/cents oracles, strict casts, exact integers, first-number Val, grouping, ANSI/UTF-16/NUL, IEEE limits, errors and Stop)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
