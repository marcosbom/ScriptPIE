#include "Files.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <cstring>

namespace pie {
Value Runtime::invokeFiles(const std::string& name,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult){
    auto checkpoint=[&]{if(cancelled_&&cancelled_->load())throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);};
    auto timed=[&](auto&& operation){
        tick(at,true);const auto started=std::chrono::steady_clock::now();
        try{auto result=operation();deadline_+=std::chrono::steady_clock::now()-started;return result;}
        catch(...){deadline_+=std::chrono::steady_clock::now()-started;throw;}
    };
    if(detail::filesBinaryMethod(name)){
        const auto path=evaluate(arguments[0]);const auto code=program_.stringCode;
        const auto& operand=arguments[1];
        const auto overwrite=[&]{return arguments.size()>2&&arguments[2]&&detail::strictBool(evaluate(arguments[2]),arguments[2]->at);};
        const auto write=[&](const uint8_t* data,size_t size,bool replace){
            timed([&]{detail::filesWriteRaw(path,code,size?std::string_view(reinterpret_cast<const char*>(data),size):std::string_view{},replace,at);return true;});
            tick(at,true);
        };
        if(name=="files.writetype"){
            auto value=evaluate(operand);auto record=std::get_if<RecordValue>(&value);
            if(!record||!program_.types.count(record->type))throw Error(operand->at,"WriteType requer um Type de largura fixa.",ErrorCode::TypeMismatch);
            if(record->bytes.size()!=binarySize(record->type,program_,at))throw Error(at,"Type com tamanho binario invalido.",ErrorCode::Internal);
            write(record->bytes.data(),record->bytes.size(),overwrite());
            return true;
        }
        if(name=="files.readtype"){
            auto target=reference(operand);
            if(!target.exists()||!target.data()||!program_.types.count(target.type))throw Error(operand->at,"ReadType requer um Type gravavel.",ErrorCode::TypeMismatch);
            const auto size=binarySize(target.type,program_,at);
            auto bytes=timed([&]{
                auto data=detail::filesReadRaw(path,code,at);
                if(data.size()!=size)throw Error(at,"O tamanho do arquivo nao corresponde ao Type de destino.");
                detail::validateBytes(reinterpret_cast<const uint8_t*>(data.data()),target.type,program_,at,checkpoint);
                return data;
            });
            tick(at,true);std::memcpy(target.data(),bytes.data(),size);
            return true;
        }
        auto slot=arraySlot(operand,at);
        if(slot->type=="string")throw Error(operand->at,"Array String nao possui layout binario contiguo.",ErrorCode::TypeMismatch);
        if(name=="files.writearray"){
            const bool replace=overwrite();
            auto storage=slot->buffer?borrowArray(slot,at):Array{};
            write(storage?storage->data():nullptr,storage?storage->byteSize():0,replace);
            return true;
        }
        const auto stride=binarySize(slot->type,program_,at);
        const auto oldCount=slot->buffer?slot->buffer->size():0;
        auto bytes=timed([&]{
            auto data=detail::filesReadRaw(path,code,at);
            if(data.size()%stride||(!slot->dynamic&&data.size()/stride!=oldCount))
                throw Error(at,"O tamanho do arquivo nao corresponde ao array de destino.");
            if(data.size()/stride>MaxArrayElements)throw Error(at,"O arquivo excede o limite de elementos do array.",ErrorCode::ResourceLimit);
            if(data.size()/stride!=oldCount&&slot->locks)throw Error(at,"Array em uso; redimensionamento nao permitido.",ErrorCode::ArrayLocked);
            auto raw=reinterpret_cast<const uint8_t*>(data.data());
            for(size_t i=0;i<data.size();i+=stride){checkpoint();detail::validateBytes(raw+i,slot->type,program_,at,checkpoint);}
            return data;
        });
        const auto count=bytes.size()/stride;
        if(count!=oldCount){
            Array candidate;
            if(count){
                const int64_t lower=slot->buffer?slot->buffer->lower:0,delta=int64_t(count)-1;
                if(lower>INT64_MAX-delta)throw Error(at,"O limite superior do array excede Long.",ErrorCode::Subscript);
                VariableInfo definition;definition.type=slot->type;definition.lower=lower;definition.upper=lower+delta;definition.at=at;
                const auto credit=slot->buffer&&slot->buffer.use_count()==1?oldCount:0;
                candidate=makeArray(definition,nullptr,credit);
                std::memcpy(candidate->data(),bytes.data(),bytes.size());
            }
            tick(at,true);slot->buffer=std::move(candidate);
        }else{
            tick(at,true);if(count)std::memcpy(slot->buffer->data(),bytes.data(),bytes.size());
        }
        return true;
    }
    std::vector<std::optional<Value>> values;
    for(const auto& arg:arguments)values.push_back(arg?std::optional<Value>(evaluate(arg)):std::nullopt);
    auto result=timed([&]{return detail::filesOperation(name,values,program_.stringCode,at,checkpoint);});
    tick(at,true);
    if(auto scalar=std::get_if<Value>(&result))return std::move(*scalar);
    if(!arrayResult)throw Error(at,"Use o array retornado pela funcao Files.",ErrorCode::TypeMismatch);
    const auto& entries=std::get<std::vector<std::string>>(result);
    VariableInfo definition;definition.type="string";definition.dynamic=true;definition.at=at;
    auto slot=makeArraySlot(definition);
    if(!entries.empty()){
        definition.lower=0;definition.upper=int64_t(entries.size())-1;
        slot->buffer=makeArray(definition);
        for(size_t i=0;i<entries.size();++i){tick(at);slot->buffer->set(i,encodeString(entries[i],program_.stringCode,at),at);}
    }
    *arrayResult=std::move(slot);
    return int64_t(0);
}
}
