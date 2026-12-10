#pragma once
#include "Script.h"
namespace pie {
struct DateParts {int year=1899,month=12,day=30,hour=0,minute=0,second=0,millisecond=0;};
DateValue dateFromSerial(double serial,Location at={});
double dateLinear(DateValue date,Location at={});
DateValue dateFromLinear(double days,Location at={});
DateValue makeDate(int64_t year,int64_t month,int64_t day,int64_t hour=0,int64_t minute=0,int64_t second=0,int64_t millisecond=0,Location at={});
DateParts dateParts(DateValue date,Location at={});
std::string dateDisplay(DateValue date);
namespace detail {
struct DateSignature {int minimum,maximum;const char* result;};
const DateSignature* dateSignature(const std::string& name);
const char* dateArgument(const std::string& name,size_t index);
bool dateConstantName(const std::string& name);
ConstantInfo dateConstant(const std::string& name,Location at);
Value dateFunction(const std::string& name,const std::vector<std::optional<Value>>& arguments,Location at,const std::function<void()>& pulse={},const DateServices& services={});
}
}
