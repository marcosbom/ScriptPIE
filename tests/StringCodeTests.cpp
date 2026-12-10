#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include <cstring>
#include <functional>
#include <iostream>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="go"){info.type=PropertyInfo::Boolean;return true;}if(name=="input.text")return true;return false;}
Runtime script(const std::string& main,const std::string& routines={}){return Runtime(compile(main,routines,resolver));}
int64_t integer(const Runtime& r,const char* name){return std::get<int64_t>(r.variables().at(name));}
void error(const std::function<void()>& action,int code,int document=0,int line=1){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());require(e.where.document==document&&e.where.line==line,"String diagnostic document/line");}require(caught,"expected String error");}
void layout(const StringValue& value,size_t bytes,size_t width){uint32_t prefix=0;std::memcpy(&prefix,value.data()-4,4);require(prefix==bytes&&value.size()==bytes,"DWORD byte length immediately precedes payload");require(value.unitWidth()==width&&value.length()==bytes/width,"stored unit/byte length");require(value.data()[bytes]==0&&(width==1||value.data()[bytes+1]==0),"terminal NUL outside counted payload");}
}
int main(){try{
    require(compile("",resolver).stringCode==StringCode::Unicode,"Unicode is default");
    for(const auto& mode:{"ANSI","Unicode"}){
        auto code=std::string(mode)=="ANSI"?StringCode::Ansi:StringCode::Unicode;size_t width=code==StringCode::Ansi?1:2;
        auto p=compile("Option String Code "+std::string(mode)+"\n",resolver);require(p.hasStringCode&&p.stringCode==code,"only public storage pattern selected");
        auto text=encodeString("ação€",code);layout(text,5*width,width);require(stringToUtf8(text,code)=="ação€","source UTF-8 converted to selected stored units");
        auto r=script("Option String Code "+std::string(mode)+"\nConst K As String=(String)42\nDim s As String=\"AB\" & vbNullChar & \"CD\"\nDim n As Long=Len(s)\nDim b As Long=LenB(s)\nDim c As String=Mid(s,4,2)\nDim z As String=K & (String)True\n");r.cycle({});require(integer(r,"n")==5&&integer(r,"b")==int64_t(5*width),"embedded NUL does not change logical length");require(display(r.variables().at("c"))=="CD"&&display(r.variables().at("z"))=="42True","slices, casts and constants use selected representation");layout(std::get<StringValue>(r.variables().at("s")),5*width,width);
        auto routines="Option String Code "+std::string(mode)+"\nSub Append(ByRef s As String, Optional ByVal suffix As String=\"!\")\ns=s & suffix\nEnd Sub\n";
        auto calls=script("Dim s As String=\"ação\"\nAppend(s)\nDim n As Long=Len(s)\nDim b As Long=LenB(s)\n",routines);calls.cycle({});require(integer(calls,"n")==5&&integer(calls,"b")==int64_t(5*width),"Option in routines applies to both tabs and Optional/ByRef");
        // A real mutable variable is borrowed, with no per-parameter String copy.
        std::string source="Option String Code "+std::string(mode)+"\nDim s As String=Space(8)\nDim copy As String=s\nDim n As Long\nDim b As Long\nDim last As Long\nIf go Then\nTouch(s)\nn=Len(s)\nb=LenB(s)\nlast=Err.LastDllError\nEndIf\n";
        auto native=compile(source,"Declare "+std::string(mode)+" Sub Touch Lib \"probe.dll\" (ByRef s As String)\n",resolver);void* expected=nullptr;bool invoked=false;
        native.nativeServices.call=[&](const Routine&,std::vector<NativeArgument>& args,StringCode actual,Location,NativeOutcome& outcome)->Value{invoked=true;require(actual==code&&args[0].data==expected,"DLL receives current variable payload pointer directly");uint32_t prefix;std::memcpy(&prefix,static_cast<uint8_t*>(args[0].data)-4,4);require(prefix==8*width&&args[0].bytes==8*width,"native payload prefix/capacity");auto data=static_cast<uint8_t*>(args[0].data);std::memset(data,0,3*width);data[0]='X';data[2*width]='Y';outcome.lastError=1234;outcome.captured=true;return int64_t(0);};
        Runtime direct(std::move(native));direct.cycle({{"go",false}});direct.withNativeBuffer("s",[&](void* data,size_t count,size_t stride,const std::string& type){expected=data;require(count==8&&stride==width&&type=="string","native view reports String units");});direct.cycle({{"go",true}});require(invoked&&integer(direct,"n")==8&&integer(direct,"b")==int64_t(8*width)&&integer(direct,"last")==1234,"DLL internal NUL preserves header/Len/LenB/LastDllError");require(display(direct.variables().at("copy"))==std::string(8,' '),"String assignment has value semantics across direct mutation");auto& changed=std::get<StringValue>(direct.variables().at("s"));require(changed[0]=='X'&&changed[width]==0&&changed[2*width]=='Y',"data beyond a new DLL terminator remains stored");layout(changed,8*width,width);
        for(bool byRef:{false,true}){
            auto prog=compile("Option String Code "+std::string(mode)+"\nDim s As String=Space(8)\nF(s,s)\nDim n As Long=Len(s)\n","Declare "+std::string(mode)+" Sub F Lib \"probe.dll\" ("+(byRef?"ByRef":"ByVal")+" a As String, "+(byRef?"ByRef":"ByVal")+" b As String)\n",resolver);
            prog.nativeServices.call=[&](const Routine&,std::vector<NativeArgument>& args,StringCode,Location,NativeOutcome&)->Value{require((args[0].data==args[1].data)==byRef,"ByRef repeated variable aliases; ByVal arguments are independent");static_cast<uint8_t*>(args[0].data)[0]='Q';return int64_t(0);};Runtime rr(std::move(prog));rr.cycle({});require(integer(rr,"n")==8&&std::get<StringValue>(rr.variables().at("s"))[0]==(byRef?'Q':' '),"ByVal does not change caller storage");
        }
        auto arr=compile("Option String Code "+std::string(mode)+"\nDim names(-2 To 0) As String\nnames(-2)=Space(8)\nRelay(names(-2))\nDim n As Long=Len(names(-2))\n","Declare "+std::string(mode)+" Sub F Lib \"probe.dll\" (ByRef s As String)\nSub Relay(ByRef s As String)\nF(s)\nEnd Sub\n",resolver);arr.nativeServices.call=[](const Routine&,std::vector<NativeArgument>& args,StringCode,Location,NativeOutcome&)->Value{static_cast<uint8_t*>(args[0].data)[0]='R';return int64_t(0);};Runtime ar(std::move(arr));ar.cycle({});require(integer(ar,"n")==8&&std::get<StringValue>(ar.arraySnapshots().at("names").elements[0])[0]=='R',"String array element/forwarded ByRef exposes original payload");
    }
    for(int b=0;b<256;++b){auto raw=StringValue::bytes(std::string(1,char(b)),StringCode::Ansi);layout(raw,1,1);auto utf=stringToUtf8(raw,StringCode::Ansi);require(encodeString(utf,StringCode::Ansi)==raw,"all 256 ANSI byte values retain storage including controls/NUL");}
    for(uint16_t unit:std::vector<uint16_t>{0,1,127,128,255,256,0x20AC,0xD800,0xDC00,0xFFFF}){std::string raw(2,0);std::memcpy(raw.data(),&unit,2);auto s=StringValue::bytes(raw,StringCode::Unicode);layout(s,2,2);require(s.str()==raw,"all tested Unicode units are stored without reinterpretation");}
    auto astral=script("Dim s As String=\"ação😀\"\nDim n As Long=Len(s)\nDim b As Long=LenB(s)\nDim half As String=Right(s,1)\nDim pair As String=Right(s,2)\n");astral.cycle({});require(integer(astral,"n")==6&&integer(astral,"b")==12,"Unicode counts UTF-16 units, not code points");require(display(astral.variables().at("pair"))=="😀"&&std::get<StringValue>(astral.variables().at("half")).size()==2,"BASIC slicing uses 16-bit units including a surrogate half");require(!display(astral.variables().at("half")).empty(),"UI can display isolated units without corrupting stored data");
    auto shown=script("Dim half As String=Right(\"😀\",1)\nDebug.Print(half)\n");auto logged=shown.cycle({});
    require(logged.logs.size()==1&&logged.logs[0]=="�"&&std::get<StringValue>(shown.variables().at("half")).size()==2,"Debug.Print presents isolated UTF-16 unit without changing storage or stopping execution");
    for(const auto& old:{"ASCII","CP1252","UTF8","UTF-8","UTF-16"})error([&]{compile("Option String Code "+std::string(old)+"\n",resolver);},5);
    error([]{compile("Option String Code ANSI\n","Option String Code Unicode\n",resolver);},5,1,1);
    for(const auto& mode:{"ANSI","Unicode"}){auto other=std::string(mode)=="ANSI"?"Unicode":"ANSI";error([&]{compile("Option String Code "+std::string(mode)+"\n","Declare "+std::string(other)+" Sub F Lib \"x.dll\" (s As String)\n",resolver);},1005,1,1);error([&]{compile("Option String Code "+std::string(mode)+"\nDim s As String="+(std::string(mode)=="ANSI"?"UnicodePtrToString":"AnsiPtrToString")+"(0)\n",resolver);},1005,0,2);}
    error([]{compile("Dim s As String\ns=s.Right(2)\n",resolver);},5,0,2);
    error([]{compile("Option String Code ANSI\nDim s As String=\"😀\"\n",resolver);},1005,0,2);
    auto host=script("Option String Code ANSI\nDim s As String=input.text\nDim b As Long=LenB(s)\n");host.cycle({{"input.text",std::string("ação")}});require(integer(host,"b")==4,"UTF-8 host transport converted once to ANSI");
    std::cout<<"PASS: "<<checks<<" ANSI/Unicode storage checks (DWORD header, NULs, UTF-16 units, direct DLL pointers, aliasing, value semantics and compile patterns)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
