#include "Core/Script.h"
#include "Core/BasicStrings.h"
#include "Core/StringEncoding.h"
#ifdef SCRIPTPIE_TEST_WINDOWS_NLS
#include "Platform.Windows/WindowsText.h"
#endif
#include <functional>
#include <algorithm>
#include <iostream>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="input.text"||name=="input.value")return true;if(name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}return false;}
Runtime script(const std::string& source,const std::string& routines={}){auto program=compile(source,routines,resolver);
#ifdef SCRIPTPIE_TEST_WINDOWS_NLS
program.textServices=windowsTextServices();
#endif
return Runtime(std::move(program));}
Value value(const std::string& expression,const std::string& type="String",const std::string& code="Unicode"){
    auto runtime=script("Option String Code "+code+"\nDim result As "+type+" = "+expression+"\n");runtime.cycle({});return runtime.variables().at("result");
}
std::string text(const std::string& expression,const std::string& code="Unicode"){return pie::display(value(expression,"String",code));}
int64_t integer(const std::string& expression,const std::string& code="Unicode"){return std::get<int64_t>(value(expression,"Long",code));}
void equal(const std::string& actual,const std::string& expected,const char* message){if(actual!=expected)std::cerr<<"Expected ["<<expected<<"], got ["<<actual<<"]\n";require(actual==expected,message);}
void error(const std::function<void()>& action,int code,int document=0,int line=2){try{action();throw std::runtime_error("expected BASIC error");}catch(const Error& e){if(int(e.code)!=code||e.where.document!=document||e.where.line!=line)std::cerr<<"Expected "<<code<<" at "<<document<<":"<<line<<" got "<<int(e.code)<<" at "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";require(int(e.code)==code,"BASIC error number");require(e.where.document==document&&e.where.line==line,"BASIC diagnostic origin");}}
}
int main(){try{
    for(const std::string code:{"ANSI","Unicode"}){
        for(int n=0;n<=7;++n){equal(text("Left(\"ABCDE\", "+std::to_string(n)+")",code),std::string("ABCDE").substr(0,std::min(n,5)),"Left clamp and zero");equal(text("Right(\"ABCDE\", "+std::to_string(n)+")",code),std::string("ABCDE").substr(5-std::min(n,5)),"Right clamp and zero");}
        equal(text("Mid(\"ABCDE\", 2, 3)",code),"BCD","Mid base one");equal(text("Mid(\"ABCDE\", 3)",code),"CDE","Mid omitted count");equal(text("Mid(\"ABCDE\", 3,)",code),"CDE","Mid empty Optional slot");equal(text("Mid(\"ABCDE\", 6)",code),"","Mid beyond end");equal(text("Mid(\"ABCDE\", 1, 0)",code),"","Mid zero count");equal(text("Left(\"\", 4)",code),"","empty source");
        require(integer("Len(\"ABCDE\")",code)==5&&integer("LenB(\"ABCDE\")",code)==(code=="ANSI"?5:10),"Len and LenB ASCII");
        equal(text("Trim(\"  A B  \" )",code),"A B","Trim removes outer spaces only");equal(text("LTrim(\"  A  \")",code),"A  ","LTrim");equal(text("RTrim(\"  A  \")",code),"  A","RTrim");equal(text("Trim(vbTab & \" x \" & vbTab)",code),"\t x \t","VB Trim does not remove tabs");
        equal(text("LCase(\"AbC\")",code),"abc","LCase");equal(text("UCase(\"aBc\")",code),"ABC","UCase");equal(text("StrReverse(\"ABCDE\")",code),"EDCBA","StrReverse");
        equal(text("Space(3)",code),"   ","Space");equal(text("Space(0)",code),"","Space zero");equal(text("String(5, \"ABC\")",code),"AAAAA","String uses first character");equal(text("String(3, 321)",code),"AAA","String numeric code wraps modulo 256");equal(text("String(3, '*')",code),"***","String numeric character literal");
        equal(text("Chr(65) & Chr(13) & Chr(10)",code),"A\r\n","Chr and controls");require(integer("Asc(\"ABC\")",code)==65,"Asc first character");equal(text("vbCrLf & vbTab & vbNullString",code),"\r\n\t","BASIC text constants");
        require(integer("InStr(\"XXpXXpXXPXXP\",\"P\")",code)==9,"InStr binary default");require(integer("InStr(4,\"XXpXXpXXPXXP\",\"P\",vbTextCompare)",code)==6,"InStr start and text compare");require(integer("InStr(,\"abc\",\"B\",1)",code)==2,"InStr omitted initial slot");require(integer("InStr(5,\"abc\",\"\")",code)==0,"InStr start beyond end before empty needle");require(integer("InStr(2,\"abc\",\"\")",code)==2&&integer("InStr(\"\",\"\")",code)==0,"InStr empty cases");
        require(integer("InStrRev(\"ababa\",\"aba\")",code)==3,"InStrRev last occurrence");require(integer("InStrRev(\"ababa\",\"aba\",4)",code)==1,"InStrRev match must end by start");require(integer("InStrRev(\"abc\",\"\",5)",code)==0,"InStrRev beyond end");require(integer("InStrRev(\"abc\",\"\")",code)==3,"InStrRev empty needle");require(integer("InStrRev(\"aBaB\",\"ab\",,vbTextCompare)",code)==3,"InStrRev optional start");
        require(integer("StrComp(\"a\",\"b\")",code)==-1&&integer("StrComp(\"b\",\"a\")",code)==1,"StrComp normalized ordering");require(integer("StrComp(\"A\",\"a\",vbTextCompare)",code)==0,"StrComp text compare");require(integer("StrComp(\"A\",\"a\",vbUseCompareOption)",code)==-1,"default Option Compare is binary");
        equal(text("Replace(\"abcabc\",\"a\",\"X\")",code),"XbcXbc","Replace all");equal(text("Replace(\"abcabc\",\"a\",\"X\",,1)",code),"Xbcabc","Replace count with omitted start");equal(text("Replace(\"abc\",\"\",\"X\",2)",code),"bc","Replace empty find still returns suffix");equal(text("Replace(\"abc\",\"a\",\"X\",2,0)",code),"bc","Replace count zero returns suffix");equal(text("Replace(\"aAaA\",\"aa\",\"x\",,,vbTextCompare)",code),"xx","Replace text compare and non-overlapping matches");equal(text("Replace(\"aaa\",\"aa\",\"x\")",code),"xa","Replace non-overlapping");equal(text("Replace(\"abc\",\"a\",\"x\",4)",code),"","Replace beyond end");
    }
    equal(text("Left(\"ação😀\", 4)"),"ação","Unicode Left uses UTF-16 units");equal(text("Right(\"ação😀\", 2)"),"😀","Unicode Right with complete pair");equal(text("Mid(\"ação😀\", 2, 2)"),"çã","Unicode Mid units");equal(text("StrReverse(\"ação\")"),"oãça","Unicode unit reverse");require(integer("Len(\"ação😀\")")==6&&integer("LenB(\"ação😀\")")==12,"UTF-16 unit and byte lengths");
    require(integer("InStr(\"ação😀\",\"😀\")")==5,"UTF-8 search returns character index");equal(text("Replace(\"ação😀\",\"çã\",\"XY\")"),"aXYo😀","UTF-8 replacement boundaries");equal(text("UCase(\"ação\")"),"AÇÃO","accent-aware upper case");equal(text("LCase(\"AÇÃO\")"),"ação","accent-aware lower case");
    require(integer("Asc(\"€\")")==128,"Asc uses Windows-1252 ANSI code, not UTF-8 first byte");equal(text("Chr(128)"),"€","Chr ANSI to UTF-8");equal(text("Chr(0)"),std::string(1,'\0'),"embedded NUL in UTF-8");require(integer("Len(vbNullChar)")==1,"NUL is a character, not terminator");
    auto cp=script("Option String Code ANSI\nDim t As String = UCase(\"ação\")\nDim n As Long = Len(t)\nDim b As Long = LenB(t)\nDim e As String = Chr(128)\nDim r As String = StrReverse(\"ação\")\n");cp.cycle({});require(pie::display(cp.variables().at("t"))=="AÇÃO"&&std::get<int64_t>(cp.variables().at("n"))==4&&std::get<int64_t>(cp.variables().at("b"))==4,"CP1252 case/length representation");require(std::get<StringValue>(cp.variables().at("e")).size()==1&&uint8_t(std::get<StringValue>(cp.variables().at("e"))[0])==128,"CP1252 Chr stores one byte");
    auto pure=script("Dim original As String = \"  ABCDE  \"\nDim a As String = Left(original,2)\nDim b As String = Mid(original,3)\nDim c As String = Trim(original)\nDim d As String = Replace(original,\"A\",\"X\")\n");pure.cycle({});require(pie::display(pure.variables().at("original"))=="  ABCDE  ","BASIC functions never mutate source");
    auto calls=script("Dim calls As Long\nDim a As String = Left(NextText(), NextCount())\n","Function NextText() As String\ncalls = calls * 10 + 1\nReturn \"ABCDE\"\nEnd Function\nFunction NextCount() As Long\ncalls = calls * 10 + 2\nReturn 2\nEnd Function\n");calls.cycle({});require(std::get<int64_t>(calls.variables().at("calls"))==12&&pie::display(calls.variables().at("a"))=="AB","arguments evaluated once left-to-right");
    auto constants=script("Const Newline As String = vbCrLf\nConst Compare As Long = vbTextCompare\nDim t As String = F()\n","Function F(Optional ByVal line As String = vbCrLf) As String\nReturn line\nEnd Function\n");constants.cycle({});require(pie::display(constants.variables().at("t"))=="\r\n","BASIC constants work in Const/Optional across tabs");
    auto custom=script("Dim t As String = Left(1)\n","Function Left(ByVal n As Long) As String\nReturn \"custom\"\nEnd Function\n");custom.cycle({});require(pie::display(custom.variables().at("t"))=="custom","user routine may shadow intrinsic");
    for(const std::string expression:{"Left(\"x\",-1)","Right(\"x\",-1)","Mid(\"x\",0)","Mid(\"x\",1,-1)","Chr(-1)","Chr(256)","Space(-1)","String(0,\"\")","Replace(\"a\",\"a\",\"b\",0)","Replace(\"a\",\"a\",\"b\",1,-2)"})error([&]{text(expression);},5);
    for(const std::string expression:{"Asc(\"\")","InStr(0,\"a\",\"b\")","InStrRev(\"a\",\"b\",0)","StrComp(\"a\",\"b\",2)"})error([&]{integer(expression);},5);
    for(const std::string expression:{"Left(1,2)","Right(\"x\",True)","Chr(\"65\")","String(3,True)"})error([&]{text(expression);},13);
    for(const std::string expression:{"Len(False)","InStr(\"a\",\"b\",1)"})error([&]{integer(expression);},13);
    error([]{text("Left(\"abc\",1.5)");},13);error([]{text("Space(1048577)");},14);error([]{text("String(600000,\"A\")");},14);
    error([]{integer("Asc(\"😀\")");},1005);require(integer("Len(vbNullChar)","ANSI")==1&&integer("LenB(vbNullChar)","Unicode")==2,"NUL allowed in both storage patterns");
    error([]{auto r=script("Dim t As String = Left(\"a\")\n");},5,0,1);error([]{script("Dim t As String = Mid(\"a\",,1)\n");},5,0,1);
    error([]{script("Dim vbTab As String\n");},5,0,1);error([]{script("vbBinaryCompare = 9\n");},5,0,1);
    error([]{script("Dim t As String\nt = t.Left(2)\n");},5,0,2);
    auto handled=script("Dim n As Long = -1\nOn Error Resume Next\nDim t As String = Left(\"abc\",n)\nDim code As Long = Err.Number\n");handled.cycle({});require(std::get<int64_t>(handled.variables().at("code"))==5,"argument error participates in On Error");
    auto failed=script("Keyboard.B = True\nDim t As String = Mid(\"a\",0)\n");CycleResult output;error([&]{output=failed.cycle({});},5,0,2);require(output.outputs.empty(),"BASIC failure never returns partial outputs");
    error([]{script("F()\n","Sub F()\nDebug.Print(Asc(\"\"))\nEnd Sub\n").cycle({});},5,1,2);
    int pulses=0;std::vector<std::optional<Value>> args{Value(encodeString(std::string(10000,'a'),StringCode::Unicode)),Value(int64_t(5))};
    error([&]{detail::basicString("left",args,StringCode::Unicode,{1,1,0},[&]{if(++pulses==3)throw Error({1,1,0},"budget",ErrorCode::Budget);});},1001,0,1);require(pulses==3,"native text work cooperates with cancellation/budget");
#ifdef SCRIPTPIE_TEST_WINDOWS_NLS
    require(integer("StrComp(\"é\",\"z\",vbTextCompare)")==-1,"Windows NLS collation matches BASIC text ordering");
    require(integer("InStr(1,\"ação\",\"AÇÃO\",vbTextCompare)")==1,"Windows NLS case-insensitive accented search");
    require(integer("InStr(1,\"abc\",Chr(173),vbTextCompare)")==0,"ignorable character does not create an empty BASIC match");
    equal(text("Replace(\"a\" & Chr(173) & \"b\",Chr(173),\"X\",,,vbTextCompare)"),"aXb","explicit ignorable character is replaced with progress");
#endif
    std::cout<<"PASS: "<<checks<<" BASIC String checks (VB positions/optionals, encodings, ANSI Chr/Asc, NLS, purity, constants, limits and diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
