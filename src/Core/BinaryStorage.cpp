#include "BinaryStorage.h"
#include "ValueOps.h"
#include "Date.h"
#include "StringEncoding.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <set>
#include <type_traits>

namespace pie {
static_assert(sizeof(int16_t)==2&&sizeof(int32_t)==4&&sizeof(int64_t)==8&&sizeof(float)==4&&sizeof(double)==8,"Binary widths");
static_assert(std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559,"IEEE-754 required");
size_t fixedStringUnits(std::string_view type){
    if(type.substr(0,7)!="string*")return 0;
    size_t count=0;
    for(char digit:type.substr(7)){
        if(digit<'0'||digit>'9'||count>(MaxFixedStringBytes-size_t(digit-'0'))/10)return 0;
        count=count*10+size_t(digit-'0');
    }
    return count;
}
size_t fixedStringWidth(const Program& program){return program.stringCode==StringCode::Unicode?2:1;}
size_t binarySize(const std::string& type,const Program& program,Location at){
    if(const auto units=fixedStringUnits(type)){
        const auto width=fixedStringWidth(program);
        if(units>MaxFixedStringBytes/width)throw Error(at,"String fixa excede 1 MiB de dados.",ErrorCode::StringLimit);
        return (units+1)*width;
    }
    if(auto width=detail::integerWidth(type))return size_t(width/8);
    if(type=="boolean")return 1;
    if(type=="float")return 4;
    if(type=="double"||type=="date"||type=="currency")return 8;
    auto found=program.types.find(type);if(found!=program.types.end()&&found->second.state==2)return found->second.size;
    throw Error(at,"Tipo sem layout binario fixo: "+type,ErrorCode::TypeMismatch);
}
template<class T> T load(const uint8_t* data){T value;std::memcpy(&value,data,sizeof(T));return value;}
template<class T> void store(uint8_t* data,T value){std::memcpy(data,&value,sizeof(T));}
Value readBinary(const uint8_t* data,const std::string& declared,const Program& program,Location at){
    const auto type=detail::baseIntegerType(declared);
    if(fixedStringUnits(type)){
        const auto width=fixedStringWidth(program),size=binarySize(type,program,at);
        if(std::any_of(data+size-width,data+size,[](auto byte){return byte!=0;}))
            throw Error(at,"Terminador da String fixa deve ser zero.",ErrorCode::Encoding);
        return StringValue::bytes(std::string(reinterpret_cast<const char*>(data),size-width),program.stringCode);
    }
    if(type=="byte")return int64_t(*data);
    if(type=="boolean")return *data!=0;
    if(type=="sbyte")return int64_t(load<int8_t>(data));
    if(type=="short")return int64_t(load<int16_t>(data));
    if(type=="ushort")return int64_t(load<uint16_t>(data));
    if(type=="integer")return int64_t(load<int32_t>(data));
    if(type=="uinteger")return int64_t(load<uint32_t>(data));
    if(type=="long")return load<int64_t>(data);
    if(type=="ulong")return load<uint64_t>(data);
    if(type=="float")return detail::convert(double(load<float>(data)),"float",at);
    if(type=="double")return detail::convert(load<double>(data),"double",at);
    if(type=="date")return dateFromSerial(load<double>(data),at);
    if(type=="currency")return CurrencyValue{load<int64_t>(data)};
    size_t size=binarySize(type,program,at);
    return RecordValue{type,std::vector<uint8_t>(data,data+size)};
}
void writeBinary(uint8_t* data,const std::string& declared,const Value& value,const Program& program,Location at){
    const auto type=detail::baseIntegerType(declared);
    if(fixedStringUnits(type)){
        auto source=std::get_if<StringValue>(&value);
        if(!source)throw Error(at,"Uma String fixa requer um valor String.",ErrorCode::TypeMismatch);
        std::optional<StringValue> encoded;
        if(source->transport()){encoded=encodeString(source->str(),program.stringCode,at);source=&*encoded;}
        if(source->code()!=program.stringCode)throw Error(at,"Codificacao incompativel com a String fixa.",ErrorCode::Encoding);
        const auto width=fixedStringWidth(program),size=binarySize(type,program,at);
        size_t bytes=std::min(source->size(),size-width);
        const auto raw=reinterpret_cast<const uint8_t*>(source->data());
        if(width==2&&bytes>=2&&bytes<source->size()){
            const auto left=load<uint16_t>(raw+bytes-2),right=load<uint16_t>(raw+bytes);
            if(left>=0xD800&&left<=0xDBFF&&right>=0xDC00&&right<=0xDFFF)bytes-=2;
        }
        if(bytes)std::memcpy(data,raw,bytes);
        std::memset(data+bytes,0,size-bytes);
        return;
    }
    auto converted=detail::convert(value,declared,at);
    if(type=="byte"){*data=uint8_t(std::get<int64_t>(converted));return;}
    if(type=="sbyte"){store(data,int8_t(std::get<int64_t>(converted)));return;}
    if(type=="boolean"){*data=std::get<bool>(converted)?1:0;return;}
    if(type=="short"){store(data,int16_t(std::get<int64_t>(converted)));return;}
    if(type=="ushort"){store(data,uint16_t(std::get<int64_t>(converted)));return;}
    if(type=="integer"){store(data,int32_t(std::get<int64_t>(converted)));return;}
    if(type=="uinteger"){store(data,uint32_t(std::get<int64_t>(converted)));return;}
    if(type=="long"){store(data,std::get<int64_t>(converted));return;}
    if(type=="ulong"){store(data,std::get<uint64_t>(converted));return;}
    if(type=="float"){store(data,float(std::get<double>(converted)));return;}
    if(type=="double"){store(data,std::get<double>(converted));return;}
    if(type=="date"){store(data,std::get<DateValue>(converted).serial);return;}
    if(type=="currency"){store(data,std::get<CurrencyValue>(converted).scaled);return;}
    auto& record=std::get<RecordValue>(converted);if(record.bytes.size()!=binarySize(type,program,at))throw Error(at,"Tamanho de Type incompativel.",ErrorCode::Internal);
    std::memcpy(data,record.bytes.data(),record.bytes.size());
}
void reverseBinary(uint8_t* data,const std::string& type,const Program& program){
    if(fixedStringUnits(type)){
        const auto width=fixedStringWidth(program),size=binarySize(type,program);
        if(width==2)for(size_t i=0;i<size;i+=2)std::swap(data[i],data[i+1]);
        return;
    }
    auto found=program.types.find(type);
    if(found==program.types.end()){std::reverse(data,data+binarySize(type,program));return;}
    for(const auto& field:found->second.fields){size_t stride=binarySize(field.definition.type,program);size_t count=field.size/stride;for(size_t i=0;i<count;++i)reverseBinary(data+field.offset+i*stride,field.definition.type,program);}
}
bool binaryField(const Program& program,const std::string& owner,const std::string& path,FieldPath& result){
    auto type=program.types.find(owner);if(type==program.types.end())return false;
    size_t dot=path.find('.');std::string name=path.substr(0,dot);
    auto field=std::find_if(type->second.fields.begin(),type->second.fields.end(),[&](const auto& f){return f.name==name;});if(field==type->second.fields.end())return false;
    result={field->definition.type,field->offset,field->size,field->definition.array,field->definition.lower,field->definition.upper};
    if(dot!=std::string::npos){if(result.array)return false;FieldPath nested;if(!binaryField(program,result.type,path.substr(dot+1),nested))return false;nested.offset+=result.offset;result=nested;}
    return true;
}
bool binaryFunction(const std::string& name){static const std::set<std::string> names{"sizeof","offsetof","writebytes","readbytes","@lset"};return names.count(name)>0;}
ArrayBuffer::ArrayBuffer(const std::string& name,int64_t first,int64_t last,const Program& program):program_(&program),type(name),lower(first),upper(last){
    count_=size_t(uint64_t(last)-uint64_t(first))+1;
    if(type=="string"){storage_=std::vector<StringValue>(count_,StringValue::bytes("",program.stringCode));return;}
    stride_=binarySize(type,program);
    if(count_>MaxBinaryBytes/stride_)throw Error({},"Array excede limite binario de 16 MiB.",ErrorCode::ResourceLimit);
    auto base=detail::baseIntegerType(type);
    if(base=="byte"||base=="boolean")storage_=std::vector<uint8_t>(count_);
    else if(base=="sbyte")storage_=std::vector<int8_t>(count_);
    else if(base=="short")storage_=std::vector<int16_t>(count_);
    else if(base=="ushort")storage_=std::vector<uint16_t>(count_);
    else if(base=="integer")storage_=std::vector<int32_t>(count_);
    else if(base=="uinteger")storage_=std::vector<uint32_t>(count_);
    else if(base=="long"||base=="currency")storage_=std::vector<int64_t>(count_);
    else if(base=="ulong")storage_=std::vector<uint64_t>(count_);
    else if(type=="float")storage_=std::vector<float>(count_);
    else if(type=="double"||type=="date")storage_=std::vector<double>(count_);
    else storage_=Raw{std::vector<uint8_t>(count_*stride_)};
}
ArrayBuffer::ArrayBuffer(const std::string& name,int64_t first,int64_t last,const Program& program,std::function<uint8_t*()> view):view_(std::move(view)),program_(&program),type(name),lower(first),upper(last){count_=size_t(uint64_t(last)-uint64_t(first))+1;stride_=binarySize(type,program);}
uint8_t* ArrayBuffer::data(){
    if(view_)return view_();
    if(type=="string")throw Error({},"String dinamica nao possui buffer binario numerico.",ErrorCode::TypeMismatch);
    return std::visit([](auto& values)->uint8_t*{using T=std::decay_t<decltype(values)>;if constexpr(std::is_same_v<T,Raw>)return values.bytes.data();else if constexpr(std::is_same_v<T,std::vector<StringValue>>)return nullptr;else return reinterpret_cast<uint8_t*>(values.data());},storage_);
}
StringValue* ArrayBuffer::stringAt(size_t index){return &std::get<std::vector<StringValue>>(storage_).at(index);}
Value ArrayBuffer::get(size_t index,Location at)const{
    if(index>=count_)throw Error(at,"Indice fora dos limites.",ErrorCode::Subscript);
    if(type=="string")return std::get<std::vector<StringValue>>(storage_)[index];
    return readBinary(data()+index*stride_,type,*program_,at);
}
void ArrayBuffer::set(size_t index,const Value& value,Location at){
    if(index>=count_)throw Error(at,"Indice fora dos limites.",ErrorCode::Subscript);
    if(type=="string"){std::get<std::vector<StringValue>>(storage_)[index]=std::get<pie::StringValue>(detail::convert(value,type,at));return;}
    writeBinary(data()+index*stride_,type,value,*program_,at);
}
}
