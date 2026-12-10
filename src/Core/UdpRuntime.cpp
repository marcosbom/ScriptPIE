#include "Udp.h"
#include "BinaryStorage.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cstring>

namespace pie {
UdpInstance Runtime::newUdp(Location at){
    udpObjects_.erase(std::remove_if(udpObjects_.begin(),udpObjects_.end(),[](const auto& item){return item.expired();}),udpObjects_.end());
    if(udpObjects_.size()>=64)throw Error(at,"Limite de 64 instancias UDP.",ErrorCode::ResourceLimit);
    auto object=std::make_shared<UdpObject>(program_.stringCode);udpObjects_.push_back(object);return object;
}
UdpInstance Runtime::udpState(const std::string& owner,Location at){
    if(owner=="udp"){if(!udp_)udp_=newUdp(at);return udp_;}
    auto value=read(owner,at);
    if(auto object=std::get_if<UdpInstance>(&value);object&&*object)return *object;
    throw Error(at,"Instancia UDP ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
void Runtime::closeUdp()noexcept{
    for(const auto& entry:udpObjects_)if(auto state=entry.lock())state->close();
}
Value Runtime::udpCall(const std::string& owner,const std::string& member,const std::vector<Expression>& args,Location at){
    auto object=udpState(owner,at);
    if(member=="available")return int64_t(object->available(at));
    const auto& argument=args.at(0);
    auto operand=argument;
    while(operand->kind==Expr::Group)operand=operand->args[0];
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    const bool collectionArray=(operand->kind==Expr::CollectionItem||operand->kind==Expr::CollectionMember)&&
        operand->valueType.size()>2&&operand->valueType.substr(operand->valueType.size()-2)=="()";
    const bool isArray=operand->kind==Expr::ArrayCall||collectionArray||
        !detail::wholeArray(operand,program_,scope).empty();
    const auto service=program_.udpServices.get();
    auto checkpoint=[&]{tick(at);};
    if(member=="sendtext"){
        const auto value=evaluate(argument);const auto* text=std::get_if<StringValue>(&value);
        if(!text)throw Error(at,"UDP.SendText requer String.",ErrorCode::TypeMismatch);
        return object->send(object->encode(*text,at),service,at);
    }
    if(member=="send"){
        if(isArray){
            auto slot=arraySlot(argument,at);
            if(slot->type=="string")throw Error(at,"UDP requer array de largura fixa.",ErrorCode::TypeMismatch);
            auto storage=slot->buffer?borrowArray(slot,at):Array{};
            return object->send(storage&&storage->byteSize()?std::string_view(reinterpret_cast<const char*>(storage->data()),storage->byteSize()):std::string_view{},service,at);
        }
        const auto staticStorage=detail::storageType(argument,program_,scope);
        if(fixedStringUnits(staticStorage)){
            const auto where=reference(argument);
            if(where.exists()&&where.data())return object->send({reinterpret_cast<const char*>(where.data()),binarySize(where.type,program_,at)},service,at);
        }
        auto [value,type]=evaluateTyped(argument);
        if(type=="string")throw Error(at,"Use UDP.SendText para String de tamanho variavel.",ErrorCode::TypeMismatch);
        const auto size=binarySize(type,program_,at);
        if(size>UdpMaxPayload)throw Error(at,"Datagrama UDP excede 65507 bytes.");
        std::string payload(size,'\0');writeBinary(reinterpret_cast<uint8_t*>(payload.data()),type,value,program_,at);
        return object->send(payload,service,at);
    }
    auto packet=object->take(at);
    if(!packet)return false;
    const auto raw=reinterpret_cast<const uint8_t*>(packet->bytes.data());
    const auto size=packet->bytes.size();
    if(member=="receivetext"){
        auto target=reference(argument);
        if(!target.exists()||target.type!="string")throw Error(at,"UDP.ReceiveText requer String gravavel.",ErrorCode::TypeMismatch);
        auto text=object->decode(packet->bytes,at);tick(at,true);target.set(std::move(text),at);
    }else if(member=="receive"&&isArray){
        auto slot=arraySlot(argument,at);
        if(slot->type=="string")throw Error(at,"UDP requer array de largura fixa.",ErrorCode::TypeMismatch);
        const auto stride=binarySize(slot->type,program_,at);
        const auto count=size/stride,old=slot->buffer?slot->buffer->size():0;
        if(size%stride||(!slot->dynamic&&count!=old))throw Error(at,"Tamanho do datagrama incompativel com o array.");
        if(count>MaxArrayElements)throw Error(at,"Limite de elementos do array excedido.",ErrorCode::ResourceLimit);
        if(count!=old&&slot->locks)throw Error(at,"Array em uso; redimensionamento nao permitido.",ErrorCode::ArrayLocked);
        for(size_t pos=0;pos<size;pos+=stride){checkpoint();detail::validateBytes(raw+pos,slot->type,program_,at,checkpoint);}
        if(count==old){tick(at,true);if(size)std::memcpy(slot->buffer->data(),raw,size);}
        else{
            Array replacement;
            if(count){
                const int64_t lower=slot->buffer?slot->buffer->lower:0,delta=int64_t(count)-1;
                if(lower>INT64_MAX-delta)throw Error(at,"Limite superior do array excede Long.",ErrorCode::Subscript);
                VariableInfo definition;definition.type=slot->type;definition.lower=lower;definition.upper=lower+delta;definition.at=at;
                replacement=makeArray(definition,nullptr,slot->buffer&&slot->buffer.use_count()==1?old:0);
                std::memcpy(replacement->data(),raw,size);
            }
            tick(at,true);slot->buffer=std::move(replacement);
        }
    }else if(member=="receive"){
        auto target=reference(argument);
        if(!target.exists()||target.type=="string")throw Error(at,"UDP.Receive requer destino binario gravavel.",ErrorCode::TypeMismatch);
        if(size!=binarySize(target.type,program_,at))throw Error(at,"Tamanho do datagrama incompativel com o destino.");
        detail::validateBytes(raw,target.type,program_,at,checkpoint);tick(at,true);
        if(auto bytes=target.data())std::memcpy(bytes,raw,size);
        else target.set(readBinary(raw,target.type,program_,at),at);
    }else throw Error(at,"Metodo UDP desconhecido: "+member);
    object->received(*packet);return true;
}
}
