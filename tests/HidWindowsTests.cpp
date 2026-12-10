#include "Platform.Windows/WindowsHid.h"
#include <windows.h>
#include <algorithm>
#include <iostream>
#include <set>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
std::set<std::string> paths(const std::vector<HidDeviceInfo>& rows,int64_t vid=-1,int64_t pid=-1){std::set<std::string> result;for(const auto& row:rows)if(matchesHidFilter(row,vid,pid))result.insert(row.path);return result;}
}
int main(int argc,char** argv){try{
    auto service=windowsHidServices();auto all=service.list(-1,-1,{});require(std::is_sorted(all.begin(),all.end(),[](const auto& a,const auto& b){return a.path<b.path;}),"HID paths deterministically ordered");require(paths(all).size()==all.size(),"unique collection paths");
    for(const auto& row:all){require(!row.path.empty()&&!row.name.empty(),"collection path and display name");for(auto value:{row.vid,row.pid,row.usagePage,row.usage})require(value>=-1&&value<=65535,"numeric metadata ranges including unknown");}
    std::cout<<"Present HID collections: "<<all.size()<<"\n";
    auto known=std::find_if(all.begin(),all.end(),[](const auto& row){return row.vid>=0&&row.pid>=0;});
    if(known!=all.end())for(auto pair:std::vector<std::pair<int64_t,int64_t>>{{known->vid,-1},{-1,known->pid},{known->vid,known->pid},{0,0},{65535,65535}}){auto filtered=service.list(pair.first,pair.second,{});require(paths(filtered)==paths(all,pair.first,pair.second),"native VID/PID filters match full inventory");}
    for(auto pair:std::vector<std::pair<int64_t,int64_t>>{{-2,-1},{-1,65536}}){bool caught=false;try{service.list(pair.first,pair.second,{});}catch(const Error& e){caught=true;require(e.code==ErrorCode::InvalidArgument,"native invalid filter error");}require(caught,"native filter rejected");}
    DWORD before=0,after=0;require(GetProcessHandleCount(GetCurrentProcess(),&before),"initial process handle count");for(int i=0;i<5;++i)service.list(-1,-1,{});require(GetProcessHandleCount(GetCurrentProcess(),&after)&&after<=before+1,"enumeration releases metadata and SetupAPI handles");
    if(argc==2&&std::string(argv[1])=="--physical"){
        auto device=service.list(9025,32823,{});require(device.size()==5,"physical fixture exposes raw HID plus four controls");int raw=0,gamepads=0;
        for(const auto& row:device){require(row.vid==9025&&row.pid==32823,"fixture VID/PID exact");if(row.usagePage==65440&&row.usage==1)++raw;if(row.usagePage==1&&row.usage==4)++gamepads;std::cout<<row.name<<" | VID="<<row.vid<<" PID="<<row.pid<<" page="<<row.usagePage<<" usage="<<row.usage<<" | "<<row.path<<"\n";}
        require(raw==1&&gamepads==4,"metadata identifies each physical collection role");
        auto program=compile("Dim paths() As String\npaths=HID.Devices(0x2341,0x8037)\nDim n As Long=paths.Length\nDim raw As Long\nDim pads As Long\nDim path As String\nFor Each path In paths\nIf HID.UsagePage(path)=65440 And HID.Usage(path)=1 Then raw++\nIf HID.UsagePage(path)=1 And HID.Usage(path)=4 Then pads++\nNext path\n",[](const auto&,auto&){return false;});program.hidServices=service;Runtime runtime(std::move(program));runtime.cycle({});require(std::get<int64_t>(runtime.variables().at("n"))==5&&std::get<int64_t>(runtime.variables().at("raw"))==1&&std::get<int64_t>(runtime.variables().at("pads"))==4,"BASIC enumeration and metadata match physical device");
    }
    std::cout<<"PASS: "<<checks<<" Windows HID enumeration checks"<<(argc>1?" including physical BASIC filters":"")<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
