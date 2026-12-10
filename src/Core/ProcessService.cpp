#include "ProcessService.h"
#include "BinaryStorage.h"
#include "Files.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cstring>
#include <limits>

namespace pie {
namespace {
constexpr size_t MaxProcessObjects=64;
std::string utf8(const Value& value,StringCode code,Location at){
    const auto* text=std::get_if<StringValue>(&value);
    if(!text)throw Error(at,"Process requer String.",ErrorCode::TypeMismatch);
    auto converted=stringToUtf8(*text,code,at);
    if(converted.find('\0')!=std::string::npos)throw Error(at,"Argumento de processo contem NUL.");
    return converted;
}
std::string wide(const std::string& text,Location at){return encodeString(text,StringCode::Unicode,at).str();}
uint32_t processId(const Value& value,Location at,bool allowZero=false){
    if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
        throw Error(at,"PID requer argumento inteiro.",ErrorCode::TypeMismatch);
    const auto pid=std::get<int64_t>(detail::convert(value,"long",at));
    if(pid<(allowZero?0:1)||uint64_t(pid)>std::numeric_limits<uint32_t>::max())throw Error(at,"PID fora da faixa do Windows.");
    return uint32_t(pid);
}
uint32_t exitCodeArg(const Value& value,Location at){
    if(const auto* unsignedCode=std::get_if<uint64_t>(&value)){
        if(*unsignedCode>std::numeric_limits<uint32_t>::max())throw Error(at,"Codigo de saida fora da faixa DWORD.");
        return uint32_t(*unsignedCode);
    }
    if(const auto* signedCode=std::get_if<int64_t>(&value)){
        if(*signedCode<0||uint64_t(*signedCode)>std::numeric_limits<uint32_t>::max())throw Error(at,"Codigo de saida fora da faixa DWORD.");
        return uint32_t(*signedCode);
    }
    throw Error(at,"Codigo de saida requer inteiro.",ErrorCode::TypeMismatch);
}
uint64_t memoryAddress(const Value& value,Location at){
    if(const auto* unsignedAddr=std::get_if<uint64_t>(&value))return *unsignedAddr;
    if(const auto* signedAddr=std::get_if<int64_t>(&value)){
        if(*signedAddr<0)throw Error(at,"Endereco de memoria nao pode ser negativo.");
        return uint64_t(*signedAddr);
    }
    throw Error(at,"Endereco de memoria requer inteiro.",ErrorCode::TypeMismatch);
}
bool validMemoryRange(uint64_t address,size_t size,uint32_t pointerSize){
    if(!address)return false;
    const uint64_t limit=pointerSize==4?0xFFFFFFFFULL:std::numeric_limits<uint64_t>::max();
    if(address>limit)return false;
    if(!size)return true;
    return uint64_t(size-1)<=limit-address;
}
std::string_view memoryScalarType(std::string_view suffix){
    static constexpr std::string_view types[]{"byte","sbyte","short","ushort","integer","uinteger","long","ulong","float","double"};
    for(auto type:types)if(type==suffix)return type;
    return {};
}
ProcessAccess accessMode(const Value& value,Location at){
    const auto* signedMode=std::get_if<int64_t>(&value);
    const auto* unsignedMode=std::get_if<uint64_t>(&value);
    if(!signedMode&&!unsignedMode)throw Error(at,"ProcessAccess requer inteiro.",ErrorCode::TypeMismatch);
    if(signedMode&&*signedMode<0)throw Error(at,"Modo ProcessAccess invalido.");
    const auto mode=signedMode?uint64_t(*signedMode):*unsignedMode;
    if(mode>uint64_t(ProcessAccessMask))throw Error(at,"Modo ProcessAccess invalido.");
    return ProcessAccess(mode);
}
uint64_t affinityMask(const Value& value,Location at){
    if(const auto* mask=std::get_if<uint64_t>(&value);mask&&*mask)return *mask;
    if(const auto* mask=std::get_if<int64_t>(&value);mask&&*mask>0)return uint64_t(*mask);
    if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
        throw Error(at,"Affinity requer uma mascara inteira.",ErrorCode::TypeMismatch);
    throw Error(at,"Affinity requer uma mascara positiva.");
}
struct ProcessQuery {std::string_view name;ProcessField field;ProcessSignature signature;};
const ProcessQuery* processQuery(std::string_view name){
    static constexpr ProcessQuery queries[]{
        {"processes.exists",ProcessField::Exists,{"boolean","l",1}},
        {"processes.name",ProcessField::Name,{"string","l",1}},
        {"processes.path",ProcessField::Path,{"string","l",1}},
        {"processes.parentpid",ProcessField::ParentPid,{"long","l",1}},
        {"processes.parentname",ProcessField::ParentName,{"string","l",1}},
        {"processes.parentpath",ProcessField::ParentPath,{"string","l",1}},
        {"processes.threads",ProcessField::Threads,{"long","l",1}},
        {"processes.user",ProcessField::User,{"string","l",1}},
        {"processes.commandline",ProcessField::CommandLine,{"string","l",1}},
        {"processes.memory",ProcessField::Memory,{"ulong","ll",1}},
        {"processes.cputimems",ProcessField::CpuTimeMs,{"double","l",1}},
        {"processes.createdat",ProcessField::CreatedAt,{"date","l",1}},
        {"processes.sessionid",ProcessField::SessionId,{"long","l",1}},
    };
    for(const auto& entry:queries)if(entry.name==name)return &entry;
    return nullptr;
}
}
std::optional<int64_t> processMemoryConstant(std::string_view name){
    if(name=="memorykind.working")return int64_t(ProcessMemoryKind::Working);
    if(name=="memorykind.private")return int64_t(ProcessMemoryKind::Private);
    if(name=="memorykind.shared")return int64_t(ProcessMemoryKind::Shared);
    if(name=="memorykind.commit")return int64_t(ProcessMemoryKind::Commit);
    return {};
}
std::optional<int64_t> processAccessConstant(std::string_view name){
    if(name=="processaccess.observe")return int64_t(ProcessAccess::Observe);
    if(name=="processaccess.control")return int64_t(ProcessAccess::Control);
    if(name=="processaccess.memoryread")return int64_t(ProcessAccess::MemoryRead);
    if(name=="processaccess.memorywrite")return int64_t(ProcessAccess::MemoryWrite);
    return {};
}
const char* systemProcessProperty(std::string_view name){
    if(name=="system.processid")return "long";
    if(name=="system.affinity")return "ulong";
    return nullptr;
}
const ProcessSignature* processesSignature(std::string_view name){
    static constexpr ProcessSignature list{"long()","s",0},find{"long","s",1},affinity{"ulong","",0},kill{"boolean","ll",1};
    if(name=="processes.systemaffinity")return &affinity;
    if(name=="processes.list")return &list;
    if(name=="processes.find")return &find;
    if(name=="processes.kill")return &kill;
    if(const auto* query=processQuery(name))return &query->signature;
    return nullptr;
}
const ProcessSignature* processMethod(std::string_view member){
    static constexpr ProcessSignature start{"long","a",0},open{"boolean","ll",1},action{"boolean","",0};
    static constexpr ProcessSignature moduleQuery{"ulong","s",0},resolvePtr{"ulong","lo",2},readable{"boolean","ll",2};
    static constexpr ProcessSignature readStr{"string","llb",2},readArr{"boolean","lFl",2},writeArr{"boolean","lfl",2};
    static constexpr ProcessSignature readRec{"boolean","lT",2},writeRec{"boolean","lt",2};
    static constexpr ProcessSignature writeInt{"boolean","ll",2},writeReal{"boolean","ln",2};
    static constexpr ProcessSignature readByte{"byte","l",1},readSByte{"sbyte","l",1},readShort{"short","l",1},readUShort{"ushort","l",1};
    static constexpr ProcessSignature readInteger{"integer","l",1},readUInteger{"uinteger","l",1},readLong{"long","l",1},readULong{"ulong","l",1};
    static constexpr ProcessSignature readFloat{"float","l",1},readDouble{"double","l",1};
    if(member=="start")return &start;
    if(member=="open")return &open;
    if(member=="close"||member=="kill")return &action;
    if(member=="memory.modulebase"||member=="memory.modulesize")return &moduleQuery;
    if(member=="memory.resolvepointer")return &resolvePtr;
    if(member=="memory.isreadable")return &readable;
    if(member=="memory.readstring")return &readStr;
    if(member=="memory.readarray")return &readArr;
    if(member=="memory.writearray")return &writeArr;
    if(member=="memory.readtype")return &readRec;
    if(member=="memory.writetype")return &writeRec;
    if(member=="memory.readbyte")return &readByte;
    if(member=="memory.readsbyte")return &readSByte;
    if(member=="memory.readshort")return &readShort;
    if(member=="memory.readushort")return &readUShort;
    if(member=="memory.readinteger")return &readInteger;
    if(member=="memory.readuinteger")return &readUInteger;
    if(member=="memory.readlong")return &readLong;
    if(member=="memory.readulong")return &readULong;
    if(member=="memory.readfloat")return &readFloat;
    if(member=="memory.readdouble")return &readDouble;
    if(member=="memory.writefloat"||member=="memory.writedouble")return &writeReal;
    if(member.rfind("memory.write",0)==0){
        const auto type=memoryScalarType(member.substr(12));
        if(!type.empty()&&type!="float"&&type!="double")return &writeInt;
    }
    return nullptr;
}
const char* processProperty(std::string_view member){
    if(member=="executable"||member=="directory")return "string";
    if(member=="pid"||member=="exitcode"||member=="launchaccess"||member==ProcessPointerSizeKey)return "long";
    if(member=="running")return "boolean";
    if(member=="affinity")return "ulong";
    return nullptr;
}
bool processPropertyWritable(std::string_view member){
    return member=="executable"||member=="directory"||member=="affinity"||member=="launchaccess";
}
bool processMember(const std::string& name,const Program& p,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==name.npos)return false;
    auto receiver=name.substr(0,dot);member=name.substr(dot+1);
    const auto isProcess=[&](const std::string& key){return key=="process"||detail::symbolType(p,scope,key)=="process";};
    if(isProcess(receiver)){owner=std::move(receiver);return true;}
    const auto branchDot=receiver.rfind('.');
    if(branchDot==receiver.npos||!processBranch(std::string_view(receiver).substr(branchDot+1)))return false;
    receiver.resize(branchDot);
    if(!isProcess(receiver))return false;
    owner=std::move(receiver);member=name.substr(branchDot+1);
    return true;
}
ProcessInstance Runtime::newProcess(Location at){
    if(worker_)throw Error(at,"Process indisponivel neste runtime.",ErrorCode::Uninitialized);
    processObjects_.erase(std::remove_if(processObjects_.begin(),processObjects_.end(),[](const auto& p){return p.expired();}),processObjects_.end());
    if(processObjects_.size()>=MaxProcessObjects)throw Error(at,"Limite de 64 instancias Process.",ErrorCode::ResourceLimit);
    auto object=std::make_shared<ProcessObject>(program_.stringCode);processObjects_.push_back(object);return object;
}
ProcessInstance Runtime::processObject(const std::string& owner,Location at){
    if(worker_)throw Error(at,"Process indisponivel neste runtime.",ErrorCode::Uninitialized);
    if(owner=="process"){if(!process_)process_=newProcess(at);return process_;}
    auto value=read(owner,at);
    if(auto state=std::get_if<ProcessInstance>(&value);state&&*state)return *state;
    throw Error(at,"Instancia Process ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
void Runtime::closeProcesses()noexcept{
    for(const auto& weak:processObjects_)if(auto object=weak.lock()){object->handle.reset();object->launched=false;}
}
Value Runtime::processGet(const std::string& owner,const std::string& member,Location at){
    auto object=processObject(owner,at);const auto handle=object->handle;
    if(member=="executable")return object->executable;
    if(member=="directory")return object->directory;
    if(member=="launchaccess")return int64_t(object->launchAccess);
    if(member=="pid")return int64_t(handle?handle->id():0);
    if(member==ProcessPointerSizeKey){
        if(!handle)throw Error(at,"Memory.PointerSize requer um processo vinculado.",ErrorCode::BadHandle);
        return int64_t(streamIo([&]{return handle->pointerSize(at);},at));
    }
    if(member=="affinity"){
        if(!handle)throw Error(at,"Affinity requer um processo vinculado.",ErrorCode::BadHandle);
        return streamIo([&]{return handle->affinity(at);},at);
    }
    const auto status=handle?streamIo([&]{return handle->exitCode(at);},at):std::optional<uint32_t>{};
    if(member=="running")return bool(handle)&&!status;
    if(member=="exitcode"){
        if(!status)throw Error(at,"ExitCode requer um processo acompanhado que ja terminou.",ErrorCode::BadHandle);
        return int64_t(*status);
    }
    throw Error(at,"Propriedade Process desconhecida: "+member,ErrorCode::Internal);
}
Value Runtime::systemProcessGet(const std::string& name,Location at){
    if(worker_||!program_.processService)throw Error(at,"Servico de processos indisponivel.",ErrorCode::Uninitialized);
    if(name=="system.processid")return int64_t(program_.processService->currentId());
    return streamIo([&]{return program_.processService->currentAffinity(at);},at);
}
void Runtime::systemProcessSetAffinity(const Value& value,Location at){
    if(worker_||!program_.processService)throw Error(at,"Servico de processos indisponivel.",ErrorCode::Uninitialized);
    const auto mask=affinityMask(value,at);
    streamIo([&]{program_.processService->setCurrentAffinity(mask,at);},at);
}
void Runtime::processSet(const std::string& owner,const std::string& member,const Value& value,Location at){
    auto object=processObject(owner,at);
    if(member=="launchaccess"){object->launchAccess=accessMode(value,at);return;}
    if(member=="affinity"){
        if(!object->handle)throw Error(at,"Affinity requer um processo vinculado.",ErrorCode::BadHandle);
        const auto mask=affinityMask(value,at);
        streamIo([&]{object->handle->setAffinity(mask,at);},at);
        return;
    }
    auto text=encodeString(utf8(value,program_.stringCode,at),program_.stringCode,at);
    if(member=="executable")object->executable=std::move(text);
    else if(member=="directory")object->directory=std::move(text);
    else throw Error(at,"Propriedade Process nao gravavel: "+member);
}
Value Runtime::processesCall(const std::string& name,const std::vector<Expression>& args,Location at,ArraySlotPtr* arrayResult){
    if(worker_||!program_.processService)throw Error(at,"Servico Processes indisponivel.",ErrorCode::Uninitialized);
    if(name=="processes.systemaffinity")
        return streamIo([&]{return program_.processService->systemAffinity(at);},at);
    if(name=="processes.kill"){
        const auto pid=processId(evaluate(args[0]),args[0]->at);
        const auto code=args.size()>1&&args[1]?exitCodeArg(evaluate(args[1]),args[1]->at):uint32_t(1);
        return streamIo([&]{return program_.processService->kill(pid,code,at);},at);
    }
    if(const auto* spec=processQuery(name)){
        const auto pid=processId(evaluate(args[0]),args[0]->at,spec->field==ProcessField::Exists);
        if(!pid)return false;
        auto kind=ProcessMemoryKind::Working;
        if(spec->field==ProcessField::Memory&&args.size()>1&&args[1]){
            const auto value=evaluate(args[1]);
            const auto* signedValue=std::get_if<int64_t>(&value);
            const auto* unsignedValue=std::get_if<uint64_t>(&value);
            if(!signedValue&&!unsignedValue)throw Error(args[1]->at,"MemoryKind requer argumento inteiro.",ErrorCode::TypeMismatch);
            constexpr auto last=int64_t(ProcessMemoryKind::Commit);
            if(signedValue?(*signedValue<0||*signedValue>last):*unsignedValue>uint64_t(last))
                throw Error(args[1]->at,"Tipo de memoria desconhecido.");
            kind=ProcessMemoryKind(signedValue?*signedValue:int64_t(*unsignedValue));
        }
        auto answer=streamIo([&]{return program_.processService->query(pid,spec->field,kind,at);},at);
        if(const auto* text=std::get_if<StringValue>(&answer))return encodeString(stringToUtf8(*text,StringCode::Unicode,at),program_.stringCode,at);
        return answer;
    }
    const bool first=name=="processes.find";
    const auto query=!args.empty()&&args[0]?wide(utf8(evaluate(args[0]),program_.stringCode,args[0]->at),at):std::string{};
    const auto result=streamIo([&]{return program_.processService->find(query,first,at);},at);
    if(first)return result.empty()?int64_t(0):int64_t(result.front());
    if(!arrayResult)throw Error(at,"Use o array retornado por Processes.List.",ErrorCode::TypeMismatch);
    if(result.size()>MaxArrayElements)throw Error(at,"Lista de processos excede o limite de arrays.",ErrorCode::ResourceLimit);
    VariableInfo definition;definition.type="long";definition.dynamic=true;definition.at=at;
    auto slot=makeArraySlot(definition);
    if(!result.empty()){
        definition.upper=int64_t(result.size()-1);slot->buffer=makeArray(definition);
        for(size_t i=0;i<result.size();++i){tick(at);slot->buffer->set(i,int64_t(result[i]),at);}
    }
    *arrayResult=std::move(slot);return int64_t(0);
}
Value Runtime::processCall(const std::string& owner,const std::string& member,const std::vector<Expression>& args,Location at){
    auto object=processObject(owner,at);
    if(member=="close"){
        const bool bound=bool(object->handle);object->handle.reset();object->launched=false;return bound;
    }
    if(member=="kill"){
        if(!object->handle)return false;
        if(!object->launched)throw Error(at,"Process.Kill requer um processo iniciado por esta instancia.",ErrorCode::BadHandle);
        return streamIo([&]{return object->handle->kill(at);},at);
    }
    if(member.rfind("memory.",0)==0){
        const auto handle=object->handle;
        if(!handle)throw Error(at,"Process.Memory requer um processo vinculado.",ErrorCode::BadHandle);
        const auto action=std::string_view(member).substr(7);
        auto checkpoint=[&]{if(cancelled_&&cancelled_->load())throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);};
        if(action=="modulebase"||action=="modulesize"){
            const auto query=!args.empty()&&args[0]?wide(utf8(evaluate(args[0]),program_.stringCode,args[0]->at),args[0]->at):std::string{};
            const auto info=streamIo([&]{return handle->moduleInfo(query,at);},at);
            return action=="modulebase"?info.base:info.size;
        }
        if(action=="isreadable"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            const auto rawSize=std::get<int64_t>(detail::convert(evaluate(args[1]),"long",args[1]->at));
            if(rawSize<=0||uint64_t(rawSize)>MaxBinaryBytes)throw Error(args[1]->at,"Tamanho invalido para IsReadable.");
            return streamIo([&]{return handle->isReadable(addr,size_t(rawSize),at);},at);
        }
        if(action=="resolvepointer"){
            const auto base=memoryAddress(evaluate(args[0]),args[0]->at);
            auto slot=arraySlot(args[1],args[1]->at);
            if(!detail::integerType(slot->type))throw Error(args[1]->at,"ResolvePointer requer array inteiro de offsets.",ErrorCode::TypeMismatch);
            auto storage=slot->buffer?borrowArray(slot,at):Array{};
            const size_t count=storage?storage->size():0;
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            const uint64_t maxAddr=ptrSize==4?0xFFFFFFFFULL:std::numeric_limits<uint64_t>::max();
            auto readPtr=[&](uint64_t addr,uint64_t& out)->bool{
                if(!validMemoryRange(addr,ptrSize,ptrSize))return false;
                uint8_t buf[8]{};
                if(!streamIo([&]{return handle->readMemory(addr,buf,ptrSize,at);},at))return false;
                if(ptrSize==4){uint32_t p32=0;std::memcpy(&p32,buf,4);out=p32;}
                else{uint64_t p64=0;std::memcpy(&p64,buf,8);out=p64;}
                return out!=0;
            };
            auto addOffset=[&](uint64_t current,int64_t offset,uint64_t& out)->bool{
                if(offset>=0){
                    const uint64_t u=uint64_t(offset);
                    if(u>maxAddr-current)return false;
                    out=current+u;
                }else{
                    const uint64_t u=uint64_t(-(offset+1))+1ULL;
                    if(u>current)return false;
                    out=current-u;
                }
                return out!=0&&out<=maxAddr;
            };
            uint64_t ptr=0;
            if(!readPtr(base,ptr))return uint64_t(0);
            for(size_t i=0;i<count;++i){
                tick(at);
                const auto offset=std::get<int64_t>(detail::convert(storage->get(i,args[1]->at),"long",args[1]->at));
                uint64_t next=0;
                if(!addOffset(ptr,offset,next))return uint64_t(0);
                if(i+1<count){
                    if(!readPtr(next,ptr))return uint64_t(0);
                }else ptr=next;
            }
            return ptr;
        }
        if(action=="readstring"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            const auto maxUnitsRaw=std::get<int64_t>(detail::convert(evaluate(args[1]),"long",args[1]->at));
            if(maxUnitsRaw<0)throw Error(args[1]->at,"MaxUnidades nao pode ser negativo.");
            const bool unicode=args.size()>2&&args[2]?detail::strictBool(evaluate(args[2]),args[2]->at):false;
            const size_t unitSize=unicode?2:1;
            if(uint64_t(maxUnitsRaw)>MaxFixedStringBytes/unitSize)throw Error(args[1]->at,"ReadString excede o limite de 1 MiB.",ErrorCode::StringLimit);
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            if(!validMemoryRange(addr,maxUnitsRaw?unitSize:0,ptrSize))throw Error(args[0]->at,"Endereco de memoria fora da faixa do processo.");
            if(maxUnitsRaw==0){
                // Verify MemoryRead permission and process state even for zero-length read.
                streamIo([&]{return handle->readMemory(addr,nullptr,0,at);},at);
                return StringValue::bytes("",program_.stringCode);
            }
            const size_t totalBytes=size_t(maxUnitsRaw)*unitSize;
            const uint64_t maxAddr=ptrSize==4?0xFFFFFFFFULL:std::numeric_limits<uint64_t>::max();
            std::string raw;
            raw.reserve(std::min<size_t>(totalBytes,4096));
            uint64_t cur=addr;
            size_t remaining=totalBytes;
            std::vector<uint8_t> chunk(4096);
            while(remaining>0){
                checkpoint();
                const uint64_t toPageEnd=4096ULL-(cur&4095ULL);
                size_t step=size_t(std::min<uint64_t>(remaining,toPageEnd));
                if(unicode){
                    if(step<2)step=2;
                    else step&=~size_t(1);
                }
                if(cur>maxAddr||uint64_t(step-1)>maxAddr-cur)throw Error(at,"Falha ao ler string da memoria do processo.",ErrorCode::DeviceIo);
                if(!streamIo([&]{return handle->readMemory(cur,chunk.data(),step,at);},at))
                    throw Error(at,"Falha ao ler string da memoria do processo.",ErrorCode::DeviceIo);
                bool ended=false;
                if(unicode){
                    for(size_t i=0;i<step;i+=2){
                        if(chunk[i]==0&&chunk[i+1]==0){raw.append(reinterpret_cast<const char*>(chunk.data()),i);ended=true;break;}
                    }
                }else{
                    for(size_t i=0;i<step;++i){
                        if(chunk[i]==0){raw.append(reinterpret_cast<const char*>(chunk.data()),i);ended=true;break;}
                    }
                }
                if(ended)break;
                raw.append(reinterpret_cast<const char*>(chunk.data()),step);
                cur+=step;
                remaining-=step;
            }
            if(unicode){
                auto value=StringValue::bytes(std::move(raw),StringCode::Unicode);
                return program_.stringCode==StringCode::Unicode?std::move(value):encodeString(stringToUtf8(value,StringCode::Unicode,at),StringCode::Ansi,at);
            }
            auto value=StringValue::bytes(std::move(raw),StringCode::Ansi);
            return program_.stringCode==StringCode::Ansi?std::move(value):encodeString(stringToUtf8(value,StringCode::Ansi,at),StringCode::Unicode,at);
        }
        if(action=="readarray"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            auto slot=arraySlot(args[1],args[1]->at);
            if(slot->type=="string")throw Error(args[1]->at,"Array String nao possui layout binario contiguo.",ErrorCode::TypeMismatch);
            const bool hasCount=args.size()>2&&args[2];
            const int64_t reqCount=hasCount?std::get<int64_t>(detail::convert(evaluate(args[2]),"long",args[2]->at)):0;
            if(hasCount&&reqCount<0)throw Error(args[2]->at,"Quantidade nao pode ser negativa.");
            if(!slot->buffer){
                if(hasCount&&reqCount==0){
                    const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
                    if(!validMemoryRange(addr,0,ptrSize))return false;
                    return streamIo([&]{return handle->readMemory(addr,nullptr,0,at);},at);
                }
                throw Error(args[1]->at,"Array de destino nao dimensionado.",ErrorCode::Uninitialized);
            }
            auto storage=borrowArray(slot,at);
            const size_t count=hasCount?size_t(reqCount):storage->size();
            if(hasCount&&uint64_t(reqCount)>storage->size())throw Error(args[2]->at,"Quantidade excede o tamanho do array de destino.");
            const size_t stride=storage->stride();
            if(count>MaxBinaryBytes/stride)throw Error(at,"Leitura excede o limite de 16 MiB.",ErrorCode::ResourceLimit);
            const size_t bytes=count*stride;
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            if(!validMemoryRange(addr,bytes,ptrSize)){
                streamIo([&]{return handle->readMemory(0,nullptr,0,at);},at);
                return false;
            }
            if(!bytes)return streamIo([&]{return handle->readMemory(addr,nullptr,0,at);},at);
            std::vector<uint8_t> tmp(bytes);
            if(!streamIo([&]{return handle->readMemory(addr,tmp.data(),bytes,at);},at))return false;
            for(size_t i=0;i<bytes;i+=stride){checkpoint();detail::validateBytes(tmp.data()+i,slot->type,program_,at,checkpoint);}
            std::memcpy(storage->data(),tmp.data(),bytes);
            return true;
        }
        if(action=="writearray"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            auto slot=arraySlot(args[1],args[1]->at);
            if(slot->type=="string")throw Error(args[1]->at,"Array String nao possui layout binario contiguo.",ErrorCode::TypeMismatch);
            auto storage=slot->buffer?borrowArray(slot,at):Array{};
            const size_t avail=storage?storage->size():0;
            const bool hasCount=args.size()>2&&args[2];
            const int64_t reqCount=hasCount?std::get<int64_t>(detail::convert(evaluate(args[2]),"long",args[2]->at)):int64_t(avail);
            if(reqCount<0||uint64_t(reqCount)>avail)throw Error(hasCount?args[2]->at:args[1]->at,"Quantidade fora dos limites do array.");
            const size_t count=size_t(reqCount);
            const size_t stride=storage?storage->stride():binarySize(slot->type,program_,at);
            if(count>MaxBinaryBytes/stride)throw Error(at,"Escrita excede o limite de 16 MiB.",ErrorCode::ResourceLimit);
            const size_t bytes=count*stride;
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            if(!validMemoryRange(addr,bytes,ptrSize)){
                streamIo([&]{return handle->writeMemory(0,nullptr,0,at);},at);
                return false;
            }
            if(!bytes)return streamIo([&]{return handle->writeMemory(addr,nullptr,0,at);},at);
            return streamIo([&]{return handle->writeMemory(addr,storage->data(),bytes,at);},at);
        }
        if(action=="readtype"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            auto target=reference(args[1]);
            if(!target.exists()||!target.data()||!program_.types.count(target.type))throw Error(args[1]->at,"ReadType requer um Type gravavel.",ErrorCode::TypeMismatch);
            const size_t size=binarySize(target.type,program_,at);
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            if(!validMemoryRange(addr,size,ptrSize)){
                streamIo([&]{return handle->readMemory(0,nullptr,0,at);},at);
                return false;
            }
            std::vector<uint8_t> tmp(size);
            if(!streamIo([&]{return handle->readMemory(addr,tmp.data(),size,at);},at))return false;
            detail::validateBytes(tmp.data(),target.type,program_,at,checkpoint);
            std::memcpy(target.data(),tmp.data(),size);
            return true;
        }
        if(action=="writetype"){
            const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
            auto value=evaluate(args[1]);
            const auto* record=std::get_if<RecordValue>(&value);
            if(!record||!program_.types.count(record->type))throw Error(args[1]->at,"WriteType requer um Type de largura fixa.",ErrorCode::TypeMismatch);
            const size_t size=binarySize(record->type,program_,at);
            if(record->bytes.size()!=size)throw Error(at,"Type com tamanho binario invalido.",ErrorCode::Internal);
            const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
            if(!validMemoryRange(addr,size,ptrSize)){
                streamIo([&]{return handle->writeMemory(0,nullptr,0,at);},at);
                return false;
            }
            return streamIo([&]{return handle->writeMemory(addr,record->bytes.data(),size,at);},at);
        }
        if(action.rfind("read",0)==0){
            const auto scalar=memoryScalarType(action.substr(4));
            if(!scalar.empty()){
                const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
                const std::string type(scalar);
                const size_t size=binarySize(type,program_,at);
                const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
                if(!validMemoryRange(addr,size,ptrSize))throw Error(args[0]->at,"Endereco de memoria fora da faixa do processo.");
                uint8_t buf[8]{};
                if(!streamIo([&]{return handle->readMemory(addr,buf,size,at);},at))
                    throw Error(at,"Falha ao ler memoria do processo.",ErrorCode::DeviceIo);
                return readBinary(buf,type,program_,at);
            }
        }
        if(action.rfind("write",0)==0){
            const auto scalar=memoryScalarType(action.substr(5));
            if(!scalar.empty()){
                const auto addr=memoryAddress(evaluate(args[0]),args[0]->at);
                const std::string type(scalar);
                const size_t size=binarySize(type,program_,at);
                uint8_t buf[8]{};
                writeBinary(buf,type,evaluate(args[1]),program_,args[1]->at);
                const uint32_t ptrSize=streamIo([&]{return handle->pointerSize(at);},at);
                if(!validMemoryRange(addr,size,ptrSize)){
                    streamIo([&]{return handle->writeMemory(0,nullptr,0,at);},at);
                    return false;
                }
                return streamIo([&]{return handle->writeMemory(addr,buf,size,at);},at);
            }
        }
        throw Error(at,"Metodo Process.Memory desconhecido: "+member,ErrorCode::Internal);
    }
    if(!program_.processService)throw Error(at,"Servico de processos indisponivel.",ErrorCode::Uninitialized);
    if(finishingObjects_)throw Error(at,"Nao se pode iniciar ou acompanhar processo durante o encerramento.");
    const auto requireIdle=[&]{
        if(object->handle&&!streamIo([&]{return object->handle->exitCode(at);},at))
            throw Error(at,"A instancia Process ja acompanha um processo ativo. Use Close para liberar.",ErrorCode::BadHandle);
    };
    if(member=="open"){
        const auto pid=processId(evaluate(args[0]),args[0]->at);
        const auto access=args.size()>1&&args[1]
            ?accessMode(evaluate(args[1]),args[1]->at):ProcessAccess::Observe;
        requireIdle();
        auto handle=streamIo([&]{return program_.processService->open(pid,access,at);},at);
        if(!handle)return false;
        object->handle=std::move(handle);object->launched=false;return true;
    }
    if(member!="start")throw Error(at,"Metodo Process desconhecido: "+member,ErrorCode::Internal);
    const auto path=streamIo([&]{return detail::filesStreamPath(object->executable,program_.stringCode,false,at);},at);
    ProcessLaunch request;request.executable=wide(path.u8string(),at);
    size_t units=request.executable.size()/2;
    if(units>MaxCommandUnits)throw Error(at,"Linha de comando de Process excede o limite do Windows.");
    if(!args.empty()&&args[0]){
        auto slot=arraySlot(args[0],args[0]->at);
        if(slot->type!="string")throw Error(args[0]->at,"Process.Start requer array String().",ErrorCode::TypeMismatch);
        if(slot->buffer){
            auto storage=borrowArray(slot,at);
            if(storage->size()>1024)throw Error(at,"Process.Start permite ate 1024 argumentos.");
            request.arguments.reserve(storage->size());
            for(size_t i=0;i<storage->size();++i){
                tick(at);auto argument=wide(utf8(storage->get(i,at),program_.stringCode,args[0]->at),at);
                units+=argument.size()/2+3;
                if(units>MaxCommandUnits)throw Error(at,"Linha de comando de Process excede o limite do Windows.");
                request.arguments.push_back(std::move(argument));
            }
        }
    }
    auto directory=utf8(object->directory,program_.stringCode,at);
    if(directory.empty())directory=path.parent_path().u8string();
    else{
        auto target=std::filesystem::u8path(directory);
        if(!target.is_absolute())throw Error(at,"Process.Directory deve ser absoluto.");
        streamIo([&]{
            std::error_code error;
            if(!std::filesystem::is_directory(target,error))throw Error(at,"Diretorio de Process inexistente ou inacessivel.",ErrorCode::DeviceIo);
        },at);
    }
    request.directory=wide(directory,at);
    request.access=object->launchAccess;
    requireIdle();
    auto handle=streamIo([&]{return program_.processService->start(request,at);},at);
    if(!handle||!handle->id())throw Error(at,"PID ausente depois de Process.Start.",ErrorCode::Internal);
    object->handle=std::move(handle);object->launched=true;
    return int64_t(object->handle->id());
}
}
