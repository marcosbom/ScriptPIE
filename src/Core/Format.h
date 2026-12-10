#pragma once
#include "Script.h"
namespace pie::detail {
StringValue formatValue(const Value& value,const std::string& type,const StringValue& mask,StringCode code,Location at={},const std::function<void()>& pulse={});
}
