#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace pie::literal {
enum class Status {NotBased,Valid,MissingDigits,InvalidDigit,TooWide};
struct Integer {
    Status status=Status::NotBased;
    unsigned base=0;
    size_t digits=0,errorOffset=0;
    uint64_t bits=0;
};
inline int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
inline Integer parse(std::string_view text){
    Integer result;
    if(text.size()<2||text[0]!='0')return result;
    if(text[1]=='x'||text[1]=='X')result.base=16;
    else if(text[1]=='b'||text[1]=='B')result.base=2;
    else return result;
    result.digits=text.size()-2;
    if(!result.digits){result.status=Status::MissingDigits;result.errorOffset=2;return result;}
    size_t maximum=result.base==16?16:64;
    if(result.digits>maximum){result.status=Status::TooWide;result.errorOffset=2+maximum;return result;}
    for(size_t i=2;i<text.size();++i){
        int value=digit(text[i]);
        if(value<0||unsigned(value)>=result.base){result.status=Status::InvalidDigit;result.errorOffset=i;return result;}
        result.bits=(result.bits<<(result.base==16?4:1))|uint64_t(value);
    }
    result.status=Status::Valid;return result;
}
inline int64_t signedValue(uint64_t bits){return bits<=uint64_t(INT64_MAX)?int64_t(bits):int64_t(-1)-int64_t(~bits);}
inline size_t paddedDigits(const Integer& value){
    if(value.status!=Status::Valid)return value.digits;
    const size_t hex[]={2,4,8,16},binary[]={8,16,32,64};
    const auto* groups=value.base==16?hex:binary;
    for(size_t i=0;i<4;++i)if(value.digits<=groups[i])return groups[i];
    return value.digits;
}
inline std::string normalized(std::string_view text){
    auto value=parse(text);if(value.status!=Status::Valid)return std::string(text);
    std::string result=value.base==16?"0x":"0b";result.append(paddedDigits(value)-value.digits,'0');
    for(char c:text.substr(2))result+=c>='a'&&c<='f'?char(c-'a'+'A'):c;
    return result;
}
}
