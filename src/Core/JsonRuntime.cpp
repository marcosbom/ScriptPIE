#include "Json.h"

namespace pie {
JsonInstance Runtime::jsonState(const std::string& owner,Location at){
    if(owner=="json"){
        if(!json_)json_=std::make_shared<JsonState>();
        return json_;
    }
    auto slot=read(owner,at);
    if(auto state=std::get_if<JsonInstance>(&slot);state&&*state)return *state;
    throw Error(at,"Instancia Json ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
Value Runtime::jsonCall(const std::string& owner,const std::string& member,const std::vector<Expression>& arguments,Location at){
    auto state=jsonState(owner,at);
    std::vector<Value> args;args.reserve(arguments.size());
    for(const auto& arg:arguments)args.push_back(evaluate(arg));
    return state->call(member,args,program_.stringCode,at,[&]{tick(at,true);});
}
}
