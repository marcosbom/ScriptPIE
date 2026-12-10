#include "Script.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "TypeInfo.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <cstring>
#include <map>

namespace pie {
Value Runtime::invokeNative(const Routine& routine,const std::vector<Expression>& arguments,Location at,std::optional<int64_t> receiver,ArraySlotPtr* arrayResult,bool defaultInstance){
    if(!program_.nativeServices.call)throw Error(at,"Servico de DLL nao disponivel neste backend.");
    const size_t count=routine.parameters.size();
    if(arguments.size()>count)throw Error(at,"Argumentos Declare em excesso.");
    std::vector<NativeArgument> values;values.reserve(count+size_t(receiver.has_value())+2);
    if(routine.fromSpx){
        // SPX exposes by-value scalars, exact numeric arrays and explicit-encoding Strings.
        if(routine.spxProvider>=0){
            values.push_back({"long",false,false,spxSession(size_t(routine.spxProvider),at)});
            if(routine.spxProviderFactory)values.push_back({"long",false,false,int64_t(defaultInstance)});
        }
        if(receiver){NativeArgument self;self.type="long";self.value=*receiver;values.push_back(std::move(self));}
        std::vector<Array> borrowed;
        std::vector<Reference> byRefStrings;
        std::vector<StringValue> ownedStrings;
        std::vector<std::string> ownedUtf8;
        ownedStrings.reserve(count);
        ownedUtf8.reserve(count);
        auto scope=frames_.empty()?nullptr:frames_.back()->routine;
        for(size_t i=0;i<count;++i){
            const auto& parameter=routine.parameters[i];
            auto argument=i<arguments.size()?arguments[i]:Expression();
            if(!argument&&!parameter.optional)throw Error(at,"Argumento SPX obrigatorio: "+parameter.name);
            const Location argAt=argument?argument->at:at;
            tick(argAt);
            NativeArgument value;value.type=parameter.type;value.byRef=parameter.byRef;
            if(parameter.array){
                auto slot=arraySlot(argument,argument->at);
                if(slot->type!=parameter.type)throw Error(argument->at,"Tipo do array SPX incompativel.",ErrorCode::TypeMismatch);
                value.isArray=true;
                if(slot->buffer){
                    auto storage=borrowArray(slot,argument->at);
                    value.data=storage->data();value.bytes=storage->byteSize();value.count=storage->size();
                    borrowed.push_back(std::move(storage)); // Later arguments may resize the source array.
                }
            }else if(parameter.type=="string"){
                if(parameter.byRef){
                    if(routine.utf8||routine.unicode!=(program_.stringCode==StringCode::Unicode))
                        throw Error(argument->at,"Parametro ByRef String em SPX requer StringCode igual a Option String Code.",ErrorCode::Encoding);
                    Reference target;
                    if(!detail::constantInfo(program_,scope,argument->text))target=reference(argument);
                    if(!target.exists()||target.type!="string")
                        throw Error(argument->at,"Parametro ByRef String em SPX requer variavel String gravavel.",ErrorCode::TypeMismatch);
                    auto* text=target.stringStorage();
                    if(!text)throw Error(argument->at,"Armazenamento String indisponivel.",ErrorCode::Uninitialized);
                    value.data=text->data();value.bytes=text->size();
                    byRefStrings.push_back(std::move(target));
                }else{
                    auto source=argument?evaluate(argument):parameter.defaultValue;
                    auto converted=detail::convert(std::move(source),"string",argAt);
                    const auto& sv=std::get<StringValue>(converted);
                    if(routine.utf8){
                        auto utf8Text=stringToUtf8(sv,program_.stringCode,argAt);
                        if(utf8Text.find('\0')!=std::string::npos)throw Error(argAt,"Texto UTF-8 SPX nao aceita caractere NUL interno.");
                        ownedUtf8.push_back(std::move(utf8Text));
                        value.data=ownedUtf8.back().data();value.bytes=ownedUtf8.back().size();
                    }else if(routine.unicode==(program_.stringCode==StringCode::Unicode)){
                        ownedStrings.push_back(sv);
                        value.data=ownedStrings.back().data();value.bytes=ownedStrings.back().size();
                    }else{
                        const StringCode targetCode=routine.unicode?StringCode::Unicode:StringCode::Ansi;
                        ownedStrings.push_back(encodeString(stringToUtf8(sv,program_.stringCode,argAt),targetCode,argAt));
                        value.data=ownedStrings.back().data();value.bytes=ownedStrings.back().size();
                    }
                }
            }else{
                auto source=argument?evaluate(argument):parameter.defaultValue;
                if((value.type=="double"||value.type=="float")&&std::holds_alternative<double>(source))value.value=std::get<double>(source);
                else value.value=detail::convert(std::move(source),value.type,argAt);
            }
            values.push_back(std::move(value));
        }
        tick(at,true);NativeOutcome outcome;Value result;
        if(routine.spxProvider>=0&&outputGuard_)outputGuard_->checkpointSpx(size_t(routine.spxProvider));
        outcome.pulse=[this,at]() -> int32_t {try{tick(at,true);return 0;}catch(const Error& e){return static_cast<int32_t>(e.code);}};
        const auto begin=std::chrono::steady_clock::now();
        auto finish=[&]{
            deadline_+=std::chrono::steady_clock::now()-begin;
            if(outcome.captured)lastDllError_=outcome.lastError;
            for(auto& ref:byRefStrings)if(auto* text=ref.stringStorage())text->terminate();
        };
        try{result=program_.nativeServices.call(routine,values,program_.stringCode,at,outcome);}
        catch(...){finish();throw;}
        finish();tick(at,true);
        if(routine.function&&routine.arrayResult.array){
            if(!arrayResult)throw Error(at,"Use o array retornado pela funcao SPX.",ErrorCode::TypeMismatch);
            VariableInfo definition;definition.type=routine.returnType;definition.dynamic=true;definition.at=at;
            auto slot=makeArraySlot(definition);
            if(outcome.arrayResult.active&&outcome.arrayResult.count>0){
                definition.lower=0;definition.upper=int64_t(outcome.arrayResult.count)-1;
                slot->buffer=makeArray(definition);
                if(routine.returnType=="string"){
                    for(size_t i=0;i<outcome.arrayResult.strings.size();++i){
                        tick(at);
                        slot->buffer->set(i,std::move(outcome.arrayResult.strings[i]),at);
                    }
                }else{
                    std::memcpy(slot->buffer->data(),outcome.arrayResult.rawBytes.data(),outcome.arrayResult.rawBytes.size());
                }
            }
            *arrayResult=std::move(slot);
            return int64_t(0);
        }
        return routine.function?detail::convert(std::move(result),routine.returnType,at):Value(int64_t(0));
    }
    std::vector<Reference> targets(count);
    std::vector<Reference> directStorage;
    std::vector<std::vector<uint8_t>> buffers(count);
    std::vector<Array> arrays(count);
    std::map<std::pair<Value*,std::string>,void*> aliases;
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    for(size_t i=0;i<count;++i){
        const auto& parameter=routine.parameters[i];auto argument=i<arguments.size()?arguments[i]:Expression();tick(at);
        NativeArgument value;value.type=parameter.type;value.byRef=parameter.byRef;
        if(argument&&!detail::wholeArray(argument,program_,scope).empty()){
            if(!parameter.byRef)throw Error(at,"Array nativo requer ByRef.");
            arrays[i]=array(argument,argument->at);auto& storage=arrays[i];
            if(parameter.type!="any"&&(!parameter.array||parameter.type!=storage->type))throw Error(at,"Tipo do array nativo incompativel.",ErrorCode::TypeMismatch);
            if(storage->type=="string")throw Error(at,"Array String nao e buffer nativo fixo.",ErrorCode::TypeMismatch);
            value.type=storage->type;value.data=storage->data();value.bytes=storage->byteSize();values.push_back(std::move(value));continue;
        }
        if(parameter.array)throw Error(at,"Parametro nativo requer array inteiro.");
        Reference target;
        if(parameter.byRef&&argument&&!detail::constantInfo(program_,scope,argument->text))target=reference(argument);
        if(target.exists()&&parameter.type!="any"&&target.type!=parameter.type)throw Error(at,"Tipo ByRef nativo incompativel.",ErrorCode::TypeMismatch);
        if(parameter.type=="any"){
            value.type=target.exists()?target.type:argument&&!argument->valueType.empty()?argument->valueType:std::string();
            if(value.type=="string")throw Error(at,"Declare String explicitamente para converter texto; Any requer armazenamento fixo.",ErrorCode::TypeMismatch);
        }
        if(parameter.byRef&&target.exists()&&target.data()&&value.type!="string"){
            value.data=target.data();value.bytes=binarySize(value.type,program_,at);
            directStorage.push_back(std::move(target)); // Later arguments can rebind the object owning this field.
            values.push_back(std::move(value));continue;
        }
        if(value.type=="string"&&parameter.byRef&&target.exists()){targets[i]=target;values.push_back(std::move(value));continue;}
        Value source=argument?(target.exists()?target.get():evaluate(argument)):parameter.defaultValue;
        if(parameter.type=="any"&&(value.type.empty()||value.type=="any"||value.type=="number"))value.type=detail::valueType(source);
        if(parameter.type=="any"&&value.type=="string")throw Error(at,"Any requer armazenamento fixo.",ErrorCode::TypeMismatch);
        value.value=detail::convert(std::move(source),value.type,at);
        if(parameter.byRef){
            targets[i]=target;
            if(value.type!="string"){
                value.bytes=binarySize(value.type,program_,at);
                auto key=std::make_pair(target.value,value.type);auto found=target.value?aliases.find(key):aliases.end();
                if(found!=aliases.end())value.data=found->second;
                else{buffers[i].resize(value.bytes);writeBinary(buffers[i].data(),value.type,value.value,program_,at);value.data=buffers[i].data();if(target.value)aliases.emplace(key,value.data);}
            }
        }
        values.push_back(std::move(value));
    }
    for(size_t i=0;i<count;++i)if(values[i].type=="string"){auto text=targets[i].exists()?targets[i].stringStorage():std::get_if<StringValue>(&values[i].value);if(!text)throw Error(at,"Armazenamento String indisponivel.",ErrorCode::Uninitialized);values[i].data=text->data();values[i].bytes=text->size();}
    tick(at,true);NativeOutcome outcome;Value result;
    auto begin=std::chrono::steady_clock::now();
    auto finish=[&]{deadline_+=std::chrono::steady_clock::now()-begin;if(outcome.captured)lastDllError_=outcome.lastError;for(size_t i=0;i<count;++i)if(values[i].type=="string"){auto text=targets[i].exists()?targets[i].stringStorage():std::get_if<StringValue>(&values[i].value);text->terminate();}};
    try{result=program_.nativeServices.call(routine,values,program_.stringCode,at,outcome);finish();}
    catch(...){finish();throw;}
    // ByRef String already refers to its owned payload; repeated references preserve identity.
    for(size_t i=0;i<count;++i)if(targets[i].exists()){
        if(values[i].type=="string")continue;
        else if(values[i].data)targets[i].set(readBinary(static_cast<const uint8_t*>(values[i].data),values[i].type,program_,at),at);
    }
    tick(at,true);
    return routine.function?detail::convert(std::move(result),routine.returnType,at):Value(int64_t(0));
}
}
