#pragma once
#include "Script.h"
namespace pie::detail {
using NumericPulse=std::function<void()>;
Value castNumericText(const StringValue& text,const std::string& type,Location at={},const NumericPulse& pulse={});
double valText(const StringValue& text,Location at={},const NumericPulse& pulse={});
}
