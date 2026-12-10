#include "TypeInfo.h"
#include "ValueOps.h"
#include <algorithm>
namespace pie::detail {
std::string valueType(const Value& value){
    if(std::holds_alternative<bool>(value))return "boolean";
    if(std::holds_alternative<int64_t>(value))return "long";
    if(std::holds_alternative<uint64_t>(value))return "ulong";
    if(std::holds_alternative<double>(value))return "double";
    if(std::holds_alternative<StringValue>(value))return "string";
    if(std::holds_alternative<DateValue>(value))return "date";
    if(std::holds_alternative<CurrencyValue>(value))return "currency";
    if(std::holds_alternative<SplitInstance>(value))return "split";
    if(std::holds_alternative<StreamInstance>(value))return "stream";
    if(std::holds_alternative<JsonInstance>(value))return "json";
    if(std::holds_alternative<TimerInstance>(value))return "timer";
    if(std::holds_alternative<ThreadInstance>(value))return "thread";
    if(std::holds_alternative<UdpInstance>(value))return "udp";
    if(std::holds_alternative<ProcessInstance>(value))return "process";
    if(std::holds_alternative<SerialInstance>(value))return "serial";
    if(std::holds_alternative<HidInstance>(value))return "hid";
    if(auto object=std::get_if<ClassInstance>(&value))return *object?(*object)->type:"nothing";
    if(std::holds_alternative<CollectionInstance>(value))return "collection";
    return std::get<RecordValue>(value).type;
}
std::string typeName(const std::string& type){
    if(type=="timer")return "Timer";
    if(type=="thread")return "Thread";
    if(type=="udp")return "UDP";
    if(wrappingInteger(type))return "Wrap "+typeName(baseIntegerType(type));
    static const std::map<std::string,std::string> names{{"currency","Currency"},{"byte","Byte"},{"sbyte","SByte"},{"short","Short"},{"ushort","UShort"},{"integer","Integer"},{"uinteger","UInteger"},{"long","Long"},{"ulong","ULong"},{"float","Float"},{"double","Double"},{"boolean","Boolean"},{"string","String"},{"date","Date"},{"split","Split"},{"stream","Stream"},{"json","Json"},{"serial","Serial"},{"hid","HID"}};
    auto found=names.find(type);return found==names.end()?type:found->second;
}
int64_t varType(const std::string& type){if(type=="thread"||type=="udp")return 9;static const std::map<std::string,int64_t> ids{{"currency",6},{"byte",17},{"sbyte",20},{"short",16},{"ushort",18},{"integer",2},{"uinteger",19},{"long",3},{"ulong",21},{"float",4},{"double",5},{"date",7},{"string",8},{"split",9},{"stream",9},{"json",9},{"serial",9},{"hid",9},{"timer",9},{"boolean",11}};auto found=ids.find(baseIntegerType(type));return found==ids.end()?36:found->second;}
bool typeConstantName(const std::string& name){static const std::map<std::string,int64_t> ids{{"vbcurrency",6},{"vbbyte",17},{"vbshort",16},{"vbinteger",2},{"vblong",3},{"vbfloat",4},{"vbdouble",5},{"vbdate",7},{"vbstring",8},{"vbobject",9},{"vbboolean",11},{"vbuserdefinedtype",36}};return ids.count(name)!=0;}
ConstantInfo typeConstant(const std::string& name,Location at){auto type=name.substr(2);ConstantInfo out;out.at=at;out.type="long";out.state=2;out.value=type=="object"?int64_t(9):type=="userdefinedtype"?int64_t(36):varType(type);return out;}
}
