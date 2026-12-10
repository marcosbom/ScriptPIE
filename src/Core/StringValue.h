#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace pie {
enum class StringCode {Ansi,Unicode};
class StringValue {
    struct Block {
        std::vector<uint32_t> words;
        static size_t allocationWords(size_t bytes){if(bytes>UINT32_MAX)throw std::length_error("String exceeds DWORD length");return (4+bytes+2+3)/4;}
        explicit Block(const std::string& bytes):words(allocationWords(bytes.size()),0){
            words[0]=uint32_t(bytes.size());if(!bytes.empty())std::memcpy(reinterpret_cast<uint8_t*>(words.data())+4,bytes.data(),bytes.size());
        }
    };
    std::shared_ptr<Block> block_;
    uint8_t width_=0; // 0: UTF-8 source/UI transport; 1/2: BASIC ANSI/Unicode storage.
    void unique(){if(!block_.unique())block_=std::make_shared<Block>(*block_);}
public:
    StringValue():StringValue(std::string()){}
    StringValue(const char* value):StringValue(std::string(value)){}
    StringValue(const std::string& value):block_(std::make_shared<Block>(value)){}
    StringValue(std::string&& value):StringValue(static_cast<const std::string&>(value)){}
    static StringValue bytes(const std::string& value,StringCode code){if(code==StringCode::Unicode&&value.size()%2)throw std::invalid_argument("Unicode storage requires complete 16-bit units");StringValue out(value);out.width_=code==StringCode::Unicode?2:1;return out;}
    bool transport()const noexcept{return width_==0;}
    size_t unitWidth()const noexcept{return width_==2?2:1;}
    StringCode code()const noexcept{return width_==2?StringCode::Unicode:StringCode::Ansi;}
    size_t size()const noexcept{return block_->words[0];}
    size_t length()const noexcept{return size()/unitWidth();}
    bool empty()const noexcept{return size()==0;}
    const char* data()const noexcept{return reinterpret_cast<const char*>(block_->words.data())+4;}
    char* data(){unique();return reinterpret_cast<char*>(block_->words.data())+4;}
    const char* c_str()const noexcept{return data();}
    const char* begin()const noexcept{return data();}
    const char* end()const noexcept{return data()+size();}
    char operator[](size_t i)const{return data()[i];}
    std::string str()const{return std::string(data(),size());}
    operator std::string()const{return str();}
    StringValue substr(size_t offset,size_t count=std::string::npos)const{if(offset>size())throw std::out_of_range("String slice offset");auto out=StringValue(std::string(data()+offset,std::min(count,size()-offset)));out.width_=width_;return out;}
    size_t find(char c,size_t offset=0)const{return str().find(c,offset);}
    void terminate(){auto p=data();p[size()]=0;if(width_==2)p[size()+1]=0;}
    friend StringValue operator+(const StringValue& a,const StringValue& b){auto out=StringValue(a.str()+b.str());out.width_=a.empty()?b.width_:a.width_;return out;}
    friend bool operator==(const StringValue& a,const StringValue& b){return a.size()==b.size()&&std::memcmp(a.data(),b.data(),a.size())==0;}
    friend bool operator!=(const StringValue& a,const StringValue& b){return !(a==b);}
    friend bool operator<(const StringValue& a,const StringValue& b){
        if(a.width_==2&&b.width_==2){for(size_t i=0;i<std::min(a.size(),b.size());i+=2){uint16_t x,y;std::memcpy(&x,a.data()+i,2);std::memcpy(&y,b.data()+i,2);if(x!=y)return x<y;}return a.size()<b.size();}
        int order=std::memcmp(a.data(),b.data(),std::min(a.size(),b.size()));return order<0||(order==0&&a.size()<b.size());
    }
    friend bool operator>(const StringValue& a,const StringValue& b){return b<a;}
};
}
