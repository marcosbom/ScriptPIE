#include "Core/Script.h"
#include "Core/ProjectSource.h"
#include "Core/StringEncoding.h"
#include <cstring>
#include <iostream>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="input.namedtext"){info.type=PropertyInfo::String;return true;}
    return name=="input.index"||name=="input.text";
}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
int64_t integer(const Runtime& runtime,const char* name){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected index error");}
std::string textBytes(const std::string& text,StringCode code){return encodeString(text,code).str();}
const std::string loop="Dim I As Long\nDim Newsize As Long\nNewsize=Len(X)\nFor I=1 To Len(X)\nIf X(I)=Chr(0) Then\nNewsize=I-1\nExit For\nEndIf\nNext I\n";
}
int main(){try{
    for(const auto& mode:{"ANSI","Unicode"}){
        std::string option="Option String Code "+std::string(mode)+"\n";auto code=std::string(mode)=="ANSI"?StringCode::Ansi:StringCode::Unicode;size_t width=code==StringCode::Ansi?1:2;
        for(const auto& sample:std::vector<std::pair<std::string,int64_t>>{{"\"\"",0},{"\"ABCD\"",4},{"Chr(0) & \"ABC\"",0},{"\"AB\" & Chr(0) & \"CD\"",2},{"\"AB\" & Chr(0)",2},{"Chr(0) & Chr(0)",0}}){
            auto rr=script(option+"Dim X As String="+sample.first+"\n"+loop+"Dim Original As Long=Len(X)\nDim Copy As String=Left(X,Newsize)\n");rr.cycle({});require(integer(rr,"newsize")==sample.second,"exact user loop finds first stored NUL or preserves full size");require(std::get<StringValue>(rr.variables().at("copy")).length()==size_t(sample.second),"explicit Left applies size selected by user");require(std::get<StringValue>(rr.variables().at("x")).length()==size_t(integer(rr,"original")),"character reads and NUL search never resize source");
        }
        auto bytes=script(option+"Dim X As String=Space(256)\nDim Actual As String\nActual=X(input.index)\n");bytes.cycle({{"input.index",int64_t(1)}});bytes.withNativeBuffer("x",[&](void* data,size_t n,size_t stride,const std::string&){require(n==256&&stride==width,"test storage units");auto p=static_cast<uint8_t*>(data);for(size_t i=0;i<n;++i){p[i*width]=uint8_t(i);if(width==2)p[i*width+1]=0;}});
        for(int i=0;i<256;++i){bytes.cycle({{"input.index",int64_t(i+1)}});const auto& actual=std::get<StringValue>(bytes.variables().at("actual"));require(actual.length()==1&&actual.size()==width&&actual.code()==code&&uint8_t(actual[0])==i&&(width==1||actual[1]==0),"index returns exact independent one-unit String including every byte and NUL");}
        for(const auto& index:{"0","-1","5","9223372036854775807"})error([&]{script(option+"Dim X As String=\"ABCD\"\nDim A As String=X("+index+")\n").cycle({});},9);
        error([&]{script(option+"Dim X As String\nDim A As String=X(1)\n").cycle({});},9);
        for(const auto& index:{"True","1.0","\"1\""})error([&]{compile(option+"Dim X As String=\"ABCD\"\nDim A As String=X("+index+")\n",resolver);},13);
        for(const auto& args:{"","1,2",",1"})error([&]{compile(option+"Dim X As String=\"ABCD\"\nDim A As String=X("+args+")\n",resolver);},5);
        auto dynamic=script(option+"Dim X As String=\"AB\"\nDim A As String=X(input.index)\n");error([&]{dynamic.cycle({{"input.index",1.0}});},13);
        auto once=script(option+"Dim X As String=\"AB\"\nDim Calls As Long\nDim A As String=X(Index())\n","Function Index() As Long\nCalls++\nX=\"CD\"\nReturn 2\nEnd Function\n");once.cycle({});require(integer(once,"calls")==1&&display(once.variables().at("a"))=="B"&&display(once.variables().at("x"))=="CD","source and index evaluated once left-to-right");
        auto scope=script(option+"Const C As String=\"PQ\"\nDim A As String=C(2)\nDim B As String=F(\"XY\")\n","Function F(ByVal X As String) As String\nStatic S As String=\"12\"\nReturn X(1) & S(2)\nEnd Function\n");scope.cycle({});require(display(scope.variables().at("a"))=="Q"&&display(scope.variables().at("b"))=="X2","constant, parameter and Static String indexing");
        auto copy=script(option+"Dim X As String=\"AB\"\nChange(X(1))\n","Sub Change(ByRef C As String)\nC=\"Z\"\nEnd Sub\n");copy.cycle({});require(display(copy.variables().at("x"))=="AB","character argument is an independent String value");
        auto native=compile(option+"Dim X As String=\"AB\"\nF(X(1))\n","Declare "+std::string(mode)+" Sub F Lib \"probe.dll\" (ByRef C As String)\n",resolver);native.nativeServices.call=[&](const Routine&,std::vector<NativeArgument>& args,StringCode,Location,NativeOutcome&)->Value{require(args[0].bytes==width,"native character temporary has one unit of capacity");static_cast<uint8_t*>(args[0].data)[0]='Z';return int64_t(0);};Runtime nr(std::move(native));nr.cycle({});require(display(nr.variables().at("x"))=="AB","DLL does not receive an alias into source String character");
        auto recursive=script(option+"Dim A As String=F(3)\n","Function F(ByVal N As Long) As String\nIf N=0 Then Return \"A\"\nReturn F(N-1) & \"B\"\nEnd Function\n");recursive.cycle({});require(display(recursive.variables().at("a"))=="ABBB","String-returning routine recursion remains a function call");
        auto arrays=script(option+"Dim Names(-2 To 0) As String\nNames(-2)=\"ABC\"\nDim Count As Long=Names.Length\nDim Size As Long=Len(Names(-2))\nDim A As String=First(Names(-2))\n","Function First(ByRef X As String) As String\nReturn X(1)\nEnd Function\n");arrays.cycle({});require(integer(arrays,"count")==3&&integer(arrays,"size")==3&&display(arrays.variables().at("a"))=="A","array metadata and String array elements remain distinct");
        for(const auto& body:{"Dim A As Long=X.Length","Dim A As Long=X.ByteLength","Dim A As Long=X.Unknown","Dim A As Long=(X).Length","X.Length=0","X(1)++"})error([&]{compile(option+"Dim X As String=\"ABC\"\n"+body+"\n",resolver);},5);
        error([&]{compile(option+"Dim A(0) As String\nDim N As Long=A(0).Length\n",resolver);},5);
        auto write=script(option+"Dim X As String=\"ABCD\"\nDim Copy As String=X\nX(2)=\"Z\"\nX(4)=Chr(0)\n");write.cycle({});require(display(write.variables().at("copy"))=="ABCD"&&std::get<StringValue>(write.variables().at("x")).str()==textBytes("AZC",code)+std::string(width,0),"indexed write preserves copy, writes NUL without truncating");
        auto mutableText=script(option+"Dim X As String=Space(256)\nDim Unit As String=\" \"\nX(input.index)=Unit\n");mutableText.cycle({{"input.index",int64_t(1)}});uintptr_t original=0;mutableText.withNativeBuffer("x",[&](void* p,size_t,size_t,const std::string&){original=reinterpret_cast<uintptr_t>(p);});std::string expected=std::get<StringValue>(mutableText.variables().at("x")).str();
        for(int i=0;i<256;++i){std::string raw(width,0);raw[0]=char(i);mutableText.withNativeBuffer("unit",[&](void* p,size_t,size_t,const std::string&){std::memcpy(p,raw.data(),width);});mutableText.cycle({{"input.index",int64_t(i+1)}});expected.replace(size_t(i)*width,width,raw);const auto& actual=std::get<StringValue>(mutableText.variables().at("x"));uint32_t header=0;std::memcpy(&header,actual.data()-4,4);require(actual.str()==expected&&actual.length()==256&&header==256*width&&actual.data()[actual.size()]==0&&(width==1||actual.data()[actual.size()+1]==0),"all byte values including NUL write exactly one stored unit, keeping header/terminator");mutableText.withNativeBuffer("x",[&](void* p,size_t,size_t,const std::string&){require(reinterpret_cast<uintptr_t>(p)==original,"exclusive String mutated in place without full payload copy");});}
        for(const auto& rhs:{"\"\"","\"ab\"","(\"a\" & \"b\")"})error([&]{compile(option+"Dim X As String=\"AB\"\nX(1)="+rhs+"\n",resolver);},5);
        error([&]{compile(option+"Const Unit As String=\"ab\"\nDim X As String=\"AB\"\nX(1)=Unit\n",resolver);},5);
        error([&]{compile(option+"Const X As String=\"AB\"\nX(1)=\"Q\"\n",resolver);},5);
        for(const auto& rhs:{"1","True","'a'"})error([&]{compile(option+"Dim X As String=\"AB\"\nX(1)="+rhs+"\n",resolver);},13);
        auto constant=script(option+"Const Unit As String=\"q\"\nDim X As String=\"AB\"\nX(2)=Unit\n");constant.cycle({});require(display(constant.variables().at("x"))=="Aq","one-unit constant allowed");
        for(const auto& rhs:{"\"\"","\"AB\""}){auto invalid=script(option+"Dim X As String=\"CD\"\nDim Copy As String=X\nDim Unit As String="+rhs+"\nX(1)=Unit\n");error([&]{invalid.cycle({});},5);require(display(invalid.variables().at("x"))=="CD"&&display(invalid.variables().at("copy"))=="CD","invalid dynamic replacement never changes target or copy");}
        for(int64_t index:{int64_t(-1),int64_t(0),int64_t(3),INT64_MAX}){auto invalid=script(option+"Dim X As String=\"AB\"\nX(input.index)=\"Q\"\n");error([&]{invalid.cycle({{"input.index",index}});},9);require(display(invalid.variables().at("x"))=="AB","invalid destination leaves String unchanged");}
        auto empty=script(option+"Dim X As String\nX(1)=\"Q\"\n");error([&]{empty.cycle({});},9);
        auto dynamicIndex=script(option+"Dim X As String=\"AB\"\nX(input.index)=\"Q\"\n");error([&]{dynamicIndex.cycle({{"input.index",1.0}});},13);
        auto dynamicValue=script(option+"Dim X As String=\"AB\"\nX(1)=input.text\n");error([&]{dynamicValue.cycle({{"input.text",int64_t(1)}});},13);
        auto aliases=script(option+"Dim X As String=\"AB\"\nDim Saved As String=X\nChange(X)\nDim AfterRef As String=X\nChangeCopy(X)\nDim Names(-1 To 0) As String\nNames(-1)=\"CD\"\nChange(Names(-1))\nDim ArrayResult As String=Names(-1)\nDim First As String=Persistent()\nDim Second As String=Persistent()\n","Sub Change(ByRef S As String)\nS(2)=\"Z\"\nEnd Sub\nSub ChangeCopy(ByVal S As String)\nS(1)=\"Q\"\nEnd Sub\nFunction Persistent() As String\nStatic S As String=\"AB\"\nDim Previous As String=S\nS(1)=\"P\"\nReturn Previous\nEnd Function\n");aliases.cycle({});require(display(aliases.variables().at("x"))=="AZ"&&display(aliases.variables().at("saved"))=="AB"&&display(aliases.variables().at("arrayresult"))=="CZ"&&display(aliases.variables().at("first"))=="AB"&&display(aliases.variables().at("second"))=="PB","writes follow real ByRef aliases and Static, preserve ByVal copies and support String array element passed ByRef");
        auto order=script(option+"Dim X As String=\"AB\"\nDim Calls As Long\nX(Index())=Replacement()\n","Function Index() As Long\nCalls=Calls*10+1\nReturn 2\nEnd Function\nFunction Replacement() As String\nCalls=Calls*10+2\nReturn \"Q\"\nEnd Function\n");order.cycle({});require(integer(order,"calls")==12&&display(order.variables().at("x"))=="AQ","index and RHS evaluated exactly once left to right");
        auto rejected=script(option+"Dim X As String=\"AB\"\nDim Calls As Long\nOn Error Resume Next\nX(0)=Replacement()\nDim Code As Long=Err.Number\n","Function Replacement() As String\nCalls++\nReturn \"Q\"\nEnd Function\n");rejected.cycle({});require(integer(rejected,"calls")==0&&integer(rejected,"code")==9,"invalid index rejected before RHS and uses On Error");
        auto resized=script(option+"Dim X As String=\"AB\"\nOn Error Resume Next\nX(2)=Replacement()\nDim Code As Long=Err.Number\n","Function Replacement() As String\nX=\"\"\nReturn \"Q\"\nEnd Function\n");resized.cycle({});require(integer(resized,"code")==9&&display(resized.variables().at("x")).empty(),"RHS replacement of destination revalidated before write; its explicit side effect remains");
        auto replaced=script(option+"Dim X As String=\"AB\"\nX(2)=Replacement()\n","Function Replacement() As String\nX=\"WXYZ\"\nReturn \"Q\"\nEnd Function\n");replaced.cycle({});require(display(replaced.variables().at("x"))=="WQYZ","write applies once to current destination after RHS without stale pointer");
        auto objectSnapshots=script(option+"Dim X As String=\"AB\"\nSplit.Text=X\nX(1)=\"Q\"\nDim S As String=Split.Text\n");objectSnapshots.cycle({});require(display(objectSnapshots.variables().at("x"))=="QB"&&display(objectSnapshots.variables().at("s"))=="AB","indexed writes preserve String snapshots stored in objects");
        auto caught=script(option+"Dim X As String=\"AB\"\nDim N As Long\nOn Error Resume Next\nDim A As String=X(0)\nN=Err.Number\n");caught.cycle({});require(integer(caught,"n")==9,"index error participates in normal On Error recovery");
    }
    const std::string sources=R"(Type Rotulo
    Nome As String * 8
End Type
Function Gerar() As String
    Calls++
    Return "Funcao"
End Function
Function RetornarStrings() As String()
    ReDim RetornarStrings(-3 To -2)
    RetornarStrings(-3) = "Vetor"
End Function
Function LerAny(ByVal Entrada As Any) As String
    Return Entrada(1)
End Function
Function I() As Long
    Calls = Calls * 10 + 2
    Return 1
End Function
Function K() As String
    Calls = Calls * 10 + 1
    Return "DADOS"
End Function
)";
    const std::string cases=R"(Dim Calls As Long
Dim X As String = "Texto"
Dim Tabelas As New Dictionary(Of String, String)
Tabelas.AddNew("DADOS", "Banco")
Dim Primeira As String = Tabelas(K())(I())
Dim Ordem As Long = Calls
Debug.Print(Tabelas("DADOS")(1))
Dim Nomes As New List(Of String)
Nomes.Add("Lista")
Dim A(-2 To -1) As String
A(-2) = Chr(0) & "Z"
Dim Arrs As New Dictionary(Of String, String())
Arrs.AddNew("DADOS", A)
Dim NoDicionario As String = Arrs("DADOS")(-2)(1)
Dim Registro As Rotulo
Registro.Nome = "Campo"
Dim Regs As New Dictionary(Of Long, Rotulo)
Regs.AddNew(14, Registro)
Dim Junta As String = (X)(1) & "Literal"(1) & ("A" & "BC")(2) & Trim("  Limpo  ")(1)
Dim Retornos As String = Gerar()(1) & RetornarStrings()(-3)(1) & Regs(14).Nome(1) & Nomes(0)(1) & A(-2)(2)
Dim Entradas As String = Input.NamedText(1) & (Input.Text)(1) & LerAny("Qualquer")
)";
    for(const auto* mode:{"ANSI","Unicode"}){
        auto rt=script("Option String Code "+std::string(mode)+"\n"+cases,sources);
        auto result=rt.cycle({{"input.namedtext","Externa"},{"input.text","Dinamica"}});
        const auto& values=rt.variables();
        require(display(values.at("primeira"))=="B"&&result.logs==std::vector<std::string>{"B"}&&integer(rt,"ordem")==12,"String from a dictionary is indexed from 1; key and index each run once");
        require(display(values.at("junta"))=="TLBL"&&display(values.at("retornos"))=="FVCLZ"&&integer(rt,"calls")==13,"postfix indexing works on groups, literals, concatenations, functions, indexed String arrays, record fields and lists");
        require(display(values.at("entradas"))=="EDQ"&&std::get<StringValue>(values.at("nodicionario")).length()==1&&std::get<StringValue>(values.at("nodicionario"))[0]==0,"input properties, Any and nested dictionary arrays preserve stored NUL units");
    }
    const SourceUnit cls{"Etiqueta.spcls",R"(Class Etiqueta
Public:
    Property Get Texto() As String
        Return "Tag"
    End Property
End Class
)",3};
    const std::string startup;
    Runtime prop(compileSources("Dim E As New Etiqueta\nDim Resultado As String = E.Texto(1) & (E.Texto)(2)\n",{},&startup,{cls},resolver));
    prop.cycle({});require(display(prop.variables().at("resultado"))=="Ta","getter result supports both direct and grouped indexing");
    error([&]{script("Dim N As Long = Len((Input.Text)(1))\n").cycle({{"input.text",int64_t(19)}});},13);
    error([&]{script("Dim T As New Dictionary(Of String, String)\nT.AddNew(\"x\",\"ABC\")\nDim A As String = T(\"x\")(0)\n").cycle({});},9);
    auto wide=script("Dim X As String=\"A😀Z\"\nDim High As String=X(2)\nDim Low As String=X(3)\nDim Last As String=X(4)\nDim N As Long=Len(X(2))\nDim B As Long=LenB(X(2))\n");wide.cycle({});auto high=std::get<StringValue>(wide.variables().at("high")),low=std::get<StringValue>(wide.variables().at("low"));uint16_t h,l;std::memcpy(&h,high.data(),2);std::memcpy(&l,low.data(),2);require(h==0xD83D&&l==0xDE00&&display(wide.variables().at("last"))=="Z"&&integer(wide,"n")==1&&integer(wide,"b")==2,"Unicode indexing uses complete 16-bit units, not UTF-8 bytes or code points");
    auto surrogateWrite=script("Dim Source As String=\"😀\"\nDim X As String=\"AB\"\nX(1)=Source(1)\nX(2)=Source(2)\nDim Count As Long=Len(X)\nDim Bytes As Long=LenB(X)\n");surrogateWrite.cycle({});require(display(surrogateWrite.variables().at("x"))=="😀"&&integer(surrogateWrite,"count")==2&&integer(surrogateWrite,"bytes")==4,"two UTF-16 writes reproduce surrogate pair without resizing");
    error([&]{compile("Dim X As String=\"AB\"\nX(1)=\"😀\"\n",resolver);},5);
    auto dynamicSurrogate=script("Dim X As String=\"AB\"\nDim Unit As String=\"😀\"\nX(1)=Unit\n");error([&]{dynamicSurrogate.cycle({});},5);
    auto big=script("Dim X As String=Space(200000)\nDim A As String=X(200000)\n");big.cycle({});require(display(big.variables().at("a"))==" ","single-unit access at end of large String");
    std::cout<<"PASS: "<<checks<<" String index checks (read/write, base 1, NUL, ANSI/UTF-16, COW, in-place mutation, scope/aliases, evaluation order and atomic validation)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
