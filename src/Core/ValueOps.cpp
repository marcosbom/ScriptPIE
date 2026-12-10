#include "ValueOps.h"
#include "Collections.h"
#include "GuiService.h"
#include "StringEncoding.h"
#include "NumericText.h"
#include "Date.h"
#include "Currency.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>

namespace pie {
std::string lower(std::string text){for(auto& c:text)c=char(std::tolower(static_cast<unsigned char>(c)));return text;}
std::string display(const Value& value){
    if(auto p=std::get_if<pie::StringValue>(&value))return stringForDisplay(*p);
    if(auto p=std::get_if<bool>(&value))return *p?"true":"false";
    if(auto p=std::get_if<DateValue>(&value))return dateDisplay(*p);
    if(auto p=std::get_if<CurrencyValue>(&value))return currencyText(*p);
    if(auto p=std::get_if<int64_t>(&value))return std::to_string(*p);
    if(auto p=std::get_if<uint64_t>(&value))return std::to_string(*p);
    if(auto p=std::get_if<SplitInstance>(&value))return *p?"Split":"Split (nao inicializado)";
    if(auto p=std::get_if<ClassInstance>(&value))return *p?(*p)->type:"Nothing";
    if(auto p=std::get_if<StreamInstance>(&value))return *p?"Stream":"Stream (nao inicializado)";
    if(auto p=std::get_if<JsonInstance>(&value))return *p?"Json":"Json (nao inicializado)";
    if(auto p=std::get_if<TimerInstance>(&value))return *p?"Timer":"Timer (nao inicializado)";
    if(auto p=std::get_if<ThreadInstance>(&value))return *p?"Thread":"Thread (nao inicializada)";
    if(auto p=std::get_if<UdpInstance>(&value))return *p?"UDP":"UDP (nao inicializado)";
    if(auto p=std::get_if<ProcessInstance>(&value))return *p?"Process":"Process (nao inicializado)";
    if(auto p=std::get_if<GuiInstance>(&value))return *p?"Gui":"Gui (nao inicializado)";
    if(auto p=std::get_if<GuiControlInstance>(&value))return (*p&&(*p)->control)?std::string(guiControlDisplayPrefix((*p)->control->kind))+" ("+(*p)->control->name+")":"GuiControl (nao inicializado)";
    if(auto p=std::get_if<SerialInstance>(&value))return *p?"Serial":"Serial (nao inicializado)";
    if(auto p=std::get_if<HidInstance>(&value))return *p?"HID":"HID (nao inicializado)";
    if(auto p=std::get_if<CollectionInstance>(&value))return *p?((*p)->type.list?"List (":"Dictionary (")+std::to_string((*p)->size())+")":"Colecao nao inicializada";
    if(auto p=std::get_if<RecordValue>(&value))return "Type "+p->type+" ("+std::to_string(p->bytes.size())+" bytes)";
    std::ostringstream out;out<<std::setprecision(10)<<std::get<double>(value);return out.str();
}
double number(const Value& value,Location at){
    if(auto p=std::get_if<int64_t>(&value))return double(*p);
    if(auto p=std::get_if<uint64_t>(&value))return double(*p);
    if(auto p=std::get_if<double>(&value))return *p;
    throw Error(at,"Esperado um valor numerico.",ErrorCode::TypeMismatch);
}
bool truth(const Value& value,Location at){
    if(auto p=std::get_if<bool>(&value))return *p;
    if(auto p=std::get_if<int64_t>(&value))return *p!=0;
    if(auto p=std::get_if<uint64_t>(&value))return *p!=0;
    if(auto p=std::get_if<double>(&value))return *p!=0.0;
    if(auto p=std::get_if<CurrencyValue>(&value))return p->scaled!=0;
    throw Error(at,"Esperado Boolean ou numero.",ErrorCode::TypeMismatch);
}
namespace detail {
bool supportedType(const std::string& type){static const std::set<std::string> types{"float","double","boolean","string","date","currency"};return integerType(type)||types.count(type);}
bool objectType(const std::string& type){return type=="split"||type=="stream"||type=="json"||type=="serial"||type=="hid"||type=="timer"||type=="thread"||type=="udp"||type=="process"||type=="gui"||guiControlType(type);}
namespace {
template<class T> std::optional<const void*> identity(const T&){return {};}
template<class T> std::optional<const void*> identity(const std::shared_ptr<T>& instance){return instance.get();}
}
std::optional<const void*> referenceIdentity(const Value& value){
    return std::visit([](const auto& item){return identity(item);},value);
}
std::string canonicalType(const std::string& type){return type;}
bool wrappingInteger(const std::string& type){return type.compare(0,5,"wrap ")==0;}
std::string baseIntegerType(const std::string& type){return wrappingInteger(type)?type.substr(5):type;}
bool unsignedInteger(const std::string& type){const auto base=baseIntegerType(type);return base=="byte"||base=="ushort"||base=="uinteger"||base=="ulong";}
int integerWidth(const std::string& type){
    const auto base=baseIntegerType(type);
    return base=="byte"||base=="sbyte"?8:base=="short"||base=="ushort"?16:base=="integer"||base=="uinteger"?32:base=="long"||base=="ulong"?64:0;
}
bool integerType(const std::string& type){return integerWidth(type)!=0;}
Value initial(const std::string& type){
    if(collectionType(type))return CollectionInstance{};
    if(type=="split")return SplitInstance{};
    if(type=="stream")return StreamInstance{};
    if(type=="json")return JsonInstance{};
    if(type=="timer")return TimerInstance{};
    if(type=="thread")return ThreadInstance{};
    if(type=="udp")return UdpInstance{};
    if(type=="process")return ProcessInstance{};
    if(type=="gui")return GuiInstance{};
    if(guiControlType(type))return GuiControlInstance{};
    if(type=="serial")return SerialInstance{};
    if(type=="hid")return HidInstance{};
    if(type=="date")return DateValue{};
    if(type=="currency")return CurrencyValue{};
    if(type=="string")return std::string();
    if(type=="boolean")return false;
    if(type=="float"||type=="double")return 0.0;
    if(baseIntegerType(type)=="ulong")return uint64_t(0);
    return int64_t(0);
}
bool strictBool(const Value& value,Location at){
    if(auto p=std::get_if<bool>(&value))return *p;
    throw Error(at,"Esperado Boolean (True ou False).",ErrorCode::TypeMismatch);
}
static double exactDouble(const Value& value,Location at){
    if(auto p=std::get_if<double>(&value)){
        if(!std::isfinite(*p))throw Error(at,"Overflow de Double.",ErrorCode::Overflow);
        return *p;
    }
    if(auto p=std::get_if<int64_t>(&value)){
        double d=static_cast<double>(*p);
        if(d<-9223372036854775808.0||d>=9223372036854775808.0||static_cast<int64_t>(d)!=*p)
            throw Error(at,"Overflow: inteiro nao representavel com exatidao em Double.",ErrorCode::Overflow);
        return d;
    }
    if(auto p=std::get_if<uint64_t>(&value)){
        double d=static_cast<double>(*p);
        if(d>=18446744073709551616.0||static_cast<uint64_t>(d)!=*p)
            throw Error(at,"Overflow: inteiro nao representavel com exatidao em Double.",ErrorCode::Overflow);
        return d;
    }
    throw Error(at,"Esperado um valor numerico.",ErrorCode::TypeMismatch);
}
static double exactFloat(const Value& value,Location at){
    if(auto p=std::get_if<double>(&value)){
        float f=static_cast<float>(*p);
        if(!std::isfinite(f))throw Error(at,"Overflow de Float.",ErrorCode::Overflow);
        return double(f);
    }
    if(auto p=std::get_if<int64_t>(&value)){
        float f=static_cast<float>(*p);
        if(f<-9223372036854775808.0f||f>=9223372036854775808.0f||static_cast<int64_t>(f)!=*p)
            throw Error(at,"Overflow: inteiro nao representavel com exatidao em Float.",ErrorCode::Overflow);
        return double(f);
    }
    if(auto p=std::get_if<uint64_t>(&value)){
        float f=static_cast<float>(*p);
        if(f>=18446744073709551616.0f||static_cast<uint64_t>(f)!=*p)
            throw Error(at,"Overflow: inteiro nao representavel com exatidao em Float.",ErrorCode::Overflow);
        return double(f);
    }
    throw Error(at,"Esperado um valor numerico.",ErrorCode::TypeMismatch);
}
Value convert(Value value,const std::string& type,Location at){
    if(auto collection=std::get_if<CollectionInstance>(&value)){
        auto expected=collectionType(type);
        if(!expected||(*collection&&((*collection)->type.list!=expected.list||(*collection)->type.key!=expected.key||(*collection)->type.item()!=expected.item())))
            throw Error(at,"Tipo de colecao incompativel.",ErrorCode::TypeMismatch);
        return value;
    }
    if(auto object=std::get_if<ClassInstance>(&value)){
        if(*object&&((*object)->type!=type||(*object)->terminating))throw Error(at,"Referencia de objeto incompativel ou em Terminate: "+type,ErrorCode::TypeMismatch);
        if(!*object&&(objectType(type)||collectionType(type)))return initial(type);
        if(!*object&&supportedType(type))throw Error(at,"Nothing requer um tipo de objeto.",ErrorCode::TypeMismatch);
        return value;
    }
    if(auto record=std::get_if<RecordValue>(&value)){
        if(record->type!=type)throw Error(at,"Type incompativel: "+record->type+" / "+type,ErrorCode::TypeMismatch);
        return value;
    }
    if(type=="hid"){if(!std::holds_alternative<HidInstance>(value))throw Error(at,"Esperada instancia HID.",ErrorCode::TypeMismatch);return value;}
    if(type=="serial"){if(!std::holds_alternative<SerialInstance>(value))throw Error(at,"Esperada instancia Serial.",ErrorCode::TypeMismatch);return value;}
    if(type=="timer"){if(!std::holds_alternative<TimerInstance>(value))throw Error(at,"Esperada instancia Timer.",ErrorCode::TypeMismatch);return value;}
    if(type=="thread"){if(!std::holds_alternative<ThreadInstance>(value))throw Error(at,"Esperada instancia Thread.",ErrorCode::TypeMismatch);return value;}
    if(type=="udp"){if(!std::holds_alternative<UdpInstance>(value))throw Error(at,"Esperada instancia UDP.",ErrorCode::TypeMismatch);return value;}
    if(type=="process"){if(!std::holds_alternative<ProcessInstance>(value))throw Error(at,"Esperada instancia Process.",ErrorCode::TypeMismatch);return value;}
    if(type=="gui"){if(!std::holds_alternative<GuiInstance>(value))throw Error(at,"Esperada instancia Gui.",ErrorCode::TypeMismatch);return value;}
    if(auto expectedKind=guiControlKindFromType(type)){
        auto ctrl=std::get_if<GuiControlInstance>(&value);
        if(!ctrl||(*ctrl&&(*ctrl)->control&&(*ctrl)->control->kind!=*expectedKind))throw Error(at,"Esperada referencia de controle "+type+".",ErrorCode::TypeMismatch);
        return value;
    }
    if(type=="json"){if(!std::holds_alternative<JsonInstance>(value))throw Error(at,"Esperada instancia Json.",ErrorCode::TypeMismatch);return value;}
    if(type=="stream"){if(!std::holds_alternative<StreamInstance>(value))throw Error(at,"Esperada instancia Stream.",ErrorCode::TypeMismatch);return value;}
    if(type=="split"){if(!std::holds_alternative<SplitInstance>(value))throw Error(at,"Esperada instancia Split.",ErrorCode::TypeMismatch);return value;}
    if(type=="string"){if(!std::holds_alternative<pie::StringValue>(value))throw Error(at,"Esperado String.",ErrorCode::TypeMismatch);return value;}
    if(!supportedType(type))throw Error(at,"Esperado Type "+type+".",ErrorCode::TypeMismatch);
    if(type=="date"){auto date=std::get_if<DateValue>(&value);if(!date)throw Error(at,"Esperado Date; use DateTime ou cast numerico explicito.",ErrorCode::TypeMismatch);return dateFromSerial(date->serial,at);}
    if(type=="currency"){if(auto p=std::get_if<CurrencyValue>(&value))return *p;if(auto p=std::get_if<int64_t>(&value))return currencyInteger(*p,at);throw Error(at,"Esperado Currency ou inteiro; converta Float/Double/String explicitamente.",ErrorCode::TypeMismatch);}
    if(type=="boolean")return strictBool(value,at);
    if(type=="double")return exactDouble(value,at);
    if(type=="float")return exactFloat(value,at);
    const int width=integerWidth(type);
    auto overflow=[&]{throw Error(at,"Overflow: conversao fora dos limites de "+type+".",ErrorCode::Overflow);};
    if(std::holds_alternative<double>(value))throw Error(at,"Conversao de Float/Double para inteiro requer cast explicito.",ErrorCode::TypeMismatch);
    if(unsignedInteger(type)){
        uint64_t n=0;
        if(auto p=std::get_if<uint64_t>(&value))n=*p;
        else if(auto p=std::get_if<int64_t>(&value)){
            if(*p<0)overflow();
            n=uint64_t(*p);
        }else{
            throw Error(at,"Esperado um valor numerico inteiro.",ErrorCode::TypeMismatch);
        }
        if(width==64)return n;
        if(n>=(uint64_t(1)<<width))overflow();
        return int64_t(n);
    }
    int64_t n;
    if(auto p=std::get_if<int64_t>(&value))n=*p;
    else if(auto p=std::get_if<uint64_t>(&value)){if(*p>uint64_t(INT64_MAX))overflow();n=int64_t(*p);}
    else throw Error(at,"Esperado um valor numerico inteiro.",ErrorCode::TypeMismatch);
    if(width<64){auto range=int64_t(1)<<(width-1);if(n<-range||n>=range)overflow();}
    return n;
}
Value explicitCast(Value value,const std::string& type,Location at,StringCode code,const std::function<void()>& pulse){
    if(type=="string"){
        if(std::holds_alternative<pie::StringValue>(value))return value;
        if(auto date=std::get_if<DateValue>(&value))return encodeString(dateDisplay(*date),code,at);
        if(auto money=std::get_if<CurrencyValue>(&value))return encodeString(currencyText(*money),code,at);
        if(auto boolean=std::get_if<bool>(&value))return encodeString(*boolean?"True":"False",code,at);
        if(auto integer=std::get_if<int64_t>(&value))return encodeString(std::to_string(*integer),code,at);
        if(auto integer=std::get_if<uint64_t>(&value))return encodeString(std::to_string(*integer),code,at);
        double real=number(value,at);if(!std::isfinite(real))throw Error(at,"Overflow de Double.",ErrorCode::Overflow);
        std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<real;return encodeString(out.str(),code,at);
    }
    if(type=="boolean")return truth(value,at);
    if(integerType(type)||type=="float"||type=="double")if(auto boolean=std::get_if<bool>(&value))
        value=int64_t(*boolean?1:0);
    if(type=="currency"){
        if(auto text=std::get_if<StringValue>(&value))return castNumericText(*text,type,at,pulse);
        if(auto p=std::get_if<double>(&value))return currencyReal(*p,at);
        if(auto p=std::get_if<uint64_t>(&value)){
            if(*p>uint64_t(INT64_MAX/CurrencyScale))throw Error(at,"Overflow de Currency (quatro casas decimais fixas).",ErrorCode::Overflow);
            return CurrencyValue{int64_t(*p)*CurrencyScale};
        }
        return convert(std::move(value),type,at);
    }
    if(auto money=std::get_if<CurrencyValue>(&value)){if(integerType(type))return convert(money->scaled/CurrencyScale,type,at);if(type=="double"||type=="float")return convert(double(money->scaled)/CurrencyScale,type,at);}
    if(type=="date"){if(auto date=std::get_if<DateValue>(&value))return dateFromSerial(date->serial,at);return dateFromSerial(number(value,at),at);}
    if(integerType(type)||type=="float"||type=="double")if(auto date=std::get_if<DateValue>(&value))value=date->serial;
    if(integerType(type)||type=="float"||type=="double")if(auto text=std::get_if<StringValue>(&value))return castNumericText(*text,type,at,pulse);
    if(integerType(type))if(auto real=std::get_if<double>(&value)){
        double d=std::trunc(*real);
        if(unsignedInteger(type)){
            if(!std::isfinite(d)||d<0||d>=18446744073709551616.0)throw Error(at,"Overflow: conversao fora dos limites de "+type+".",ErrorCode::Overflow);
            value=uint64_t(d);
        }else{
            if(!std::isfinite(d)||d<-9223372036854775808.0||d>=9223372036854775808.0)throw Error(at,"Overflow: conversao fora dos limites de "+type+".",ErrorCode::Overflow);
            value=int64_t(d);
        }
    }
    return convert(std::move(value),type,at);
}
static int64_t checked(int64_t a,int64_t b,const std::string& op,Location at){
    int64_t result=0;bool overflow=false;
#if defined(__GNUC__) || defined(__clang__)
    if(op=="+")overflow=__builtin_add_overflow(a,b,&result);
    else if(op=="-")overflow=__builtin_sub_overflow(a,b,&result);
    else overflow=__builtin_mul_overflow(a,b,&result);
#else
    long double n=op=="+"?(long double)a+b:op=="-"?(long double)a-b:(long double)a*b;
    overflow=n<-9223372036854775808.0L||n>=9223372036854775808.0L;
    if(!overflow)result=int64_t(n);
#endif
    if(overflow)throw Error(at,"Overflow de inteiro de 64 bits.",ErrorCode::Overflow);
    return result;
}
static bool integerValue(const Value& value){return std::holds_alternative<int64_t>(value)||std::holds_alternative<uint64_t>(value);}
static uint64_t bitsOf(const Value& value){if(auto bits=std::get_if<uint64_t>(&value))return *bits;return uint64_t(std::get<int64_t>(value));}
static uint64_t widthMask(int width){return width==64?UINT64_MAX:(uint64_t(1)<<width)-1;}
static Value wordValue(uint64_t bits,int width,bool unsign){
    const auto mask=widthMask(width);bits&=mask;
    if(unsign)return width==64?Value(bits):Value(int64_t(bits));
    return (bits&(uint64_t(1)<<(width-1)))?int64_t(-1)-int64_t(mask^bits):int64_t(bits);
}
static Value wrapBinary(const std::string& op,const Value& a,const Value& b,const std::string& type,Location at){
    const auto width=integerWidth(type);const auto unsign=unsignedInteger(type);
    if(!integerValue(a)||!integerValue(b))throw Error(at,"Wrap requer operandos inteiros.",ErrorCode::TypeMismatch);
    const auto x=convert(a,type,at),y=convert(b,type,at);const auto left=bitsOf(x),right=bitsOf(y);
    uint64_t bits=0;
    if(op=="+")bits=left+right;
    else if(op=="-")bits=left-right;
    else if(op=="*")bits=left*right;
    else if(op=="and")bits=left&right;
    else if(op=="or")bits=left|right;
    else if(op=="xor")bits=left^right;
    else if(op=="/"||op=="mod"){
        if(!right)throw Error(at,"Divisao por zero.",ErrorCode::DivisionByZero);
        if(unsign)bits=op=="/"?left/right:left%right;
        else{
            auto sx=std::get<int64_t>(x),sy=std::get<int64_t>(y);
            bits=sx==INT64_MIN&&sy==-1?(op=="/"?uint64_t(sx):0):uint64_t(op=="/"?sx/sy:sx%sy);
        }
    }else throw Error(at,"Operador Wrap desconhecido.",ErrorCode::Internal);
    return wordValue(bits,width,unsign);
}
Value unary(const std::string& op,const Value& value,Location at,int integerWidth,bool unsignedValue,const std::string& wrapType){
    if(auto money=std::get_if<CurrencyValue>(&value))return currencyUnary(op,*money,at);
    if(op=="not"){
        if(auto boolean=std::get_if<bool>(&value))return !*boolean;
        if(integerValue(value))return wordValue(~bitsOf(value),integerWidth,unsignedValue||std::holds_alternative<uint64_t>(value));
        throw Error(at,"Not requer Boolean ou inteiro.",ErrorCode::TypeMismatch);
    }
    if(!wrapType.empty())return wordValue(op=="-"?uint64_t(0)-bitsOf(value):bitsOf(value),integerWidth,unsignedValue);
    if(auto n=std::get_if<uint64_t>(&value)){
        if(op!="-"||!*n)return value;
        throw Error(at,"Negacao fora dos limites de ULong.",ErrorCode::Overflow);
    }
    if(std::holds_alternative<int64_t>(value))return op=="-"?Value(checked(0,std::get<int64_t>(value),"-",at)):value;
    double n=number(value,at);return op=="-"?-n:n;
}
static Value shift(const std::string& op,const Value& a,const Value& b,Location at,int width,bool unsignedValue){
    if(!integerValue(a)||!integerValue(b))throw Error(at,"<< e >> requerem operandos inteiros.",ErrorCode::TypeMismatch);
    if(width!=8&&width!=16&&width!=32&&width!=64)throw Error(at,"Largura inteira invalida para deslocamento.",ErrorCode::Internal);
    if(bitsOf(b)>=uint64_t(width))throw Error(at,"Quantidade de deslocamento deve estar entre 0 e "+std::to_string(width-1)+" para "+std::to_string(width)+" bits.");
    unsigned count=unsigned(bitsOf(b));
    unsignedValue=unsignedValue||std::holds_alternative<uint64_t>(a);
    uint64_t mask=widthMask(width);
    uint64_t sign=uint64_t(1)<<(width-1);
    uint64_t bits=bitsOf(a)&mask;
    if(op=="<<")bits=(bits<<count)&mask;
    else{
        bool negative=!unsignedValue&&(bits&sign)!=0;
        bits>>=count;
        if(negative&&count)bits|=mask^(mask>>count);
    }
    return wordValue(bits,width,unsignedValue);
}
Value rotateBits(bool left,const Value& value,const Value& count,int width,bool unsignedValue,Location at){
    if(!integerValue(value)||!integerValue(count))throw Error(at,"RotL/RotR requerem dois inteiros.",ErrorCode::TypeMismatch);
    if(auto n=std::get_if<int64_t>(&count);n&&*n<0)throw Error(at,"Quantidade de rotacao deve ser nao negativa.");
    if(width!=8&&width!=16&&width!=32&&width!=64)throw Error(at,"Largura inteira invalida para rotacao.",ErrorCode::Internal);
    const auto n=unsigned(bitsOf(count)%width);
    const auto mask=widthMask(width);
    uint64_t bits=bitsOf(value)&mask;
    if(n)bits=(left?((bits<<n)|(bits>>(width-n))):((bits>>n)|(bits<<(width-n))))&mask;
    return wordValue(bits,width,unsignedValue||std::holds_alternative<uint64_t>(value));
}
Value packRgb(const Value& r,const Value& g,const Value& b,const std::optional<Value>& a,Location at){
    const auto rv=uint32_t(std::get<int64_t>(convert(r,"byte",at)));
    const auto gv=uint32_t(std::get<int64_t>(convert(g,"byte",at)));
    const auto bv=uint32_t(std::get<int64_t>(convert(b,"byte",at)));
    const auto av=a?uint32_t(std::get<int64_t>(convert(*a,"byte",at))):255u;
    return int64_t((av<<24)|(rv<<16)|(gv<<8)|bv);
}
static int integerRealOrder(int64_t integer,double real,Location at){
    if(!std::isfinite(real))throw Error(at,"Resultado numerico fora dos limites.",ErrorCode::Overflow);
    if(real>=9223372036854775808.0)return -1;
    if(real<-9223372036854775808.0)return 1;
    int64_t truncated=int64_t(real);
    if(integer<truncated)return -1;
    if(integer>truncated)return 1;
    return double(truncated)<real?-1:double(truncated)>real?1:0;
}
static int unsignedOrder(uint64_t value,const Value& other,Location at){
    if(auto p=std::get_if<uint64_t>(&other))return value<*p?-1:value>*p?1:0;
    if(auto p=std::get_if<int64_t>(&other))return *p<0?1:value<uint64_t(*p)?-1:value>uint64_t(*p)?1:0;
    const auto n=number(other,at);
    if(!std::isfinite(n))throw Error(at,"Resultado numerico fora dos limites.",ErrorCode::Overflow);
    if(n<0)return 1;
    if(n>=18446744073709551616.0)return -1;
    const auto truncated=uint64_t(n);
    return value<truncated?-1:value>truncated?1:double(truncated)<n?-1:0;
}
Value binary(const std::string& op,const Value& a,const Value& b,Location at,int integerWidth,bool unsignedShift,const std::string& wrapType){
    if(!wrapType.empty())return wrapBinary(op,a,b,wrapType,at);
    if(std::holds_alternative<SplitInstance>(a)||std::holds_alternative<SplitInstance>(b)){auto left=std::get_if<SplitInstance>(&a),right=std::get_if<SplitInstance>(&b);if(!left||!right||(op!="="&&op!="=="&&op!="<>"))throw Error(at,"Objetos Split permitem igualdade por identidade.",ErrorCode::TypeMismatch);return op=="<>"?*left!=*right:*left==*right;}
    if(std::holds_alternative<CurrencyValue>(a)||std::holds_alternative<CurrencyValue>(b))return currencyBinary(op,a,b,at);
    if(std::holds_alternative<DateValue>(a)||std::holds_alternative<DateValue>(b)){
        auto left=std::get_if<DateValue>(&a),right=std::get_if<DateValue>(&b);
        if(op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">="){
            if(!left||!right)throw Error(at,"Comparacao Date requer duas datas.",ErrorCode::TypeMismatch);
            auto x=dateLinear(*left,at),y=dateLinear(*right,at);return op=="="||op=="=="?x==y:op=="<>"?x!=y:op=="<"?x<y:op==">"?x>y:op=="<="?x<=y:x>=y;
        }
        if(op=="+")return dateFromLinear((left?dateLinear(*left,at):number(a,at))+(right?dateLinear(*right,at):number(b,at)),at);
        if(op=="-"&&left){auto x=dateLinear(*left,at);if(right)return x-dateLinear(*right,at);return dateFromLinear(x-number(b,at),at);}
        throw Error(at,"Operador Date requer soma/subtracao de dias ou comparacao.",ErrorCode::TypeMismatch);
    }
    if(op=="<<"||op==">>")return shift(op,a,b,at,integerWidth,unsignedShift);
    if(op=="&"){
        if(!std::holds_alternative<pie::StringValue>(a)||!std::holds_alternative<pie::StringValue>(b))throw Error(at,"& requer String com String; use cast explicito para concatenar outros tipos.",ErrorCode::TypeMismatch);
        if(std::get<pie::StringValue>(a).size()+std::get<pie::StringValue>(b).size()>1024*1024)throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);
        return std::get<pie::StringValue>(a)+std::get<pie::StringValue>(b);
    }
    if(op=="and"||op=="or"||op=="xor"){
        if(auto left=std::get_if<bool>(&a)){
            auto right=std::get_if<bool>(&b);if(!right)throw Error(at,"Nao misture Boolean e inteiro em And/Or/Xor.",ErrorCode::TypeMismatch);
            return op=="and"?*left&&*right:op=="or"?*left||*right:*left!=*right;
        }
        if(!integerValue(a)||!integerValue(b))throw Error(at,"And/Or/Xor requerem dois inteiros ou dois Boolean.",ErrorCode::TypeMismatch);
        uint64_t x=bitsOf(a),y=bitsOf(b),bits=op=="and"?x&y:op=="or"?x|y:x^y;
        return wordValue(bits,integerWidth,unsignedShift||std::holds_alternative<uint64_t>(a)||std::holds_alternative<uint64_t>(b));
    }
    if(op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">="){
        if(auto real=std::get_if<double>(&a);real&&!std::isfinite(*real))throw Error(at,"Resultado numerico fora dos limites.",ErrorCode::Overflow);
        if(auto real=std::get_if<double>(&b);real&&!std::isfinite(*real))throw Error(at,"Resultado numerico fora dos limites.",ErrorCode::Overflow);
        int order=0;
        if(a.index()==b.index())order=a<b?-1:a>b?1:0;
        else if(auto value=std::get_if<uint64_t>(&a))order=unsignedOrder(*value,b,at);
        else if(auto value=std::get_if<uint64_t>(&b))order=-unsignedOrder(*value,a,at);
        else if(auto integer=std::get_if<int64_t>(&a))order=integerRealOrder(*integer,number(b,at),at);
        else if(auto integer=std::get_if<int64_t>(&b))order=-integerRealOrder(*integer,number(a,at),at);
        else throw Error(at,"Comparacao requer tipos compativeis.",ErrorCode::TypeMismatch);
        if(op=="="||op=="==")return order==0;
        if(op=="<>")return order!=0;
        if(op=="<")return order<0;
        if(op==">")return order>0;
        if(op=="<=")return order<=0;
        return order>=0;
    }
    if(integerValue(a)&&integerValue(b)&&(std::holds_alternative<uint64_t>(a)||std::holds_alternative<uint64_t>(b))){
        const auto x=std::get<uint64_t>(convert(a,"ulong",at)),y=std::get<uint64_t>(convert(b,"ulong",at));
        auto overflow=[&]{throw Error(at,"Overflow de ULong.",ErrorCode::Overflow);};
        if(op=="+"){if(x>UINT64_MAX-y)overflow();return x+y;}
        if(op=="-"){if(x<y)overflow();return x-y;}
        if(op=="*"){if(y&&x>UINT64_MAX/y)overflow();return x*y;}
        if(op=="/"||op=="mod"){
            if(!y)throw Error(at,"Divisao por zero.",ErrorCode::DivisionByZero);
            return op=="/"?x/y:x%y;
        }
        throw Error(at,"Operador numerico desconhecido.",ErrorCode::Internal);
    }
    if(std::holds_alternative<int64_t>(a)&&std::holds_alternative<int64_t>(b)){
        auto x=std::get<int64_t>(a),y=std::get<int64_t>(b);
        if(op=="/"||op=="mod"){
            if(!y)throw Error(at,"Divisao por zero.",ErrorCode::DivisionByZero);
            if(x==INT64_MIN&&y==-1){if(op=="mod")return int64_t(0);throw Error(at,"Overflow de inteiro de 64 bits.",ErrorCode::Overflow);}
            return op=="/"?x/y:x%y;
        }
        if(op=="+"||op=="-"||op=="*")return checked(x,y,op,at);
        throw Error(at,"Operador numerico desconhecido.",ErrorCode::Internal);
    }
    if(op=="mod")throw Error(at,"Mod requer operandos inteiros.",ErrorCode::TypeMismatch);
    double x=number(a,at),y=number(b,at),result=0;
    if(op=="+")result=x+y;else if(op=="-")result=x-y;else if(op=="*")result=x*y;
    else if(op=="/"){if(y==0)throw Error(at,"Divisao por zero.",ErrorCode::DivisionByZero);result=x/y;}
    else throw Error(at,"Operador numerico desconhecido.",ErrorCode::Internal);
    if(!std::isfinite(result))throw Error(at,"Resultado numerico fora dos limites.",ErrorCode::Overflow);
    return result;
}
int builtinArity(const std::string& name){
    static const std::map<std::string,int> arities{{"abs",1},{"min",2},{"max",2},{"clamp",3},{"deadzone",2}};
    auto found=arities.find(name);return found==arities.end()?-1:found->second;
}
Value builtin(const std::string& name,const std::vector<Value>& values,Location at){
    int arity=builtinArity(name);
    if(arity<0)throw Error(at,"Funcao desconhecida: "+name);
    if(values.size()!=size_t(arity))throw Error(at,"Quantidade de argumentos invalida: "+name);
    std::vector<double> args;for(const auto& value:values)args.push_back(number(value,at));
    if(name=="abs")return std::abs(args[0]);
    if(name=="min")return std::min(args[0],args[1]);
    if(name=="max")return std::max(args[0],args[1]);
    if(name=="deadzone"){if(args[1]<0)throw Error(at,"DeadZone requer zona nao negativa.");return std::abs(args[0])<args[1]?0.0:args[0];}
    if(args[1]>args[2])throw Error(at,"Clamp: minimo maior que maximo.");
    return std::clamp(args[0],args[1],args[2]);
}
Value constant(const Expression& e,const std::function<Value(const std::string&,Location)>& resolve,StringCode code){
    if(!e)throw Error({},"Optional requer valor padrao.");
    if(e->kind==Expr::Literal)return e->value;
    if(e->kind==Expr::Name&&resolve)return resolve(e->text,e->at);
    if(e->kind==Expr::Group)return constant(e->args[0],resolve,code);
    if(e->kind==Expr::Cast)return explicitCast(constant(e->args[0],resolve,code),e->text,e->at,code);
    if(e->kind==Expr::Unary)return unary(e->text,constant(e->args[0],resolve,code),e->at,e->integerWidth,e->unsignedShift,e->wrapType);
    if(e->kind==Expr::Call&&rotationFunction(e->text)){
        auto value=constant(e->args[0],resolve,code);
        auto count=constant(e->args[1],resolve,code);
        return rotateBits(e->text=="rotl",value,count,e->integerWidth,e->unsignedShift,e->at);
    }
    if(e->kind==Expr::Call&&colorFunction(e->text)){
        auto r=constant(e->args[0],resolve,code),g=constant(e->args[1],resolve,code),b=constant(e->args[2],resolve,code);
        std::optional<Value> a;if(e->args.size()==4&&e->args[3])a=constant(e->args[3],resolve,code);
        return packRgb(r,g,b,a,e->at);
    }
    if(e->kind==Expr::Binary){
        auto a=constant(e->args[0],resolve,code);
        if(e->text=="and"&&std::holds_alternative<bool>(a)&&!std::get<bool>(a))return false;
        if(e->text=="or"&&std::holds_alternative<bool>(a)&&std::get<bool>(a))return true;
        return binary(e->text,a,constant(e->args[1],resolve,code),e->at,e->integerWidth,e->unsignedShift,e->wrapType);
    }
    throw Error(e->at,"O valor padrao de Optional deve ser uma expressao constante.");
}
}
}
