#include "Currency.h"
#include "NumericText.h"
#include <charconv>
#include <cmath>
namespace pie {
namespace {
uint64_t magnitude(int64_t n){return n<0?uint64_t(-(n+1))+1:uint64_t(n);}
[[noreturn]] void overflow(Location at){throw Error(at,"Overflow de Currency (quatro casas decimais fixas).",ErrorCode::Overflow);}
struct Wide {uint64_t high=0,low=0;};
Wide multiply(uint64_t a,uint64_t b){
    constexpr uint64_t mask=0xFFFFFFFFu;uint64_t a0=a&mask,a1=a>>32,b0=b&mask,b1=b>>32;
    uint64_t w0=a0*b0,t=a1*b0+(w0>>32),w1=t&mask,w2=t>>32;w1+=a0*b1;
    return {a1*b1+w2+(w1>>32),(w1<<32)|(w0&mask)};
}
int64_t rounded(Wide numerator,uint64_t denominator,bool negative,Location at){
    if(!denominator)throw Error(at,"Divisao por zero.",ErrorCode::DivisionByZero);
    Wide quotient;uint64_t remainder=0;
    // Denominator is at most 2^63; remainder*2 fits uint64_t. Portable 128/64 division.
    for(int bit=127;bit>=0;--bit){uint64_t next=bit>=64?(numerator.high>>(bit-64))&1:(numerator.low>>bit)&1;remainder=(remainder<<1)|next;
        if(remainder>=denominator){remainder-=denominator;if(bit>=64)quotient.high|=uint64_t(1)<<(bit-64);else quotient.low|=uint64_t(1)<<bit;}}
    if(quotient.high)overflow(at);
    if(remainder>=(denominator+1)/2){if(quotient.low==UINT64_MAX)overflow(at);++quotient.low;}
    uint64_t limit=negative?(uint64_t(1)<<63):uint64_t(INT64_MAX);if(quotient.low>limit)overflow(at);
    return negative?(quotient.low==(uint64_t(1)<<63)?INT64_MIN:-int64_t(quotient.low)):int64_t(quotient.low);
}
int compare(CurrencyValue a,int64_t integer){auto whole=a.scaled/CurrencyScale,rest=a.scaled%CurrencyScale;return whole<integer?-1:whole>integer?1:rest<0?-1:rest>0?1:0;}
CurrencyValue operand(const Value& v,Location at){if(auto p=std::get_if<CurrencyValue>(&v))return *p;if(auto p=std::get_if<int64_t>(&v))return detail::currencyInteger(*p,at);throw Error(at,"Currency combina com Currency ou inteiro; converta Float/Double explicitamente.",ErrorCode::TypeMismatch);}
}
std::string currencyText(CurrencyValue value){auto n=magnitude(value.scaled);auto fraction=std::to_string(n%CurrencyScale);fraction.insert(0,4-fraction.size(),'0');return (value.scaled<0?"-":"")+std::to_string(n/CurrencyScale)+"."+fraction;}
namespace detail {
CurrencyValue currencyInteger(int64_t value,Location at){if(value>INT64_MAX/CurrencyScale||value<INT64_MIN/CurrencyScale)overflow(at);return {value*CurrencyScale};}
CurrencyValue currencyReal(double value,Location at){
    if(!std::isfinite(value))overflow(at);
    char text[128];auto out=std::to_chars(text,text+sizeof(text),value);if(out.ec!=std::errc())overflow(at);
    return std::get<CurrencyValue>(castNumericText(StringValue(std::string(text,out.ptr)),"currency",at));
}
Value currencyUnary(const std::string& op,CurrencyValue value,Location at){if(op=="+")return value;if(op!="-")throw Error(at,"Operador unario incompativel com Currency.",ErrorCode::TypeMismatch);if(value.scaled==INT64_MIN)overflow(at);return CurrencyValue{-value.scaled};}
Value currencyBinary(const std::string& op,const Value& left,const Value& right,Location at){
    auto a=std::get_if<CurrencyValue>(&left),b=std::get_if<CurrencyValue>(&right);
    if(op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">="){
        int order=0;if(a&&b)order=a->scaled<b->scaled?-1:a->scaled>b->scaled?1:0;
        else if(a&&std::holds_alternative<int64_t>(right))order=compare(*a,std::get<int64_t>(right));
        else if(b&&std::holds_alternative<int64_t>(left))order=-compare(*b,std::get<int64_t>(left));
        else throw Error(at,"Comparacao Currency requer Currency ou inteiro.",ErrorCode::TypeMismatch);
        return op=="="||op=="=="?order==0:op=="<>"?order!=0:op=="<"?order<0:op==">"?order>0:op=="<="?order<=0:order>=0;
    }
    if(op!="+"&&op!="-"&&op!="*"&&op!="/")throw Error(at,"Operador incompativel com Currency.",ErrorCode::TypeMismatch);
    auto x=operand(left,at).scaled,y=operand(right,at).scaled;int64_t result=0;
    if(op=="+"){if((y>0&&x>INT64_MAX-y)||(y<0&&x<INT64_MIN-y))overflow(at);result=x+y;}
    else if(op=="-"){if((y<0&&x>INT64_MAX+y)||(y>0&&x<INT64_MIN+y))overflow(at);result=x-y;}
    else if(op=="*")result=rounded(multiply(magnitude(x),magnitude(y)),CurrencyScale,(x<0)!=(y<0),at);
    else result=rounded(multiply(magnitude(x),CurrencyScale),magnitude(y),(x<0)!=(y<0),at);
    return CurrencyValue{result};
}
}
}
