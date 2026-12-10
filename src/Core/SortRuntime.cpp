#include "Script.h"
#include "BinaryStorage.h"
#include "Sorting.h"

namespace pie {
Value Runtime::sortCall(const std::string& name,const std::vector<Expression>& arguments,Location at){
    if(arguments.empty()||arguments.size()>3||!arguments[0])throw Error(at,"Ordenacao requer array e limites opcionais inicio/final.");
    auto storage=array(arguments[0],arguments[0]->at);
    if(!detail::sortableType(storage->type))throw Error(at,"Ordenacao requer array numerico de Byte, Short, Integer, Long, Float ou Double.",ErrorCode::TypeMismatch);
    std::optional<Value> firstValue,lastValue;
    if(arguments.size()>1&&arguments[1])firstValue=evaluate(arguments[1]);
    if(arguments.size()>2&&arguments[2])lastValue=evaluate(arguments[2]);
    auto bound=[&](const std::optional<Value>& value,int64_t fallback,size_t argument){
        if(!value)return fallback;
        auto integer=std::get_if<int64_t>(&*value);
        if(!integer)throw Error(arguments[argument]->at,"Limite de ordenacao deve ser inteiro.",ErrorCode::TypeMismatch);
        return *integer;
    };
    int64_t first=bound(firstValue,storage->lower,1),last=bound(lastValue,storage->upper,2);
    if(first<storage->lower||first>storage->upper||last<storage->lower||last>storage->upper)throw Error(at,"Inicio/final de ordenacao fora de LBound/UBound.",ErrorCode::Subscript);
    if(first>last)throw Error(at,"Inicio da ordenacao deve ser menor ou igual ao final.");
    size_t offset=size_t(uint64_t(first)-uint64_t(storage->lower)),count=size_t(uint64_t(last)-uint64_t(first))+1;
    tick(at,true);
    auto begin=std::chrono::steady_clock::now();
    try{
        detail::sortNumeric(*storage,offset,count,name=="heapsort"?detail::SortAlgorithm::Heap:detail::SortAlgorithm::Shell,at);
        deadline_+=std::chrono::steady_clock::now()-begin;
    }catch(...){deadline_+=std::chrono::steady_clock::now()-begin;throw;}
    // Like Declare: no polling/accounting inside the native operation; the VM resumes here.
    tick(at,true);return int64_t(0);
}
}
