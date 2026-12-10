#include "Collections.h"
#include "Symbols.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <cstring>

namespace pie::detail {
namespace {
constexpr size_t MaxCollectionBytes=8*1024*1024;
constexpr size_t MaxCollectionEntries=MaxArrayElements;
constexpr std::string_view Magic="SPIECOL1";
[[noreturn]] void badFile(Location at){throw Error(at,"Arquivo de colecao invalido ou truncado.");}
uint64_t fingerprint(std::string_view bytes){
    uint64_t hash=14695981039346656037ull;
    for(unsigned char byte:bytes){hash^=byte;hash*=1099511628211ull;}
    return hash;
}
void u64(std::string& out,uint64_t n){for(unsigned i=0;i<8;++i)out.push_back(char(n>>(i*8)));}
void blob(std::string& out,std::string_view data){u64(out,data.size());out.append(data);}
struct Reader {
    std::string_view data;Location at;
    std::string_view take(size_t n){if(n>data.size())badFile(at);auto result=data.substr(0,n);data.remove_prefix(n);return result;}
    uint64_t u64(){uint64_t n=0;unsigned shift=0;for(unsigned char c:take(8)){n|=uint64_t(c)<<shift;shift+=8;}return n;}
    int64_t i64(){auto bits=u64();int64_t result;std::memcpy(&result,&bits,8);return result;}
    std::string_view blob(){auto n=u64();if(n>data.size())badFile(at);return take(size_t(n));}
};
uint64_t layout(const Program& p,const std::string& type,std::map<std::string,uint64_t>& cache){
    if(auto found=cache.find(type);found!=cache.end())return found->second;
    std::string definition;blob(definition,type);
    if(auto record=p.types.find(type);record!=p.types.end()){
        u64(definition,record->second.size);u64(definition,record->second.fields.size());
        for(const auto& field:record->second.fields){
            blob(definition,field.name);u64(definition,field.offset);u64(definition,field.size);
            u64(definition,field.definition.array);u64(definition,uint64_t(field.definition.lower));u64(definition,uint64_t(field.definition.upper));
            u64(definition,layout(p,field.definition.type,cache));
        }
    }
    const auto hash=fingerprint(definition);
    cache.emplace(type,hash);return hash;
}
Value keyValue(const CollectionKey& key){if(auto integer=std::get_if<int64_t>(&key))return *integer;return std::get<StringValue>(key);}
}
CollectionType collectionType(std::string_view text){
    CollectionType result;
    if(text.size()<7||text.back()!='>')return {};
    if(text.substr(0,5)=="list<"){result.list=true;result.key="long";text=text.substr(5,text.size()-6);}
    else if(text.substr(0,11)=="dictionary<"){
        auto comma=text.find(',');if(comma==text.npos)return {};
        result.key=std::string(text.substr(11,comma-11));text=text.substr(comma+1,text.size()-comma-2);
    }else return {};
    if(text.size()>2&&text.substr(text.size()-2)=="()"){result.array=true;text.remove_suffix(2);}
    result.value=std::string(text);return result;
}
void checkCollectionType(const CollectionType& shape,const Program& p,Location at){
    if(shape.key!="long"&&shape.key!="string")throw Error(at,"Dictionary requer chave String ou Long.",ErrorCode::TypeMismatch);
    if(!supportedType(shape.value)&&!p.types.count(shape.value))throw Error(at,"Colecao requer valor persistivel: "+shape.value,ErrorCode::TypeMismatch);
}
CollectionMember collectionMember(const Program& p,const Routine* scope,const std::string& name){
    auto dot=name.rfind('.');if(dot==std::string::npos)return {};
    auto owner=name.substr(0,dot);auto type=collectionType(symbolType(p,scope,owner));
    if(!type)return {};
    return {std::move(owner),name.substr(dot+1),std::move(type)};
}
bool CollectionState::Less::operator()(const CollectionKey& a,const CollectionKey& b)const{
    if(!textual)return a<b;
    // TextCompare uses the same host service as StrComp in the IDE.
    const auto left=stringToUtf8(std::get<StringValue>(a),program->stringCode);
    const auto right=stringToUtf8(std::get<StringValue>(b),program->stringCode);
    if(program->textServices.compare)return program->textServices.compare(left,right,true,{})<0;
    return lower(left)<lower(right);
}
CollectionState::CollectionState(CollectionType shape,const Program& context,bool compare):map_(Less{&context,compare}),type(std::move(shape)),program(context){}
CollectionKey CollectionState::key(Value input,Location at)const{
    if(type.key=="long")return std::get<int64_t>(convert(std::move(input),"long",at));
    auto converted=convert(std::move(input),"string",at);
    auto value=std::get<StringValue>(std::move(converted));
    if(value.transport())value=encodeString(value.str(),program.stringCode,at);
    if(value.size()>MaxFixedStringBytes)throw Error(at,"Chave String excede 1 MiB.",ErrorCode::ResourceLimit);
    if(textual())(void)stringToUtf8(value,program.stringCode,at);
    return value;
}
size_t CollectionState::cost(const CollectionItem& item)const{
    auto scalar=[&](const Value& val){if(auto str=std::get_if<StringValue>(&val))return str->size();if(auto record=std::get_if<RecordValue>(&val))return record->bytes.size();return size_t(0);};
    if(auto one=std::get_if<Value>(&item))return sizeof(CollectionItem)+scalar(*one);
    size_t total=sizeof(CollectionItem);for(const auto& one:std::get<ArrayValue>(item).elements){total+=sizeof(Value)+scalar(one);if(total>MaxCollectionBytes)break;}return total;
}
void CollectionState::room(size_t old,size_t next,bool extra,Location at)const{
    if(next>MaxCollectionBytes||used_-old>MaxCollectionBytes-next||(extra&&size()>=MaxCollectionEntries))
        throw Error(at,"Limite da colecao excedido.",ErrorCode::ResourceLimit);
}
size_t CollectionState::index(const CollectionKey& k,Location at,bool end)const{
    const auto n=std::get<int64_t>(k);if(n<0||uint64_t(n)>=list_.size()+size_t(end))throw Error(at,"Indice de List fora dos limites.",ErrorCode::Subscript);return size_t(n);
}
const CollectionItem* CollectionState::find(const CollectionKey& k,Location at)const{
    if(type.list)return &list_[index(k,at)];
    auto found=map_.find(k);return found==map_.end()?nullptr:&found->second;
}
const CollectionItem& CollectionState::get(const CollectionKey& k,Location at)const{
    if(auto result=find(k,at))return *result;
    throw Error(at,"Chave nao encontrada no Dictionary.",ErrorCode::Subscript);
}
void CollectionState::put(const CollectionKey& k,CollectionItem item,bool add,Location at){
    auto next=cost(item);
    if(type.list){
        auto i=index(k,at,add);auto old=add?0:cost(list_[i]);room(old,next,add,at);
        if(add)list_.insert(list_.begin()+i,std::move(item));else list_[i]=std::move(item);
        used_=used_-old+next;return;
    }
    auto found=map_.find(k);
    if(add){
        if(found!=map_.end())throw Error(at,"Chave ja existe no Dictionary.");
        if(auto key=std::get_if<StringValue>(&k))next+=key->size();
        room(0,next,true,at);map_.emplace(k,std::move(item));used_+=next;
    }else{
        if(found==map_.end())throw Error(at,"Use AddNew para inserir a chave no Dictionary.",ErrorCode::Subscript);
        auto old=cost(found->second);room(old,next,false,at);found->second=std::move(item);used_=used_-old+next;
    }
}
bool CollectionState::erase(const CollectionKey& k,Location at){
    if(type.list){auto i=index(k,at);used_-=cost(list_[i]);list_.erase(list_.begin()+i);return true;}
    auto found=map_.find(k);if(found==map_.end())return false;
    used_-=cost(found->second);if(auto key=std::get_if<StringValue>(&found->first))used_-=key->size();map_.erase(found);return true;
}
void CollectionState::clear(){list_.clear();map_.clear();used_=0;}
ArrayValue CollectionState::keys()const{
    ArrayValue result;result.type=type.key;
    for(const auto& [key,item]:map_)result.elements.push_back(keyValue(key));
    result.upper=int64_t(result.elements.size())-1;return result;
}
ArrayValue CollectionState::values(Location at)const{
    if(type.array)throw Error(at,"List de arrays requer acesso por indice.",ErrorCode::TypeMismatch);
    ArrayValue result;result.type=type.value;
    for(const auto& value:list_)result.elements.push_back(std::get<Value>(value));
    result.upper=int64_t(result.elements.size())-1;return result;
}
std::string CollectionState::encode(Location at,const std::function<void()>& check)const{
    std::string out(Magic);u64(out,type.list);u64(out,program.stringCode==StringCode::Unicode);u64(out,textual());
    blob(out,type.key);blob(out,type.item());std::map<std::string,uint64_t> cache;u64(out,layout(program,type.value,cache));u64(out,size());
    auto emitScalar=[&](const Value& value,const std::string& declared){
        check();
        if(declared=="string"){const auto& s=std::get<StringValue>(value);blob(out,std::string_view(s.data(),s.size()));return;}
        auto start=out.size();out.resize(start+binarySize(declared,program,at));
        writeBinary(reinterpret_cast<uint8_t*>(out.data()+start),declared,value,program,at);
    };
    auto emit=[&](const CollectionItem& item){
        if(auto scalar=std::get_if<Value>(&item))emitScalar(*scalar,type.value);
        else{const auto& array=std::get<ArrayValue>(item);u64(out,uint64_t(array.lower));u64(out,array.elements.size());for(const auto& value:array.elements)emitScalar(value,type.value);}
    };
    if(type.list)for(const auto& item:list_)emit(item);
    else for(const auto& [key,item]:map_){emitScalar(keyValue(key),type.key);emit(item);}
    if(out.size()>MaxCollectionBytes-8)throw Error(at,"Arquivo de colecao excede o limite.",ErrorCode::ResourceLimit);
    u64(out,fingerprint(out));
    return out;
}
void CollectionState::decode(std::string_view bytes,Location at,const std::function<void()>& check){
    if(bytes.size()>MaxCollectionBytes)throw Error(at,"Arquivo de colecao excede o limite.",ErrorCode::ResourceLimit);
    if(bytes.size()<Magic.size()+8)badFile(at);
    Reader checksum{bytes.substr(bytes.size()-8),at};bytes.remove_suffix(8);
    if(checksum.u64()!=fingerprint(bytes))badFile(at);
    check();
    Reader in{bytes,at};if(in.take(Magic.size())!=Magic)badFile(at);
    const auto list=in.u64(),unicode=in.u64(),compare=in.u64();
    if(list>1||unicode>1||compare>1||(compare&&(type.list||type.key!="string")))badFile(at);
    const auto keyName=in.blob(),item=in.blob();std::map<std::string,uint64_t> cache;
    if(list!=type.list||unicode!=(program.stringCode==StringCode::Unicode)||keyName!=type.key||item!=type.item()||in.u64()!=layout(program,type.value,cache))
        throw Error(at,"Tipo, layout ou Option String Code da colecao difere do arquivo.",ErrorCode::TypeMismatch);
    const auto count=in.u64();if(count>MaxCollectionEntries)badFile(at);
    CollectionState staged(type,program,compare!=0);
    auto scalar=[&](const std::string& declared)->Value{
        check();
        if(declared=="string"){
            auto data=in.blob();if(unicode&&data.size()%2)badFile(at);
            return StringValue::bytes(std::string(data),program.stringCode);
        }
        auto data=in.take(binarySize(declared,program,at));auto raw=reinterpret_cast<const uint8_t*>(data.data());
        validateBytes(raw,declared,program,at,check);return readBinary(raw,declared,program,at);
    };
    for(uint64_t i=0;i<count;++i){
        auto key=type.list?CollectionKey(int64_t(i)):staged.key(scalar(type.key),at);
        if(!type.array)staged.put(key,scalar(type.value),true,at);
        else{
            ArrayValue array;array.type=type.value;array.lower=in.i64();auto n=in.u64();
            if(n>MaxArrayElements||(n&&array.lower>INT64_MAX-int64_t(n-1))||(!n&&array.lower!=0))badFile(at);
            array.upper=n?array.lower+int64_t(n-1):-1;
            array.elements.reserve(size_t(n));for(uint64_t j=0;j<n;++j)array.elements.push_back(scalar(type.value));
            staged.put(key,std::move(array),true,at);
        }
    }
    if(!in.data.empty())badFile(at);
    check();list_.swap(staged.list_);map_.swap(staged.map_);used_=staged.used_;
}
}
