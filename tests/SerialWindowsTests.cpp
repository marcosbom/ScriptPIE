#include "Platform.Windows/WindowsSerial.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;void require(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected Windows serial error");}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="send"||name=="binary"){info.type=PropertyInfo::Boolean;return true;}return name=="command"||name=="count";}
void physical(const std::string& name){
    auto source="Option String Code ANSI\nIf Not Serial.IsOpen Then Serial.Open(\""+name+"\",115200)\nDim rx(1023) As Byte\nDim tx(1023) As Byte\nDim n As Long\nDim written As Long\nIf send Then\nIf binary Then\nwritten=Serial.Write(tx(),count)\nElse\nwritten=Serial.Write(command)\nEndIf\nEndIf\nn=Serial.Read(rx())\n";
    auto p=compile(source,resolver);p.serialServices=windowsSerialServices();Runtime r(std::move(p));
    r.cycle({{"send",false},{"binary",false},{"command",std::string()},{"count",int64_t(0)}});
    auto exchange=[&](const std::string& command,bool binary){
        if(binary)r.withNativeBuffer("tx",[&](void* data,size_t,size_t,const std::string&){std::memcpy(data,command.data(),command.size());});
        r.cycle({{"send",true},{"binary",binary},{"command",command},{"count",int64_t(command.size())}});
        require(std::get<int64_t>(r.variables().at("written"))==int64_t(command.size()),"BASIC WriteSerial accepts complete command");
        std::string response;
        auto collect=[&]{size_t count=size_t(std::get<int64_t>(r.variables().at("n")));r.withNativeBuffer("rx",[&](void* data,size_t,size_t,const std::string&){response.append(static_cast<const char*>(data),count);});};collect();
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(response.find('\n')==std::string::npos&&std::chrono::steady_clock::now()<deadline){std::this_thread::sleep_for(std::chrono::milliseconds(2));r.cycle({{"send",false},{"binary",false},{"command",std::string()},{"count",int64_t(0)}});collect();}
        require(response.find('\n')!=std::string::npos,"physical Arduino response before timeout");std::cout<<command<<response;return response;
    };
    require(exchange("HELLO\n",false).find("HELLO VISION/2")!=std::string::npos,"physical firmware identity through BASIC serial");
    require(exchange("STATUS\n",true).find("state=IDLE")!=std::string::npos,"Byte array transmission and BASIC ReadSerial");
    require(exchange("MOTOR_QUERY\n",false).find("pulses=0/0")!=std::string::npos,"fixture reports no emitted motor pulses");
    require(exchange("SHOW 1000001 TEXT ScriptPIE SERIAL OK\n",true).find("ACK 1000001 SHOWN")!=std::string::npos,"display command acknowledgement");
    r.closeSerialPorts();SerialConfig config;config.port=name;config.baud=115200;auto port=windowsSerialServices().open(config,{});require(port->connected(),"execution cleanup permits immediate reopen");port->line(false,false,{});port->line(false,true,{});port->close();require(!port->connected(),"explicit native close");
}
}
int main(int argc,char** argv){try{
    auto services=windowsSerialServices();auto ports=services.list({});std::cout<<"Present serial ports: "<<ports.size()<<"\n";
    for(const auto& port:ports){std::cout<<port.name<<" | "<<port.description<<" | "<<port.id<<"\n";require(port.name.rfind("COM",0)==0&&!port.description.empty()&&!port.id.empty(),"enumerated metadata");}
    SerialConfig config;config.port="not-a-port";error([&]{services.open(config,{});},5);config.port="COM0";error([&]{services.open(config,{});},5);config.port="COM999999";error([&]{services.open(config,{});},57);
    if(argc==3&&std::string(argv[1])=="--physical")physical(argv[2]);
    std::cout<<"PASS: "<<checks<<" Windows serial checks"<<(argc>1?" including physical BASIC I/O":" (inventory and Win32 error handling)")<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
