#include "Core/Split.h"
#include "Core/StringEncoding.h"
#include <algorithm>
#include <iostream>
#ifdef SCRIPTPIE_TEST_WINDOWS_NLS
#include "Platform.Windows/WindowsText.h"
#endif
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected Split error");}
StringValue text(const std::string& value,StringCode code){return encodeString(value,code);}
bool resolver(const std::string& name,PropertyInfo&){return name=="mode"||name=="input.value";}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
int64_t integer(const Runtime& r,const char* name){return std::get<int64_t>(r.variables().at(name));}
std::vector<std::string> oracle(const std::string& input,const std::string& delimiter){if(input.empty())return {};if(delimiter.empty())return {input};std::vector<std::string> out;size_t begin=0;for(;;){auto end=input.find(delimiter,begin);if(end==std::string::npos){out.push_back(input.substr(begin));return out;}out.push_back(input.substr(begin,end-begin));begin=end+delimiter.size();}}
std::vector<std::string> combinations(const std::string& alphabet,size_t maximum){std::vector<std::string> out{""},level{""};for(size_t n=0;n<maximum;++n){std::vector<std::string> next;for(const auto& s:level)for(char c:alphabet)next.push_back(s+c);out.insert(out.end(),next.begin(),next.end());level=std::move(next);}return out;}
}
int main(){try{
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    SplitState state(code);require(display(state.get("delimiter"))==" "&&std::get<int64_t>(state.get("compare"))==0&&!truth(state.get("success")),"default delimiter/compare/result");
    for(const auto& input:combinations("ab;",4))for(const auto& delimiter:std::vector<std::string>{"",";","a","aa","ab",";;",";a;","xxxx"}){
        state.set("text",text(input,code),{});state.set("delimiter",text(delimiter,code),{});auto expected=oracle(input,delimiter);std::vector<std::string> actual;
        // Random access before enumeration must not create a current result.
        for(size_t n=expected.size();n>0;--n){require(display(state.token(int64_t(n)))==expected[n-1],"Token(N) uses one-based token ordinal");require(!truth(state.get("success"))&&std::get<int64_t>(state.get("index"))==0,"Token(N) leaves enumeration/result unchanged");}
        while(state.next()){actual.push_back(display(state.get("value")));require(actual.size()<=expected.size(),"Next progresses");require(std::get<int64_t>(state.get("length"))==int64_t(expected[actual.size()-1].size()),"Length is stored unit count");}
        require(actual==expected&&!state.next(),"literal delimiter enumeration agrees with independent oracle including empty fields");
        error([&]{state.token(int64_t(expected.size()+1));},9);require(!truth(state.get("success")),"out-of-range Token does not revive result");
        state.reset();require(state.next()==!expected.empty(),"Reset preserves configuration and indexed bounds");
    }
    state.set("text",text("x;;z;",code),{});state.set("delimiter",text(";",code),{});require(state.next(),"first token");auto beforeValue=display(state.get("value"));auto beforeIndex=std::get<int64_t>(state.get("index"));require(display(state.token(4)).empty()&&display(state.get("value"))==beforeValue&&std::get<int64_t>(state.get("index"))==beforeIndex&&truth(state.get("success")),"Token after cursor can fill cache without changing any visible enumeration property");require(state.next()&&display(state.get("value")).empty()&&std::get<int64_t>(state.get("index"))==3,"empty middle field remains current Success=True");
    error([&]{state.token(0);},9);error([&]{state.token(-1);},9);error([&]{state.token(INT64_MAX);},9);require(state.next()&&display(state.get("value"))=="z","invalid random access does not advance cursor");require(state.next()&&std::get<int64_t>(state.get("index"))==6&&std::get<int64_t>(state.get("length"))==0,"trailing empty token at Len(Text)+1");
    state.set("text",text("aXbxc",code),{});state.set("delimiter",text("x",code),{});state.set("compare",int64_t(0),{});require(display(state.token(1))=="aXb","binary default case-sensitive delimiter");state.set("compare",int64_t(1),{});require(display(state.token(1))=="a"&&display(state.token(2))=="b"&&display(state.token(3))=="c","text compare folds case");state.set("compare",int64_t(-1),{});require(display(state.token(1))=="aXb","vbUseCompareOption uses binary");error([&]{state.set("compare",int64_t(2),{});},5);error([&]{state.set("compare",1.0,{});},13);
    std::string nul("A\0B\0",4);state.set("text",text(nul,code),{});state.set("delimiter",text(std::string(1,0),code),{});require(display(state.token(1))=="A"&&display(state.token(2))=="B"&&display(state.token(3)).empty(),"NUL is a counted delimiter and final field is preserved");
    size_t pulses=0;state.set("text",text(std::string(8192,'a')+"b",code),{});state.set("delimiter",text("aaaaac",code),{});error([&]{state.next({}, {},[&]{if(++pulses==3)throw Error({},"cancel",ErrorCode::Cancelled);});},1002);require(!truth(state.get("success")),"cancelled scan does not publish partial result");
    std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto nested=script(option+"Dim Linhas As New Split\nDim Campos As New Split\nDim Count As Long\nDim Last As String\nSplit.Text=\"default source\"\nLinhas.Text=\"a;b||c;;\"\nLinhas.Delimiter=\"||\"\nCampos.Delimiter=\";\"\nWhile Linhas.Next()\nCampos.Text=Linhas.Value\nWhile Campos.Next()\nCount++\nLast=Campos.Value\nWend\nWend\nDim DefaultFirst As String=Split.Token(1)\nDim Direct As String=Linhas.Token(2)\n");nested.cycle({});require(integer(nested,"count")==5&&display(nested.variables().at("last")).empty()&&display(nested.variables().at("defaultfirst"))=="default"&&display(nested.variables().at("direct"))=="c;;","As New instances and default instance are independent in nested loops");require(nested.inspectedVariables().count("linhas.text")&&nested.inspectedVariables().count("campos.success"),"named instances expose readonly Watch snapshots");
    auto cycles=script(option+"Dim A As New Split\nDim Found As Boolean\nDim Last As String\nIf mode=0 Then A.Text=\"x y z\"\nIf mode=1 Then\nFound=A.Next()\nLast=A.Value\nEndIf\nIf mode=2 Then Last=A.Token(3)\n");cycles.cycle({{"mode",int64_t(0)}});auto identity=std::get<SplitInstance>(cycles.variables().at("a"));cycles.cycle({{"mode",int64_t(1)}});require(display(cycles.variables().at("last"))=="x","first token across cycles");cycles.cycle({{"mode",int64_t(2)}});require(display(cycles.variables().at("last"))=="z","direct access across cycles");cycles.cycle({{"mode",int64_t(1)}});require(display(cycles.variables().at("last"))=="y"&&std::get<SplitInstance>(cycles.variables().at("a"))==identity,"As New global persists, Token did not change Next cursor");
    auto locals=script(option+"Dim A As Long=LocalCount()\nDim B As Long=LocalCount()\nDim C As Long=StaticCount()\nDim D As Long=StaticCount()\n","Function LocalCount() As Long\nDim S As New Split\nS.Text=\"a b\"\nS.Next()\nReturn S.Index\nEnd Function\nFunction StaticCount() As Long\nStatic S As New Split\nIf S.Text=\"\" Then S.Text=\"a b\"\nS.Next()\nReturn S.Index\nEnd Function\n");locals.cycle({});require(integer(locals,"a")==1&&integer(locals,"b")==1&&integer(locals,"c")==1&&integer(locals,"d")==3,"Dim local creates per call and Static persists");
    auto references=script(option+"Dim A As New Split\nA.Text=\"a b\"\nAdvance(A)\nDim First As String=A.Value\nReplace(A)\nDim NewText As String=A.Text\nDim B As Split=A\nB.Next()\nDim Shared As String=A.Value\n","Sub Advance(ByVal S As Split)\nS.Next()\nEnd Sub\nSub Replace(ByRef S As Split)\nDim Other As New Split\nOther.Text=\"q r\"\nS=Other\nEnd Sub\n");references.cycle({});require(display(references.variables().at("first"))=="a"&&display(references.variables().at("newtext"))=="q r"&&display(references.variables().at("shared"))=="q","ByVal copies object reference, ByRef can rebind and assignment aliases instance");
    auto factory=script(option+"Dim A As Split=Make()\nDim First As String=A.Token(1)\n","Function Make() As Split\nDim S As New Split\nS.Text=\"factory result\"\nReturn S\nEnd Function\n");factory.cycle({});require(display(factory.variables().at("first"))=="factory","returned object outlives its local reference");
    auto held=script(option+"Dim A As New Split\nA.Text=\"old value\"\nDim First As String=A.Token(ChangeOwner())\nDim Current As String=A.Text\n","Function ChangeOwner() As Long\nDim B As New Split\nB.Text=\"new value\"\nA=B\nReturn 1\nEnd Function\n");held.cycle({});require(display(held.variables().at("first"))=="old"&&display(held.variables().at("current"))=="new value","method receiver stays alive and is evaluated before arguments rebind owner");
    auto uninitialized=script(option+"Dim A As Split\nA.Next()\n");error([&]{uninitialized.cycle({});},91);
    auto any=script(option+"Split.Text=input.value\n");error([&]{any.cycle({{"input.value",int64_t(1)}});},13);
 }
 for(const auto& source:{"Split.Text=1","Split.Delimiter=True","Split.Compare=0.0","Split.Token(1.0)","Dim S As New Split\nS.Text=1"})error([&]{compile(source,resolver);},13);
 for(const auto& source:{"Split.Unknown=1","Split.Index=1","Split.Success=True","Split.Value=\"x\"","Split.Next(1)","Split.Token()","Dim N As Long=Split.Reset()","Dim S As New Long","Dim S As New Split=Split","Dim Split As New Split","Dim A(1) As New Split"})error([&]{compile(source,resolver);},5);
 error([]{compile("Dim A(1) As Split",resolver);},13);
 error([]{compile("","Declare Sub F Lib \"x.dll\" (S As Split)",resolver);},13);
 error([]{compile("Dim S As New Split\nF(S)","Declare Sub F Lib \"x.dll\" (S As Any)",resolver);},13);
#ifdef SCRIPTPIE_TEST_WINDOWS_NLS
 auto services=windowsTextServices();
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    SplitState state(code);state.set("text",text("Ação-xx-AÇÃO",code),{});state.set("delimiter",text("ação",code),{});state.set("compare",int64_t(1),{});
    require(display(state.token(1,services)).empty()&&display(state.token(2,services))=="-xx-"&&display(state.token(3,services)).empty(),"Windows NLS case-insensitive accented delimiter and translated storage spans");
    state.set("text",text("a\xC2\xAD" "b",code),{});state.set("delimiter",text("\xC2\xAD",code),{});require(display(state.token(1,services))=="a"&&display(state.token(2,services))=="b","ignorable NLS delimiter consumes its explicit literal units");
 }
 SplitState astral(StringCode::Unicode);astral.set("text",text("A😀B😀C",StringCode::Unicode),{});astral.set("delimiter",text("😀",StringCode::Unicode),{});astral.set("compare",int64_t(1),{});require(display(astral.token(2,services))=="B","NLS positions stay in UTF-16 units");
#endif
 std::cout<<"PASS: "<<checks<<" Split checks (oracle, default/independent objects, direct access, empty fields, multi-unit delimiters, ANSI/UTF-16 and scope/lifetime)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
