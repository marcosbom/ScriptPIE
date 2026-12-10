#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
struct JsonSignature {std::string_view name,result,args;size_t required;};
const JsonSignature* jsonSignature(std::string_view member);
bool jsonMember(const std::string& name,const Program&,const Routine*,std::string& owner,std::string& member);

class JsonState {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    JsonState();
    ~JsonState();
    JsonState(const JsonState&)=delete;
    JsonState& operator=(const JsonState&)=delete;
    Value call(std::string_view member,const std::vector<Value>& args,StringCode code,Location at,const std::function<void()>& pulse);
};
}
