#include "Core/Script.h"
#include "Common/IntegerLiteral.h"
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
Program compiled(const std::string& source,const std::string& routines={}){return compile(source,routines,[](const auto&,auto&){return false;});}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compiled(source,routines));}
int64_t integer(const Runtime& runtime,const std::string& name="v"){return std::get<int64_t>(runtime.variables().at(lower(name)));}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected numeric literal error");}
std::string binary(uint64_t value){std::string text="0b";for(int i=63;i>=0;--i)text+=((value>>i)&1)?'1':'0';return text;}
}
int main(){try{
    for(const auto& test:std::vector<std::pair<std::string,int64_t>>{{"0x1",1},{"0XfF",255},{"0b1",1},{"0B1010",10},{"0x0001",1},{"0b000000001",1},{"0xFFFF",65535},{"0xFFFFFFFF",INT64_C(4294967295)},{"0x20000000000001",INT64_C(9007199254740993)},{"0x7FFFFFFFFFFFFFFF",INT64_MAX},{"0x8000000000000000",INT64_MIN},{"0xFFFFFFFFFFFFFFFF",-1},{"0x0000000000000000",0},{"0b"+std::string(64,'1'),-1},{"0b1"+std::string(63,'0'),INT64_MIN},{"0b"+std::string(64,'0'),0},{"-0x1",-1},{"+0b1",1},{"010",10}}){auto runtime=script("Dim v As Long="+test.first+"\n");runtime.cycle({});require(integer(runtime)==test.second,"hex/binary Long values and decimal compatibility");}
    std::mt19937_64 random(0xB17A);
    for(int i=0;i<64;++i){uint64_t bits=random();std::ostringstream hex;hex<<"0x"<<std::hex<<bits;auto bin=binary(bits);auto runtime=script("Dim h As Long="+hex.str()+"\nDim b As Long="+bin+"\nDim padded As Long="+literal::normalized(hex.str())+"\n");runtime.cycle({});require(uint64_t(integer(runtime,"h"))==bits&&uint64_t(integer(runtime,"b"))==bits&&integer(runtime,"h")==integer(runtime,"padded"),"exact 64-bit patterns across parser and zero padding");}
    for(const auto& source:{"0x","0X","0b","0B","0xG1","0x12g","0b2","0b102","0x1.0","0b1.0","0xFFu","0xFF_FF","0b1_0","0x1p2","&H1234","1234h"})error([&]{compiled("Dim v As Long="+std::string(source)+"\n");},5);
    for(const auto& source:std::vector<std::string>{"0x10000000000000000","0x00000000000000000","0b1"+std::string(64,'0'),"0b"+std::string(65,'0')})error([&]{compiled("Dim v As Long="+source+"\n");},6);
    {
        std::string source="Dim v As Long=0x12G\n";try{compiled(source);require(false,"invalid hex expected");}catch(const Error& e){require(e.where.line==1&&e.where.column==int(source.find('G'))+1,"invalid digit source column");}
        source="Dim v As Long=0b102\n";try{compiled(source);require(false,"invalid binary expected");}catch(const Error& e){require(e.where.column==int(source.find('2'))+1,"invalid binary digit source column");}
    }
    auto constant=script("Const N=0x03\nDim a(0b1 To N) As Long\na(0x01)=0x20000000000001\nDim v As Long=F()\n", "Function F(Optional ByVal mask As Long=0xFF) As Long\nReturn mask And 0b1111\nEnd Function\n");constant.cycle({});require(integer(constant)==15&&std::get<int64_t>(constant.arraySnapshots().at("a").elements[0])==INT64_C(9007199254740993),"Const, Optional and array bounds preserve based integers");
    auto control=script("Dim v As Long\nSelect Case 0xA\nCase 0b1010:v=1\nCase Else:v=2\nEnd Select\n");control.cycle({});require(integer(control)==1,"based values in control-flow expressions");
    auto bits=script("Dim notLong As Long=Not 0xFF\nDim notByte As Byte=Not (Byte)0xFF\nDim shift As Long=0x01 << 63\nDim right As Long=0xFFFFFFFFFFFFFFFF >> 63\nDim b As Byte=0b10000000\n");bits.cycle({});require(integer(bits,"notLong")==-256&&integer(bits,"notByte")==0&&integer(bits,"shift")==INT64_MIN&&integer(bits,"right")==-1&&integer(bits,"b")==128,"padding groups do not infer integer widths");
    for(const auto& source:{"Dim v As Byte=0x100","Dim v As Short=0xFFFF","Dim v As Integer=0xFFFFFFFF","Dim v As Long=-0x8000000000000000","Dim v As Long=0x7FFFFFFFFFFFFFFF+1"}){auto runtime=script(source);error([&]{runtime.cycle({});},6);}
    error([&]{compiled("Const V=-0x8000000000000000\n");},6);
    auto minimum=script("Dim v As Long=-9223372036854775808\n");minimum.cycle({});require(integer(minimum)==INT64_MIN,"decimal minimum special case preserved");error([&]{compiled("Dim v As Long=9223372036854775808\n");},6);
    for(const auto& zero:{"0x00","0b00000000"}){auto runtime=script("On Error Resume Next\nDim failure As Long=1/0\nOn Error GoTo "+std::string(zero)+"\nfailure=1/0\n");error([&]{runtime.cycle({});},11);}
    auto opaque=script("Dim v As String=\"0x1 0b1\" // 0xGG\n/* 0b2 */\n");opaque.cycle({});require(pie::display(opaque.variables().at("v"))=="0x1 0b1","strings and comments remain opaque");
    for(const auto& test:std::vector<std::pair<std::string,std::string>>{{"0x1","0x01"},{"0Xabc","0x0ABC"},{"0x0001","0x0001"},{"0x00001","0x00000001"},{"0x000000001","0x0000000000000001"},{"0b1","0b00000001"},{"0b000000001","0b0000000000000001"}})require(literal::normalized(test.first)==test.second,"explicit padding groups and leading zeros");
    std::cout<<"PASS: "<<checks<<" integer literal checks (hex/binary, exact signed 64-bit patterns, constants, widths, padding and diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
