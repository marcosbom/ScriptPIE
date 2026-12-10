#pragma once
#include "Script.h"
namespace pie::detail {
std::string valueType(const Value& value);
std::string typeName(const std::string& type);
int64_t varType(const std::string& type);
bool typeConstantName(const std::string& name);
ConstantInfo typeConstant(const std::string& name,Location at);
}
