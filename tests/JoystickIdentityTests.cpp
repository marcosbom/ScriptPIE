#include "Platform.Windows/WindowsBackend.h"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::string text(const pie::Value& value){return pie::display(value);}
int64_t integer(const pie::Value& value){return std::get<int64_t>(value);}
int indexOf(pie::WindowsBackend& backend,SDL_JoystickID id){
    const auto snap=backend.joystickSnapshot(false);
    for(size_t i=0;i<snap.devices.size();++i)if(snap.devices[i].deviceKey==uint64_t(id))return int(i+1);
    return 0;
}
void testVirtual(pie::WindowsBackend& backend){
    const char* name=u8"ScriptPIE controle ç";
    SDL_VirtualJoystickDesc desc;SDL_INIT_INTERFACE(&desc);
    desc.name=name;desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.vendor_id=0x1234;desc.product_id=0xABCD;desc.naxes=2;desc.nbuttons=2;
    auto first=SDL_AttachVirtualJoystick(&desc),second=SDL_AttachVirtualJoystick(&desc);
    require(first&&second,"attach two SDL controllers with identical model identity");
    backend.updateControllers();
    const int idx1=indexOf(backend,first),idx2=indexOf(backend,second);
    require(idx1>0&&idx2>0&&idx1!=idx2,"identical models must remain separate indices");
    auto resolve=[&](const auto& name,auto& info){return backend.resolve(name,info);};
    const std::string init=
        "Public A As New Joystick\n"
        "Public B As New Joystick\n"
        "Public reconhecido As Boolean\n"
        "Public vidOb As Long\n"
        "Public nomeOb As String\n"
        "Public caminhoOb As String\n"
        "Public serieOb As String\n"
        "Public bPid As Long\n"
        "A.AttachById(0x1234, 0xABCD, 1)\n"
        "B.AttachById(0x1234, 0xABCD, 2)\n";
    const std::string loop=
        std::string("reconhecido = A.Name = \"")+name+"\" And A.VID = 0x1234 And A.PID = 0xABCD And B.Connected\n"+
        "vidOb = A.VID\nnomeOb = A.Name\ncaminhoOb = A.Path\nserieOb = A.SerialNumber\nbPid = B.PID\n";
    auto program=pie::compile(loop,"",init,resolve);
    program.joystickService=backend.joystickService();
    pie::Runtime runtime(std::move(program));
    runtime.cycle({});
    require(pie::truth(runtime.variables().at("reconhecido")),"BASIC comparison with UTF-8 name and hexadecimal IDs");
    require(text(runtime.variables().at("nomeob"))==name,"BASIC Unicode identity conversion");
    require(integer(runtime.variables().at("bpid"))==0xABCD,"second occurrence bound independently");
    for(const auto& member:{"Name","VID","PID","Path","SerialNumber"}){
        bool rejected=false;
        try{pie::compile(std::string("Joystick.")+member+" = 0\n",resolve);}catch(const pie::Error&){rejected=true;}
        require(rejected,"identity must be read-only");
    }
    // Detaching second occurrence keeps first occurrence unaffected and clears B
    require(SDL_DetachVirtualJoystick(second),"detach second controller");backend.updateControllers();
    runtime.cycle({});
    require(integer(runtime.variables().at("vidob"))==0x1234&&integer(runtime.variables().at("bpid"))==0,"same-model sibling A unaffected when B disconnects");
    // Detaching first clears A as well
    require(SDL_DetachVirtualJoystick(first),"detach first controller");backend.updateControllers();
    runtime.cycle({});
    require(!pie::truth(runtime.variables().at("reconhecido"))&&integer(runtime.variables().at("vidob"))==0,"disconnected slot clears numeric identity");
    for(auto key:{"nomeob","caminhoob","serieob"})require(text(runtime.variables().at(key)).empty(),"disconnected slot clears String identity");
}
void testBench(pie::WindowsBackend& backend){
    const auto snap=backend.joystickSnapshot(false);std::set<std::string> paths;int count=0;
    for(size_t i=0;i<snap.devices.size();++i){
        const auto& dev=snap.devices[i];
        if(dev.vid!=0x2341||dev.pid!=0x8037)continue;
        ++count;
        require(!dev.path.empty()&&paths.insert(dev.path).second,"Arduino collections must expose nonempty distinct paths");
        require(!dev.name.empty(),"Arduino collection name available");
        std::cout<<"Joystick #"<<(i+1)<<" | "<<dev.name<<" | VID 2341 PID 8037 | serial "
                 <<(dev.serialNumber.empty()?"unavailable":"present")<<'\n';
    }
    require(count==4,"four physical DEVICE_TEST Arduino controllers expected");
    std::cout<<"PASS: four physical Arduino controller paths are distinct\n";
}
}
int main(int argc,char** argv){try{
    pie::WindowsBackend backend;
    if(argc==2&&std::string(argv[1])=="--bench")testBench(backend);
    else{testVirtual(backend);std::cout<<"PASS: joystick identity, same-model isolation and disconnect\n";}
    return 0;
}catch(const std::exception& failure){std::cerr<<"FAIL: "<<failure.what()<<'\n';return 1;}}
