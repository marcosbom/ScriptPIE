#include "Udp.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"

namespace pie {
namespace {
bool ipv4(std::string_view text){
    for(int i=0;i<4;++i){
        const auto dot=text.find('.');
        if((dot==text.npos)!=(i==3))return false;
        const auto part=text.substr(0,dot);
        if(part.empty()||part.size()>3||(part.size()>1&&part.front()=='0'))return false;
        int value=0;
        for(char c:part){if(c<'0'||c>'9')return false;value=value*10+c-'0';}
        if(value>255)return false;
        if(dot==text.npos)return true;
        text.remove_prefix(dot+1);
    }
    return false;
}
[[noreturn]] void udpError(int code,Location at){
    throw Error(at,"Falha na recepcao UDP ("+std::to_string(code)+").",ErrorCode::DeviceIo);
}
const UdpServices& requireService(const UdpServices* service,Location at){
    if(!service)throw Error(at,"Servico UDP indisponivel.",ErrorCode::Uninitialized);
    return *service;
}
}
const UdpProperty* udpProperty(std::string_view member){
    static const UdpProperty text{"string",true},port{"long",true},flag{"boolean",true},number{"long",false},sender{"string",false};
    if(member=="localaddress"||member=="targetaddress"||member=="encoding")return &text;
    if(member=="localport"||member=="targetport")return &port;
    if(member=="broadcast"||member=="listener")return &flag;
    if(member=="boundport"||member=="lastsenderport"||member=="lastsize"||member=="dropped")return &number;
    if(member=="lastsenderaddress")return &sender;
    return nullptr;
}
bool udpMember(const std::string& name,const Program& p,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return owner=="udp"||detail::symbolType(p,scope,owner)=="udp";
}
Value UdpObject::get(std::string_view member,Location at)const{
    if(member=="listener")return bool(session_);
    if(member=="broadcast")return broadcast_;
    if(member=="localport")return localPort_;
    if(member=="targetport")return targetPort_;
    if(member=="boundport")return int64_t(session_?session_->port():0);
    if(member=="lastsenderport")return lastPort_;
    if(member=="lastsize")return lastSize_;
    if(member=="dropped")return session_?session_->info().dropped:dropped_;
    const std::string* text=member=="localaddress"?&localAddress_:member=="targetaddress"?&targetAddress_:member=="lastsenderaddress"?&lastAddress_:nullptr;
    if(text)return encodeString(*text,code_,at);
    if(member=="encoding")return encodeString(encoding_==Encoding::Utf8?"UTF-8":encoding_==Encoding::Ansi?"ANSI":"UTF-16LE",code_,at);
    throw Error(at,"Propriedade UDP desconhecida: "+std::string(member));
}
void UdpObject::set(std::string_view member,const Value& value,const UdpServices* service,Location at){
    if(member=="listener"){
        if(!detail::strictBool(value,at)){close();return;}
        if(session_)return;
        session_=requireService(service,at).listen(localAddress_,uint16_t(localPort_),at);
        dropped_=0;lastPort_=0;lastSize_=0;lastAddress_.clear();return;
    }
    if(member=="broadcast"){broadcast_=detail::strictBool(value,at);return;}
    if((member=="localaddress"||member=="localport")&&session_)throw Error(at,"Desligue UDP.Listener antes de alterar o endereco ou porta local.");
    if(member=="localport"||member=="targetport"){
        if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))throw Error(at,"Porta UDP requer inteiro.",ErrorCode::TypeMismatch);
        const auto port=std::get<int64_t>(detail::convert(value,"long",at));
        if(port<0||port>65535)throw Error(at,"Porta UDP fora de 0 a 65535.");
        (member=="localport"?localPort_:targetPort_)=port;return;
    }
    const auto* str=std::get_if<StringValue>(&value);
    if(!str)throw Error(at,"Propriedade UDP requer String.",ErrorCode::TypeMismatch);
    auto text=stringToUtf8(*str,code_,at);
    if(member=="encoding"){
        text=lower(text);
        if(text=="utf-8"||text=="utf8")encoding_=Encoding::Utf8;
        else if(text=="ansi")encoding_=Encoding::Ansi;
        else if(text=="utf-16le"||text=="utf16le")encoding_=Encoding::Utf16;
        else throw Error(at,"UDP.Encoding deve ser UTF-8, ANSI ou UTF-16LE.");
        return;
    }
    if(member=="localaddress"||member=="targetaddress"){
        if(!(member=="targetaddress"&&text.empty())&&!ipv4(text))throw Error(at,"UDP requer um endereco IPv4 numerico.");
        (member=="localaddress"?localAddress_:targetAddress_)=std::move(text);return;
    }
    throw Error(at,"Propriedade UDP somente leitura: "+std::string(member));
}
bool UdpObject::send(std::string_view bytes,const UdpServices* service,Location at){
    if(bytes.size()>UdpMaxPayload)throw Error(at,"Datagrama UDP excede 65507 bytes.");
    if(targetAddress_.empty()||targetPort_==0)throw Error(at,"Configure UDP.TargetAddress e UDP.TargetPort antes de enviar.");
    if(session_)return session_->send(bytes,targetAddress_,uint16_t(targetPort_),broadcast_,at);
    return requireService(service,at).send(localAddress_,uint16_t(localPort_),bytes,targetAddress_,uint16_t(targetPort_),broadcast_,at);
}
size_t UdpObject::available(Location at)const{
    if(!session_)return 0;
    const auto info=session_->info();if(!info.available&&info.error)udpError(info.error,at);
    return info.available;
}
std::optional<UdpDatagram> UdpObject::take(Location at){
    if(!session_)return {};
    auto data=session_->take();
    if(!data)if(const auto error=session_->info().error)udpError(error,at);
    return data;
}
void UdpObject::received(const UdpDatagram& data){
    lastAddress_=data.address;lastPort_=data.port;lastSize_=int64_t(data.bytes.size());
}
void UdpObject::close()noexcept{
    if(session_)dropped_=session_->info().dropped;
    session_.reset();
}
std::string UdpObject::encode(const StringValue& text,Location at)const{
    const auto utf8=stringToUtf8(text,code_,at);
    if(encoding_==Encoding::Utf8)return utf8;
    if(encoding_==Encoding::Ansi)return utf8ToCp1252(utf8,at);
    return encodeString(utf8,StringCode::Unicode,at).str();
}
StringValue UdpObject::decode(const std::string& bytes,Location at)const{
    if(encoding_==Encoding::Utf8)return encodeString(bytes,code_,at);
    if(encoding_==Encoding::Ansi)return encodeString(cp1252ToUtf8(bytes),code_,at);
    if(bytes.size()%2)throw Error(at,"Datagrama UTF-16LE incompleto.",ErrorCode::Encoding);
    return encodeString(stringToUtf8(StringValue::bytes(bytes,StringCode::Unicode),StringCode::Unicode,at),code_,at);
}
}
