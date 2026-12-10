#include "Core/Hid.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected HID session error");}
struct State {HidConfig config;HidReportInfo info;bool closed=false,failed=false,loseDuringFeature=false;int closes=0,gets=0,sets=0,delay=0;std::map<uint8_t,std::vector<uint8_t>> features;std::deque<std::vector<uint8_t>> rx,tx;};
struct Factory {HidReportInfo info{3,4,5,{0,1},{0,2},{}};std::vector<std::shared_ptr<State>> opened;bool fail=false;};
class Fake final:public HidConnection {
    std::shared_ptr<State> state;
    void check(Location at){if(state->failed)throw Error(at,"Device disconnected (Windows 1167).",ErrorCode::DeviceIo);}
    void access(bool input,Location at){check(at);if(state->config.access=="metadata"||(input&&state->config.access=="write")||(!input&&state->config.access=="read"))throw Error(at,"Access mode mismatch.");}
public:
    explicit Fake(std::shared_ptr<State> value):state(std::move(value)){}
    ~Fake()override{close();}
    const HidReportInfo& reports()const noexcept override{return state->info;}
    bool connected()const noexcept override{return !state->closed&&!state->failed;}
    uint32_t error()const noexcept override{return state->failed?1167:0;}
    size_t available(Location at)override{access(true,at);return state->rx.size();}
    size_t pending(Location at)override{access(false,at);return state->tx.size();}
    size_t read(uint8_t* data,size_t bytes,Location at)override{access(true,at);if(bytes<state->info.inputBytes)throw Error(at,"Small buffer.",ErrorCode::Subscript);if(state->rx.empty())return 0;auto count=state->rx.front().size();std::memcpy(data,state->rx.front().data(),count);state->rx.pop_front();return count;}
    size_t write(const uint8_t* data,size_t bytes,Location at)override{access(false,at);if(state->tx.size()>=size_t(state->config.queueReports))return 0;state->tx.emplace_back(data,data+bytes);return bytes;}
    size_t getFeature(uint8_t* data,size_t bytes,Location at)override{access(true,at);++state->gets;if(state->loseDuringFeature){state->failed=true;check(at);}if(state->delay)std::this_thread::sleep_for(std::chrono::milliseconds(state->delay));auto id=data[0];auto found=state->features.find(id);if(found==state->features.end())std::memset(data,0,bytes);else std::memcpy(data,found->second.data(),bytes);data[0]=id;return bytes;}
    size_t setFeature(const uint8_t* data,size_t bytes,Location at)override{access(false,at);++state->sets;if(state->loseDuringFeature){state->failed=true;check(at);}if(state->delay)std::this_thread::sleep_for(std::chrono::milliseconds(state->delay));state->features[data[0]]=std::vector<uint8_t>(data,data+bytes);return bytes;}
    void close()noexcept override{if(!state->closed){state->closed=true;++state->closes;state->rx.clear();state->tx.clear();}}
};
class DummySerial final:public SerialPort {
    bool closed_=false;
public:
    bool connected()const noexcept override{return !closed_;}uint32_t error()const noexcept override{return 0;}
    size_t available(Location)override{return 0;}size_t pending(Location)override{return 0;}
    size_t read(uint8_t*,size_t,Location)override{return 0;}size_t write(const uint8_t*,size_t n,Location)override{return n;}
    void line(bool,bool,Location)override{}void close()noexcept override{closed_=true;}
};
HidServices services(const std::shared_ptr<Factory>& factory){HidServices result;result.open=[factory](const HidConfig& config,Location at){if(factory->fail)throw Error(at,"Open failed (Windows 5).",ErrorCode::DeviceIo);auto state=std::make_shared<State>();state->config=config;state->info=factory->info;factory->opened.push_back(state);return std::make_shared<Fake>(state);};return result;}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="go"){info.type=PropertyInfo::Boolean;return true;}return false;}
Runtime script(const std::string& source,const std::shared_ptr<Factory>& factory,const std::string& routines={}){auto p=compile(source,routines,resolver);p.hidServices=services(factory);return Runtime(std::move(p));}
int64_t integer(const Runtime& r,const std::string& name){return std::get<int64_t>(r.variables().at(lower(name)));}
std::string text(const Runtime& r,const std::string& name){return pie::display(r.variables().at(lower(name)));}
const std::string opened="If System.Cycle=0 Then HID.Open(\"path\")\n";
}
int main(){try{
    {
        auto f=std::make_shared<Factory>();
        auto r=script("Dim beforeOpen As Boolean=HID.IsOpen\nDim beforeConn As Boolean=HID.Connected\nDim beforeLen As Long=HID.InputReportLength\nHID.Open(\"path\")\nDim isOpen As Boolean=HID.IsOpen\nDim input As Long=HID.InputReportLength\nDim output As Long=HID.OutputReportLength\nDim feature As Long=HID.FeatureReportLength\nDim connected As Boolean=HID.Connected\nDim os As Long=HID.Error\nDim access As String=HID.Access\nDim path As String=HID.Path\nDim q As Long=HID.QueueReports\n",f);
        r.cycle({});
        require(!truth(r.variables().at("beforeopen"))&&!truth(r.variables().at("beforeconn"))&&integer(r,"beforelen")==0,"closed read-only properties return defaults safely");
        require(truth(r.variables().at("isopen"))&&integer(r,"input")==3&&integer(r,"output")==4&&integer(r,"feature")==5,"independent descriptor lengths discovered on open");
        require(f->opened[0]->config.access=="readwrite"&&f->opened[0]->config.queueReports==64&&text(r,"access")=="ReadWrite"&&text(r,"path")=="path"&&integer(r,"q")==64,"default mode and queue prepared");
        require(truth(r.variables().at("connected"))&&integer(r,"os")==0,"open status");
        auto watched=r.inspectedVariables();
        require(watched.count("hid.isopen")&&truth(watched.at("hid.isopen"))&&std::get<int64_t>(watched.at("hid.inputreportlength"))==3&&pie::display(watched.at("hid.access"))=="ReadWrite","Watch snapshots default HID properties");
        r.closeHidDevices();require(f->opened[0]->closed&&f->opened[0]->closes==1,"execution cleanup closes HID");
    }
    {
        auto f=std::make_shared<Factory>();
        {
            auto r=script("HID.Path=\"ação\"\nHID.Access=\"rEaD\"\nHID.QueueReports=2\nHID.Open()\nDim access As String=HID.Access\n",f);
            r.cycle({});
            require(f->opened[0]->config.path=="ação"&&f->opened[0]->config.access=="read"&&f->opened[0]->config.queueReports==2&&text(r,"access")=="Read","property-configured open and canonical access");
        }
        require(f->opened[0]->closed,"Runtime destruction closes connection");
        auto cp=script("Option String Code ANSI\nHID.Open(\"ação\")\n",f);cp.cycle({});require(f->opened.back()->config.path=="ação","path converted from script encoding to UTF-8 service");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script("HID.Open(\"path\")\nDim c1 As Long\nDim c2 As Long\nDim c3 As Long\nOn Error Resume Next\nHID.Path=\"other\"\nc1=Err.Number\nHID.Access=\"Read\"\nc2=Err.Number\nHID.QueueReports=8\nc3=Err.Number\n",f);
        r.cycle({});require(integer(r,"c1")==5&&integer(r,"c2")==5&&integer(r,"c3")==5,"mutating config properties while open throws error 5");
    }
    for(const auto& args:{"\"\"","\"a\" & Chr(0) & \"b\"","\"p\",\"bad\"","\"p\",,0","\"p\",,-1","\"p\",,4097"}){
        auto f=std::make_shared<Factory>();auto r=script("HID.Open("+std::string(args)+")\n",f);error([&]{r.cycle({});},5);require(f->opened.empty(),"invalid open config rejected before backend");
    }
    for(const auto& stmt:{"HID.Path=\"a\" & Chr(0) & \"b\"","HID.Access=\"bad\"","HID.QueueReports=0","HID.QueueReports=4097"}){
        auto f=std::make_shared<Factory>();auto r=script(std::string(stmt)+"\n",f);error([&]{r.cycle({});},5);
    }
    for(const auto& source:{"HID.Open(1)","HID.Open(\"p\",1)","HID.Open(\"p\",,1.0)","Dim b(3) As Integer\nHID.Read(b())","HID.Read(\"data\")","HID.Write(\"data\")","Dim b As Byte\nHID.Write(b)","Dim b(3) As Byte\nHID.Read(b(),0.0)","HID.Path=1","HID.Access=1","HID.QueueReports=\"64\""})error([&]{compile(source,resolver);},13);
    for(const auto& source:{"HID.Read()","HID.Write()","Dim v As Long=HID.Open(\"p\")","Dim v As Long=HID.Close()","HID.IsOpen=True","HID.Connected=True","HID.InputReportLength=8","HID=Nothing","Dim HID As Long","OpenHID(\"p\")","CloseHID(1)","Dim b(3) As Byte\nReadHID(1,b())","Dim b(3) As Byte\nGetHIDFeature(1,b())","Dim ok As Boolean=HIDConnected(1)"})error([&]{compile(source,resolver);},5);
    {
        error([&]{compile("Dim T As New Thread\nT.Execute = AddressOf W\n","Function W(ByVal X As Long) As Long\nHID.Open(\"p\")\nReturn X\nEnd Function\n",resolver);},5);
        error([&]{compile("Dim T As New Thread\nT.Execute = AddressOf W\n","Function W(ByVal X As Long) As Long\nDim d As New HID\nReturn X\nEnd Function\n",resolver);},5);
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script(opened+"Dim data(-3 To 4) As Byte\nDim n As Long\nDim available As Long\nIf go Then\navailable=HID.Available\nn=HID.Read(data(),2)\nEndIf\n",f);
        r.cycle({{"go",false}});r.withNativeBuffer("data",[](void* data,size_t count,size_t,const std::string&){std::memset(data,0xcc,count);});
        f->opened[0]->rx.push_back({0,0xff,0x80});r.cycle({{"go",true}});
        auto b=r.arraySnapshots().at("data");
        require(integer(r,"available")==1&&integer(r,"n")==3&&f->opened[0]->rx.empty(),"one input report consumed atomically");
        require(std::get<int64_t>(b.elements[0])==0xcc&&std::get<int64_t>(b.elements[2])==0&&std::get<int64_t>(b.elements[3])==255&&std::get<int64_t>(b.elements[4])==128&&std::get<int64_t>(b.elements[5])==0xcc,"binary report offset relative to LBound preserves outside bytes");
        r.cycle({{"go",true}});require(integer(r,"n")==0,"empty read returns zero");
    }
    for(const auto& offset:{"-1","3","9223372036854775807"}){
        auto f=std::make_shared<Factory>();auto r=script(opened+"Dim data(4) As Byte\nIf go Then HID.Read(data(),"+offset+")\n",f);
        r.cycle({{"go",false}});f->opened[0]->rx.push_back({0,1,2});error([&]{r.cycle({{"go",true}});},9);require(f->opened[0]->rx.size()==1,"bad read range does not consume a report");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script("If System.Cycle=0 Then HID.Open(\"p\",,1)\nDim tx(7) As Byte\nDim n As Long\nDim second As Long\nDim pending As Long\nIf go Then\nn=HID.Write(tx(),2)\nsecond=HID.Write(tx(),2)\npending=HID.Pending\nEndIf\n",f);
        r.cycle({{"go",false}});r.withNativeBuffer("tx",[](void* p,size_t,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);b[2]=2;b[3]=0;b[4]=255;b[5]=128;});
        r.cycle({{"go",true}});
        require(integer(r,"n")==4&&integer(r,"second")==0&&integer(r,"pending")==1,"full queue accepts whole report or zero");
        require(f->opened[0]->tx.front()==std::vector<uint8_t>({2,0,255,128}),"output ID and binary bytes copied exactly");
        r.withNativeBuffer("tx",[](void* p,size_t,size_t,const std::string&){static_cast<uint8_t*>(p)[3]=99;});
        require(f->opened[0]->tx.front()[1]==0,"queued output independent from later BASIC mutations");
    }
    {
        auto f=std::make_shared<Factory>();auto r=script(opened+"Dim tx(3) As Byte\ntx(0)=3\nHID.Write(tx())\n",f);error([&]{r.cycle({});},5);require(f->opened[0]->tx.empty(),"undeclared output report ID rejected before enqueue");
        f->info.outputIds.clear();auto unknown=script(opened+"Dim tx(3) As Byte\ntx(0)=3\nDim n As Long=HID.Write(tx())\n",f);unknown.cycle({});require(integer(unknown,"n")==4,"unknown report ID metadata delegated to backend/driver");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script(opened+"Dim p As Packet\np.Tag=77\np.Tail=99\nIf go Then HID.Read(p.Data)\n",f,"Type Packet\nTag As Byte\nData(-1 To 4) As Byte\nTail As Byte\nEnd Type\n");
        r.cycle({{"go",false}});f->opened[0]->rx.push_back({0,255,128});r.cycle({{"go",true}});
        auto p=std::get<RecordValue>(r.variables().at("p"));require(p.bytes==std::vector<uint8_t>({77,0,255,128,0,0,0,99}),"packed Byte field buffer supported");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script(opened+"Dim data(3) As Byte\nIf go Then\nCopy(data())\nEndIf\n",f,"Sub Copy(ByVal data() As Byte)\nHID.Read(data())\nEnd Sub\n");
        r.cycle({{"go",false}});f->opened[0]->rx.push_back({0,1,2});r.cycle({{"go",true}});
        require(std::get<int64_t>(r.arraySnapshots().at("data").elements[1])==0&&f->opened[0]->rx.empty(),"ByVal buffer remains a copy while I/O consumes report");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script("HID.Open(\"p\",\"Metadata\")\nDim n As Long=HID.InputReportLength\nDim data(3) As Byte\nOn Error Resume Next\nHID.Read(data())\nDim code As Long=Err.Number\n",f);
        r.cycle({});require(integer(r,"n")==3&&integer(r,"code")==5,"metadata-only session exposes sizes without reading");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script("Dim disp As New HID\nIf System.Cycle=0 Then disp.Open(\"p\")\nDim data(3) As Byte\nDim code As Long\nDim os As Long\nDim rx As Long\nDim tx As Long\nDim live As Boolean\nDim openAfter As Boolean\nIf go Then\nrx=disp.Read(data())\ntx=disp.Write(data())\ncode=Err.Number\nos=disp.Error\nlive=disp.Connected\ndisp.Close()\nopenAfter=disp.IsOpen\nEndIf\n",f);
        r.cycle({{"go",false}});f->opened[0]->failed=true;
        auto watchedFail=r.inspectedVariables();
        require(watchedFail.count("disp.connected")&&!truth(watchedFail.at("disp.connected"))&&std::get<int64_t>(watchedFail.at("disp.error"))==1167,"Watch snapshot safe after async disconnect");
        r.cycle({{"go",true}});
        require(integer(r,"rx")==0&&integer(r,"tx")==0&&integer(r,"code")==0&&integer(r,"os")==1167&&!truth(r.variables().at("live"))&&!truth(r.variables().at("openafter"))&&f->opened[0]->closed,"lost HID link returns zero without interrupting Close");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script("HID.Close()\nHID.Open(\"p\")\nHID.Close()\nHID.Close()\nDim data(3) As Byte\nOn Error Resume Next\nHID.Read(data())\nDim code As Long=Err.Number\nHID.Open(\"p\")\nDim reopened As Boolean=HID.IsOpen\n",f);
        r.cycle({});require(integer(r,"code")==52&&truth(r.variables().at("reopened")),"Close is idempotent, closed I/O raises 52, explicit reopen succeeds");
        auto uninit=script("Dim u As HID\nu.Open(\"p\")\n",f);error([&]{uninit.cycle({});},91);
        std::string limitCode;
        for(int i=1;i<=17;++i)limitCode+="Dim d"+std::to_string(i)+" As New HID\nd"+std::to_string(i)+".Open(\"p\")\n";
        auto limit=script(limitCode,f);error([&]{limit.cycle({});},1003);limit.closeHidDevices();
        require(std::count_if(f->opened.begin(),f->opened.end(),[](const auto& s){return !s->closed;})==1,"resource limit cleanup leaves only other Runtime connection");
    }
    {
        auto f=std::make_shared<Factory>();f->info.inputBytes=65535;auto r=script("HID.Open(\"p\",,4096)\n",f);error([&]{r.cycle({});},5);require(f->opened[0]->closed,"invalid memory budget closes prepared connection");
        auto p=compile("HID.Open(\"p\")\n",resolver);Runtime none(std::move(p));error([&]{none.cycle({});},91);
        auto slow=compile("HID.Open(\"p\")\nDim done As Long=1\n",resolver);auto service=services(std::make_shared<Factory>());slow.hidServices.open=[service](const HidConfig& c,Location at){std::this_thread::sleep_for(std::chrono::milliseconds(25));return service.open(c,at);};Runtime native(std::move(slow));native.cycle({});require(integer(native,"done")==1,"native open excluded from BASIC deadline");
    }
    {
        auto f=std::make_shared<Factory>();
        auto r=script(opened+"Dim data(7) As Byte\nDim a As Long\nDim b As Long\nIf go Then\na=HID.Read(data())\nb=HID.Read(data(),3)\nEndIf\n",f);
        r.cycle({{"go",false}});r.withNativeBuffer("data",[](void* p,size_t n,size_t,const std::string&){std::memset(p,0xcc,n);});
        f->opened[0]->rx.push_back({1,9});f->opened[0]->rx.push_back({0,2,3});r.cycle({{"go",true}});
        auto values=r.arraySnapshots().at("data").elements;
        require(integer(r,"a")==2&&integer(r,"b")==3&&std::get<int64_t>(values[2])==0xcc&&std::get<int64_t>(values[3])==0&&std::get<int64_t>(values[6])==0xcc,"variable-length input reports remain separate and unpadded");
    }
    {
        auto f=std::make_shared<Factory>();
        auto p=compile("Serial.Open(\"COM8\")\nHID.Open(\"p\")\nDim disp As New HID\nDim b(3) As Byte\nOn Error Resume Next\ndisp.Read(b())\nDim closedDisp As Long=Err.Number\nDim liveHid As Boolean=HID.Connected\nDim liveSerial As Boolean=Serial.Connected\n",resolver);
        p.hidServices=services(f);p.serialServices.open=[](const SerialConfig&,Location){return std::make_shared<DummySerial>();};
        Runtime r(std::move(p));r.cycle({});
        require(integer(r,"closeddisp")==52&&truth(r.variables().at("livehid"))&&truth(r.variables().at("liveserial")),"Serial object and multiple HID instances coexist independently");
    }

    // Feature reports use an independent synchronous control transaction.
    for(const auto& name:{"HID.GetFeature","HID.SetFeature"}){
        for(const auto& args:{"\"text\"","b(),0.0","1"})error([&]{compile("Dim b(7) As Byte\n"+std::string(name)+"("+args+")",resolver);},13);
        error([&]{compile("Dim b(7) As Integer\n"+std::string(name)+"(b())",resolver);},13);
        for(const auto& args:{"",",0","b(),0,1"})error([&]{compile("Dim b(7) As Byte\n"+std::string(name)+"("+args+")",resolver);},5);
    }
    {
        auto f=std::make_shared<Factory>();f->info.featureIds={0,7};
        auto r=script(opened+"Dim tx(-3 To 6) As Byte\nDim rx(-3 To 6) As Byte\nDim sent As Long\nDim got As Long\nDim available As Long\nDim pending As Long\nIf go Then\nsent=HID.SetFeature(tx(),2)\ngot=HID.GetFeature(rx(),2)\navailable=HID.Available\npending=HID.Pending\nEndIf\n",f);
        r.cycle({{"go",false}});std::vector<uint8_t> expected{7,0,255,128,42};
        r.withNativeBuffer("tx",[&](void* p,size_t n,size_t,const std::string&){std::memset(p,0xaa,n);std::memcpy(static_cast<uint8_t*>(p)+2,expected.data(),5);});
        r.withNativeBuffer("rx",[](void* p,size_t n,size_t,const std::string&){std::memset(p,0xcc,n);static_cast<uint8_t*>(p)[2]=7;});
        f->opened[0]->rx.push_back({0,1,2});f->opened[0]->tx.push_back({0,2,3,4});r.cycle({{"go",true}});
        require(integer(r,"sent")==5&&integer(r,"got")==5&&f->opened[0]->gets==1&&f->opened[0]->sets==1,"Feature returns full descriptor size and executes each call synchronously");
        r.withNativeBuffer("rx",[&](void* p,size_t n,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(b[0]==0xcc&&b[1]==0xcc&&std::equal(expected.begin(),expected.end(),b+2)&&std::all_of(b+7,b+n,[](uint8_t v){return v==0xcc;}),"GetFeature respects negative LBound/physical offset and outside bytes");});
        r.withNativeBuffer("tx",[&](void* p,size_t,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(b[0]==0xaa&&b[1]==0xaa&&std::equal(expected.begin(),expected.end(),b+2)&&b[7]==0xaa,"SetFeature preserves source bytes");});
        require(integer(r,"available")==1&&integer(r,"pending")==1,"Feature does not consume or enqueue Input/Output reports");
    }
    for(const auto& name:{"HID.GetFeature","HID.SetFeature"}){
        for(const auto& offset:{"-1","4","9223372036854775807"}){
            auto f=std::make_shared<Factory>();auto r=script(opened+"Dim b(7) As Byte\nIf go Then "+name+"(b(),"+offset+")\n",f);r.cycle({{"go",false}});error([&]{r.cycle({{"go",true}});},9);require(f->opened[0]->gets==0&&f->opened[0]->sets==0,"Feature range rejected before native call");
        }
        {
            auto f=std::make_shared<Factory>();auto r=script(opened+"Dim b(3) As Byte\n"+name+"(b())",f);error([&]{r.cycle({});},9);require(f->opened[0]->gets==0&&f->opened[0]->sets==0,"Feature short buffer rejected without transfer");
        }
        {
            auto f=std::make_shared<Factory>();f->info.featureIds={0,7};auto r=script(opened+"Dim b(4) As Byte\nb(0)=6\n"+name+"(b())",f);error([&]{r.cycle({});},5);require(f->opened[0]->gets==0&&f->opened[0]->sets==0&&!f->opened[0]->failed,"Feature ID rejected without poisoning session");
        }
        {
            auto f=std::make_shared<Factory>();f->info.featureBytes=0;auto r=script(opened+"Dim b(7) As Byte\n"+name+"(b())",f);error([&]{r.cycle({});},5);require(f->opened[0]->gets==0&&f->opened[0]->sets==0,"absent Feature type rejected before transfer");
        }
        for(const auto& mode:{"Read","Write","ReadWrite","Metadata"}){
            bool allowed=std::string(mode)=="ReadWrite"||std::string(mode)==(std::string(name)=="HID.GetFeature"?"Read":"Write");
            auto f=std::make_shared<Factory>();auto r=script("HID.Open(\"p\",\""+std::string(mode)+"\")\nDim b(4) As Byte\nDim n As Long="+name+"(b())",f);
            if(allowed){r.cycle({});require(integer(r,"n")==5,"Feature uses compatible explicit access");}else{error([&]{r.cycle({});},5);require(f->opened[0]->gets==0&&f->opened[0]->sets==0,"Feature incompatible mode fails before transfer");}
        }
        {
            auto f=std::make_shared<Factory>();auto r=script(opened+"Dim b(7) As Byte\nDim n As Long\nIf go Then n="+name+"(b())",f);r.cycle({{"go",false}});f->opened[0]->loseDuringFeature=true;r.withNativeBuffer("b",[](void* p,size_t n,size_t,const std::string&){std::memset(p,0xcc,n);});r.cycle({{"go",true}});require(integer(r,"n")==0 && f->opened[0]->failed,"loss during Feature returns zero after a previously healthy status check");r.withNativeBuffer("b",[](void* p,size_t n,size_t,const std::string&){auto b=static_cast<uint8_t*>(p);require(std::all_of(b,b+n,[](uint8_t v){return v==0xcc;}),"failed Feature preserves caller buffer");});r.closeHidDevices();require(f->opened[0]->closed,"failed Feature session can be closed");
        }
        {
            auto f=std::make_shared<Factory>();auto r=script("Dim b(7) As Byte\n"+std::string(name)+"(b())",f);error([&]{r.cycle({});},52);
        }
    }
    {
        auto f=std::make_shared<Factory>();f->info={0,0,5,{},{},{7}};
        auto r=script(opened+"Dim p As Packet\np.Tag=77\np.Tail=99\np.Data(0)=7\np.Data(1)=255\nDim n As Long\nDim input As Long=HID.InputReportLength\nDim output As Long=HID.OutputReportLength\nIf go Then\nn=HID.SetFeature(p.Data,1)\nFetch(p.Data)\nEndIf\n",f,"Type Packet\nTag As Byte\nData(-1 To 5) As Byte\nTail As Byte\nEnd Type\nSub Fetch(ByRef b() As Byte)\nHID.GetFeature(b(),1)\nEnd Sub\n");r.cycle({{"go",false}});r.cycle({{"go",true}});
        auto p=std::get<RecordValue>(r.variables().at("p"));require(integer(r,"input")==0&&integer(r,"output")==0&&integer(r,"n")==5,"Feature-only collection needs no Input/Output reports");require(p.bytes==std::vector<uint8_t>({77,0,7,255,0,0,0,0,99}),"Feature supports packed Byte fields and ByRef forwarding");
    }
    {
        auto f=std::make_shared<Factory>();auto r=script(opened+"Dim b(4) As Byte\nIf go Then Fetch(b())\n",f,"Sub Fetch(ByVal b() As Byte)\nHID.GetFeature(b())\nEnd Sub\n");r.cycle({{"go",false}});f->opened[0]->features[0]={0,255,128,42,1};r.cycle({{"go",true}});require(std::get<int64_t>(r.arraySnapshots().at("b").elements[1])==0&&f->opened[0]->gets==1,"ByVal Feature destination remains an independent copy");
    }
    {
        auto f=std::make_shared<Factory>();auto r=script(opened+"Dim b(4) As Byte\nb(0)=213\nDim sent As Long\nDim got As Long\nDim done As Long\nIf go Then\nsent=HID.SetFeature(b(),)\ngot=HID.GetFeature(b(),)\ndone=1\nEndIf\n",f);r.cycle({{"go",false}});f->opened[0]->delay=25;r.cycle({{"go",true}});require(integer(r,"sent")==5&&integer(r,"got")==5&&integer(r,"done")==1,"Feature time excluded from BASIC deadline; omitted offset; unknown IDs delegated");
    }
    {
        auto f=std::make_shared<Factory>();auto p=compile(opened+"Dim b(4) As Byte\nMark()\nHID.SetFeature(b())\nHID.GetFeature(b())\nDim closed As New HID\nOn Error Resume Next\nclosed.GetFeature(b())\nDim code As Long=Err.Number\nDim dll As Long=Err.LastDllError\n", "Declare Function Mark Lib \"fake.dll\" () As Long\n",resolver);p.hidServices=services(f);p.nativeServices.call=[](const Routine&,std::vector<NativeArgument>&,StringCode,Location,NativeOutcome& outcome)->Value{outcome.captured=true;outcome.lastError=0x4321;return int64_t(0);};Runtime r(std::move(p));r.cycle({});require(integer(r,"dll")==0x4321&&integer(r,"code")==52,"Feature success/error preserve Err.LastDllError");
    }
    std::cout<<"PASS: "<<checks<<" HID session checks (paths, modes, sizes, whole reports, buffers, IDs, queues, errors and cleanup)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
