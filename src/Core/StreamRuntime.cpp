#include "Stream.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cstring>

namespace pie {
StreamInstance Runtime::newStream(Location at){
    streams_.erase(std::remove_if(streams_.begin(),streams_.end(),[](const auto& stream){return stream.expired();}),streams_.end());
    if(streams_.size()>=64)throw Error(at,"Limite de 64 instancias Stream simultaneas.",ErrorCode::ResourceLimit);
    auto stream=std::make_shared<StreamState>(program_.stringCode);streams_.push_back(stream);return stream;
}
StreamInstance Runtime::streamState(const std::string& owner,Location at){
    if(owner=="stream"){if(!stream_)stream_=newStream(at);return stream_;}
    auto slot=reference(owner,at);
    if(slot.exists()){
        auto value=slot.get();
        if(auto stream=std::get_if<StreamInstance>(&value);stream&&*stream)return *stream;
    }
    throw Error(at,"Instancia Stream ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
void Runtime::closeStreams()noexcept{
    for(const auto& weak:streams_)if(auto state=weak.lock())state->closeQuietly();
}
Value Runtime::streamGet(const std::string& owner,const std::string& member,Location at){
    return streamIo([&]{return streamState(owner,at)->get(member,at);},at);
}
void Runtime::streamSet(const std::string& owner,const std::string& member,const Value& value,Location at){
    streamIo([&]{streamState(owner,at)->set(member,value,at);return true;},at);
}
Value Runtime::streamCall(const std::string& owner,const std::string& member,const std::vector<Expression>& args,Location at){
    auto stream=streamState(owner,at);
    const auto checkpoint=[&]{if(cancelled_&&cancelled_->load())throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);};
    if(member=="close"||member=="flush")return streamIo([&]{if(member=="close")stream->close(at);else stream->flush(at);return true;},at);
    if(member=="seek"){
        auto value=evaluate(args[0]);const auto* offset=std::get_if<int64_t>(&value);
        if(!offset)throw Error(at,"Stream.Seek requer posicao inteira.",ErrorCode::TypeMismatch);
        return streamIo([&]{stream->seek(*offset,at);return true;},at);
    }
    if(member=="readline"){
        auto line=streamIo([&]{return stream->line(at,checkpoint);},at);
        if(!line)throw Error(at,"Leitura alem do fim do arquivo.",ErrorCode::EndOfFile);
        return std::move(*line);
    }
    if(member=="writeline"){
        const auto value=evaluate(args[0]);const auto* text=std::get_if<StringValue>(&value);
        if(!text)throw Error(at,"WriteLine requer String.",ErrorCode::TypeMismatch);
        return streamIo([&]{stream->writeLine(*text,at);return true;},at);
    }
    if(member=="readbytes"||member=="writebytes"){
        auto bytes=array(args[0],at);
        if(bytes->type!="byte")throw Error(at,"Stream requer array Byte inteiro.",ErrorCode::TypeMismatch);
        int64_t count=int64_t(bytes->size());
        if(args.size()==2){
            const auto value=evaluate(args[1]);const auto* requested=std::get_if<int64_t>(&value);
            if(!requested)throw Error(at,"Quantidade de bytes deve ser inteira.",ErrorCode::TypeMismatch);
            count=*requested;
        }
        if(count<0||uint64_t(count)>bytes->size())throw Error(at,"Quantidade de bytes fora do buffer.",ErrorCode::Subscript);
        if(member=="writebytes")return streamIo([&]{stream->write({reinterpret_cast<const char*>(bytes->data()),size_t(count)},at);return count;},at);
        auto data=streamIo([&]{return stream->read(size_t(count),at);},at);
        if(!data.empty())std::memcpy(bytes->data(),data.data(),data.size());
        return int64_t(data.size());
    }
    if(member=="writetype"){
        auto value=evaluate(args[0]);const auto* record=std::get_if<RecordValue>(&value);
        if(!record||!program_.types.count(record->type))throw Error(at,"WriteType requer Type.",ErrorCode::TypeMismatch);
        return streamIo([&]{stream->write({reinterpret_cast<const char*>(record->bytes.data()),record->bytes.size()},at);return true;},at);
    }
    if(member=="readtype"){
        auto target=reference(args[0]);
        if(!target.exists()||!program_.types.count(target.type))throw Error(at,"ReadType requer variavel Type gravavel.",ErrorCode::TypeMismatch);
        const auto size=binarySize(target.type,program_,at);
        auto data=streamIo([&]{
            auto bytes=stream->read(size,at);
            if(!bytes.empty()){
                if(bytes.size()!=size)throw Error(at,"Registro incompleto no fim do Stream.",ErrorCode::DeviceIo);
                detail::validateBytes(reinterpret_cast<const uint8_t*>(bytes.data()),target.type,program_,at,checkpoint);
            }
            return bytes;
        },at);
        if(data.empty())return false;
        target.set(RecordValue{target.type,{data.begin(),data.end()}},at);return true;
    }
    throw Error(at,"Metodo Stream desconhecido: "+member);
}
}
