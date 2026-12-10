#include "Core/Script.h"
#include "Core/BinaryStorage.h"
#include "Core/Sorting.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <type_traits>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="run"){info.type=PropertyInfo::Boolean;return true;}if(name=="bound"){info.type=PropertyInfo::Number;return true;}return false;}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
void error(const std::function<void()>& action,int code){bool caught=false;try{action();}catch(const Error& e){caught=true;if(int(e.code)!=code)std::cerr<<e.what()<<" ("<<int(e.code)<<")\n";require(int(e.code)==code,"sort error number");}require(caught,"sort error expected");}
std::vector<int64_t> values(const Runtime& runtime,const std::string& name="a"){auto array=runtime.arraySnapshots().at(name);std::vector<int64_t> result;for(const auto& value:array.elements)result.push_back(std::get<int64_t>(value));return result;}
const std::string initialize="Dim a(-3 To 4) As Long\na(-3)=9\na(-2)=8\na(-1)=7\na(0)=6\na(1)=5\na(2)=4\na(3)=3\na(4)=2\n";
template<class T> void typed(const std::string& type,detail::SortAlgorithm algorithm){
    Program metadata;std::mt19937_64 random(0x534f5254);
    for(size_t count:{size_t(0),size_t(1),size_t(2),size_t(3),size_t(8),size_t(31),size_t(257),size_t(16384)}){
        ArrayBuffer buffer(type,0,count?int64_t(count-1):-1,metadata);std::vector<T> original(count);
        for(size_t i=0;i<count;++i){if constexpr(std::is_floating_point_v<T>)original[i]=T(int64_t(random()%20001)-10000)/T(4);else if constexpr(std::is_unsigned_v<T>)original[i]=T(random()%256);else original[i]=T(int64_t(random()%20001)-10000);}
        if(count>3){original[0]=std::numeric_limits<T>::lowest();original[1]=std::numeric_limits<T>::max();original[2]=T(0);original[3]=T(0);}
        if constexpr(std::is_same_v<T,int64_t>){if(count>5){original[4]=INT64_C(9007199254740993);original[5]=INT64_C(9007199254740995);}}
        auto expected=original;std::sort(expected.begin(),expected.end());void* address=buffer.data();if(count)std::memcpy(buffer.data(),original.data(),count*sizeof(T));detail::sortNumeric(buffer,0,count,algorithm,{});
        require(buffer.data()==address&&buffer.size()==count&&buffer.stride()==sizeof(T),"native sorting preserves original typed storage and shape");if(count)require(std::equal(expected.begin(),expected.end(),reinterpret_cast<T*>(buffer.data())),"all numeric widths compare exactly");
        detail::sortNumeric(buffer,0,count,algorithm,{});if(count)require(std::equal(expected.begin(),expected.end(),reinterpret_cast<T*>(buffer.data())),"already sorted input");
        if(count>2){std::memcpy(buffer.data(),original.data(),count*sizeof(T));expected=original;std::sort(expected.begin()+1,expected.end()-1);detail::sortNumeric(buffer,1,count-2,algorithm,{});require(std::equal(expected.begin(),expected.end(),reinterpret_cast<T*>(buffer.data())),"subrange leaves both outside elements unchanged");}
    }
    constexpr size_t count=17;std::vector<uint8_t> packed(2+count*sizeof(T),0xa5);std::vector<T> expected(count);
    for(size_t i=0;i<count;++i){expected[i]=T(count-i);std::memcpy(packed.data()+1+i*sizeof(T),&expected[i],sizeof(T));}ArrayBuffer view(type,-8,8,metadata,[&]{return packed.data()+1;});std::sort(expected.begin(),expected.end());detail::sortNumeric(view,0,count,algorithm,{});
    for(size_t i=0;i<count;++i){T actual;std::memcpy(&actual,packed.data()+1+i*sizeof(T),sizeof(T));require(actual==expected[i],"packed/unaligned fields sort in original bytes");}require(packed.front()==0xa5&&packed.back()==0xa5,"packed sentinels preserved");
}
}
int main(){try{
    for(auto algorithm:{detail::SortAlgorithm::Heap,detail::SortAlgorithm::Shell}){typed<uint8_t>("byte",algorithm);typed<int16_t>("short",algorithm);typed<int32_t>("integer",algorithm);typed<int64_t>("long",algorithm);typed<float>("float",algorithm);typed<double>("double",algorithm);}
    for(const std::string sort:{"HeapSort","ShellSort"}){
        for(const std::string& call:{sort+"(a())",sort+"(a)",sort+"(a(),,)",sort+"(a(), -3, 4)"}){auto runtime=script(initialize+call+"\n");runtime.cycle({});require(values(runtime)==std::vector<int64_t>({2,3,4,5,6,7,8,9}),"whole array and omitted endpoints");}
        auto partial=script(initialize+sort+"(a(), -1, 2)\n");partial.cycle({});require(values(partial)==std::vector<int64_t>({9,8,4,5,6,7,3,2}),"inclusive partial range and outside preservation");
        auto prefix=script(initialize+sort+"(a(),,0)\n");prefix.cycle({});require(values(prefix)==std::vector<int64_t>({6,7,8,9,5,4,3,2}),"omitted start uses lower bound");
        auto suffix=script(initialize+sort+"(a(),0,)\n");suffix.cycle({});require(values(suffix)==std::vector<int64_t>({9,8,7,2,3,4,5,6}),"omitted final uses upper bound");
        auto single=script(initialize+sort+"(a(),1,1)\n");single.cycle({});require(values(single)==std::vector<int64_t>({9,8,7,6,5,4,3,2}),"single element range valid");
        for(const auto& bad:std::vector<std::pair<std::string,int>>{{"-4,4",9},{"-3,5",9},{"5,6",9},{"2,-1",5}}){auto runtime=script(initialize+"On Error Resume Next\n"+sort+"(a(),"+bad.first+")\nDim code As Long = Err.Number\n");runtime.cycle({});require(std::get<int64_t>(runtime.variables().at("code"))==bad.second&&values(runtime)==std::vector<int64_t>({9,8,7,6,5,4,3,2}),"all bounds validated before mutation and errors recoverable");}
        error([&]{script(initialize+sort+"(a(), 1.0, 3)\n");},13);error([&]{script(initialize+sort+"(a(), True, 3)\n");},13);error([&]{script(initialize+sort+"(a(), 0, \"3\")\n");},13);
        error([&]{script(sort+"()\n");},5);error([&]{script(initialize+sort+"(,1,2)\n");},5);error([&]{script(initialize+sort+"(a(),0,1,2)\n");},5);error([&]{script("Dim n As Long\n"+sort+"(n)\n");},13);error([&]{script(initialize+sort+"(a(0))\n");},13);error([&]{script(initialize+"Dim result As Long = "+sort+"(a())\n");},5);
        for(const auto& type:{"Boolean","String","Packet"})error([&]{script("Dim a(3) As "+std::string(type)+"\n"+sort+"(a())\n","Type Packet\nX As Long\nEnd Type\n");},13);
        auto dynamic=script(initialize+"On Error Resume Next\n"+sort+"(a(), bound, 3)\nDim code As Long = Err.Number\n");dynamic.cycle({{"bound",1.0}});require(std::get<int64_t>(dynamic.variables().at("code"))==13&&values(dynamic)[0]==9,"runtime dynamic noninteger type rejected before native operation");
        std::string field="Type Packet\nTag As Byte\nSamples(-1 To 3) As Long\nTail As Byte\nEnd Type\n";
        auto record=script("Dim p As Packet\np.Tag=171\np.Tail=205\np.Samples(-1)=9\np.Samples(0)=-1\np.Samples(1)=7\np.Samples(2)=0\np.Samples(3)=3\n"+sort+"(p.Samples)\nDim first As Long=p.Samples(-1)\nDim last As Long=p.Samples(3)\n",field);record.cycle({});require(std::get<int64_t>(record.variables().at("first"))==-1&&std::get<int64_t>(record.variables().at("last"))==9,"fixed numeric Type field array supported");auto p=std::get<RecordValue>(record.variables().at("p"));require(p.bytes.front()==171&&p.bytes.back()==205,"packed adjacent fields untouched");
        auto rows=script("Dim rows(1) As Packet\nrows(1).Samples(-1)=8\nrows(1).Samples(0)=4\nrows(1).Samples(1)=2\nrows(1).Samples(2)=6\nrows(1).Samples(3)=0\n"+sort+"(rows(1).Samples)\nDim first As Long=rows(1).Samples(-1)\nDim last As Long=rows(1).Samples(3)\n",field);rows.cycle({});require(std::get<int64_t>(rows.variables().at("first"))==0&&std::get<int64_t>(rows.variables().at("last"))==8,"indexed record member array supported");
        auto ref=script("Dim a(2) As Integer\nDim copied As Long\na(0)=3\na(1)=1\na(2)=2\nCopy(a())\nDim original As Long=a(0)\nTouch(a())\n","Sub Copy(ByVal data() As Integer)\n"+sort+"(data())\ncopied=data(0)\nEnd Sub\nSub Touch(ByRef data() As Integer)\n"+sort+"(data())\nEnd Sub\n");ref.cycle({});require(std::get<int64_t>(ref.variables().at("original"))==3&&std::get<int64_t>(ref.variables().at("copied"))==1&&values(ref)==std::vector<int64_t>({1,2,3}),"ByVal copy and ByRef original retain routine semantics");
        auto order=script(initialize+"Dim calls As Long\n"+sort+"(a(),Lo(),Hi())\n","Function Lo() As Long\ncalls=calls*10+1\nReturn -1\nEnd Function\nFunction Hi() As Long\ncalls=calls*10+2\nReturn 2\nEnd Function\n");order.cycle({});require(std::get<int64_t>(order.variables().at("calls"))==12&&values(order)==std::vector<int64_t>({9,8,4,5,6,7,3,2}),"optional bound expressions evaluate left-to-right");
        std::string lo="9223372036854775804",hi="9223372036854775807";auto extreme=script("Dim a("+lo+" To "+hi+") As Long\na("+lo+")=4\na(9223372036854775805)=3\na(9223372036854775806)=2\na("+hi+")=1\n"+sort+"(a(),9223372036854775805,"+hi+")\n");extreme.cycle({});require(values(extreme)==std::vector<int64_t>({4,1,2,3}),"Long index bounds avoid signed overflow");
        auto uninitialized=script("On Error Resume Next\n"+sort+"(a())\nDim code As Long=Err.Number\nDim a(1) As Integer\n");uninitialized.cycle({});require(std::get<int64_t>(uninitialized.variables().at("code"))==91,"array initialization still required");
        auto budget=script("Dim a(16383) As Long\nDim pass As Long\nIf run Then\nFor pass=1 To 1024\n"+sort+"(a())\nNext pass\nEndIf\n");budget.cycle({{"run",false}});void* address=nullptr;budget.withNativeBuffer("a",[&](void* data,size_t count,size_t stride,const std::string&){address=data;require(count==16384&&stride==8,"maximum numeric buffer");auto values=static_cast<int64_t*>(data);for(size_t i=0;i<count;++i)values[i]=int64_t(count-i);});
        auto begin=std::chrono::steady_clock::now();budget.cycle({{"run",true}});double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();require(elapsed>15&&std::get<int64_t>(budget.variables().at("pass"))==1025,"native sorting time excluded from 15 ms BASIC deadline and comparisons not instruction-counted");budget.withNativeBuffer("a",[&](void* data,size_t count,size_t,const std::string&){require(data==address&&std::is_sorted(static_cast<int64_t*>(data),static_cast<int64_t*>(data)+count),"native buffer identity and sorted results retained");});std::cout<<sort<<" native batch (1024 x 16384 Long): "<<elapsed<<" ms\n";
    }
    std::cout<<"PASS: "<<checks<<" sorting checks (six physical types, exact Long, packed views, optional bounds, errors, ByRef/ByVal and native deadline exclusion)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
