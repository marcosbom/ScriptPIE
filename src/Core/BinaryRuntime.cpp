#include "Script.h"
#include "Collections.h"
#include "GuiService.h"
#include "BinaryStorage.h"
#include "Symbols.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <cstring>

namespace pie {
void Runtime::Reference::set(Value source,Location at)const{
    if(type.empty()&&store){store(source);return;}
    if(fixedStringUnits(type)){
        if(!store)throw Error(at,"Destino String fixa somente leitura.");
        store(source);
        return;
    }
    auto converted=detail::convert(std::move(source),type,at);
    if(value)*value=std::move(converted);else if(store)store(converted);else throw Error(at,"Destino somente leitura.");
}
StringValue* Runtime::Reference::stringStorage()const{return value?std::get_if<StringValue>(value):text?text():nullptr;}
uint8_t* Runtime::Reference::data()const{
    if(value){auto record=std::get_if<RecordValue>(value);return record?record->bytes.data():nullptr;}
    return bytes?bytes():nullptr;
}
Value Runtime::initialValue(const std::string& type,Location at)const{
    if(program_.classes.count(type))return ClassInstance{};
    if(detail::collectionType(type))return CollectionInstance{};
    if(program_.types.count(type)||fixedStringUnits(type))return RecordValue{type,std::vector<uint8_t>(binarySize(type,program_,at))};
    if(type=="string")return StringValue::bytes("",program_.stringCode);
    return detail::initial(type);
}
Runtime::Array Runtime::makeArray(const VariableInfo& definition,const ArrayBuffer* source,size_t credit){
    int64_t first=source?source->lower:definition.lower,last=source?source->upper:definition.upper;
    if(first>last||uint64_t(last)-uint64_t(first)>=MaxArrayElements)throw Error(definition.at,"Limites de array invalidos.",ErrorCode::Internal);
    size_t count=size_t(uint64_t(last)-uint64_t(first))+1;
    if(count>MaxLiveArrayElements+credit||*arrayElements_>MaxLiveArrayElements+credit-count)throw Error(definition.at,"Limite de "+std::to_string(MaxLiveArrayElements)+" elementos de arrays simultaneos excedido.",ErrorCode::ResourceLimit);
    auto counter=arrayElements_;
    auto allocated=std::make_unique<ArrayBuffer>(definition.type,first,last,program_);
    *counter+=count;
    Array result(allocated.release(),[counter](ArrayBuffer* value){*counter-=value->size();delete value;});
    for(size_t i=0;i<count;++i){tick(definition.at);if(source)result->set(i,source->get(i,definition.at),definition.at);}
    return result;
}
Runtime::ArraySlotPtr Runtime::makeArraySlot(const VariableInfo& definition,const ArraySlotPtr& source){
    auto slot=std::make_shared<ArraySlot>();slot->type=source?source->type:definition.type;slot->dynamic=source?source->dynamic:definition.dynamic;
    if(source){if(source->buffer)slot->buffer=makeArray(definition,source->buffer.get());}
    else if(!definition.dynamic)slot->buffer=makeArray(definition);
    return slot;
}
Runtime::ArraySlotPtr Runtime::arraySlot(const std::string& name,Location at){
    if(!frames_.empty()){
        auto found=frames_.back()->arrays.find(name);if(found!=frames_.back()->arrays.end())return found->second;
        if(detail::localName(frames_.back()->routine,name))throw Error(at,"Nome local nao e um array: "+name);
    }
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    auto found=arrays_.find(name);if(found!=arrays_.end()&&detail::visibleGlobal(program_,scope,name))return found->second;
    if(name.find('.')!=std::string::npos){auto field=reference(name,at);if(field.exists()&&field.type.size()>2&&field.type.substr(field.type.size()-2)=="()"){
        auto slot=std::make_shared<ArraySlot>();slot->type=field.type.substr(0,field.type.size()-2);slot->buffer=std::make_shared<ArrayBuffer>(slot->type,field.lower,field.upper,program_,[field]{return field.data();});return slot;
    }}
    throw Error(at,"Array ainda nao inicializado: "+name,ErrorCode::Uninitialized);
}
Runtime::ArraySlotPtr Runtime::arraySlot(const Expression& expression,Location at){
    if(expression->kind==Expr::Group)return arraySlot(expression->args[0],at);
    if(expression->kind==Expr::CollectionItem||expression->kind==Expr::CollectionMember)return collectionArray(expression);
    if(expression->kind==Expr::ArrayCall){
        ArraySlotPtr result;
        invoke(expression->text,expression->args,expression->at,&result);
        if(!result)throw Error(at,"Resultado de array ausente.",ErrorCode::Internal);
        return result;
    }
    if(expression->kind==Expr::Name||expression->kind==Expr::Call)return arraySlot(expression->text,at);
    auto field=reference(expression);
    if(!field.exists()||field.type.size()<2||field.type.substr(field.type.size()-2)!="()")throw Error(at,"Esperado array inteiro.");
    auto slot=std::make_shared<ArraySlot>();slot->type=field.type.substr(0,field.type.size()-2);slot->buffer=std::make_shared<ArrayBuffer>(slot->type,field.lower,field.upper,program_,[field]{return field.data();});return slot;
}
Runtime::Array Runtime::borrowArray(const ArraySlotPtr& slot,Location at){
    if(!slot->buffer)throw Error(at,"Array dinamico ainda sem dimensoes; use ReDim.",ErrorCode::Subscript);
    auto lease=std::make_shared<ArrayLease>(slot);return Array(lease,lease->buffer.get());
}
Runtime::Array Runtime::array(const std::string& name,Location at){return borrowArray(arraySlot(name,at),at);}
Runtime::Array Runtime::array(const Expression& expression,Location at){return borrowArray(arraySlot(expression,at),at);}
void Runtime::resizeArray(const Statement& statement){
    auto slot=arraySlot(statement.name,statement.at);if(!slot->dynamic)throw Error(statement.at,"ReDim requer array dinamico.",ErrorCode::Subscript);
    auto first=evaluate(statement.expression),last=evaluate(statement.limit);auto low=std::get_if<int64_t>(&first),high=std::get_if<int64_t>(&last);
    if(!low||!high)throw Error(statement.at,"Limites de ReDim requerem inteiros.",ErrorCode::TypeMismatch);
    if(*low>*high||uint64_t(*high)-uint64_t(*low)>=MaxArrayElements)throw Error(statement.at,"Limites de ReDim invalidos ou limite de elementos excedido.",ErrorCode::Subscript);
    if(slot->locks)throw Error(statement.at,"Array em uso por enumeracao ou referencia; ReDim nao permitido.",ErrorCode::ArrayLocked);
    if(statement.preserve&&slot->buffer&&*low!=slot->buffer->lower)throw Error(statement.at,"ReDim Preserve deve conservar o limite inferior.",ErrorCode::Subscript);
    VariableInfo definition;definition.type=slot->type;definition.lower=*low;definition.upper=*high;definition.at=statement.at;
    size_t credit=slot->buffer&&slot->buffer.use_count()==1?slot->buffer->size():0;auto candidate=makeArray(definition,nullptr,credit);
    if(statement.preserve&&slot->buffer){auto count=std::min(candidate->size(),slot->buffer->size());for(size_t i=0;i<count;++i){tick(statement.at);candidate->set(i,slot->buffer->get(i,statement.at),statement.at);}}
    tick(statement.at,true);slot->buffer=std::move(candidate);
}

void Runtime::assignArray(const std::string& name,const Expression& source,Location at){
    auto destination=arraySlot(name,at);
    auto input=arraySlot(source,at);
    copyArray(destination,input,at,source->kind==Expr::ArrayCall||source->kind==Expr::CollectionItem||source->kind==Expr::CollectionMember);
}
void Runtime::copyArray(const ArraySlotPtr& destination,const ArraySlotPtr& input,Location at,bool movable){
    if(destination==input)return;
    if(destination->type!=input->type)throw Error(at,"Tipo dos elementos do array incompativel.",ErrorCode::TypeMismatch);
    if(destination->locks)throw Error(at,"Array em uso; atribuicao inteira nao permitida.",ErrorCode::ArrayLocked);
    if(!destination->dynamic&&(!input->buffer||input->buffer->lower!=destination->buffer->lower||input->buffer->upper!=destination->buffer->upper))
        throw Error(at,"Limites do array nao correspondem aos limites fixos do destino.",ErrorCode::Subscript);
    Array candidate;
    if(input->buffer){
        // Returned arrays own their buffer; named sources are copied.
        if(movable&&input.use_count()==1&&!input->locks&&input->buffer.use_count()==1)candidate=std::move(input->buffer);
        else{VariableInfo definition;definition.type=input->type;definition.at=at;size_t credit=destination->buffer&&destination->buffer.use_count()==1?destination->buffer->size():0;candidate=makeArray(definition,input->buffer.get(),credit);}
    }
    tick(at,true);
    destination->buffer=std::move(candidate);
}

Runtime::Reference Runtime::fieldReference(Reference owner,const std::string& path,Location at){
    FieldPath field;if(!binaryField(program_,owner.type,path,field))return {};
    Reference result;result.type=field.type+(field.array?"()":"");result.lower=field.lower;result.upper=field.upper;
    if(owner.proxy){
        if(field.array)return {};
        result.proxy=true;
        result.load=[this,owner,field,at](){auto record=std::get<RecordValue>(owner.get());return readBinary(record.bytes.data()+field.offset,field.type,program_,at);};
        result.store=[this,owner,field,at](const Value& value){auto record=std::get<RecordValue>(owner.get());writeBinary(record.bytes.data()+field.offset,field.type,value,program_,at);owner.set(std::move(record),at);};
        return result;
    }
    result.bytes=[owner,offset=field.offset]{return owner.data()+offset;};
    result.load=[this,owner,field,at]()->Value{if(field.array)throw Error(at,"Use um indice para o campo array.");return readBinary(owner.data()+field.offset,field.type,program_,at);};
    if(!field.array)result.store=[this,owner,field,at](const Value& value){writeBinary(owner.data()+field.offset,field.type,value,program_,at);};
    return result;
}
Runtime::Reference Runtime::reference(const std::string& name,Location at){
    auto fixedRef=[this,at](Value* slot,const std::string& type){
        Reference result;result.type=type;
        result.bytes=[slot]{return std::get<RecordValue>(*slot).bytes.data();};
        result.load=[this,slot,type,at]{return readBinary(std::get<RecordValue>(*slot).bytes.data(),type,program_,at);};
        result.store=[this,slot,type,at](const Value& source){
            if(auto record=std::get_if<RecordValue>(&source);record&&record->type==type){*slot=*record;return;}
            writeBinary(std::get<RecordValue>(*slot).bytes.data(),type,source,program_,at);
        };
        return result;
    };
    auto accessScope=frames_.empty()?nullptr:frames_.back()->routine;
    if(detail::objectProperty(program_,accessScope,name).property)return {};
    if(auto field=objectField(name,at);field.exists())return field;
    if(!frames_.empty()){
        auto routine=frames_.back()->routine;auto key=routine->function&&routine->shortName==name?routine->name:name;
        auto found=frames_.back()->cells.find(key);
        if(found!=frames_.back()->cells.end())return found->second.alias.exists()?found->second.alias:fixedStringUnits(found->second.type)?fixedRef(&found->second.value,found->second.type):Reference{&found->second.value,found->second.type};
        if(detail::localName(frames_.back()->routine,name)){
            auto type=detail::symbolType(program_,accessScope,name);
            if(program_.classes.count(type))return objectSlot(name,type);
            if(program_.scoped)return {};
        }
    }
    auto type=program_.variables.find(name);
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(type!=program_.variables.end()&&detail::visibleGlobal(program_,scope,name)){
        if(program_.classes.count(type->second))return objectSlot(name,type->second);
        auto value=values_.find(name);if(value==values_.end())throw Error(at,"Variavel global ainda nao inicializada: "+name,ErrorCode::Uninitialized);
        return fixedStringUnits(type->second)?fixedRef(&value->second,type->second):Reference{&value->second,type->second};
    }
    auto dot=name.find('.');if(dot!=std::string::npos){auto owner=reference(name.substr(0,dot),at);if(owner.exists())return fieldReference(owner,name.substr(dot+1),at);}
    return {};
}
Runtime::Reference Runtime::reference(const Expression& target){
    if(target->kind==Expr::CollectionItem){
        if(target->valueType.size()>2&&target->valueType.substr(target->valueType.size()-2)=="()")return {};
        return collectionReference(target);
    }
    if(target->kind==Expr::Element&&target->args[0]->kind==Expr::ArrayCall)return {};
    if(target->kind==Expr::Element&&target->args[0]->kind==Expr::CollectionItem)return collectionReference(target);
    if(target->kind==Expr::Element&&target->args[0]->kind==Expr::CollectionMember){
        auto buffer=borrowArray(collectionArray(target->args[0]),target->at);auto value=evaluate(target->args[1]);
        auto index=std::get_if<int64_t>(&value);if(!index||*index<buffer->lower||*index>buffer->upper)throw Error(target->at,"Indice fora dos limites.",ErrorCode::Subscript);
        Reference result;result.type=buffer->type;result.load=[buffer,offset=size_t(uint64_t(*index)-uint64_t(buffer->lower)),at=target->at]{return buffer->get(offset,at);};return result;
    }
    if(target->kind==Expr::Name)return reference(target->text,target->at);
    if(target->kind==Expr::Member){
        if(program_.classes.count(target->args[0]->valueType))return classPostfixReference(target);
        if(guiControlType(target->args[0]->valueType))return guiControlPostfixReference(target);
        auto owner=reference(target->args[0]);return owner.exists()?fieldReference(owner,target->text,target->at):Reference{};
    }
    if(target->kind==Expr::Element){
        auto owner=reference(target->args[0]);auto value=evaluate(target->args[1]);auto index=std::get_if<int64_t>(&value);
        if(!index)throw Error(target->at,"Indice de array deve ser inteiro.",ErrorCode::TypeMismatch);
        if(*index<owner.lower||*index>owner.upper)throw Error(target->at,"Indice fora dos limites.",ErrorCode::Subscript);
        std::string type=owner.type.substr(0,owner.type.size()-2);size_t offset=size_t(uint64_t(*index)-uint64_t(owner.lower))*binarySize(type,program_,target->at);
        Reference result;result.type=type;result.bytes=[owner,offset]{return owner.data()+offset;};
        result.load=[this,owner,type,offset,at=target->at]{return readBinary(owner.data()+offset,type,program_,at);};
        result.store=[this,owner,type,offset,at=target->at](const Value& source){writeBinary(owner.data()+offset,type,source,program_,at);};return result;
    }
    if(target->kind!=Expr::Index||target->args.size()!=1) return {};
    auto storage=array(target->text,target->at);auto value=evaluate(target->args[0]);auto index=std::get_if<int64_t>(&value);
    if(!index)throw Error(target->args[0]->at,"Indice de array deve ser inteiro.",ErrorCode::TypeMismatch);
    if(*index<storage->lower||*index>storage->upper)throw Error(target->at,"Indice "+std::to_string(*index)+" fora dos limites de "+target->text+".",ErrorCode::Subscript);
    size_t offset=size_t(uint64_t(*index)-uint64_t(storage->lower));Reference result;result.type=storage->type;
    result.load=[storage,offset,at=target->at]{return storage->get(offset,at);};
    result.store=[storage,offset,at=target->at](const Value& source){storage->set(offset,source,at);};
    if(storage->type=="string")result.text=[storage,offset]{return storage->stringAt(offset);};
    if(storage->type!="string")result.bytes=[storage,offset]{return storage->data()+offset*storage->stride();};
    return result;
}
void Runtime::assignStringIndex(const Expression& target,const Expression& source,Location at){
    auto destination=target->args.size()==2?reference(target->args[1]):reference(target->text,target->at);
    const auto capacity=fixedStringUnits(destination.type);
    if(!destination.exists()||(!capacity&&destination.type!="string"))throw Error(at,"Escrita indexada requer variavel String.",ErrorCode::TypeMismatch);
    auto value=evaluate(target->args.at(0));auto index=std::get_if<int64_t>(&value);
    if(!index)throw Error(target->args[0]->at,"Indice de String requer inteiro.",ErrorCode::TypeMismatch);
    auto checked=[&](){
        auto text=capacity?nullptr:destination.stringStorage();
        if(capacity?!destination.data():!text)throw Error(at,"Destino String indisponivel.",ErrorCode::Internal);
        if(*index<1||uint64_t(*index)>(capacity?capacity:text->length()))throw Error(target->args[0]->at,"Indice de String fora de 1 a Len(String).",ErrorCode::Subscript);
        return text;
    };
    checked(); // Reject an invalid destination before evaluating the RHS.
    auto replacement=evaluate(source);const StringValue* unit=std::get_if<StringValue>(&replacement);
    if(!unit)throw Error(source->at,"Escrita indexada requer String.",ErrorCode::TypeMismatch);
    if(unit->length()!=1)throw Error(source->at,"Escrita indexada requer exatamente uma unidade ANSI/UTF-16.");
    // Index/RHS calls may change the destination; validate current storage again.
    auto text=checked();const auto width=capacity?fixedStringWidth(program_):text->unitWidth();
    if(unit->unitWidth()!=width)throw Error(source->at,"Unidade String com codificacao incompativel.",ErrorCode::Encoding);
    tick(at,true);size_t offset=size_t(*index-1)*width;char bytes[2];std::memcpy(bytes,unit->data(),width);
    auto output=capacity?reinterpret_cast<char*>(destination.data()):text->data();
    std::memcpy(output+offset,bytes,width);
}
void Runtime::withNativeBuffer(const std::string& name,const std::function<void(void*,size_t,size_t,const std::string&)>& operation){
    auto key=lower(name);
    if(arrays_.count(key)){auto storage=array(key,{});operation(storage->data(),storage->size(),storage->stride(),storage->type);return;}
    auto record=reference(key,{});if(record.exists()&&record.type=="string"){auto text=record.stringStorage();operation(text->data(),text->length(),text->unitWidth(),"string");return;}
    if(record.exists()&&program_.types.count(record.type)){operation(record.data(),1,binarySize(record.type,program_),record.type);return;}
    if(!detail::arrayType(program_,nullptr,key).empty()){auto storage=array(key,{});operation(storage->data(),storage->size(),storage->stride(),storage->type);return;}
    throw Error({},"Buffer nativo requer array de largura fixa ou Type.",ErrorCode::TypeMismatch);
}
namespace detail {
void validateBytes(const uint8_t* data,const std::string& type,const Program& program,Location at,const std::function<void()>& pulse){
    auto found=program.types.find(type);if(found==program.types.end()){readBinary(data,type,program,at);return;}
    for(const auto& field:found->second.fields){size_t stride=binarySize(field.definition.type,program);for(size_t offset=0;offset<field.size;offset+=stride){pulse();validateBytes(data+field.offset+offset,field.definition.type,program,at,pulse);}}
}
}
Value Runtime::binaryCall(const std::string& name,const std::vector<Expression>& arguments,Location at){
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(name=="@lset"){
        struct Region {
            Array array;Reference scalar;Value value{};std::string type;size_t size=0,stride=0;
            uint8_t* data()const{return array?array->data():scalar.data();}
        };
        auto region=[&](Expression operand,bool destination){
            while(operand->kind==Expr::Group)operand=operand->args[0];
            Region result;
            if(operand->kind==Expr::ArrayCall||!detail::wholeArray(operand,program_,scope).empty()){
                auto slot=arraySlot(operand,operand->at);result.type=slot->type;
                result.stride=binarySize(result.type,program_,operand->at);
                if(slot->buffer){result.array=borrowArray(slot,operand->at);result.size=result.array->byteSize();}
                return result;
            }
            result.scalar=reference(operand);
            if(result.scalar.exists())result.type=result.scalar.type;
            else{
                if(destination)throw Error(operand->at,"LSet requer um destino gravavel.",ErrorCode::TypeMismatch);
                auto typed=evaluateTyped(operand);result.value=std::move(typed.first);result.type=std::move(typed.second);
            }
            result.size=result.stride=binarySize(result.type,program_,operand->at);
            return result;
        };
        auto target=region(arguments[0],true);
        auto source=region(arguments[1],false);
        const auto count=std::min(target.size,source.size);
        if(!count)return int64_t(0);
        // Retain any bytes beyond the prefix of a partially overwritten element.
        const auto affected=(count+target.stride-1)/target.stride;
        std::vector<uint8_t> candidate(affected*target.stride);
        if(candidate.size()!=count){
            if(auto old=target.data())std::memcpy(candidate.data()+count,old+count,candidate.size()-count);
            else writeBinary(candidate.data(),target.type,target.scalar.get(),program_,at);
        }
        if(auto raw=source.data())std::memcpy(candidate.data(),raw,count);
        else{
            std::vector<uint8_t> bits(source.size);
            writeBinary(bits.data(),source.type,source.scalar.exists()?source.scalar.get():source.value,program_,at);
            std::memcpy(candidate.data(),bits.data(),count);
        }
        for(size_t i=0;i<affected;++i){tick(at);detail::validateBytes(candidate.data()+i*target.stride,target.type,program_,at,[&]{tick(at);});}
        tick(at,true);
        if(auto targetData=target.data())std::memcpy(targetData,candidate.data(),count);
        else target.scalar.set(readBinary(candidate.data(),target.type,program_,at),at);
        return int64_t(count);
    }
    auto sourceType=[&](const Expression& arg){
        if(arg->kind==Expr::Name&&(program_.types.count(arg->text)||detail::supportedType(arg->text)))return arg->text;
        auto ref=reference(arg);if(ref.exists())return ref.type;
        if(!arg->valueType.empty())return arg->valueType;
        if(arg->kind==Expr::Cast)return arg->text;
        auto value=evaluate(arg);return std::holds_alternative<int64_t>(value)?std::string("long"):std::holds_alternative<double>(value)?std::string("double"):std::string("boolean");
    };
    if(name=="offsetof"){FieldPath field;auto type=sourceType(arguments[0]);auto path=lower(stringToUtf8(std::get<pie::StringValue>(arguments[1]->value),program_.stringCode,at));if(!binaryField(program_,type,path,field))throw Error(at,"Campo desconhecido.");return int64_t(field.offset);}
    auto whole=detail::wholeArray(arguments[0],program_,scope);
    if(name=="sizeof"){
        if(!whole.empty()){auto slot=arraySlot(arguments[0],at);if(slot->type=="string")throw Error(at,"String nao tem tamanho binario fixo.",ErrorCode::TypeMismatch);return int64_t(slot->buffer?slot->buffer->byteSize():0);}
        auto type=sourceType(arguments[0]);if(type.size()>2&&type.substr(type.size()-2)=="()"){auto ref=reference(arguments[0]);return int64_t((uint64_t(ref.upper)-uint64_t(ref.lower)+1)*binarySize(type.substr(0,type.size()-2),program_,at));}
        return int64_t(binarySize(type,program_,at));
    }
    size_t byteIndex=name=="writebytes"?1:0;auto payload=arguments[1-byteIndex];
    auto buffer=array(arguments[byteIndex],at);
    auto arrayName=detail::wholeArray(payload,program_,scope);Array storage;
    Reference target;std::string type;size_t count=1,stride=0;Value value;
    if(!arrayName.empty()){storage=array(payload,at);type=storage->type;count=storage->size();stride=binarySize(type,program_,at);}
    else{target=reference(payload);type=target.exists()?target.type:sourceType(payload);if(type.size()>2&&type.substr(type.size()-2)=="()"){type.resize(type.size()-2);count=size_t(uint64_t(target.upper)-uint64_t(target.lower))+1;}stride=binarySize(type,program_,at);}
    size_t size=count*stride;if(size>buffer->size())throw Error(at,"Buffer Byte insuficiente.",ErrorCode::Subscript);
    bool big=arguments.size()==3&&arguments[2]?detail::strictBool(evaluate(arguments[2]),at):false;
    uint16_t marker=1;bool nativeLittle=*reinterpret_cast<uint8_t*>(&marker)==1;bool reverse=big==nativeLittle;
    std::vector<uint8_t> candidate(size);
    if(name=="writebytes"){
        if(storage)std::memcpy(candidate.data(),storage->data(),size);
        else if(target.data())std::memcpy(candidate.data(),target.data(),size);
        else{value=target.exists()?target.get():evaluate(payload);writeBinary(candidate.data(),type,value,program_,at);}
        if(reverse)for(size_t i=0;i<count;++i){tick(at,true);reverseBinary(candidate.data()+i*stride,type,program_);}
        tick(at,true);std::memcpy(buffer->data(),candidate.data(),size);
    }else{
        if(!storage&&!target.exists())throw Error(at,"ReadBytes requer destino gravavel.");
        std::memcpy(candidate.data(),buffer->data(),size);
        if(reverse)for(size_t i=0;i<count;++i){tick(at,true);reverseBinary(candidate.data()+i*stride,type,program_);}
        for(size_t i=0;i<count;++i)detail::validateBytes(candidate.data()+i*stride,type,program_,at,[&]{tick(at);});
        tick(at,true);
        if(storage)std::memcpy(storage->data(),candidate.data(),size);
        else if(target.data())std::memcpy(target.data(),candidate.data(),size);
        else target.set(readBinary(candidate.data(),type,program_,at),at);
    }
    return int64_t(size);
}
}
