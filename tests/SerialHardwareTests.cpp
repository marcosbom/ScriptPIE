// Manual physical acceptance test. The external fixture firmware lives under C:\_Arduino.
#include "Platform.Windows/WindowsSerial.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
using namespace pie;
namespace {
int checks=0;void require(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
}
int main(int argc,char** argv){try{
    if(argc!=2)throw std::runtime_error("Usage: pie_serial_hardware_tests.exe COM8 (external SERIAL_TEST/1 fixture required)");
    std::string source="Option String Code ANSI\nIf Not Serial.IsOpen Then Serial.Open(\""+std::string(argv[1])+"\",115200)\nDim tx(16383) As Byte\nDim rx(16383) As Byte\nDim n As Long\nDim written As Long\nIf mode=1 Then written=Serial.Write(command)\nIf mode=2 Then written=Serial.Write(tx(),amount,offset)\nn=Serial.Read(rx(),limit)\n";
    auto p=compile(source,[](const std::string& name,PropertyInfo&){return name=="mode"||name=="command"||name=="amount"||name=="offset"||name=="limit";});p.serialServices=windowsSerialServices();Runtime runtime(std::move(p));
    auto cycle=[&](int mode,const std::string& command,int64_t amount=0,int64_t offset=0,int64_t limit=1024){runtime.cycle({{"mode",int64_t(mode)},{"command",command},{"amount",amount},{"offset",offset},{"limit",limit}});};
    auto collect=[&](std::vector<uint8_t>& data){size_t count=size_t(std::get<int64_t>(runtime.variables().at("n")));runtime.withNativeBuffer("rx",[&](void* p,size_t,size_t,const std::string&){auto bytes=static_cast<uint8_t*>(p);data.insert(data.end(),bytes,bytes+count);});};
    auto exchange=[&](const std::string& command){
        std::vector<uint8_t> data;cycle(1,command);collect(data);require(std::get<int64_t>(runtime.variables().at("written"))==int64_t(command.size()),"ASCII command queued by BASIC");
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while((data.empty()||data.back()!=10)&&std::chrono::steady_clock::now()<deadline){std::this_thread::sleep_for(std::chrono::milliseconds(2));cycle(0,{});collect(data);}
        require(!data.empty()&&data.back()==10,"ASCII response received by BASIC");std::string text(data.begin(),data.end());std::cout<<text;return text;
    };
    cycle(0,{});require(exchange("HELLO\n").find("SERIAL_TEST/1")!=std::string::npos,"external fixture identity");
    runtime.withNativeBuffer("tx",[](void* data,size_t count,size_t,const std::string&){auto bytes=static_cast<uint8_t*>(data);for(size_t i=0;i<count;++i)bytes[i]=uint8_t(i*37+11);});
    for(size_t total:{size_t(256),size_t(4096),size_t(65536)}){
        require(exchange("ECHO "+std::to_string(total)+"\n").find("READY "+std::to_string(total))!=std::string::npos,"fixture binary mode ready");
        std::vector<uint8_t> received;size_t sent=0,round=0;auto begin=std::chrono::steady_clock::now(),deadline=begin+std::chrono::seconds(12);
        while((sent<total||received.size()<total)&&std::chrono::steady_clock::now()<deadline){
            size_t offset=sent%16384,wanted=std::min({size_t(997),total-sent,size_t(16384)-offset});
            size_t limit=round%4==0?1:round%4==1?7:round%4==2?64:511;
            cycle(sent<total?2:0,{},int64_t(wanted),int64_t(offset),int64_t(limit));
            if(sent<total){size_t count=size_t(std::get<int64_t>(runtime.variables().at("written")));require(count<=wanted,"write count within requested range");sent+=count;}
            collect(received);++round;std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        require(sent==total&&received.size()==total,"exact physical byte counts, no loss or duplication");
        for(size_t i=0;i<total;++i)require(received[i]==uint8_t(i*37+11),"physical binary echo exact including NUL and 128..255");
        std::cout<<"BINARY PASS "<<total<<" bytes; "<<round<<" BASIC cycles; "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<" ms\n";
    }
    require(exchange("STATUS\n").find("RX=69888 TX=69888 pending=0")!=std::string::npos,"fixture independently counted all bytes");
    require(exchange("TEXT SERIAL BINARIO OK\n").find("OK TEXT")!=std::string::npos,"LCD test status acknowledged");
    runtime.closeSerialPorts();SerialConfig config;config.port=argv[1];auto port=windowsSerialServices().open(config,{});require(port->connected(),"port released after BASIC cleanup");port->close();
    std::cout<<"PASS: "<<checks<<" physical serial checks; 69888 binary bytes through BASIC ReadSerial/WriteSerial\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
