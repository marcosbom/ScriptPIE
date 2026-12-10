#include "Core/Script.h"
#include "Core/ProjectSource.h"
#include "Platform.Windows/WindowsNative.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void closeEnough(double a,double b,const char* message){require(std::abs(a-b)<1e-8,message);}
bool resolver(const std::string&,PropertyInfo&){return false;}
Runtime script(const std::string& main,const std::string& routines,const std::string& chosen={}){auto service=windowsNativeServices();auto mode=chosen.empty()?(routines.find("Declare Unicode")!=std::string::npos?"Unicode":"ANSI"):chosen;auto program=compile(main,"Option String Code "+mode+"\n"+routines,resolver);program.nativeServices=std::move(service);return Runtime(std::move(program));}
std::string declaration(const std::string& local,const std::string& entry,const std::string& parameters,const std::string& result,const std::string& qualifier={}){return "Declare "+qualifier+"Function "+local+" Lib \"" SCRIPTPIE_DECLARE_PROBE "\" Alias \""+entry+"\" ("+parameters+") As "+result+"\n";}
std::string sub(const std::string& local,const std::string& entry,const std::string& parameters){return "Declare Sub "+local+" Lib \"" SCRIPTPIE_DECLARE_PROBE "\" Alias \""+entry+"\" ("+parameters+")\n";}
std::string text(const Runtime& runtime,const std::string& name="result"){return pie::display(runtime.variables().at(name));}
int64_t integer(const Runtime& runtime,const std::string& name="result"){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int code,int document=-1,int line=-1){try{action();throw std::runtime_error("expected Declare error");}catch(const Error& e){if(int(e.code)!=code)std::cerr<<"Expected "<<code<<" got "<<int(e.code)<<" "<<e.what()<<"\n";require(int(e.code)==code,"Declare error code");if(document>=0)require(e.where.document==document&&e.where.line==line,"Declare diagnostic origin");}}
}
int main(){try{
    auto mixed=script("Dim result As Double = Mix(-7, 1 << 40, 1.5, .25, -2, 250, 9, 3.5)\n",declaration("Mix","ProbeMixed","ByVal a As Integer, ByVal b As Long, ByVal c As Float, ByVal d As Double, ByVal e As Short, ByVal f As Byte, ByVal g As Integer, ByVal h As Double","Double"));mixed.cycle({});closeEnough(number(mixed.variables().at("result")),1099511627776.0+255.25,"mixed register and stack integer/float ABI");
    auto dword=script("Dim result As Integer = F()\n",declaration("F","ProbeDword","","Integer"));dword.cycle({});require(integer(dword)==-1,"DWORD high bits exposed through signed Integer");
    for(const std::string value:{"-1","-9223372036854775807","9223372036854775807"}){auto runtime=script("Dim result As Long = F("+value+")\n",declaration("F","ProbeLong","ByVal x As Long","Long"));runtime.cycle({});require(integer(runtime)==std::stoll(value),"Long preserves unsigned pointer bit patterns");}
    for(const auto& item:std::vector<std::pair<std::string,std::string>>{{"Short","-32768"},{"Byte","255"},{"Float","1.25"},{"Double","-2.5"},{"Boolean","True"}}){auto runtime=script("Dim result As "+item.first+" = F("+item.second+")\n",declaration("F","Probe"+(item.first=="Boolean"?std::string("Bool"):item.first),"ByVal x As "+item.first,item.first));runtime.cycle({});require(item.first=="Boolean"?truth(runtime.variables().at("result")):number(runtime.variables().at("result"))==std::stod(item.second),"fixed-width native argument and return");}
    auto scalar=script("Dim value As Integer = 3\nF(value)\nDim result As Integer = value\n",sub("F","ProbeRef","value As Integer"));scalar.cycle({});require(integer(scalar)==10,"ByRef Integer temporary copied back");
    auto alias=script("Dim value As Integer\nDim result As Integer = F(value,value)\nDim changed As Integer = value\n",declaration("F","ProbeAlias","a As Integer, b As Integer","Integer"));alias.cycle({});require(integer(alias)==1&&integer(alias,"changed")==10,"scalar numeric ByRef alias preserves original identity");
    for(const std::string parameter:{"ByRef values As Any","values() As Integer"}){auto runtime=script("Dim a(-1 To 1) As Integer\na(-1) = 1\na(0) = 2\na(1) = 3\nF(a,3)\nDim result As Integer = a(1)\n",sub("F","ProbeArray",parameter+", ByVal count As Integer"));runtime.cycle({});require(integer(runtime)==13,"typed and Any arrays pass original contiguous storage");}
    auto element=script("Dim a(1) As Integer\na(1)=4\nF(a(1))\nDim result As Integer=a(1)\n",sub("F","ProbeRef","ByRef value As Any"));element.cycle({});require(integer(element)==11,"Any array element uses typed address");
    auto record=script("Dim p As Packet\np.Value = 5\nF(p)\nDim result As Integer = p.Value\nDim tag As Byte = p.Tag\n","Type Packet\nTag As Byte\nValue As Integer\nEnd Type\n"+sub("F","ProbeRecord","ByRef p As Packet"));record.cycle({});require(integer(record)==105&&integer(record,"tag")==77,"packed Type passed directly to native DLL");
    for(const std::string qualifier:{"","Ansi "}){
        auto runtime=script("Dim input As String=Space(8)\nDim result As String=F(input)\nDim count As Long=Len(input)\nDim bytes As Long=LenB(input)\nDim code As Long=Err.LastDllError\n",declaration("F","ProbeStringA","input As String","String",qualifier));runtime.cycle({});require(text(runtime)=="torno"&&text(runtime,"input")==std::string("retorno\0",8),"ANSI direct write keeps embedded terminator inside original length");require(integer(runtime,"count")==8&&integer(runtime,"bytes")==8&&integer(runtime,"code")==4321,"ANSI prefix/length preserved and LastDllError captured");
    }
    auto unicode=script("Dim input As String=Space(8)\nDim result As String=F(input)\nDim count As Long=Len(input)\nDim bytes As Long=LenB(input)\nDim code As Long=Err.LastDllError\n",declaration("F","ProbeStringW","input As String","String","Unicode "));unicode.cycle({});require(text(unicode)=="ção"&&text(unicode,"input")==std::string("ação")+std::string(1,0)+"   ","UTF-16 direct buffer preserves all eight units");require(integer(unicode,"count")==8&&integer(unicode,"bytes")==16&&integer(unicode,"code")==8765,"Unicode header and LastDllError survive a new NUL");
    auto byval=script("Dim input As String=Space(8)\nDim result As String=F(input)\n",declaration("F","ProbeValueA","ByVal input As String","String"));byval.cycle({});require(text(byval)=="mudou"&&text(byval,"input")==std::string(8,' '),"ByVal String owns independent writable storage");
    for(bool wide:{false,true}){
        auto q=wide?"Unicode ":"Ansi ";auto mode=wide?"Unicode":"ANSI";
        auto repeated=script("Dim input As String=Space(8)\nDim result As String=F(input,input)\n",declaration("F",wide?"ProbeRepeatW":"ProbeRepeatA","ByRef a As String, ByRef b As String","String",q));repeated.cycle({});require(text(repeated)=="alias"&&text(repeated,"input")==std::string(8,' '),"repeated ByRef String parameters receive same native pointer");
        auto copied=script("Dim input As String=Space(8)\nDim result As String=F(input,input)\n",declaration("F",wide?"ProbeRepeatW":"ProbeRepeatA","ByVal a As String, ByVal b As String","String",q));copied.cycle({});require(text(copied)=="ok"&&text(copied,"input")==std::string(8,' '),"repeated ByVal Strings remain independent");
        for(int length:{0,1,8,255}){auto runtime=script("Dim input As String=Space("+std::to_string(length)+")\nDim result As Integer=F(input)\nDim prefix As Integer=Header(input)\n",declaration("F",wide?"ProbeCapacityW":"ProbeCapacityA","input As String","Integer",q)+declaration("Header","ProbeHeader","input As String","Integer",q));runtime.cycle({});require(integer(runtime)==length*(wide?2:1)&&integer(runtime,"prefix")==length*(wide?2:1),"DLL sees terminal NUL and DWORD byte length prefix");}
        auto prog=compile("Option String Code "+std::string(mode)+"\nDim input As String=Space(8)\nDim address As Long\nDim prefix As Integer\nDim count As Long\nIf go Then\naddress=Pointer(input)\nprefix=Cut(input)\ncount=Len(input)\nEndIf\n",declaration("Pointer","ProbePointer","input As String","Long",q)+declaration("Cut",wide?"ProbeCutW":"ProbeCutA","input As String","Integer",q),[](const std::string& n,PropertyInfo& info){if(n=="go"){info.type=PropertyInfo::Boolean;return true;}return false;});prog.nativeServices=windowsNativeServices();Runtime direct(std::move(prog));direct.cycle({{"go",false}});uintptr_t expected=0;direct.withNativeBuffer("input",[&](void* p,size_t,size_t,const std::string&){expected=reinterpret_cast<uintptr_t>(p);});direct.cycle({{"go",true}});require(uint64_t(integer(direct,"address"))==expected,"native DLL receives original String payload, not conversion buffer");require(integer(direct,"prefix")==8*(wide?2:1)&&integer(direct,"count")==8,"native NUL write keeps BSTR-shaped prefix and Len unchanged");
        std::string helper=wide?"UnicodePtrToString":"AnsiPtrToString";auto pointers=script("Dim result As String="+helper+"(Get())\nDim empty As String="+helper+"(0)\n",declaration("Get",wide?"ProbeUnicode":"ProbeAnsi","","Long"),mode);pointers.cycle({});require(text(pointers)==(wide?"ação 😀":"ação")&&text(pointers,"empty").empty(),"pointer helper copies matching ANSI/Unicode representation");
    }
    auto null=script("Dim input As String=Space(8)\nDim result As String=F(input)\n",declaration("F","ProbeNull","input As String","String"));null.cycle({});require(text(null).empty()&&text(null,"input")==std::string("mudou\0  ",8),"null pointer return does not trim ByRef input");
    auto ansi=script("Dim result As String=F()\n",declaration("F","ProbeAnsi","","String"));ansi.cycle({});require(text(ansi)=="ação","ANSI byte storage uses host ACP at source/display boundaries");
    auto utf=script("Dim result As String=F()\nDim units As Long=Len(result)\nDim bytes As Long=LenB(result)\n",declaration("F","ProbeUnicode","","String","Unicode "));utf.cycle({});require(text(utf)=="ação 😀"&&integer(utf,"units")==7&&integer(utf,"bytes")==14,"Unicode pointer return stored as UTF-16 units");
    error([]{compile("Option String Code ANSI\n",declaration("F","ProbeUnicode","","String","Unicode "),resolver);},1005,1,1);
    error([]{compile("Option String Code Unicode\n",declaration("F","ProbeAnsi","","String","Ansi "),resolver);},1005,1,1);
    error([]{script("Dim result As String=F()\n",declaration("F","ProbeBadPointer","","String")).cycle({});},5,0,1);
    error([]{script("Dim result As String=AnsiPtrToString(1)\n","").cycle({});},5,0,1);
    auto errors=script("Dim result As Integer = F()\nDim captured As Long = Err.LastDllError\nDim queried As Integer = LastError()\nErr.Clear\nDim retained As Long = Err.LastDllError\n",declaration("F","ProbeError","","Integer")+"Declare Function LastError Lib \"kernel32.dll\" Alias \"GetLastError\" () As Integer\n");errors.cycle({});require(integer(errors,"captured")==-2147483647&&integer(errors,"queried")==-2147483647&&integer(errors,"retained")==-2147483647,"LastDllError uses signed DWORD bits and survives Err.Clear");
    auto sleep=script("F(40)\nDim result As Long = 7\n",sub("F","ProbeSleep","ByVal ms As Integer"));auto begin=std::chrono::steady_clock::now();sleep.cycle({});require(std::chrono::steady_clock::now()-begin>=std::chrono::milliseconds(40)&&integer(sleep)==7,"DLL execution excluded from 15 ms script budget");
    auto implicit=script("Dim result As Integer = probedword()\n","Declare Function ProbeDword Lib \"" SCRIPTPIE_DECLARE_PROBE "\" () As Integer\n");implicit.cycle({});require(integer(implicit)==-1,"omitted Alias preserves declared export case");
    auto continued=script("Dim result As Short = F()\n","Public Declare Ansi Function F Lib \"" SCRIPTPIE_DECLARE_PROBE "\" _\nAlias \"ProbeShort\" ( _\nOptional ByVal value As Short = 17) As Short\n");continued.cycle({});require(integer(continued)==17,"Public Declare, continuation and constant Optional");
    for(const std::string parameters:{"ByVal value As Any","Optional value As Any = 0","ByVal values() As Integer","values() As String"})error([&]{compile("",sub("F","ProbeRef",parameters),resolver);},parameters.find("Any")!=std::string::npos?5:parameters.find("String")!=std::string::npos?1005:13);
    error([]{compile("Declare Sub F Lib \"x.dll\" ()\n",resolver);},5,0,1);
    error([]{compile("Dim value As Any\n",resolver);},5,0,1);
    error([]{compile("", "Declare Function F Lib \"\" () As Long\n",resolver);},5,1,1);
    error([]{compile("", "Declare Function F Lib \"x.dll\" () As Any\n",resolver);},5,1,1);
    error([]{compile("", "Type P\nX As Long\nEnd Type\nDeclare Sub F Lib \"x.dll\" (ByVal p As P)\n",resolver);},13);
    error([]{compile("Err.LastDllError = 0\n",resolver);},5,0,1);
    error([]{compile("F(\"text\")\n",sub("F","ProbeRef","value As Any"),resolver);},13,0,1);
    auto missing=script("On Error Resume Next\nF()\nDim result As Long = Err.Number\nDim dll As Long = Err.LastDllError\n","Declare Sub F Lib \"scriptpie-missing-library-67492.dll\" ()\n");missing.cycle({});require(integer(missing)==5&&integer(missing,"dll")!=0,"missing DLL participates in On Error and records loader error");
    auto entry=script("On Error Resume Next\nF()\nDim result As Long = Err.Number\nDim dll As Long = Err.LastDllError\n",sub("F","ThisExportDoesNotExist",""));entry.cycle({});require(integer(entry)==5&&integer(entry,"dll")==127,"missing export error and exact GetLastError");
    auto lazy=script("Dim result As Long = 1\n","Declare Sub Unused Lib \"scriptpie-missing-unused.dll\" ()\n");lazy.cycle({});require(integer(lazy)==1,"unused Declare does not load a DLL");
    // Real Win64 DLL tests for SPX StringCode (UTF8, Unicode, ANSI) and Object Property Get/Let
    {
        namespace fs=std::filesystem;
        const auto probePath=fs::u8path(SCRIPTPIE_DECLARE_PROBE);
        const auto binDir=probePath.parent_path();
        const auto dllName=probePath.filename().u8string();
        const auto spxDir=fs::temp_directory_path()/("scriptpie-spxstr-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        require(fs::create_directories(spxDir),"create SPX String temp dir");
        struct Cleanup {fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{spxDir};
        ProjectPaths paths{spxDir.u8string(),"",binDir.u8string()};

        // 1) StringCode UTF8 + Object with Property Get/Let + Method
        {
            std::ofstream(spxDir/"Utf8Mod.spx")<<"SPX/1\nBinary \""<<dllName<<"\"\nStringCode UTF8\n"
                "Function Emoji() As String Alias \"SpxUtf8Emoji\"\n"
                "Function BadUtf8() As String Alias \"SpxUtf8Invalid\"\n"
                "Object CaixaTexto Create \"SpxUtf8Create\" Destroy \"SpxUtf8Destroy\"\n"
                "Property Let Texto(ByVal V As String) Alias \"SpxUtf8SetText\"\n"
                "Property Get Texto() As String Alias \"SpxUtf8GetText\"\n"
                "Function Contem(ByVal Trecho As String) As Boolean Alias \"SpxUtf8Contains\"\n"
                "End Object\n";
            auto plan=prepareIncludes("#Library \"Utf8Mod.spx\"\n");
            auto decls=loadSpxLibraries(plan,paths);
            const std::string initUni="Option String Code Unicode\n"+plan.initialization;
            auto progUni=compileSources("Dim C As New CaixaTexto\nC.Texto = \"Olá ação 😀\"\nDim result As String = C.Texto\nDim achou As Boolean = C.Contem(\"ação\")\nDim em As String = Emoji()\n","",&initUni,{},resolver,decls);
            progUni.nativeServices=windowsNativeServices();
            Runtime rtUni(std::move(progUni));rtUni.cycle({});
            require(text(rtUni)=="Olá ação 😀"&&truth(rtUni.variables().at("achou"))&&text(rtUni,"em")=="ação 😀","SPX StringCode UTF8 works with Unicode project, Property Get/Let and accents/emoji");
            rtUni.finishObjects();

            const std::string initAnsi="Option String Code ANSI\n"+plan.initialization;
            auto progAnsi=compileSources("Dim C As New CaixaTexto\nC.Texto = \"ação\"\nDim result As String = C.Texto\nDim achou As Boolean = C.Contem(\"ção\")\n","",&initAnsi,{},resolver,decls);
            progAnsi.nativeServices=windowsNativeServices();
            Runtime rtAnsi(std::move(progAnsi));rtAnsi.cycle({});
            require(text(rtAnsi)=="ação"&&truth(rtAnsi.variables().at("achou")),"SPX StringCode UTF8 works with ANSI project for representable text");
            rtAnsi.finishObjects();

            // Unrepresentable emoji in ANSI project must raise strict Error 1005 (no silent '?')
            error([&]{
                auto p=compileSources("Dim s As String = Emoji()\n","",&initAnsi,{},resolver,decls);
                p.nativeServices=windowsNativeServices();
                Runtime rt(std::move(p));rt.cycle({});
            },1005);
            // Invalid UTF-8 bytes returned by DLL must raise Error 1005
            error([&]{
                auto p=compileSources("Dim s As String = BadUtf8()\n","",&initUni,{},resolver,decls);
                p.nativeServices=windowsNativeServices();
                Runtime rt(std::move(p));rt.cycle({});
            },1005);
        }
        // 2) StringCode Unicode: ByRef direct zero-copy in Unicode project, cross-encoding ByVal in ANSI project, ByRef rejected in ANSI project
        {
            std::ofstream(spxDir/"UniMod.spx")<<"SPX/1\nBinary \""<<dllName<<"\"\nStringCode Unicode\n"
                "Function Mutar(ByRef Buf As String) As String Alias \"SpxUnicodeMutate\"\n"
                "Function Eco(ByVal Texto As String) As String Alias \"SpxUnicodeEcho\"\n";
            auto plan=prepareIncludes("#Library \"UniMod.spx\"\n");
            auto decls=loadSpxLibraries(plan,paths);
            const std::string initUni="Option String Code Unicode\n"+plan.initialization;
            auto progUni=compileSources("Dim buf As String = Space(6)\nDim result As String = Mutar(buf)\nDim ecoRes As String = Eco(\"ação\")\nDim tam As Long = Len(buf)\n","",&initUni,{},resolver,decls);
            progUni.nativeServices=windowsNativeServices();
            Runtime rtUni(std::move(progUni));rtUni.cycle({});
            require(text(rtUni)=="OK!"&&text(rtUni,"ecores")=="ação"&&integer(rtUni,"tam")==6,"SPX StringCode Unicode supports zero-copy ByRef mutation and ByVal/return");
            // ByRef String with mismatched Option String Code ANSI rejected at compile time with 1005
            const std::string initAnsi="Option String Code ANSI\n"+plan.initialization;
            error([&]{compileSources("Dim s As String = Eco(\"ação\")\n","",&initAnsi,{},resolver,decls);},1005);
        }
        // 3) SPX Module + Enum + Optional + Default + Singleton + spx_last_error on real Win64 DLL
        {
            std::ofstream(spxDir/"ProtoMod.spx")<<"SPX/1\nBinary \""<<dllName<<"\"\n"
                "Enum Passo\n    Base = 10\n    Duplo = 20\nEnd Enum\n"
                "Module Conta\n"
                "    Function Somar(ByVal A As Long, Optional ByVal B As Long = 5) As Long Alias \"SpxModAdd\"\n"
                "    Sub Falhar(ByVal Code As Integer) Alias \"SpxModFail\"\n"
                "End Module\n"
                "Object Acumulador Default Create \"SpxCntCreate\" Destroy \"SpxCntDestroy\"\n"
                "    Property Get Total() As Long Alias \"SpxCntGet\"\n"
                "    Sub Somar(Optional ByVal Delta As Long = 1) Alias \"SpxCntAdd\"\n"
                "End Object\n"
                "Object GlobalCnt Singleton Create \"SpxCntCreate\" Destroy \"SpxCntDestroy\"\n"
                "    Property Get Total() As Long Alias \"SpxCntGet\"\n"
                "    Sub Somar(Optional ByVal Delta As Long = 2) Alias \"SpxCntAdd\"\n"
                "End Object\n";
            auto plan=prepareIncludes("#Library \"ProtoMod.spx\"\n");
            auto decls=loadSpxLibraries(plan,paths);
            auto prog=compileSources(R"(Dim A As Long = Conta.Somar(Passo.Base)
Dim B As Long = Conta.Somar(Passo.Duplo, 7)
Acumulador.Somar()
Acumulador.Somar(4)
Dim Outro As New Acumulador
Outro.Somar(9)
GlobalCnt.Somar()
GlobalCnt.Somar(3)
Dim DefTot As Long = Acumulador.Total
Dim NewTot As Long = Outro.Total
Dim SingTot As Long = GlobalCnt.Total
On Error Resume Next
Conta.Falhar(6)
Dim ErrCode As Long = Err.Number
On Error GoTo 0
)","",&plan.initialization,{},resolver,decls);
            prog.nativeServices=windowsNativeServices();
            Runtime rt(std::move(prog));rt.cycle({});
            require(integer(rt,"a")==15&&integer(rt,"b")==27&&integer(rt,"deftot")==5&&integer(rt,"newtot")==9&&integer(rt,"singtot")==5&&integer(rt,"errcode")==6,
                    "real Win64 SPX DLL supports Module, Enum, Optional, Default, Singleton and spx_last_error");
            rt.finishObjects();
            error([&]{compileSources("Dim X As New GlobalCnt\n","",&plan.initialization,{},resolver,decls);},5);
        }
        // 4) SPX/1 Array ABI: zero-copy ByRef/ByVal numeric arrays (data, count) and As Long()/As String() returns
        {
            std::ofstream(spxDir/"ArrMod.spx")<<"SPX/1\nBinary \""<<dllName<<"\"\nStringCode UTF8\n"
                "Module Vetor\n"
                "    Sub Escalar(ByRef Dados() As Long, ByVal Fator As Long) Alias \"SpxArrScale\"\n"
                "    Function Somar(ByVal Dados() As Long) As Long Alias \"SpxArrSum\"\n"
                "    Function Gerar(ByVal N As Long) As Long() Alias \"SpxArrMakeLongs\"\n"
                "    Function Palavras(ByVal Prefixo As String) As String() Alias \"SpxArrMakeWords\"\n"
                "End Module\n";
            auto plan=prepareIncludes("#Library \"ArrMod.spx\"\n");
            auto decls=loadSpxLibraries(plan,paths);
            auto prog=compileSources(R"(Dim A(0 To 2) As Long
A(0) = 2 : A(1) = 3 : A(2) = 5
Vetor.Escalar(A(), 4)
Dim SomaInPlace As Long = Vetor.Somar(A())
Dim Vazio() As Long
Dim SomaVazio As Long = Vetor.Somar(Vazio())
Dim Gerados() As Long
Gerados = Vetor.Gerar(3)
Dim SomaGerados As Long = Vetor.Somar(Vetor.Gerar(4))
Dim GeradoVazio() As Long
GeradoVazio = Vetor.Gerar(0)
Dim TamVazio As Long = GeradoVazio.Length
Dim Pals() As String
Pals = Vetor.Palavras("ok")
Dim Pal0 As String = Pals(0)
Dim Pal1 As String = Pals(1)
)","",&plan.initialization,{},resolver,decls);
            prog.nativeServices=windowsNativeServices();
            Runtime rt(std::move(prog));rt.cycle({});
            require(integer(rt,"somainplace")==40&&integer(rt,"somavazio")==0&&integer(rt,"somagerados")==100&&
                    integer(rt,"tamvazio")==0&&text(rt,"pal0")=="ok-1"&&text(rt,"pal1")==u8"ok-ação",
                    "real Win64 SPX Array ABI supports zero-copy ByRef/ByVal (data,count), empty dynamic arrays, and As Long()/As String() returns");
            rt.finishObjects();
        }
    }
    std::cout<<"PASS: "<<checks<<" Declare/DLL checks (Win64 ABI, signed bits, ANSI/Unicode header storage, zero-copy ByRef, immediate returns, true aliases, Any/ByRef, LastDllError, lazy loading and native budget exclusion)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
