#include "StringEncoding.h"
#include <array>
#include <cstring>
#include <memory>
namespace pie {
namespace {
std::shared_ptr<const AnsiCodec> hostAnsi;
constexpr std::array<uint32_t,32> extended{0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178};
uint32_t nextUtf8(const std::string& text,size_t& position,Location at){
    auto first=uint8_t(text[position++]);if(first<128)return first;
    int count=first>=0xF0&&first<=0xF4?3:first>=0xE0&&first<=0xEF?2:first>=0xC2&&first<=0xDF?1:-1;
    if(count<0||position+count>text.size())throw Error(at,"Fonte UTF-8 invalida.",ErrorCode::Encoding);
    uint32_t minimum=count==1?0x80:count==2?0x800:0x10000,value=first&((1u<<(6-count))-1);
    while(count--){auto byte=uint8_t(text[position++]);if((byte&0xC0)!=0x80)throw Error(at,"Fonte UTF-8 invalida.",ErrorCode::Encoding);value=(value<<6)|(byte&0x3F);}
    if(value<minimum||value>0x10FFFF||(value>=0xD800&&value<=0xDFFF))throw Error(at,"Fonte UTF-8 invalida.",ErrorCode::Encoding);
    return value;
}
void appendUtf8(std::string& out,uint32_t cp){
    if(cp<0x80)out+=char(cp);
    else if(cp<0x800){out+=char(0xC0|(cp>>6));out+=char(0x80|(cp&0x3F));}
    else if(cp<0x10000){out+=char(0xE0|(cp>>12));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
    else{out+=char(0xF0|(cp>>18));out+=char(0x80|((cp>>12)&0x3F));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
}
void appendWord(std::string& out,uint16_t word){out+=char(word&255);out+=char(word>>8);}
uint16_t word(const StringValue& data,size_t offset){return uint16_t(uint8_t(data[offset]))|(uint16_t(uint8_t(data[offset+1]))<<8);}
std::string unicodeUtf8(const StringValue& bytes,Location at,bool replacement){
    if(bytes.size()%2)throw Error(at,"String Unicode requer unidades de 16 bits.",ErrorCode::Encoding);
    std::string out;out.reserve(bytes.size());
    for(size_t i=0;i<bytes.size();i+=2){uint32_t cp=word(bytes,i);
        if(cp>=0xD800&&cp<=0xDBFF){if(i+3<bytes.size()&&word(bytes,i+2)>=0xDC00&&word(bytes,i+2)<=0xDFFF){cp=0x10000+((cp-0xD800)<<10)+(word(bytes,i+2)-0xDC00);i+=2;}else if(replacement)cp=0xFFFD;else throw Error(at,"Unidade Unicode substituta isolada.",ErrorCode::Encoding);}
        else if(cp>=0xDC00&&cp<=0xDFFF){if(replacement)cp=0xFFFD;else throw Error(at,"Unidade Unicode substituta isolada.",ErrorCode::Encoding);}
        appendUtf8(out,cp);
    }return out;
}
}
void configureAnsiCodec(AnsiCodec codec){if(!codec.encode||!codec.decode)throw std::invalid_argument("ANSI codec requires both directions");std::shared_ptr<const AnsiCodec> value=std::make_shared<AnsiCodec>(std::move(codec));std::atomic_store(&hostAnsi,std::move(value));}
const char* stringCodeName(StringCode code){return code==StringCode::Unicode?"Unicode":"ANSI";}
std::string utf8ToCp1252(const std::string& utf8,Location at){
    std::string out;out.reserve(utf8.size());size_t position=0;
    while(position<utf8.size()){
        auto cp=nextUtf8(utf8,position,at);
        if(cp<128||(cp>=160&&cp<=255)){out+=char(cp);continue;}
        auto found=std::find(extended.begin(),extended.end(),cp);
        if(found==extended.end())throw Error(at,"Caractere nao representavel em CP1252.",ErrorCode::Encoding);
        out+=char(128+(found-extended.begin()));
    }
    return out;
}
std::string cp1252ToUtf8(const std::string& bytes){
    std::string out;out.reserve(bytes.size());
    for(uint8_t b:bytes)appendUtf8(out,b>=128&&b<160?extended[b-128]:b);
    return out;
}
void validateUtf8(const std::string& utf8,Location at,const std::function<void()>& pulse){
    size_t position=0,checked=0;
    while(position<utf8.size()){
        if(position-checked>=4096){if(pulse)pulse();checked=position;}
        (void)nextUtf8(utf8,position,at);
    }
}
StringValue encodeString(const std::string& utf8,StringCode code,Location at){
    if(code==StringCode::Ansi)if(auto host=std::atomic_load(&hostAnsi)){
        auto bytes=host->encode(utf8,at);if(bytes.size()>1024*1024)throw Error(at,"String excede 1 MiB de dados.",ErrorCode::StringLimit);
        return StringValue::bytes(bytes,code);
    }
    std::string out;out.reserve(utf8.size());size_t position=0;
    while(position<utf8.size()){auto cp=nextUtf8(utf8,position,at);
        if(code==StringCode::Unicode){if(cp<=0xFFFF)appendWord(out,uint16_t(cp));else{cp-=0x10000;appendWord(out,uint16_t(0xD800+(cp>>10)));appendWord(out,uint16_t(0xDC00+(cp&1023)));}}
        else{int byte=-1;if(cp<128||(cp>=160&&cp<=255))byte=int(cp);else for(size_t i=0;i<extended.size();++i)if(extended[i]==cp){byte=int(i)+128;break;}if(byte<0)throw Error(at,"Caractere nao representavel em ANSI.",ErrorCode::Encoding);out+=char(byte);}
    }
    if(out.size()>1024*1024)throw Error(at,"String excede 1 MiB de dados.",ErrorCode::StringLimit);
    return StringValue::bytes(out,code);
}
std::string stringToUtf8(const StringValue& bytes,StringCode code,Location at){
    if(bytes.transport())return bytes.str();
    if(code==StringCode::Unicode)return unicodeUtf8(bytes,at,false);
    if(auto host=std::atomic_load(&hostAnsi))return host->decode(bytes.str(),at);
    std::string out;out.reserve(bytes.size());for(uint8_t b:bytes)appendUtf8(out,b>=128&&b<160?extended[b-128]:b);return out;
}
std::string stringForDisplay(const StringValue& bytes){
    if(bytes.transport())return bytes.str();
    if(bytes.code()==StringCode::Unicode)return unicodeUtf8(bytes,{},true);
    try{return stringToUtf8(bytes,StringCode::Ansi);}catch(const Error&){std::string out;for(uint8_t b:bytes)appendUtf8(out,b<128?b:0xFFFD);return out;}
}
size_t stringLength(const StringValue& bytes,StringCode code,Location at){
    (void)at;if(bytes.transport())return encodeString(bytes.str(),code).length();return bytes.size()/(code==StringCode::Unicode?2:1);
}
uint32_t readStringCharacter(const StringValue& bytes,StringCode code,size_t& position,Location at){
    size_t step=code==StringCode::Unicode?2:1;if(position+step>bytes.size())throw Error(at,"Posicao de caractere invalida.");auto result=step==1?uint32_t(uint8_t(bytes[position])):uint32_t(word(bytes,position));position+=step;return result;
}
StringValue encodeCharacter(uint32_t cp,StringCode code,Location at){
    if(code==StringCode::Unicode&&cp<=0xFFFF){std::string raw;appendWord(raw,uint16_t(cp));return StringValue::bytes(raw,code);}
    if(cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF))throw Error(at,"Caractere Unicode invalido.",ErrorCode::Encoding);
    std::string text;appendUtf8(text,cp);return encodeString(text,code,at);
}
Properties stringsForDisplay(Properties values,StringCode code){(void)code;return values;}
}
