#pragma once
#include "Script.h"
namespace pie {
constexpr int64_t CurrencyScale=10000;
std::string currencyText(CurrencyValue value);
namespace detail {
CurrencyValue currencyInteger(int64_t value,Location at={});
CurrencyValue currencyReal(double value,Location at={});
Value currencyBinary(const std::string& op,const Value& left,const Value& right,Location at);
Value currencyUnary(const std::string& op,CurrencyValue value,Location at);
}
}
