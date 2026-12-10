#pragma once
#include "Script.h"

namespace pie::detail {
bool supportedType(const std::string& type);
bool objectType(const std::string& type);
std::optional<const void*> referenceIdentity(const Value&);
std::string canonicalType(const std::string& type);
bool wrappingInteger(const std::string& type);
std::string baseIntegerType(const std::string& type);
bool unsignedInteger(const std::string& type);
int integerWidth(const std::string& type);
bool integerType(const std::string& type);
Value initial(const std::string& type);
bool strictBool(const Value& value,Location at={});
Value convert(Value value,const std::string& type,Location at);
Value explicitCast(Value value,const std::string& type,Location at,StringCode code=StringCode::Unicode,const std::function<void()>& pulse={});
Value unary(const std::string& operation,const Value& value,Location at,int integerWidth=64,bool unsignedValue=false,const std::string& wrapType={});
inline bool rotationFunction(const std::string& name){return name=="rotl"||name=="rotr";}
inline bool colorFunction(const std::string& name){return name=="rgb";}
Value rotateBits(bool left,const Value& value,const Value& count,int width,bool unsignedValue,Location at);
Value packRgb(const Value& r,const Value& g,const Value& b,const std::optional<Value>& a,Location at);
Value binary(const std::string& operation,const Value& left,const Value& right,Location at,int integerWidth=64,bool unsignedShift=false,const std::string& wrapType={});
int builtinArity(const std::string& name);
Value builtin(const std::string& name,const std::vector<Value>& arguments,Location at);
Value constant(const Expression& expression,const std::function<Value(const std::string&,Location)>& resolve={},StringCode code=StringCode::Unicode);
}
