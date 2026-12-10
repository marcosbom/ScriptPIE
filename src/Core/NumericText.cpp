#include "NumericText.h"
#include "ValueOps.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>
#include <system_error>

namespace pie::detail {
namespace {
struct Work {
    Location at;const NumericPulse& pulse;size_t count=0;
    Work(Location location,const NumericPulse& callback):at(location),pulse(callback){check();}
    void check()const{if(pulse)pulse();}
    void step(){if((++count&127)==0)check();}
    [[noreturn]] void invalid()const{throw Error(at,"String nao contem um numero decimal completo.",ErrorCode::TypeMismatch);}
    [[noreturn]] void overflow()const{throw Error(at,"Numero textual fora dos limites de destino.",ErrorCode::Overflow);}
};
bool digit(uint16_t c){return c>='0'&&c<='9';}
bool separator(uint16_t c){return c=='.'||c==',';}
bool whitespace(uint16_t c){return c==' '||(c>=9&&c<=13);}
struct Units {
    const StringValue& value;size_t width,count;
    explicit Units(const StringValue& source,Location at):value(source),width(source.unitWidth()),count(source.length()){
        if(source.size()>1024*1024)throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);
    }
    uint16_t operator[](size_t index)const{if(index>=count)return 0;auto p=reinterpret_cast<const uint8_t*>(value.data())+index*width;return width==1?p[0]:uint16_t(p[0])|(uint16_t(p[1])<<8);}
};
struct Decimal {
    bool negative=false;std::string digits;size_t fraction=0,first=0;int64_t exponent=0;
};
Decimal decimal(const std::string& source,Work& work){
    Decimal out;size_t i=0;if(i<source.size()&&(source[i]=='+'||source[i]=='-'))out.negative=source[i++]=='-';
    while(i<source.size()&&digit(uint8_t(source[i]))){work.step();out.digits+=source[i++];}
    if(i<source.size()&&source[i]=='.'){
        ++i;auto begin=out.digits.size();while(i<source.size()&&digit(uint8_t(source[i]))){work.step();out.digits+=source[i++];}out.fraction=out.digits.size()-begin;
    }
    if(out.digits.empty())work.invalid();
    if(i<source.size()&&(source[i]=='e'||source[i]=='E')){
        ++i;bool negative=false;if(i<source.size()&&(source[i]=='+'||source[i]=='-'))negative=source[i++]=='-';
        auto begin=i;int64_t exponent=0;
        // Twice the maximum payload exceeds any mantissa length, even ANSI.
        while(i<source.size()&&digit(uint8_t(source[i]))){work.step();exponent=std::min<int64_t>(2097152,exponent*10+(source[i++]-'0'));}
        if(i==begin)work.invalid();
        out.exponent=negative?-exponent:exponent;
    }
    if(i!=source.size())work.invalid();
    while(out.first<out.digits.size()&&out.digits[out.first]=='0'){++out.first;work.step();}return out;
}
int64_t integer(const Decimal& value,Work& work){
    if(value.first==value.digits.size())return 0;
    int64_t integerDigits=int64_t(value.digits.size())-int64_t(value.fraction)+value.exponent;
    int64_t significant=integerDigits-int64_t(value.first);if(significant<=0)return 0;if(significant>19)work.overflow();
    uint64_t result=0,limit=value.negative?(uint64_t(1)<<63):uint64_t(INT64_MAX);
    for(int64_t n=0;n<significant;++n){work.step();size_t index=value.first+size_t(n);unsigned next=index<value.digits.size()?unsigned(value.digits[index]-'0'):0;if(result>(limit-next)/10)work.overflow();result=result*10+next;}
    if(!value.negative)return int64_t(result);
    return result==(uint64_t(1)<<63)?INT64_MIN:-int64_t(result);
}
uint64_t unsignedIntegerText(const Decimal& value,Work& work){
    if(value.first==value.digits.size())return 0;
    const auto end=int64_t(value.digits.size())-int64_t(value.fraction)+value.exponent;
    const auto count=end-int64_t(value.first);
    if(count<=0)return 0;
    if(value.negative||count>20)work.overflow();
    uint64_t result=0;
    for(int64_t n=0;n<count;++n){work.step();const auto index=value.first+size_t(n);const unsigned digit=index<value.digits.size()?unsigned(value.digits[index]-'0'):0;
        if(result>(UINT64_MAX-digit)/10)work.overflow();
        result=result*10+digit;
    }
    return result;
}
template<class T> double real(const std::string& token,const Decimal& value,Work& work){
    if(value.first==value.digits.size())return value.negative?-0.0:0.0;
    const char* begin=token.data();if(*begin=='+')++begin;T result{};work.check();
    auto parsed=std::from_chars(begin,token.data()+token.size(),result,std::chars_format::general);work.check();
    if(parsed.ec==std::errc::result_out_of_range){
        int64_t order=int64_t(value.digits.size())-int64_t(value.first)-int64_t(value.fraction)+value.exponent-1;
        if(order<0)return value.negative?-0.0:0.0;
        work.overflow();
    }
    if(parsed.ec!=std::errc()||parsed.ptr!=token.data()+token.size())work.invalid();
    if(!std::isfinite(result))work.overflow();
    return double(result);
}
std::string strict(const Units& text,Work& work){
    size_t first=0,last=text.count;
    while(first<last&&whitespace(text[first])){++first;work.step();}
    while(last>first&&whitespace(text[last-1])){--last;work.step();}
    std::string result;result.reserve(last-first);
    for(size_t i=first;i<last;++i){work.step();auto c=text[i];if(c>127)work.invalid();result+=char(c);}return result;
}
bool validGroups(std::string_view raw,size_t begin,size_t end,char group,Work& work){
    size_t length=0,groups=0;
    for(size_t i=begin;i<end;++i){work.step();auto c=raw[i];if(digit(uint8_t(c))){++length;continue;}if(c!=group||(!groups?(length<1||length>3):length!=3))return false;++groups;length=0;}
    return groups>0&&length==3;
}
bool grouped(const std::string& raw,std::string& normalized,size_t& consumed,Work& work){
    size_t begin=(raw[0]=='+'||raw[0]=='-')?1:0,first=begin;
    while(first<raw.size()&&digit(uint8_t(raw[first]))){++first;work.step();}
    if(first==raw.size())return false;
    char group=raw[first];size_t decimalPoint=first+1,separators=1;
    while(decimalPoint<raw.size()&&(digit(uint8_t(raw[decimalPoint]))||raw[decimalPoint]==group)){if(raw[decimalPoint]==group)++separators;++decimalPoint;work.step();}
    bool mixed=decimalPoint<raw.size();size_t end=mixed?decimalPoint:raw.size();
    if(!mixed&&separators<2)return false;
    if(!validGroups(raw,begin,end,group,work))return false;
    consumed=raw.size();if(mixed){consumed=decimalPoint+1;while(consumed<raw.size()&&digit(uint8_t(raw[consumed]))){++consumed;work.step();}}
    normalized.reserve(consumed);for(size_t i=0;i<consumed;++i){work.step();if(raw[i]==group)continue;normalized+=mixed&&i==decimalPoint?'.':raw[i];}return true;
}
}
Value castNumericText(const StringValue& source,const std::string& type,Location at,const NumericPulse& pulse){
    Work work(at,pulse);Units units(source,at);auto token=strict(units,work);auto parsed=decimal(token,work);Value result;
    if(baseIntegerType(type)=="ulong")result=unsignedIntegerText(parsed,work);
    else if(integerType(type))result=convert(integer(parsed,work),type,at);
    else if(type=="currency"){
        parsed.exponent+=4;
        const int64_t scaled=integer(parsed,work);
        if(parsed.first<parsed.digits.size()){
            const int64_t point=int64_t(parsed.digits.size())-int64_t(parsed.fraction)+parsed.exponent;
            const size_t start=point<=int64_t(parsed.first)?parsed.first:size_t(point);
            for(size_t i=start;i<parsed.digits.size();++i){
                work.step();
                if(parsed.digits[i]!='0')throw Error(at,"Overflow: valor excede as quatro casas decimais exatas de Currency.",ErrorCode::Overflow);
            }
        }
        result=CurrencyValue{scaled};
    }
    else if(type=="double")result=real<double>(token,parsed,work);
    else if(type=="float")result=real<float>(token,parsed,work);
    else throw Error(at,"Cast textual requer destino numerico.",ErrorCode::TypeMismatch);
    work.check();return result;
}
double valText(const StringValue& source,Location at,const NumericPulse& pulse){
    Work work(at,pulse);Units text(source,at);
    for(size_t first=0;first<text.count;++first){
        work.step();size_t begin=first;if(text[begin]=='+'||text[begin]=='-')++begin;
        bool starts=digit(text[begin])||(separator(text[begin])&&digit(text[begin+1]));if(!starts)continue;
        size_t end=begin;while(end<text.count&&(digit(text[end])||separator(text[end]))){++end;work.step();}
        std::string raw;raw.reserve(end-first);for(size_t i=first;i<end;++i){work.step();raw+=char(text[i]);}
        std::string token;size_t consumed=0;bool found=grouped(raw,token,consumed,work),whole=found&&consumed==raw.size();
        if(!found){
            size_t i=begin-first;while(i<raw.size()&&digit(uint8_t(raw[i]))){++i;work.step();}
            if(i<raw.size()&&separator(uint8_t(raw[i]))){++i;while(i<raw.size()&&digit(uint8_t(raw[i]))){++i;work.step();}}
            token=raw.substr(0,i);for(auto& c:token){work.step();if(c==',')c='.';}whole=i==raw.size();
        }
        if(whole&&(text[end]=='e'||text[end]=='E')){
            size_t next=end+1;if(text[next]=='+'||text[next]=='-')++next;size_t digits=next;while(next<text.count&&digit(text[next])){++next;work.step();}
            if(next>digits)for(size_t i=end;i<next;++i){work.step();token+=char(text[i]);}
        }
        auto parsed=decimal(token,work);auto result=real<double>(token,parsed,work);work.check();return result;
    }
    work.check();return 0.0;
}
}
