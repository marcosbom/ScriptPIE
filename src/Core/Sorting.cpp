#include "Sorting.h"
#include "BinaryStorage.h"
#include <cstdint>
#include <cstring>

namespace pie::detail {
namespace {
template<class T> struct TypedSpan {
    using Value=T;T* values;
    T load(size_t i)const{return values[i];}
    void store(size_t i,T value)const{values[i]=value;}
};
// Type Pack 1 fields may be unaligned and have byte-storage object lifetime.
// Fixed-size memcpy keeps the same algorithms safe without marshaling/copying the array.
template<class T> struct PackedSpan {
    using Value=T;uint8_t* bytes;
    T load(size_t i)const{T value;std::memcpy(&value,bytes+i*sizeof(T),sizeof(T));return value;}
    void store(size_t i,T value)const{std::memcpy(bytes+i*sizeof(T),&value,sizeof(T));}
};
template<class Span> void siftDown(Span array,size_t root,size_t count){
    auto value=array.load(root);
    for(size_t child=root*2+1;child<count;child=root*2+1){
        if(child+1<count&&array.load(child)<array.load(child+1))++child;
        auto candidate=array.load(child);if(!(value<candidate))break;
        array.store(root,candidate);root=child;
    }
    array.store(root,value);
}
template<class Span> void heapSort(Span array,size_t count){
    if(count<2)return;
    for(size_t root=count/2;root>0;)siftDown(array,--root,count);
    for(size_t end=count-1;end>0;--end){auto maximum=array.load(0);array.store(0,array.load(end));array.store(end,maximum);siftDown(array,0,end);}
}
template<class Span> void shellSort(Span array,size_t count){
    // Ciura increments extended by 2.25; covers the current maximum of 16384 elements.
    constexpr size_t gaps[]={1,4,10,23,57,132,301,701,1750,3937,8858};
    for(size_t g=sizeof(gaps)/sizeof(gaps[0]);g>0;){
        size_t gap=gaps[--g];if(gap>=count)continue;
        for(size_t i=gap;i<count;++i){auto value=array.load(i);size_t j=i;while(j>=gap&&value<array.load(j-gap)){array.store(j,array.load(j-gap));j-=gap;}array.store(j,value);}
    }
}
template<class Span> void run(Span array,size_t count,SortAlgorithm algorithm){if(algorithm==SortAlgorithm::Heap)heapSort(array,count);else shellSort(array,count);}
template<class T> void dispatch(ArrayBuffer& array,size_t first,size_t count,SortAlgorithm algorithm,Location at){
    if(array.stride()!=sizeof(T))throw Error(at,"Largura nativa do array incompativel.",ErrorCode::Internal);
    auto bytes=array.data()+first*sizeof(T);
    if(array.isView())run(PackedSpan<T>{bytes},count,algorithm);
    else run(TypedSpan<T>{reinterpret_cast<T*>(bytes)},count,algorithm);
}
}
bool sortingFunction(const std::string& name){return name=="heapsort"||name=="shellsort";}
bool sortableType(const std::string& type){return type=="byte"||type=="short"||type=="integer"||type=="long"||type=="float"||type=="double";}
void sortNumeric(ArrayBuffer& array,size_t first,size_t count,SortAlgorithm algorithm,Location at){
    if(!sortableType(array.type))throw Error(at,"Ordenacao requer array numerico de Byte, Short, Integer, Long, Float ou Double.",ErrorCode::TypeMismatch);
    if(first>array.size()||count>array.size()-first)throw Error(at,"Trecho de ordenacao fora do array.",ErrorCode::Subscript);
    if(count<2)return;
    if(array.type=="byte")dispatch<uint8_t>(array,first,count,algorithm,at);
    else if(array.type=="short")dispatch<int16_t>(array,first,count,algorithm,at);
    else if(array.type=="integer")dispatch<int32_t>(array,first,count,algorithm,at);
    else if(array.type=="long")dispatch<int64_t>(array,first,count,algorithm,at);
    else if(array.type=="float")dispatch<float>(array,first,count,algorithm,at);
    else if(array.type=="double")dispatch<double>(array,first,count,algorithm,at);
    else throw Error(at,"Ordenacao requer array numerico de Byte, Short, Integer, Long, Float ou Double.",ErrorCode::TypeMismatch);
}
}
