#include "Collections.h"
#include "Files.h"
#include "Symbols.h"
#include "ValueOps.h"

namespace pie {
using detail::CollectionItem;
using detail::CollectionKey;
using detail::collectionType;
CollectionInstance Runtime::collection(const std::string& name,Location at){
    auto value=read(name,at);
    if(auto found=std::get_if<CollectionInstance>(&value);found&&*found)return *found;
    throw Error(at,"Colecao ainda nao criada: "+name,ErrorCode::Uninitialized);
}
Value Runtime::newCollection(const Expression& e){
    auto type=collectionType(e->text);bool textual=false;
    if(!e->args.empty()){
        auto mode=std::get<int64_t>(detail::convert(evaluate(e->args[0]),"long",e->at));
        if(mode!=0&&mode!=1)throw Error(e->at,"Use vbBinaryCompare ou vbTextCompare.");
        textual=mode==1;
    }
    return std::make_shared<detail::CollectionState>(std::move(type),program_,textual);
}
ArrayValue Runtime::collectionArrayInput(const Expression& e){
    auto slot=arraySlot(e,e->at);ArrayValue result;result.type=slot->type;
    if(auto buffer=slot->buffer){
        result.lower=buffer->lower;result.upper=buffer->upper;result.elements.reserve(buffer->size());
        for(size_t i=0;i<buffer->size();++i){tick(e->at);result.elements.push_back(buffer->get(i,e->at));}
    }
    return result;
}
Runtime::ArraySlotPtr Runtime::collectionArraySlot(const ArrayValue& snapshot,Location at){
    VariableInfo definition;definition.type=snapshot.type;definition.dynamic=true;definition.at=at;
    auto slot=makeArraySlot(definition);
    if(!snapshot.elements.empty()){
        definition.lower=snapshot.lower;definition.upper=snapshot.upper;slot->buffer=makeArray(definition);
        for(size_t i=0;i<snapshot.elements.size();++i){tick(at);slot->buffer->set(i,snapshot.elements[i],at);}
    }
    return slot;
}
Runtime::ArraySlotPtr Runtime::collectionArray(const Expression& e){
    if(e->kind==Expr::CollectionMember){
        auto dot=e->text.rfind('.');auto state=collection(e->text.substr(0,dot),e->at);
        return collectionArraySlot(e->text.substr(dot+1)=="keys"?state->keys():state->values(e->at),e->at);
    }
    auto state=collection(e->text,e->at);auto key=state->key(evaluate(e->args[0]),e->at);
    return collectionArraySlot(std::get<ArrayValue>(state->get(key,e->at)),e->at);
}
Runtime::Reference Runtime::collectionReference(const Expression& e){
    auto target=e->kind==Expr::Element?e->args[0]:e;
    auto state=collection(target->text,e->at);
    auto key=state->key(evaluate(target->args[0]),target->at);
    Reference result;result.type=state->type.value;result.proxy=true;
    if(e->kind==Expr::Element){
        auto position=std::get<int64_t>(detail::convert(evaluate(e->args[1]),"long",e->at));
        auto offset=[position,at=e->at](const ArrayValue& a){
            if(position<a.lower||position>a.upper)throw Error(at,"Indice fora dos limites do array armazenado.",ErrorCode::Subscript);
            return size_t(uint64_t(position)-uint64_t(a.lower));
        };
        result.load=[state,key,offset,at=e->at]{const auto& a=std::get<ArrayValue>(state->get(key,at));return a.elements[offset(a)];};
        result.store=[state,key,offset,at=e->at](const Value& value){auto a=std::get<ArrayValue>(state->get(key,at));a.elements[offset(a)]=value;state->put(key,std::move(a),false,at);};
    }else if(!state->type.array){
        result.load=[state,key,at=e->at]{return std::get<Value>(state->get(key,at));};
        result.store=[state,key,at=e->at](const Value& value){state->put(key,value,false,at);};
    }
    return result;
}
void Runtime::assignCollection(const Expression& target,const Expression& source){
    auto state=collection(target->text,target->at);auto key=state->key(evaluate(target->args[0]),target->at);
    if(state->type.array)state->put(key,collectionArrayInput(source),false,target->at);
    else state->put(key,detail::convert(evaluate(source),state->type.value,source->at),false,target->at);
}
Value Runtime::invokeCollection(const Expression& e){
    auto dot=e->text.rfind('.');auto state=collection(e->text.substr(0,dot),e->at);const auto method=e->text.substr(dot+1);
    auto key=[&]{return state->key(evaluate(e->args[0]),e->args[0]->at);};
    auto item=[&](size_t n)->CollectionItem{
        if(state->type.array)return collectionArrayInput(e->args[n]);
        return detail::convert(evaluate(e->args[n]),state->type.value,e->args[n]->at);
    };
    if(method=="count")return int64_t(state->size());
    if(method=="clear"){state->clear();return true;}
    if(method=="addnew"||method=="insert"){auto k=key();state->put(k,item(1),true,e->at);return true;}
    if(method=="add"){auto value=item(0);state->put(int64_t(state->size()),std::move(value),true,e->at);return true;}
    if(method=="delete"||method=="removeat")return state->erase(key(),e->at);
    if(method=="containskey")return bool(state->find(key(),e->at));
    if(method=="tryget"){
        auto found=state->find(key(),e->at);if(!found)return false;
        // Saved copy remains valid if evaluating the destination invokes user code.
        auto snapshot=*found;
        if(auto scalar=std::get_if<Value>(&snapshot)){
            auto destination=reference(e->args[1]);if(!destination.exists())throw Error(e->at,"TryGet requer destino gravavel.");
            destination.set(std::move(*scalar),e->at);
        }else{
            auto destination=arraySlot(e->args[1],e->at);
            auto source=collectionArraySlot(std::get<ArrayValue>(snapshot),e->at);
            copyArray(destination,source,e->at,true);
        }
        return true;
    }
    if(method=="save"||method=="load"){
        auto path=evaluate(e->args[0]);const auto begin=std::chrono::steady_clock::now();
        auto check=[&]{if(cancelled_&&cancelled_->load())throw Error(e->at,"Execucao interrompida.",ErrorCode::Cancelled);};
        try{
            check();
            if(method=="save"){auto data=state->encode(e->at,check);check();detail::filesWriteRaw(path,program_.stringCode,data,true,e->at);}
            else{auto data=detail::filesReadRaw(path,program_.stringCode,e->at);state->decode(data,e->at,check);}
        }catch(...){deadline_+=std::chrono::steady_clock::now()-begin;throw;}
        deadline_+=std::chrono::steady_clock::now()-begin;return true;
    }
    throw Error(e->at,"Use o array retornado pelo membro da colecao.",ErrorCode::TypeMismatch);
}
}
