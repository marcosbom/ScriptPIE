#include "Core/Script.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="keyboard.a"||name=="keyboard.b"){info.type=PropertyInfo::Boolean;info.writable=true;return true;}if(name=="input.value")return true;return false;}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
Value value(const std::string& expression,const std::string& type="Long"){auto runtime=script("Dim result As "+type+" = "+expression+"\n");runtime.cycle({});return runtime.variables().at("result");}
int64_t integer(const std::string& expression){return std::get<int64_t>(value(expression));}
void error(const std::function<void()>& action,int code,int document=0,int line=1){try{action();throw std::runtime_error("expected operator error");}catch(const Error& e){if(int(e.code)!=code||e.where.document!=document||e.where.line!=line)std::cerr<<"Expected "<<code<<" at "<<document<<":"<<line<<" got "<<int(e.code)<<" at "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";require(int(e.code)==code,"error code");require(e.where.document==document&&e.where.line==line,"error location");}}
}
int main(){try{
    require(std::get<int64_t>(value("2147483647","Integer"))==INT32_MAX,"Integer is signed 32 bits");
    error([]{value("2147483648","Integer");},6);
    require(std::get<int64_t>(value("9223372036854775807","Long"))==INT64_MAX,"Long remains signed 64 bits");
    require(std::get<int64_t>(value("32767","Short"))==INT16_MAX,"Short is signed 16 bits");
    error([]{script("Dim n As Integer = 3\nChange(n)\n","Sub Change(value As Long)\nEnd Sub\n");},5,0,2);
    require(integer("6 And 3")==2&&integer("6 Or 3")==7&&integer("6 Xor 3")==5,"integer bitwise operations");
    require(integer("Not 0")==-1&&integer("Not -1")==0&&integer("Not (1 << 63)")==INT64_MAX,"64-bit complement including minimum value");
    require(integer("-9223372036854775808")==INT64_MIN,"minimum signed integer literal accepted directly");
    error([]{integer("9223372036854775808");},6);
    error([]{integer("-(-9223372036854775808)");},6);
    require(integer("Not 9223372036854775807")==INT64_MIN,"complement of maximum integer");
    for(const auto& operation:std::vector<std::pair<std::string,int64_t>>{{"Not a",127},{"a And b",128},{"a Or b",255},{"a Xor b",127},{"(Not a) >> 1",63}}){
        auto runtime=script("Dim a As Byte = 128\nDim b As Byte = 255\nDim result As Long = "+operation.first+"\n");runtime.cycle({});require(std::get<int64_t>(runtime.variables().at("result"))==operation.second,"Byte bitwise operations retain eight-bit width");
    }
    require(integer("Not (Byte)0")==255&&integer("Not (Byte)255")==0,"Byte casts retain complement width");
    require(integer("((Byte)128 Or (Byte)1) << 1")==2,"Byte Or result retains eight-bit shift width");
    require(integer("((Byte)128 Or 1) << 1")==258,"Byte with Long promotes bitwise result to 64 bits");
    require(integer("((Byte)128 + (Byte)128) << 1")==512,"Byte arithmetic promotes to signed 64 bits");
    for(bool a:{false,true})for(bool b:{false,true}){
        std::string left=a?"True":"False",right=b?"True":"False";
        require(std::get<bool>(value(left+" And "+right,"Boolean"))==(a&&b),"Boolean And truth table");
        require(std::get<bool>(value(left+" Or "+right,"Boolean"))==(a||b),"Boolean Or truth table");
        require(std::get<bool>(value(left+" Xor "+right,"Boolean"))==(a!=b),"Boolean Xor truth table");
    }
    require(std::get<bool>(value("Not 1 = 0","Boolean")),"Not binds below comparison like VB6");
    require(integer("1 Or 2 And 4 Xor 3")==2,"And then Or then Xor precedence");
    require(integer("20 Mod 6 * 2")==8&&integer("20 / 3 Mod 4")==2,"multiply/divide before Mod");
    require(integer("10 - 5 Mod 3")==8,"Mod before addition/subtraction");
    auto order=script("Dim calls As Long\nDim a As Boolean = False And BoolValue()\nDim b As Boolean = True Or BoolValue()\nDim c As Boolean = True Xor BoolValue()\nDim n As Long = 0 And IntValue()\n","Function BoolValue() As Boolean\ncalls++\nReturn False\nEnd Function\nFunction IntValue() As Long\ncalls++\nReturn 7\nEnd Function\n");order.cycle({});require(std::get<int64_t>(order.variables().at("calls"))==2,"short-circuit only Boolean And/Or; Xor and integer And evaluate both sides");
    require(!std::get<bool>(value("False And (1 / 0 = 0)","Boolean")),"False And skips valid Boolean faulting expression");
    require(std::get<bool>(value("True Or (1 / 0 = 0)","Boolean")),"True Or skips valid Boolean faulting expression");
    error([]{integer("0 And (1 / 0)");},11);
    error([]{value("False Xor (1 / 0 = 0)","Boolean");},11);
    for(int64_t a:std::vector<int64_t>{-17,-9,-1,0,1,9,17,INT64_MIN+1,INT64_MAX})for(int64_t b:std::vector<int64_t>{-9,-2,-1,1,2,9}){
        std::string x=a==INT64_MIN+1?"(-9223372036854775807)":std::to_string(a),y=std::to_string(b);
        auto quotient=integer(x+" / ("+y+")"),remainder=integer(x+" Mod ("+y+")");
        require(quotient==a/b,"integer division truncates toward zero");
        require(quotient*b+remainder==a,"division/remainder identity");
        require(remainder==0||(remainder<0)==(a<0),"remainder sign follows dividend");
        require(uint64_t(remainder<0?-remainder:remainder)<uint64_t(b<0?-b:b),"remainder magnitude below divisor");
    }
    require(number(value("(Double)(9 / 2)","Double"))==4,"explicit cast after integer division preserves integer quotient");
    error([]{script("Dim result As Double = 9 / 2\n");},13);
    require(number(value("(Double)9 / (Double)2","Double"))==4.5,"explicit casts request real division");
    require(number(value("9 / 2.0","Double"))==4.5,"existing numeric promotion with real operand");
    require(integer("(1 << 63) Mod -1")==0,"minimum integer remainder minus one is zero without UB");
    error([]{integer("(1 << 63) / -1");},6);
    error([]{integer("1 / 0");},11);error([]{integer("1 Mod 0");},11);
    for(const std::string expression:{"1.0 Mod 2","1 Mod 2.0","1 And True","True Or 1","False And 1","True Or \"x\"","1 Xor False","Not 1.0","True + 1","\"a\" + \"b\"","1 & 2","\"a\" & 1","True & \"b\"","1 = True","\"1\" = 1"})error([&]{value(expression);},13);
    require(pie::display(value("\"a\" & \"b\"","String"))=="ab","String concatenation exclusively via &");
    require(pie::display(value("\"n=\" & (String)42 & \", ok=\" & (String)True","String"))=="n=42, ok=True","explicit scalar to String casts");
    require(integer("(Long)3.9")==3&&integer("(Integer)-3.9")==-3&&integer("(Byte)255.9")==255,"explicit integer casts truncate toward zero and check target range");
    error([]{integer("(Byte)256");},6);error([]{integer("(Byte)-1");},6);error([]{integer("(Long)1e30");},6);
    require(integer("(Long)\"12\"")==12,"explicit String to Long cast");
    require(std::get<bool>(value("(Boolean)-3","Boolean"))&&!std::get<bool>(value("(Boolean)0","Boolean")),"numeric Boolean cast");
    require(integer("(Long)True")==1&&integer("(Long)False")==0,"Boolean to numeric cast");
    require(std::get<bool>(value("(Boolean)True","Boolean")),"Boolean identity cast");
    require(number(value("(Float)0.1","Double"))==double(float(0.1)),"Float cast rounds to 32-bit precision");
    error([]{value("(Float)1e100","Double");},6);
    require(std::get<bool>(value("9007199254740993 > 9007199254740992.0","Boolean")),"integer/real comparison preserves integer precision");
    require(!std::get<bool>(value("9223372036854775807 = 9223372036854775808.0","Boolean")),"maximum integer does not equal rounded-up real");
    auto defaults=script("Const Mask As Byte = Not (Byte)0\nConst Label As String = \"m=\" & (String)Mask\nDim n As Double = F()\n","Function F(Optional ByVal x As Double = (Double)9 / 2) As Double\nReturn x\nEnd Function\n");defaults.cycle({});require(std::get<int64_t>(defaults.variables().at("mask"))==255&&pie::display(defaults.variables().at("label"))=="m=255"&&number(defaults.variables().at("n"))==4.5,"operators and casts in Const/Optional");
    auto once=script("Dim calls As Long\nDim n As Double = (Double)NextValue() / (Double)NextValue()\n","Function NextValue() As Long\ncalls++\nReturn calls\nEnd Function\n");once.cycle({});require(std::get<int64_t>(once.variables().at("calls"))==2&&number(once.variables().at("n"))==0.5,"casts evaluate operands once and preserve left-to-right order");
    auto copied=script("Dim n As Integer = 4\nChange((Long)n)\n","Sub Change(value As Long)\nvalue = 9\nEnd Sub\n");copied.cycle({});require(std::get<int64_t>(copied.variables().at("n"))==4,"cast argument is a converted temporary");
    auto handled=script("On Error Resume Next\nDim n As Long = Input.Value And 3\nDim code As Long = Err.Number\n");handled.cycle({{"input.value",true}});require(std::get<int64_t>(handled.variables().at("code"))==13,"unknown backend value mismatch is recoverable at runtime");
    error([]{auto runtime=script("Dim b As Boolean = Input.Value = Input.Value\n");runtime.cycle({{"input.value",std::numeric_limits<double>::quiet_NaN()}});},6);
    error([]{auto runtime=script("Dim b As Boolean = Input.Value < 1\n");runtime.cycle({{"input.value",std::numeric_limits<double>::infinity()}});},6);
    auto overflow=script("Dim n As Integer = 2147483647\nKeyboard.B = True\nn++\n");CycleResult output;error([&]{output=overflow.cycle({});},6,0,3);require(output.outputs.empty(),"Integer overflow never returns partial outputs");
    error([]{script("F()\n","Sub F()\nDim n As Long = True And 1\nEnd Sub\n");},13,1,2);
    std::cout<<"PASS: "<<checks<<" typed operator/cast checks (distinct widths, 8/16/32/64 bits, Boolean short-circuit, concat, integer division/Mod, casts, constants, diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
