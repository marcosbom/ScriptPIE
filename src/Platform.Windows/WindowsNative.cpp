#include "WindowsNative.h"
#include "Core/StringEncoding.h"
#include "Core/Date.h"
#include "Core/ValueOps.h"
#include <windows.h>
#include <dyncall.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>

namespace pie {
namespace {
constexpr size_t limit=1024*1024;
template<class Signed,class Unsigned> Signed signedBits(Unsigned value){
    static_assert(sizeof(Signed)==sizeof(Unsigned),"integral ABI width");
    Signed result;std::memcpy(&result,&value,sizeof(result));return result;
}
static_assert(sizeof(void*)==8&&sizeof(wchar_t)==2,"Declare backend requires Windows x64 and UTF-16 wchar_t");
std::wstring wide(const std::string& utf8,Location at){
    if(utf8.empty())return {};
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8.data(),int(utf8.size()),nullptr,0);
    if(!count)throw Error(at,"Texto UTF-8 invalido na chamada DLL.",ErrorCode::Encoding);
    std::wstring result(count,L'\0');if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8.data(),int(utf8.size()),result.data(),count))throw Error(at,"Conversao Unicode da DLL falhou.",ErrorCode::Encoding);return result;
}
std::string utf8(const std::wstring& text,Location at){
    if(text.empty())return {};
    int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    if(!count)throw Error(at,"UTF-16 invalido retornado pela DLL.",ErrorCode::Encoding);
    std::string result(count,'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),count,nullptr,nullptr))throw Error(at,"Conversao de retorno Unicode falhou.",ErrorCode::Encoding);return result;
}
StringValue returnedText(const void* pointer,bool unicode,StringCode code,Location at){
    if(!pointer)return StringValue::bytes("",code);
    uintptr_t address=reinterpret_cast<uintptr_t>(pointer);std::vector<uint8_t> data;
    size_t maximum=unicode?limit+2:limit+1,checked=0;
    while(data.size()<maximum){
        MEMORY_BASIC_INFORMATION memory{};
        if(!VirtualQuery(reinterpret_cast<const void*>(address),&memory,sizeof(memory))||memory.State!=MEM_COMMIT||(memory.Protect&(PAGE_NOACCESS|PAGE_GUARD)))throw Error(at,"Ponteiro de String retornado pela DLL nao pode ser lido.");
        uintptr_t end=reinterpret_cast<uintptr_t>(memory.BaseAddress)+memory.RegionSize;
        size_t count=std::min({size_t(end-address),size_t(512),maximum-data.size()});
        if(!count)throw Error(at,"Ponteiro de String da DLL sem progresso.");
        auto old=data.size();data.resize(old+count);SIZE_T read=0;
        BOOL ok=ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data.data()+old,count,&read);data.resize(old+read);
        size_t step=unicode?2:1;
        for(;checked+step<=data.size();checked+=step)if(data[checked]==0&&(!unicode||data[checked+1]==0))return StringValue::bytes(std::string(reinterpret_cast<const char*>(data.data()),checked),code);
        if(!ok||read!=count)throw Error(at,"Falha ao ler String retornada pela DLL.");
        address+=count;
    }
    throw Error(at,"String retornada pela DLL excede o limite ou nao possui NUL.",ErrorCode::StringLimit);
}
struct State {
    using SpxLastErrorFn=int32_t(*)(const char**);
    using SpxPulseCb=int32_t(*)(void*);
    using SpxSetPulseFn=void(*)(SpxPulseCb,void*);
    struct SpxHooks {SpxLastErrorFn lastError=nullptr;SpxSetPulseFn setPulse=nullptr;};
    std::mutex mutex;
    std::map<std::string,HMODULE> libraries;
    std::map<std::string,SpxHooks> spxHooks;
    std::map<std::pair<std::string,std::string>,void*> entries;
    DCCallVM* vm=nullptr;DWORD lastError=0;
    State(){vm=dcNewCallVM(4096);if(!vm)throw std::runtime_error("Nao foi possivel criar a VM de chamada nativa.");dcMode(vm,DC_CALL_C_X64_WIN64);}
    ~State(){for(const auto& entry:libraries)FreeLibrary(entry.second);dcFree(vm);}
    static int32_t spxPulseTrampoline(void* ctx)noexcept{auto* fn=static_cast<const std::function<int32_t()>*>(ctx);return fn&&*fn?(*fn)():0;}
    void* resolve(const Routine& routine,Location at,NativeOutcome& outcome){
        auto key=std::make_pair(routine.library,routine.entry);auto cached=entries.find(key);if(cached!=entries.end())return cached->second;
        HMODULE module=nullptr;auto library=libraries.find(routine.library);
        if(library==libraries.end()){
            auto path=wide(routine.library,at);module=LoadLibraryW(path.c_str());
            if(!module){DWORD error=GetLastError();lastError=error;outcome.lastError=int64_t(int32_t(error));outcome.captured=true;throw Error(at,"Nao foi possivel carregar DLL '"+routine.library+"' (Windows "+std::to_string(error)+").");}
            libraries.emplace(routine.library,module);
            SpxHooks hooks;
            auto le=GetProcAddress(module,"spx_last_error");
            auto sp=GetProcAddress(module,"spx_set_pulse");
            if(le)std::memcpy(&hooks.lastError,&le,sizeof(le));
            if(sp)std::memcpy(&hooks.setPulse,&sp,sizeof(sp));
            spxHooks.emplace(routine.library,hooks);
        }else module=library->second;
        FARPROC function=nullptr;
        if(routine.entry.size()>1&&routine.entry[0]=='#'){
            try{size_t used=0;auto ordinal=std::stoul(routine.entry.substr(1),&used);if(used==routine.entry.size()-1&&ordinal>=1&&ordinal<=65535)function=GetProcAddress(module,reinterpret_cast<LPCSTR>(uintptr_t(ordinal)));}catch(...){}
        }else function=GetProcAddress(module,routine.entry.c_str());
        if(!function){DWORD error=GetLastError();lastError=error;outcome.lastError=int64_t(int32_t(error));outcome.captured=true;throw Error(at,"Export da DLL nao encontrado: "+routine.entry+" (Windows "+std::to_string(error)+").");}
        void* result=nullptr;static_assert(sizeof(result)==sizeof(function));std::memcpy(&result,&function,sizeof(result));entries.emplace(key,result);return result;
    }
    int32_t dispatchProvider(const std::string& binary,const std::string& entry,int64_t& cookie,
                             const PieSpxCycleEvent& event,Location at){
        std::lock_guard lock(mutex);
        Routine routine;
        routine.library=binary;routine.entry=entry;
        NativeOutcome outcome;
        auto function=resolve(routine,at,outcome);
        PieSpxCycleProvider provider=nullptr;
        static_assert(sizeof(provider)==sizeof(function));
        std::memcpy(&provider,&function,sizeof(provider));
        return provider(&cookie,&event);
    }
    Value call(const Routine& routine,std::vector<NativeArgument>& args,StringCode code,Location at,NativeOutcome& outcome){
        std::lock_guard lock(mutex);void* function=resolve(routine,at,outcome);
        dcReset(vm);dcMode(vm,DC_CALL_C_X64_WIN64);
        bool hasText=routine.returnType=="string"||std::any_of(args.begin(),args.end(),[](const NativeArgument& argument){return argument.type=="string";});
        if(!routine.fromSpx&&hasText&&routine.unicode!=(code==StringCode::Unicode))throw Error(at,"Padrao String incompativel com Declare.",ErrorCode::Encoding);
        for(size_t i=0;i<args.size();++i){auto& arg=args[i];
            auto type=detail::baseIntegerType(arg.type);
            if(type=="string"){
                dcArgPointer(vm,arg.data);
                if(routine.spxSizedStrings)dcArgLongLong(vm,int64_t(arg.bytes));
            }
            else if(routine.fromSpx&&arg.isArray){dcArgPointer(vm,arg.data);dcArgLongLong(vm,int64_t(arg.count));}
            else if(arg.byRef)dcArgPointer(vm,arg.data);
            else if(type=="byte"||type=="sbyte")dcArgChar(vm,signedBits<char>(uint8_t(std::get<int64_t>(arg.value))));
            else if(type=="boolean")dcArgChar(vm,std::get<bool>(arg.value)?1:0);
            else if(type=="short"||type=="ushort")dcArgShort(vm,signedBits<short>(uint16_t(std::get<int64_t>(arg.value))));
            else if(type=="integer"||type=="uinteger")dcArgInt(vm,signedBits<int>(uint32_t(std::get<int64_t>(arg.value))));
            else if(type=="long")dcArgLongLong(vm,std::get<int64_t>(arg.value));
            else if(type=="ulong")dcArgLongLong(vm,signedBits<int64_t>(std::get<uint64_t>(arg.value)));
            else if(type=="float")dcArgFloat(vm,static_cast<float>(std::get<double>(arg.value)));
            else if(type=="double")dcArgDouble(vm,std::get<double>(arg.value));
            else if(type=="date")dcArgDouble(vm,std::get<DateValue>(arg.value).serial);
            else if(type=="currency")dcArgLongLong(vm,std::get<CurrencyValue>(arg.value).scaled);
            else throw Error(at,"Tipo ByVal nao suportado na DLL: "+arg.type,ErrorCode::TypeMismatch);
        }
        const bool spxArrayReturn=routine.fromSpx&&routine.function&&routine.arrayResult.array;
        const void* outArrayPtr=nullptr;
        int64_t outArrayCount=0;
        if(spxArrayReturn){dcArgPointer(vm,&outArrayPtr);dcArgPointer(vm,&outArrayCount);}
        int64_t returnedBytes=0;
        if(routine.spxSizedStrings&&!spxArrayReturn&&routine.returnType=="string")dcArgPointer(vm,&returnedBytes);
        if(dcGetError(vm)!=DC_ERROR_NONE)throw Error(at,"ABI de chamada nativa nao suportada.");
        const auto base=detail::baseIntegerType(routine.returnType);
        SpxHooks hooks;
        if(routine.fromSpx){if(auto it=spxHooks.find(routine.library);it!=spxHooks.end())hooks=it->second;}
        struct PulseGuard {SpxSetPulseFn fn=nullptr;~PulseGuard(){if(fn)fn(nullptr,nullptr);}} pulseGuard;
        if(routine.fromSpx&&hooks.setPulse&&outcome.pulse){hooks.setPulse(&spxPulseTrampoline,&outcome.pulse);pulseGuard.fn=hooks.setPulse;}
        SetLastError(lastError);auto begin=std::chrono::steady_clock::now();Value result=int64_t(0);void* pointer=nullptr;
        {
            if(!routine.function||spxArrayReturn)dcCallVoid(vm,function);
            else if(routine.returnType=="string")pointer=dcCallPointer(vm,function);
            else if(base=="byte")result=int64_t(uint8_t(dcCallChar(vm,function)));
            else if(base=="sbyte")result=int64_t(int8_t(dcCallChar(vm,function)));
            else if(routine.returnType=="boolean")result=uint8_t(dcCallChar(vm,function))!=0;
            else if(base=="short")result=int64_t(dcCallShort(vm,function));
            else if(base=="ushort")result=int64_t(uint16_t(dcCallShort(vm,function)));
            else if(base=="integer")result=int64_t(dcCallInt(vm,function));
            else if(base=="uinteger")result=int64_t(uint32_t(dcCallInt(vm,function)));
            else if(base=="long")result=int64_t(dcCallLongLong(vm,function));
            else if(base=="ulong")result=uint64_t(dcCallLongLong(vm,function));
            else if(routine.returnType=="currency")result=CurrencyValue{int64_t(dcCallLongLong(vm,function))};
            else if(routine.returnType=="float")result=double(dcCallFloat(vm,function));
            else if(routine.returnType=="double"||routine.returnType=="date")result=dcCallDouble(vm,function);
        }
        // No Win32/NLS/conversion operation may intervene before this capture.
        lastError=GetLastError();outcome.lastError=int64_t(int32_t(lastError));outcome.captured=true;outcome.duration=std::chrono::steady_clock::now()-begin;
        for(auto& argument:args)if(argument.type=="string"){auto bytes=static_cast<uint8_t*>(argument.data);bytes[argument.bytes]=0;if(routine.unicode)bytes[argument.bytes+1]=0;}
        if(routine.fromSpx&&hooks.lastError){
            const char* errMsg=nullptr;
            if(const int32_t errCode=hooks.lastError(&errMsg);errCode!=0){
                throw Error(at,errMsg&&*errMsg?std::string(errMsg):std::string("Erro na biblioteca SPX."),static_cast<ErrorCode>(errCode));
            }
        }
        if(spxArrayReturn){
            if(outArrayCount<0||(outArrayCount>0&&!outArrayPtr))
                throw Error(at,"Array retornado pela biblioteca SPX invalido.",ErrorCode::InvalidArgument);
            if(size_t(outArrayCount)>MaxArrayElements)
                throw Error(at,"Array retornado pela biblioteca SPX excede o limite de elementos.",ErrorCode::ResourceLimit);
            outcome.arrayResult.active=true;
            outcome.arrayResult.count=size_t(outArrayCount);
            if(outArrayCount>0){
                if(routine.returnType=="string"){
                    outcome.arrayResult.strings.reserve(size_t(outArrayCount));
                    const auto* const items=static_cast<const void* const*>(outArrayPtr);
                    for(int64_t i=0;i<outArrayCount;++i){
                        const void* itemPtr=items[i];
                        if(routine.utf8){
                            auto raw=returnedText(itemPtr,false,StringCode::Ansi,at);
                            outcome.arrayResult.strings.push_back(encodeString(raw.str(),code,at));
                        }else if(routine.unicode!=(code==StringCode::Unicode)){
                            const StringCode nativeCode=routine.unicode?StringCode::Unicode:StringCode::Ansi;
                            auto raw=returnedText(itemPtr,routine.unicode,nativeCode,at);
                            outcome.arrayResult.strings.push_back(encodeString(stringToUtf8(raw,nativeCode,at),code,at));
                        }else{
                            outcome.arrayResult.strings.push_back(returnedText(itemPtr,routine.unicode,code,at));
                        }
                    }
                }else{
                    const size_t stride=(base=="byte"||base=="sbyte"||routine.returnType=="boolean")?1:
                        (base=="short"||base=="ushort")?2:
                        (base=="integer"||base=="uinteger"||routine.returnType=="float")?4:
                        (base=="long"||base=="ulong"||routine.returnType=="double"||routine.returnType=="date"||routine.returnType=="currency")?8:0;
                    if(!stride)throw Error(at,"Tipo de retorno array SPX nao suportado: "+routine.returnType,ErrorCode::TypeMismatch);
                    const size_t totalBytes=size_t(outArrayCount)*stride;
                    outcome.arrayResult.rawBytes.resize(totalBytes);
                    std::memcpy(outcome.arrayResult.rawBytes.data(),outArrayPtr,totalBytes);
                }
            }
            return result;
        }
        if(routine.function&&routine.returnType=="date")result=dateFromSerial(std::get<double>(result),at);
        if(routine.function&&routine.returnType=="string"){
            if(routine.spxSizedStrings){
                if(returnedBytes<0||returnedBytes%2||(returnedBytes>0&&!pointer))
                    throw Error(at,"String SPX com comprimento invalido.",ErrorCode::Encoding);
                if(returnedBytes>1024*1024)
                    throw Error(at,"String SPX excede 1 MiB.",ErrorCode::StringLimit);
                auto bytes=returnedBytes?std::string(static_cast<const char*>(pointer),size_t(returnedBytes)):std::string{};
                auto raw=StringValue::bytes(bytes,StringCode::Unicode);
                result=encodeString(stringToUtf8(raw,StringCode::Unicode,at),code,at);
            }else if(routine.fromSpx&&routine.utf8){
                auto raw=returnedText(pointer,false,StringCode::Ansi,at);
                result=encodeString(raw.str(),code,at);
            }else if(routine.fromSpx&&routine.unicode!=(code==StringCode::Unicode)){
                const StringCode nativeCode=routine.unicode?StringCode::Unicode:StringCode::Ansi;
                auto raw=returnedText(pointer,routine.unicode,nativeCode,at);
                result=encodeString(stringToUtf8(raw,nativeCode,at),code,at);
            }else{
                result=returnedText(pointer,routine.unicode,code,at);
            }
        }
        return result;
    }
};
}
void initializeWindowsStringEncoding(){
    static std::once_flag once;
    std::call_once(once,[]{
        AnsiCodec codec;
        codec.encode=[](const std::string& source,Location at){
            auto text=wide(source,at);if(text.empty())return std::string();UINT cp=GetACP();BOOL used=FALSE;DWORD flags=cp==CP_UTF8?WC_ERR_INVALID_CHARS:WC_NO_BEST_FIT_CHARS;
            auto fallback=cp==CP_UTF8?nullptr:&used;int count=WideCharToMultiByte(cp,flags,text.data(),int(text.size()),nullptr,0,nullptr,fallback);
            if(!count||used)throw Error(at,"Caractere nao representavel na pagina ANSI do Windows.",ErrorCode::Encoding);
            std::string result(count,0);if(!WideCharToMultiByte(cp,flags,text.data(),int(text.size()),result.data(),count,nullptr,fallback)||used)throw Error(at,"Conversao ANSI invalida.",ErrorCode::Encoding);return result;
        };
        codec.decode=[](const std::string& source,Location at){
            if(source.empty())return std::string();
            UINT cp=GetACP();int count=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,source.data(),int(source.size()),nullptr,0);
            if(!count)throw Error(at,"Sequencia ANSI invalida para a pagina do Windows.",ErrorCode::Encoding);
            std::wstring result(count,0);if(!MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,source.data(),int(source.size()),result.data(),count))throw Error(at,"Conversao ANSI invalida.",ErrorCode::Encoding);return utf8(result,at);
        };
        configureAnsiCodec(std::move(codec));
    });
}
NativeServices windowsNativeServices(){
    initializeWindowsStringEncoding();
    auto state=std::make_shared<State>();NativeServices services;
    services.call=[state](const Routine& routine,std::vector<NativeArgument>& args,StringCode code,Location at,NativeOutcome& outcome){return state->call(routine,args,code,at,outcome);};
    services.readText=[state](int64_t pointer,bool unicode,StringCode code,Location at){if(unicode!=(code==StringCode::Unicode))throw Error(at,"Conversor ANSI/Unicode incompativel com Option String Code.",ErrorCode::Encoding);std::lock_guard lock(state->mutex);return returnedText(reinterpret_cast<const void*>(static_cast<uintptr_t>(static_cast<uint64_t>(pointer))),unicode,code,at);};
    services.independent=[](NativeServices& target){target=windowsNativeServices();};
    services.cycleProvider=[state](const std::string& binary,const std::string& entry,int64_t& cookie,
                                  const PieSpxCycleEvent& event,Location at){
        return state->dispatchProvider(binary,entry,cookie,event,at);
    };
    return services;
}
}
