#pragma once
#include "Script.h"
namespace pie::detail {
struct BasicStringSignature {int minimum,maximum;const char* result;};
const BasicStringSignature* basicStringSignature(const std::string& name);
const char* basicStringArgument(const std::string& name,size_t index,size_t count);
bool basicStringOptional(const std::string& name,size_t index,size_t count);
bool basicConstantName(const std::string& name);
ConstantInfo basicConstant(const std::string& name,StringCode code,Location at);
Value basicString(const std::string& name,const std::vector<std::optional<Value>>& arguments,StringCode code,Location at,const std::function<void()>& pulse,const TextServices& services={});
}
