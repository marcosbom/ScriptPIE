#pragma once
#include "Script.h"

namespace pie::detail {
constexpr double Pi=3.141592653589793238462643383279502884;
struct MathSignature {int minimum,maximum;};
const MathSignature* mathSignature(const std::string& name);
bool mathOptional(const std::string& name,size_t index);
bool mathBooleanArgument(const std::string& name,size_t index);
bool mathConstantName(const std::string& name);
ConstantInfo mathConstant(const std::string& name,Location at);
Value mathFunction(const std::string& name,const std::vector<std::optional<Value>>& arguments,Location at);
}
