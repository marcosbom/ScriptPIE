#include "Core/Hid.h"
#include <chrono>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const std::string& message){++checks;if(!ok)throw std::runtime_error(message);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected HID error");}
struct State {
    std::vector<HidDeviceInfo> rows{
        {"path-b","Gamepad","Arduino LLC","SERIAL",9025,32823,1,4},
        {"path-a","Raw HID","Arduino LLC","SERIAL",9025,32823,65440,1},
        {"path-c","Other product","Vendor","SERIAL2",9025,32822,1,4},
        {"path-d","Other vendor","Logitech","",1133,50475,1,2},
        {"path-e","Zero IDs","","",0,0,0,0},
        {"path-f","Unknown IDs","","",-1,-1,-1,-1},
        {"path-a","Raw HID","Arduino LLC","SERIAL",9025,32823,65440,1}};
    std::vector<std::pair<int64_t,int64_t>> calls;bool fail=false;
};
HidServices services(const std::shared_ptr<State>& state){return {[state](int64_t vid,int64_t pid,Location at){state->calls.emplace_back(vid,pid);if(state->fail)throw Error(at,"Enumeration failed (Windows 5).",ErrorCode::DeviceIo);return state->rows;}};}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="refresh"){info.type=PropertyInfo::Boolean;return true;}return name=="dynamicvid"||name=="dynamicpath";}
Runtime script(const std::string& source,const std::shared_ptr<State>& state,const std::string& routines={}){auto p=compile(source,routines,resolver);p.hidServices=services(state);return Runtime(std::move(p));}
int64_t integer(const Runtime& r,const std::string& name){return std::get<int64_t>(r.variables().at(name));}
std::string text(const Runtime& r,const std::string& name){return pie::display(r.variables().at(name));}
}
int main(){try{
    struct Case {const char* call;int64_t vid,pid,count;};
    for(const auto& test:std::vector<Case>{{"HID.Devices()",-1,-1,6},{"HID.Devices(,)",-1,-1,6},{"HID.Devices(-1,-1)",-1,-1,6},{"HID.Devices(9025)",9025,-1,3},{"HID.Devices(9025,)",9025,-1,3},{"HID.Devices(,32823)",-1,32823,2},{"HID.Devices(-1,32823)",-1,32823,2},{"HID.Devices(0x2341,0x8037)",9025,32823,2},{"HID.Devices(9025,32823)",9025,32823,2},{"HID.Devices(9025,32822)",9025,32822,1},{"HID.Devices(1133,32823)",1133,32823,0},{"HID.Devices(0,0)",0,0,1},{"HID.Devices(0)",0,-1,1},{"HID.Devices(,0)",-1,0,1},{"HID.Devices(65535,65535)",65535,65535,0}}){
        auto state=std::make_shared<State>();auto r=script("Dim items() As String\nitems="+std::string(test.call)+"\nDim count As Long=items.Length\n",state);r.cycle({});require(integer(r,"count")==test.count,"independent VID/PID filters including zero and wildcards");require(state->calls==std::vector<std::pair<int64_t,int64_t>>{{test.vid,test.pid}},"filters forwarded to backend once");
    }
    {
        auto state=std::make_shared<State>();
        auto r=script("Dim items() As String\nDim path As String\nDim game As String\nDim name As String\nDim nameUpper As String\nDim maker As String\nDim serialNum As String\nDim vid As Long\nDim pid As Long\nDim page As Long\nDim usage As Long\nDim missingName As String\nDim missingVid As Long\nDim kind As String\nDim vt As Long\nIf System.Cycle=0 Then\nitems=HID.Devices(9025,32823)\npath=items(0)\ngame=items(1)\nname=HID.Name(path)\nnameUpper=HID.Name(\"PATH-A\")\nmaker=HID.Manufacturer(path)\nserialNum=HID.SerialNumber(path)\nvid=HID.VID(path)\npid=HID.PID(path)\npage=HID.UsagePage(path)\nusage=HID.Usage(path)\nmissingName=HID.Name(\"path-missing\")\nmissingVid=HID.VID(\"path-missing\")\nkind=TypeName(HID)\nvt=VarType(HID)\nEndIf\n",state);
        r.cycle({});
        require(text(r,"path")=="path-a"&&text(r,"game")=="path-b","sorted paths and distinct same-device collections");
        require(text(r,"name")=="Raw HID"&&text(r,"nameupper")=="Raw HID"&&text(r,"maker")=="Arduino LLC"&&text(r,"serialnum")=="SERIAL","string metadata and case-insensitive path lookup");
        require(integer(r,"vid")==9025&&integer(r,"pid")==32823&&integer(r,"page")==65440&&integer(r,"usage")==1,"numeric metadata");
        require(text(r,"missingname").empty()&&integer(r,"missingvid")==-1,"unknown path returns empty string or -1");
        require(text(r,"kind")=="HID"&&integer(r,"vt")==9,"TypeName and VarType for HID");
        require(state->calls.size()==1,"metadata lookups reuse same snapshot");
        r.cycle({});require(state->calls.size()==1,"cycle 0 guard does not re-enumerate every cycle");
    }
    for(const auto& name:{"Name","Manufacturer","SerialNumber","VID","PID","UsagePage","Usage"}){
        auto state=std::make_shared<State>();auto r=script("Debug.Print(HID."+std::string(name)+"(\"path-a\"))\n",state);r.cycle({});require(state->calls==std::vector<std::pair<int64_t,int64_t>>{{-1,-1}},"first metadata lookup obtains unfiltered snapshot lazily");
    }
    for(const auto& filters:{"-2","65536","-9223372036854775808","9223372036854775807",",-2",",65536","9025,65536"}){
        auto state=std::make_shared<State>();auto r=script("Dim items() As String\nitems=HID.Devices("+std::string(filters)+")\n",state);error([&]{r.cycle({});},5);require(state->calls.empty(),"invalid filter rejected before enumeration");
    }
    for(const auto& call:{"Dim a() As String\na=HID.Devices(True)","Dim a() As String\na=HID.Devices(1.0)","Dim a() As String\na=HID.Devices(\"2341\")","Dim a() As String\na=HID.Devices(,False)","HID.Name(1)","HID.VID(1)","HID.UsagePage(True)"})error([&]{compile(call,resolver);},13);
    for(const auto& call:{"Dim a() As String\na=HID.Devices(1,2,3)","HID.Devices()","HID.Name()","HID.Name(,)","HID.VID(,\"path-a\")","HID.Unknown()"})error([&]{compile(call,resolver);},5);
    for(const auto& legacy:{"Dim n As Long=ListHID()","Dim s As String=HIDPath(1)","Dim s As String=HIDName(1)","Dim v As Long=HIDVID(1)"})error([&]{compile(legacy,resolver);},5);
    {
        auto state=std::make_shared<State>();auto r=script("Dim items() As String\nitems=HID.Devices(dynamicvid)\n",state);error([&]{r.cycle({{"dynamicvid",1.0}});},13);require(state->calls.empty(),"dynamic Double filter is not an integer");
        auto badPath=script("Dim n As String=HID.Name(dynamicpath)\n",state);error([&]{badPath.cycle({{"dynamicpath",true}});},13);
    }
    {
        auto state=std::make_shared<State>();
        auto r=script("Dim items() As String\nDim name As String\nIf refresh Then items=HID.Devices(9025,32823)\nname=HID.Name(\"path-a\")\n",state);
        r.cycle({{"refresh",true}});state->rows.clear();r.cycle({{"refresh",false}});
        require(text(r,"name")=="Raw HID"&&state->calls.size()==1,"physical changes do not mutate existing snapshot");
        r.cycle({{"refresh",true}});require(text(r,"name").empty()&&state->calls.size()==2,"successful zero-result refresh replaces snapshot");
    }
    for(bool providerFailure:{false,true}){
        auto state=std::make_shared<State>();
        auto r=script("Dim items() As String\nDim code As Long\nDim name As String\nIf System.Cycle=0 Then items=HID.Devices(9025,32823)\nIf refresh Then\nOn Error Resume Next\nitems=HID.Devices("+std::string(providerFailure?"9025,32823":"65536")+")\ncode=Err.Number\nEndIf\nname=HID.Name(\"path-b\")\n",state);
        r.cycle({{"refresh",false}});state->fail=providerFailure;r.cycle({{"refresh",true}});
        require(integer(r,"code")==int64_t(providerFailure?57:5)&&text(r,"name")=="Gamepad","failed enumeration preserves previous snapshot and participates in On Error");
    }
    {
        auto state=std::make_shared<State>();
        auto r=script("Dim items() As String\nitems=HID.Devices(0,0)\nDim serialNum As String=HID.SerialNumber(items(0))\nDim vid As Long=HID.VID(items(0))\nDim page As Long=HID.UsagePage(items(0))\n",state);
        r.cycle({});require(text(r,"serialnum").empty()&&integer(r,"vid")==0&&integer(r,"page")==0,"missing text distinct from numeric zero");
        auto unknown=script("Dim items() As String\nitems=HID.Devices()\nDim vid As Long=HID.VID(\"path-f\")\nDim usage As Long=HID.Usage(\"path-f\")\n",state);
        unknown.cycle({});require(integer(unknown,"vid")==-1&&integer(unknown,"usage")==-1,"unknown numeric metadata stays explicit");
    }
    {
        auto state=std::make_shared<State>();state->rows.resize(1);state->rows[0].name="ação €";
        auto r=script("Option String Code ANSI\nDim name As String=HID.Name(\"path-b\")\n",state);
        r.cycle({});require(text(r,"name")=="ação €","metadata follows strict script String Code");
        state->rows[0].name="😀";auto bad=script("Option String Code ANSI\nDim name As String=HID.Name(\"path-b\")\n",state);
        error([&]{bad.cycle({});},1005);
    }
    {
        auto state=std::make_shared<State>();
        auto r=script("Dim order As Long\nDim items() As String\nitems=HID.Devices(Vendor(),Product())\nDim n As Long=items.Length\n",state,"Function Vendor() As Long\norder=order*10+1\nReturn 9025\nEnd Function\nFunction Product() As Long\norder=order*10+2\nReturn 32823\nEnd Function\n");
        r.cycle({});require(integer(r,"order")==12&&integer(r,"n")==2,"filter expressions evaluated left to right");
    }
    {
        auto state=std::make_shared<State>();
        auto inst=script("Dim disp As New HID\nDim items() As String\nitems=disp.Devices(9025,32823)\nDim raw As Long\nDim p As String\nFor Each p In items\nIf disp.UsagePage(p)=65440 And disp.Usage(p)=1 Then raw++\nNext p\n",state);
        inst.cycle({});require(integer(inst,"raw")==1,"independent HID instance enumerates and queries metadata via For Each");
        auto uninit=script("Dim disp As HID\nDim items() As String\nitems=disp.Devices()\n",state);
        error([&]{uninit.cycle({});},91);
    }
    {
        auto p=compile("Dim items() As String\nitems=HID.Devices()\n",resolver);Runtime r(std::move(p));error([&]{r.cycle({});},91);
        auto slow=compile("Dim items() As String\nitems=HID.Devices()\nDim complete As Boolean=True\n",resolver);slow.hidServices.list=[](int64_t,int64_t,Location){std::this_thread::sleep_for(std::chrono::milliseconds(25));return std::vector<HidDeviceInfo>{};};Runtime native(std::move(slow));native.cycle({});require(truth(native.variables().at("complete")),"native enumeration excluded from 15 ms BASIC deadline");
    }
    std::cout<<"PASS: "<<checks<<" HID enumeration checks (VID/PID filters, optional slots, snapshots, metadata, types, errors, encoding and native time)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
