#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
constexpr size_t MaxBinaryBytes=16*1024*1024;
constexpr size_t MaxFixedStringBytes=1024*1024;
size_t fixedStringUnits(std::string_view type);
size_t fixedStringWidth(const Program& program);
size_t binarySize(const std::string& type,const Program& program,Location at={});
Value readBinary(const uint8_t* data,const std::string& type,const Program& program,Location at={});
void writeBinary(uint8_t* data,const std::string& type,const Value& value,const Program& program,Location at={});
void reverseBinary(uint8_t* data,const std::string& type,const Program& program);
namespace detail {void validateBytes(const uint8_t*,const std::string&,const Program&,Location,const std::function<void()>&);}
struct FieldPath {std::string type;size_t offset=0,size=0;bool array=false;int64_t lower=0,upper=-1;};
bool binaryField(const Program& program,const std::string& owner,const std::string& path,FieldPath& result);
bool binaryFunction(const std::string& name);
class ArrayBuffer {
    struct Raw {std::vector<uint8_t> bytes;};
    using Storage=std::variant<std::vector<uint8_t>,std::vector<int8_t>,std::vector<int16_t>,std::vector<uint16_t>,std::vector<int32_t>,std::vector<uint32_t>,std::vector<int64_t>,std::vector<uint64_t>,std::vector<float>,std::vector<double>,std::vector<StringValue>,Raw>;
    Storage storage_;
    std::function<uint8_t*()> view_;
    size_t count_=0,stride_=0;
    const Program* program_=nullptr;
public:
    std::string type;int64_t lower=0,upper=-1;
    ArrayBuffer(const std::string& type,int64_t lower,int64_t upper,const Program& program);
    ArrayBuffer(const std::string& type,int64_t lower,int64_t upper,const Program& program,std::function<uint8_t*()> view);
    size_t size()const{return count_;}
    size_t stride()const{return stride_;}
    bool isView()const{return bool(view_);}
    size_t byteSize()const{return count_*stride_;}
    uint8_t* data();
    const uint8_t* data()const{return const_cast<ArrayBuffer*>(this)->data();}
    StringValue* stringAt(size_t index);
    Value get(size_t index,Location at={})const;
    void set(size_t index,const Value& value,Location at={});
};
}
