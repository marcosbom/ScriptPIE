#include "Split.h"
#include "Symbols.h"
namespace pie {
SplitInstance Runtime::splitState(const std::string& owner,Location at){
    if(owner=="split"){if(!split_)split_=std::make_shared<SplitState>(program_.stringCode);return split_;}
    auto value=reference(owner,at);if(!value.exists())throw Error(at,"Instancia Split ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
    auto data=value.get();auto instance=std::get_if<SplitInstance>(&data);if(!instance||!*instance)throw Error(at,"Instancia Split ainda nao inicializada: "+owner,ErrorCode::Uninitialized);return *instance;
}
Value Runtime::splitCall(const std::string& owner,const std::string& member,const std::vector<Expression>& arguments,Location at){
    auto state=splitState(owner,at);auto pulse=[&]{tick(at,true);};
    if(member=="next")return state->next(program_.textServices,at,pulse);
    if(member=="reset"){state->reset();return int64_t(0);}
    auto value=evaluate(arguments.at(0));auto index=std::get_if<int64_t>(&value);if(!index)throw Error(at,"Split.Token requer indice inteiro.",ErrorCode::TypeMismatch);return state->token(*index,program_.textServices,at,pulse);
}
}
