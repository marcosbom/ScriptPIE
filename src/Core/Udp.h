#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
constexpr size_t UdpMaxPayload=65507;
constexpr size_t UdpQueuePackets=64,UdpQueueBytes=1024*1024;
struct UdpDatagram {std::string bytes,address;uint16_t port=0;};
struct UdpQueueInfo {size_t available=0;int64_t dropped=0;int error=0;};
class UdpSession {
public:
    virtual ~UdpSession()=default;
    virtual uint16_t port()const=0;
    virtual UdpQueueInfo info()const=0;
    virtual std::optional<UdpDatagram> take()=0;
    virtual bool send(std::string_view,const std::string&,uint16_t,bool,Location)=0;
};
class UdpServices {
public:
    virtual ~UdpServices()=default;
    virtual std::unique_ptr<UdpSession> listen(const std::string&,uint16_t,Location)const=0;
    virtual bool send(const std::string&,uint16_t,std::string_view,const std::string&,uint16_t,bool,Location)const=0;
};
struct UdpProperty {const char* type;bool writable;};
const UdpProperty* udpProperty(std::string_view member);
bool udpMember(const std::string&,const Program&,const Routine*,std::string& owner,std::string& member);

class UdpObject {
public:
    explicit UdpObject(StringCode code):code_(code){}
    Value get(std::string_view member,Location at)const;
    void set(std::string_view member,const Value&,const UdpServices*,Location);
    bool send(std::string_view,const UdpServices*,Location);
    size_t available(Location)const;
    std::optional<UdpDatagram> take(Location);
    void received(const UdpDatagram&);
    void close() noexcept;
    std::string encode(const StringValue&,Location)const;
    StringValue decode(const std::string&,Location)const;
private:
    enum class Encoding {Utf8,Ansi,Utf16};
    const StringCode code_;
    Encoding encoding_=Encoding::Utf8;
    std::string localAddress_="0.0.0.0",targetAddress_,lastAddress_;
    int64_t localPort_=0,targetPort_=0,lastPort_=0,lastSize_=0,dropped_=0;
    bool broadcast_=false;
    std::unique_ptr<UdpSession> session_;
};
}
