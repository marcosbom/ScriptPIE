#include "Core/Script.h"
#include <functional>
#include <iostream>
#include <limits>
using namespace pie;
int checks=0;
void require(bool value,const char* name){++checks;if(!value)throw std::runtime_error(name);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}return false;}
Runtime script(const std::string& main,const std::string& functions={}){return Runtime(compile(main,functions,resolver));}
int64_t expression(const std::string& source){auto r=script("Dim result As Long = "+source+"\n");r.cycle({});return std::get<int64_t>(r.variables().at("result"));}
void error(const std::function<void()>& action,int document,int line){try{action();throw std::runtime_error("expected shift error");}catch(const Error& e){require(e.where.document==document&&e.where.line==line,"shift diagnostic document/line");}}
int main(){try{
    require(expression("RotL((Byte)0x81, 1)")==3,"Byte rotates around bit seven");
    require(expression("RotR((Byte)1, 1)")==128,"Byte rotates bit zero into bit seven");
    require(expression("RotL(0x81, 1)")==258,"bare literal rotates at Long width");
    require(expression("RotR((Short)1, 1)")==-32768,"Short rotated sign bit");
    require(expression("RotR((Integer)1, 1)")==INT32_MIN,"Integer width");
    require(expression("RotR(1, 1)")==INT64_MIN,"Long width");
    require(expression("RotR(RotL((Byte)0x81, 81), 1)")==129,"modulo count, nested result keeps type");
    auto constants=script("Const Origem As Byte = 0x81\nConst Giro As Byte = RotL(Origem, 1)\nDim result As Long = RotR(Giro, 1)\n");
    constants.cycle({});require(std::get<int64_t>(constants.variables().at("result"))==129,"typed constant rotations");
    for(const auto* invalid:{"RotL((Byte)1, -1)","RotL(1.0, 1)","RotR(1, True)","RotL(1)","RotR(, 2)"})error([&]{expression(invalid);},0,1);
    auto pic=script("Dim estado(0 To 0) As Byte\nDim saida As Byte\nsaida = RotL(estado(0), 1) Xor (((estado(0) >> 4) Xor (estado(0) >> 5) Xor (estado(0) >> 3)) And 1)\n");
    pic.cycle({});
    for(unsigned original=0;original<256;++original){
        pic.withNativeBuffer("estado",[&](void* raw,size_t,size_t,const std::string&){*static_cast<uint8_t*>(raw)=uint8_t(original);});
        pic.cycle({});
        for(unsigned inputCarry=0;inputCarry<2;++inputCarry){
            unsigned carry=inputCarry,w=0;
            for(int r=0;r<2;++r){w=((original*2)&255)|carry;carry=original>=128;}
            for(unsigned bit:{4,5,3})if(original&(1u<<bit))w^=1;
            require(std::get<int64_t>(pic.variables().at("saida"))==w,"PIC18 double RLCF and taps for every byte and both carry inputs");
        }
    }
    require(expression("3 << 2")==12,"left shift");
    require(expression("16 >> 2")==4,"right shift positive");
    require(expression("-8 >> 2")==-2,"right shift preserves signed value");
    require(expression("-1 >> 63")==-1,"sign extension across 63 positions");
    require(expression("1 << 40")==1099511627776LL,"literal uses 64 bits");
    require(expression("1 << 63")==INT64_MIN,"left shift reaches Long sign bit");
    require(expression("(1 << 63) << 1")==0,"Long high bits discarded");
    require(expression("(1 << 63) >> 63")==-1,"Long sign bit right shift");
    require(expression("-1 << 1")==-2,"negative left shift defined without signed-shift UB");
    require(expression("9223372036854775807 << 1")==-2,"Long bit truncation rather than arithmetic overflow");
    require(expression("-7 << 0")==-7&&expression("-7 >> 0")==-7,"zero count is identity");
    require(expression("1 << 2 + 1")==8,"addition binds before shift");
    require(expression("1 + 2 << 1")==6,"left addition binds before shift");
    require(expression("16 >> 1 + 1")==4,"right count expression precedence");
    require(expression("8 >> 1 << 1")==8,"shifts associate left-to-right");
    require(expression("3 << 2 And 7")==4,"shift binds before bitwise And");
    for(int count=0;count<63;++count)require(expression("1 << "+std::to_string(count)+" >> "+std::to_string(count))==1,"non-sign-bit shifts round trip");
    auto bytes=script("Dim x As Byte = 1\nx = x << 1\n");for(int i=1;i<=8;++i){bytes.cycle({});require(std::get<int64_t>(bytes.variables().at("x"))==(i==8?0:int64_t(1)<<i),"Byte truncates at eight bits across cycles");}
    auto byteRight=script("Dim x As Byte = 128\nx = x >> 1\n");byteRight.cycle({});require(std::get<int64_t>(byteRight.variables().at("x"))==64,"Byte right shift fills zero");
    auto signed64=script("Dim x As Long = 1\nDim y As Long\nx = x << 63\ny = x >> 63\n");signed64.cycle({});require(std::get<int64_t>(signed64.variables().at("x"))==INT64_MIN&&std::get<int64_t>(signed64.variables().at("y"))==-1,"Long uses 64-bit sign bit and arithmetic shift");
    auto negative64=script("Dim x As Long = -9223372036854775807 - 1\nx = x >> 1\n");negative64.cycle({});require(std::get<int64_t>(negative64.variables().at("x"))==-4611686018427387904LL,"Long negative sign extension");
    auto promotedByte=script("Dim x As Byte = 128\nDim y As Long = -x >> 1\n");promotedByte.cycle({});require(std::get<int64_t>(promotedByte.variables().at("y"))==-64,"unary sign promotes Byte to signed Integer");
    auto grouped=script("Dim x As Long = 1\nDim y As Long = (x) << 63\n");grouped.cycle({});require(std::get<int64_t>(grouped.variables().at("y"))==INT64_MIN,"grouping preserves operand integer width");
    auto fromFunction=script("Dim x As Long = One() << 63\n","Function One() As Long\nReturn 1\nEnd Function\n");fromFunction.cycle({});require(std::get<int64_t>(fromFunction.variables().at("x"))==INT64_MIN,"function return type determines shift width");
    auto parameter=script("Dim x As Long = Shift(1)\n","Function Shift(ByVal value As Long) As Long\nReturn value << 63\nEnd Function\n");parameter.cycle({});require(std::get<int64_t>(parameter.variables().at("x"))==INT64_MIN,"procedure parameter integer width");
    auto defaultValue=script("Dim x As Long = DefaultShift()\n","Function DefaultShift(Optional ByVal value As Long = 1 << 3) As Long\nReturn value\nEnd Function\n");defaultValue.cycle({});require(std::get<int64_t>(defaultValue.variables().at("x"))==8,"shift in constant Optional default");
    auto logical=script("Dim flag As Boolean = True Or (1 << -1 = 0)\n");logical.cycle({});require(truth(logical.variables().at("flag")),"Boolean short circuit still skips invalid shift");
    require(expression("12 And 10")==8,"bitwise And");
    auto concatenate=script("Dim text As String = \"A\" & \"B\"\n");concatenate.cycle({});require(pie::display(concatenate.variables().at("text"))=="AB","string concatenation uses &");
    for(const auto& bad:{"1 << -1","1 >> -1","1 << 64","1 >> 64","1 << 9223372036854775807","1.0 << 1","1 << 1.0","True << 1","1 >> False","\"A\" << 1"})error([&]{expression(bad);},0,1);
    error([]{script("Dim x As Byte = 1\nx = x << 8\n").cycle({});},0,2);
    error([]{script("Dim x As Byte = 128\nx = x >> 8\n").cycle({});},0,2);
    error([]{script("Dim x As Long = 1\nx = x << 64\n").cycle({});},0,2);
    error([]{script("Dim x As Long = 1\nx = x >> 64\n").cycle({});},0,2);
    auto bit31=script("Dim x As Long = 1 << 31\n");bit31.cycle({});require(std::get<int64_t>(bit31.variables().at("x"))==2147483648LL,"bit 31 is not Long sign bit");
    error([]{script("Dim x As Long = Broken(1)\n","Function Broken(ByVal value As Long) As Long\nReturn value << 64\nEnd Function\n").cycle({});},1,2);
    error([]{script("","Function BadDefault(Optional x As Long = 1 << 64) As Long\nReturn x\nEnd Function\n");},1,1);
    error([]{expression("1 & 2");},0,1);
    require(expression("1 And 2")==0,"integer And accepted");
    require(expression("1 Or 2")==3,"integer Or accepted");
    require(expression("Not 1")==-2,"integer Not accepted");
    auto failed=script("Dim x As Long = 1\nKeyboard.B = True\nx = x << 64\n");CycleResult pending;error([&]{pending=failed.cycle({});},0,3);require(pending.outputs.empty()&&std::get<int64_t>(failed.variables().at("x"))==1,"invalid count discards pending outputs without changing target");
    std::cout<<"PASS: "<<checks<<" integer shift/compatibility checks (8/16/32/64 bits, distinct types, sign, precedence, calls, counts, type errors)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
