#include <winsock2.h>
#include <ws2tcpip.h>
#include "WindowsUdp.h"
#include <array>
#include <deque>
#include <limits>
#include <mutex>
#include <system_error>
#include <thread>

namespace pie {
namespace {
[[noreturn]] void io(const char* action,int error,Location at){
    throw Error(at,std::string("UDP: ")+action+" ("+std::to_string(error)+").",ErrorCode::DeviceIo);
}
struct Winsock {
    explicit Winsock(Location at){WSADATA data{};if(auto error=WSAStartup(MAKEWORD(2,2),&data))io("inicializar Winsock",error,at);}
    ~Winsock(){WSACleanup();}
};
struct Socket {
    Winsock runtime;
    const SOCKET handle;
    explicit Socket(Location at):runtime(at),handle(::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP)){
        if(handle==INVALID_SOCKET)io("criar socket",WSAGetLastError(),at);
    }
    ~Socket(){::closesocket(handle);}
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
};
struct Event {
    const WSAEVENT handle;
    explicit Event(Location at):handle(WSACreateEvent()){
        if(handle==WSA_INVALID_EVENT)io("criar evento",WSAGetLastError(),at);
    }
    ~Event(){WSACloseEvent(handle);}
    Event(const Event&)=delete;
    Event& operator=(const Event&)=delete;
};
sockaddr_in endpoint(const std::string& address,uint16_t port,Location at){
    sockaddr_in result{};result.sin_family=AF_INET;result.sin_port=htons(port);
    if(address.find('\0')!=std::string::npos||InetPtonA(AF_INET,address.c_str(),&result.sin_addr)!=1)
        throw Error(at,"UDP requer um endereco IPv4 numerico.");
    return result;
}
uint16_t bindLocal(SOCKET socket,const std::string& address,uint16_t port,Location at){
    const auto local=endpoint(address,port,at);const BOOL exclusive=TRUE;u_long nonblocking=1;
    if(setsockopt(socket,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))==SOCKET_ERROR||
       ioctlsocket(socket,FIONBIO,&nonblocking)==SOCKET_ERROR)io("configurar socket",WSAGetLastError(),at);
    if(::bind(socket,reinterpret_cast<const sockaddr*>(&local),sizeof(local))==SOCKET_ERROR)io("vincular endereco local",WSAGetLastError(),at);
    sockaddr_in bound{};int size=sizeof(bound);
    if(getsockname(socket,reinterpret_cast<sockaddr*>(&bound),&size)==SOCKET_ERROR)io("consultar porta local",WSAGetLastError(),at);
    return ntohs(bound.sin_port);
}
bool sendPacket(SOCKET socket,std::string_view bytes,const std::string& address,uint16_t port,bool broadcast,Location at){
    if(bytes.size()>UdpMaxPayload)throw Error(at,"Datagrama UDP excede 65507 bytes.");
    const auto target=endpoint(address,port,at);const BOOL enabled=broadcast?TRUE:FALSE;
    if(setsockopt(socket,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&enabled),sizeof(enabled))==SOCKET_ERROR)
        io("configurar broadcast",WSAGetLastError(),at);
    const auto sent=sendto(socket,bytes.empty()?"":bytes.data(),int(bytes.size()),0,reinterpret_cast<const sockaddr*>(&target),sizeof(target));
    if(sent==SOCKET_ERROR){const auto error=WSAGetLastError();if(error==WSAEWOULDBLOCK)return false;io("enviar datagrama",error,at);}
    return sent==int(bytes.size());
}
class Session final:public UdpSession {
    Socket socket_;
    Event stop_,readable_;
    const uint16_t port_;
    mutable std::mutex mutex_;
    std::deque<UdpDatagram> queue_;
    size_t queuedBytes_=0;
    int64_t dropped_=0;
    int error_=0;
    std::thread worker_;
    void fail(int error){std::lock_guard lock(mutex_);error_=error;}
    void run(){
        const WSAEVENT events[]{stop_.handle,readable_.handle};
        std::array<char,UdpMaxPayload> buffer;
        for(;;){
            const auto ready=WSAWaitForMultipleEvents(2,events,FALSE,WSA_INFINITE,FALSE);
            if(ready==WSA_WAIT_EVENT_0)return;
            if(ready!=WSA_WAIT_EVENT_0+1){fail(WSAGetLastError());return;}
            WSANETWORKEVENTS network{};
            if(WSAEnumNetworkEvents(socket_.handle,readable_.handle,&network)==SOCKET_ERROR){fail(WSAGetLastError());return;}
            while(WSAWaitForMultipleEvents(1,events,FALSE,0,FALSE)==WSA_WAIT_TIMEOUT){
                sockaddr_in sender{};int size=sizeof(sender);
                const auto length=recvfrom(socket_.handle,buffer.data(),int(buffer.size()),0,reinterpret_cast<sockaddr*>(&sender),&size);
                if(length==SOCKET_ERROR){
                    const auto error=WSAGetLastError();
                    if(error==WSAEWOULDBLOCK)break;
                    // An ICMP unreachable for an earlier send must not stop the listener.
                    if(error==WSAECONNRESET||error==WSAENETRESET)continue;
                    fail(error);return;
                }
                char address[INET_ADDRSTRLEN]{};
                if(!InetNtopA(AF_INET,&sender.sin_addr,address,sizeof(address))){fail(WSAGetLastError());return;}
                std::lock_guard lock(mutex_);
                if(queue_.size()>=UdpQueuePackets||size_t(length)>UdpQueueBytes-queuedBytes_){
                    if(dropped_<std::numeric_limits<int64_t>::max())++dropped_;
                    continue;
                }
                queue_.push_back({std::string(buffer.data(),size_t(length)),address,ntohs(sender.sin_port)});
                queuedBytes_+=size_t(length);
            }
        }
    }
public:
    Session(const std::string& address,uint16_t port,Location at):socket_(at),stop_(at),readable_(at),port_(bindLocal(socket_.handle,address,port,at)){
        if(WSAEventSelect(socket_.handle,readable_.handle,FD_READ)==SOCKET_ERROR)io("ativar listener",WSAGetLastError(),at);
        try{worker_=std::thread([this]{try{run();}catch(...){fail(WSAENOBUFS);}});}
        catch(const std::system_error& error){io("iniciar listener",error.code().value(),at);}
    }
    ~Session()override{
        WSASetEvent(stop_.handle);
        if(worker_.joinable())worker_.join();
        WSAEventSelect(socket_.handle,nullptr,0);
    }
    uint16_t port()const override{return port_;}
    UdpQueueInfo info()const override{std::lock_guard lock(mutex_);return {queue_.size(),dropped_,error_};}
    std::optional<UdpDatagram> take()override{
        std::lock_guard lock(mutex_);if(queue_.empty())return {};
        auto packet=std::move(queue_.front());queue_.pop_front();queuedBytes_-=packet.bytes.size();return packet;
    }
    bool send(std::string_view bytes,const std::string& address,uint16_t port,bool broadcast,Location at)override{
        return sendPacket(socket_.handle,bytes,address,port,broadcast,at);
    }
};
class Services final:public UdpServices {
public:
    std::unique_ptr<UdpSession> listen(const std::string& address,uint16_t port,Location at)const override{
        return std::make_unique<Session>(address,port,at);
    }
    bool send(const std::string& local,uint16_t localPort,std::string_view bytes,const std::string& target,uint16_t targetPort,bool broadcast,Location at)const override{
        Socket socket(at);bindLocal(socket.handle,local,localPort,at);return sendPacket(socket.handle,bytes,target,targetPort,broadcast,at);
    }
};
}
std::shared_ptr<const UdpServices> windowsUdpServices(){static auto service=std::make_shared<Services>();return service;}
}
