#include "Platform.Windows/WindowsHid.h"
#include "Platform.Windows/WindowsSerial.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected native HID error");}
std::string rawPath(){for(const auto& device:windowsHidServices().list(0x2341,0x8037,{}))if(device.usagePage==0xFFA0&&device.usage==1)return device.path;throw std::runtime_error("External DEVICE_TEST/1 Raw HID fixture not found");}
int64_t integer(const Runtime& r,const std::string& name){return std::get<int64_t>(r.variables().at(name));}
void physical(){
    auto path=rawPath();HidConfig metadata;metadata.path=path;metadata.access="Metadata";auto info=windowsHidServices().open(metadata,{});require(info->reports().inputBytes==65&&info->reports().outputBytes==65&&info->reports().featureBytes==3,"physical sizes include Windows report ID");error([&]{uint8_t bytes[65];info->read(bytes,sizeof(bytes),{});},5);info->close();
    std::string source="Dim paths() As String\nDim candidate As String\nDim path As String\nDim opened As Boolean\nDim rx(-5 To 127) As Byte\nDim tx(-5 To 127) As Byte\nDim small(63) As Byte\nDim n As Long\nDim written As Long\nDim available As Long\nDim code As Long\nDim inputBytes As Long\nDim outputBytes As Long\nDim featureBytes As Long\nDim featureSet As Long\nDim featureGet As Long\nDim featureCode As Long\nDim smallFeature(1) As Byte\nDim connected As Boolean\nDim os As Long\nIf System.Cycle=0 Then\npaths=HID.Devices(0x2341,0x8037)\nFor Each candidate In paths\nIf HID.UsagePage(candidate)=0xFFA0 And HID.Usage(candidate)=1 Then path=candidate\nNext candidate\nHID.Open(path)\ninputBytes=HID.InputReportLength\noutputBytes=HID.OutputReportLength\nfeatureBytes=HID.FeatureReportLength\nEndIf\nIf mode=6 Then HID.Open(path)\nIf mode=5 Then HID.Close()\nopened=HID.IsOpen\nIf opened Then\nconnected=HID.Connected\nos=HID.Error\nIf mode=1 Then written=HID.Write(tx(),2)\nIf mode=7 Then featureSet=HID.SetFeature(tx(),2)\nIf mode=8 Then featureGet=HID.GetFeature(rx(),2)\nIf mode=9 Or mode=10 Then\nOn Error Resume Next\nIf mode=9 Then HID.GetFeature(smallFeature())\nIf mode=10 Then HID.SetFeature(smallFeature())\nfeatureCode=Err.Number\nOn Error GoTo 0\nEndIf\nIf mode=0 Then n=HID.Read(rx(),2)\nIf mode=2 Then\nOn Error Resume Next\nn=HID.Read(small())\ncode=Err.Number\nOn Error GoTo 0\nEndIf\nIf connected Then available=HID.Available\nEndIf\n";
    auto program=compile(source,[](const std::string& n,PropertyInfo& p){if(n=="mode"){p.type=PropertyInfo::Number;return true;}return false;});program.hidServices=windowsHidServices();Runtime runtime(std::move(program));
    auto cycle=[&](int mode){runtime.cycle({{"mode",int64_t(mode)}});};cycle(3);
    require(integer(runtime,"inputbytes")==65&&integer(runtime,"outputbytes")==65&&integer(runtime,"featurebytes")==3,"BASIC obtains descriptor sizes on HID.Open");

    {
        uint8_t original[3]{};HidConfig cfg{path,"ReadWrite",64};auto native=windowsHidServices().open(cfg,{});
        require(native->reports().featureIds==std::vector<uint8_t>({0}),"physical Feature ID discovered from descriptor");require(native->getFeature(original,sizeof(original),{})==3,"read original external Feature value");
        native->close();
        cycle(9);require(integer(runtime,"featurecode")==9,"short BASIC GetFeature rejected");cycle(10);require(integer(runtime,"featurecode")==9,"short BASIC SetFeature rejected");
        // Two payload bytes cover 0..255 in both positions, including NUL/0x80/0xFF.
        for(int value=0;value<256;++value){
            uint8_t expected[3]={0,uint8_t(value),uint8_t(255-value)};
            runtime.withNativeBuffer("tx",[&](void* p,size_t n,size_t,const std::string&){std::memset(p,0xaa,n);std::memcpy(static_cast<uint8_t*>(p)+2,expected,3);});
            runtime.withNativeBuffer("rx",[](void* p,size_t n,size_t,const std::string&){std::memset(p,0xcc,n);static_cast<uint8_t*>(p)[2]=0;});
            cycle(7);cycle(8);require(integer(runtime,"featureset")==3&&integer(runtime,"featureget")==3,"physical BASIC Feature transfer returns descriptor size");
            runtime.withNativeBuffer("rx",[&](void* p,size_t n,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(b[0]==0xcc&&b[1]==0xcc&&std::equal(std::begin(expected),std::end(expected),b+2)&&std::all_of(b+5,b+n,[](uint8_t v){return v==0xcc;}),"physical Feature exact binary bytes, negative LBound, offset and preserved tail");});
            runtime.withNativeBuffer("tx",[&](void* p,size_t n,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(b[0]==0xaa&&b[1]==0xaa&&std::equal(std::begin(expected),std::end(expected),b+2)&&std::all_of(b+5,b+n,[](uint8_t v){return v==0xaa;}),"physical SetFeature source unchanged");});
            require(integer(runtime,"available")==0,"Feature transactions stay outside Input queue");
        }
        auto restore=windowsHidServices().open(cfg,{});require(restore->setFeature(original,sizeof(original),{})==3,"restore original external Feature value");
        uint8_t bad[3]={1,0xcc,0xcc};error([&]{restore->getFeature(bad,3,{});},5);error([&]{restore->setFeature(bad,3,{});},5);require(bad[0]==1&&bad[1]==0xcc&&restore->connected()&&restore->error()==0,"invalid native Feature IDs do not change buffer/session");restore->close();
        for(const auto& mode:{"Read","Write","Metadata"}){
            auto c=windowsHidServices().open(HidConfig{path,mode,64},{});uint8_t data[3]{};
            if(std::string(mode)=="Read")require(c->getFeature(data,3,{})==3,"Read mode supports GetFeature");else error([&]{c->getFeature(data,3,{});},5);
            if(std::string(mode)=="Write")require(c->setFeature(original,3,{})==3,"Write mode supports SetFeature");else error([&]{c->setFeature(data,3,{});},5);
            c->close();error([&]{c->getFeature(data,3,{});},52);error([&]{c->setFeature(data,3,{});},52);
        }
        std::cout<<"BASIC Feature: 256 Set/Get roundtrips, all byte values; modes/IDs/offsets/unchanged buffers passed\n";
    }
    for(int frame=0;frame<64;++frame){
        std::vector<uint8_t> expected(65);for(size_t i=1;i<65;++i)expected[i]=uint8_t(i*37+frame*11);
        runtime.withNativeBuffer("tx",[&](void* p,size_t count,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);std::memset(b,0xaa,count);std::memcpy(b+2,expected.data(),expected.size());});
        runtime.withNativeBuffer("rx",[](void* p,size_t count,size_t,const std::string&){std::memset(p,0xcc,count);});
        cycle(1);require(integer(runtime,"written")==65,"WriteHID enqueues one complete physical report");
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        if(frame==0){while(integer(runtime,"available")==0&&std::chrono::steady_clock::now()<deadline){std::this_thread::sleep_for(std::chrono::milliseconds(2));cycle(3);}runtime.withNativeBuffer("rx",[](void* p,size_t,size_t,const std::string&){static_cast<uint8_t*>(p)[2]=0;});cycle(8);require(integer(runtime,"featureget")==3&&integer(runtime,"available")==1,"GetFeature does not consume an already queued physical Input Report");cycle(2);require(integer(runtime,"code")==9&&integer(runtime,"available")==1,"undersized BASIC read does not consume physical input");}
        while(integer(runtime,"n")!=65&&std::chrono::steady_clock::now()<deadline){std::this_thread::sleep_for(std::chrono::milliseconds(2));cycle(0);}
        require(integer(runtime,"n")==65,"ReadHID receives one full echo report");
        runtime.withNativeBuffer("rx",[&](void* p,size_t count,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(b[0]==0xcc&&b[1]==0xcc&&std::equal(expected.begin(),expected.end(),b+2)&&std::all_of(b+67,b+count,[](uint8_t v){return v==0xcc;}),"physical report bytes/ID/offset/outside bytes exact");});
        cycle(0);require(integer(runtime,"n")==0,"empty ReadHID is nonblocking and returns zero");
    }
    std::cout<<"BASIC HID echo: 64 reports, 4096 payload bytes, all byte values; exact report boundaries\n";
    cycle(5);require(!truth(runtime.variables().at("opened")),"HID.Close called from BASIC");auto first=integer(runtime,"inputbytes");cycle(6);require(truth(runtime.variables().at("opened"))&&integer(runtime,"inputbytes")==first,"explicit reopen works");runtime.closeHidDevices();
    // A bounded queue overflow is reported, never a silently truncated report.
    HidConfig tiny;tiny.path=path;tiny.queueReports=1;auto overflow=windowsHidServices().open(tiny,{});uint8_t report[65]{};
    require(overflow->write(report,65,{})==65,"first overflow-test report queued");auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);while((overflow->available({})<1||overflow->pending({})!=0)&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    require(overflow->write(report,65,{})==65,"second overflow-test report queued");deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(overflow->connected()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));require(!overflow->connected()&&overflow->error()==ERROR_BUFFER_OVERFLOW,"RX queue overflow becomes explicit session failure");error([&]{overflow->read(report,65,{});},57);overflow->close();
    // Explicit mode selections do not fall back to other access rights.
    HidConfig readOnly;readOnly.path=path;readOnly.access="Read";auto r=windowsHidServices().open(readOnly,{});error([&]{r->write(report,65,{});},5);r->close();
    HidConfig writeOnly;writeOnly.path=path;writeOnly.access="Write";auto w=windowsHidServices().open(writeOnly,{});error([&]{w->read(report,65,{});},5);w->close();
    auto pending=windowsHidServices().open(HidConfig{path,"ReadWrite",64},{});std::this_thread::sleep_for(std::chrono::milliseconds(20));auto begin=std::chrono::steady_clock::now();pending->close();require(!pending->connected()&&std::chrono::steady_clock::now()-begin<std::chrono::seconds(2),"close cancels an empty pending overlapped read");
    auto disconnected=windowsHidServices().open(HidConfig{path,"ReadWrite",64},{});
    auto featureDisconnected=windowsHidServices().open(HidConfig{path,"Write",64},{});
    auto serials=windowsSerialServices().list({});std::vector<std::string> ports;for(const auto& s:serials)if(s.id.find("VID_2341&PID_8037&MI_00")!=std::string::npos)ports.push_back(s.name);require(ports.size()==1,"unambiguous external fixture serial control port");
    SerialConfig reset;reset.port=ports[0];reset.baud=1200;auto control=windowsSerialServices().open(reset,{});std::this_thread::sleep_for(std::chrono::milliseconds(150));control->line(true,false,{});
    deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);while(disconnected->connected()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));require(!disconnected->connected()&&disconnected->error()!=0,"pending HID read detects physical USB disconnect");std::cout<<"Physical disconnect Win32 code: "<<disconnected->error()<<"\n";
    require(featureDisconnected->connected()&&featureDisconnected->error()==0,"idle Write session has no pending Input to detect unplug");
    uint8_t featureOnRemoved[3]={0,0xcc,0x80};error([&]{featureDisconnected->setFeature(featureOnRemoved,3,{});},57);auto featureError=featureDisconnected->error();require(featureError!=0&&!featureDisconnected->connected()&&featureOnRemoved[0]==0&&featureOnRemoved[1]==0xcc&&featureOnRemoved[2]==0x80,"native SetFeature failure records Win32, fails session and preserves source");
    error([&]{featureDisconnected->setFeature(featureOnRemoved,3,{});},57);require(featureDisconnected->error()==featureError,"first Feature transport error persists");featureDisconnected->close();
    std::memset(report,0xcc,sizeof(report));error([&]{disconnected->read(report,sizeof(report),{});},57);require(std::all_of(std::begin(report),std::end(report),[](uint8_t v){return v==0xcc;}),"failed HID read does not mutate caller buffer");error([&]{disconnected->getFeature(report,3,{});},57);error([&]{disconnected->setFeature(report,3,{});},57);require(std::all_of(std::begin(report),std::end(report),[](uint8_t v){return v==0xcc;}),"disconnected Feature preserves caller data");control->close();disconnected->close();
    bool returned=false;deadline=std::chrono::steady_clock::now()+std::chrono::seconds(12);
    while(!returned&&std::chrono::steady_clock::now()<deadline){for(const auto& row:windowsHidServices().list(0x2341,0x8037,{}))if(row.path==path&&row.usagePage==0xFFA0&&row.usage==1)returned=true;if(!returned)std::this_thread::sleep_for(std::chrono::milliseconds(30));}
    require(returned,"same physical collection returned after bootloader timeout");std::this_thread::sleep_for(std::chrono::milliseconds(150));auto reopened=windowsHidServices().open(HidConfig{path,"ReadWrite",64},{});std::memset(report,0,sizeof(report));require(reopened->write(report,sizeof(report),{})==65,"explicit reopen can transmit again");uint8_t echo[65]{};size_t n=0;deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!n&&std::chrono::steady_clock::now()<deadline){n=reopened->read(echo,sizeof(echo),{});if(!n)std::this_thread::sleep_for(std::chrono::milliseconds(2));}require(n==65&&std::equal(std::begin(report),std::end(report),std::begin(echo)),"echo resumes after explicit reopen");reopened->close();
    std::cout<<"Physical HID sizes, modes, queue overflow and close/reopen/cancellation passed\n";
}
}
int main(int argc,char** argv){try{
    auto service=windowsHidServices();for(const auto& config:std::vector<HidConfig>{{"","readwrite",64},{"x","bad",64},{"x","readwrite",0},{"x","readwrite",4097}})error([&]{service.open(config,{});},5);
    error([&]{service.open(HidConfig{"\\\\?\\hid#ScriptPIE_missing_device_1942","metadata",64},{});},57);
    auto all=service.list(-1,-1,{});bool checked=false;
    for(const auto& device:all){try{auto connection=service.open(HidConfig{device.path,"metadata",64},{});require(connection->connected(),"metadata connection opened");auto sizes=connection->reports();require(sizes.inputBytes<=65535&&sizes.outputBytes<=65535&&sizes.featureBytes<=65535,"descriptor sizes in Windows range");connection->close();require(!connection->connected(),"metadata connection closed");checked=true;break;}catch(const Error& e){if(e.code!=ErrorCode::DeviceIo)throw;}}
    std::cout<<"Metadata-capable HID present: "<<(checked?"yes":"no")<<"\n";
    if(argc==2&&std::string(argv[1])=="--physical")physical();
    std::cout<<"PASS: "<<checks<<" Windows HID session checks"<<(argc>1?" including physical BASIC I/O":"")<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
