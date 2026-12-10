#include "Core/Json.h"
#include "Core/StringEncoding.h"
#include <iostream>

using namespace pie;
namespace {
bool noDevice(const std::string&,PropertyInfo&){return false;}
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void language(){
    Runtime rt(compile(R"(Dim Data As New Json
Data.Parse("{""items"":[{""id"":9007199254740993,""label"":""ação""},null],""a.b"":42,""a/b"":{""~"":true},"""":false}")
Dim Exact As Long = Data.GetLongAt("/items/0/id")
Dim Label As String = Data.GetStringAt("/items/0/label")
Dim Escaped As Boolean = Data.GetBooleanAt("/a~1b/~0")
Dim EmptyKey As Boolean = Data.GetBooleanAt("/")
Dim Dotted As Long = Data.GetLong("a.b")
Dim RootKind As String = Data.TypeAt()
Dim RootCount As Long = Data.CountAt("")
Dim ItemCount As Long = Data.CountAt("/items")
Dim NullNode As Boolean = Data.IsNullAt("/items/1") And Data.HasAt("/items/1")
Dim HasMissing As Boolean = Data.HasAt("/items/9/id")
Data.SetLongAt("/items/0/id", -9223372036854775808)
Data.SetBooleanAt("/items/0/active", True)
Data.SetJsonAt("/items/-", "{""s"":[]}")
Data.SetDoubleAt("/items/2/s/-", 2.0)
Data.SetStringAt("/items/2/s/-", "texto")
Data.SetNullAt("/items/2/s/-")
Dim Changed As Long = Data.GetLongAt("/items/0/id")
Dim BoolChange As Boolean = Data.GetBooleanAt("/items/0/active")
Dim Decimal As Double = Data.GetDoubleAt("/items/2/s/0")
Dim Removed As Boolean = Data.RemoveAt("/items/1") And Not Data.RemoveAt("/items/9")
Dim Fragment As String = Data.GetJsonAt("/items/1/s")
Json.SetJsonAt("", "[false,{}]")
Dim ArrayRoot As String = Json.TypeAt("")
Dim ArrayCount As Long = Json.CountAt()
Dim ArrayValue As Boolean = Json.GetBooleanAt("/0")
)",noDevice));
    rt.cycle({});const auto& v=rt.variables();
    const auto n=[&](const char* key){return std::get<int64_t>(v.at(key));};
    const auto t=[&](const char* key){return display(v.at(key));};
    const auto b=[&](const char* key){return truth(v.at(key));};
    require(n("exact")==9007199254740993LL&&n("changed")==INT64_MIN,"exact 64-bit integers in nested objects");
    require(t("label")==u8"ação"&&b("escaped")&&!b("emptykey")&&n("dotted")==42,"Unicode, pointer escapes, empty and literal dotted keys");
    require(t("rootkind")=="Object"&&n("rootcount")==4&&n("itemcount")==2&&b("nullnode")&&!b("hasmissing"),"object/array types and counts, null versus missing");
    require(b("boolchange")&&b("removed")&&std::get<double>(v.at("decimal"))==2.0&&t("fragment")=="[2.0,\"texto\",null]","nested writes, append, remove and fragment serialization");
    require(t("arrayroot")=="Array"&&n("arraycount")==2&&!b("arrayvalue"),"array root replacement, CountAt and index zero");
    for(const char* invalid:{"Json.GetLongAt(1)\n","Json.SetLongAt(\"/n\", \"2\")\n","Json.CountAt(\"\", \"/n\")\n","Json.SetJsonAt(\"/n\")\n"}){
        bool rejected=false;try{compile(invalid,noDevice);}catch(const Error&){rejected=true;}
        require(rejected,"compiler validates path arguments and arity");
    }
}
struct Fixture {
    JsonState json;
    // Use single-byte ASCII fixtures to reach the UTF-8 document limit independently of the BASIC String limit.
    Value text(const std::string& utf8){return encodeString(utf8,StringCode::Ansi);}
    Value call(const char* member,std::vector<Value> args={}){
        return json.call(member,args,StringCode::Ansi,{},[]{});
    }
    void reject(const char* member,std::vector<Value> args,ErrorCode code){
        try{call(member,std::move(args));}catch(const Error& e){require(e.code==code,"wrong JSON diagnostic");return;}
        throw std::runtime_error("expected JSON diagnostic");
    }
};
void limitsAndErrors(){
    Fixture f;f.call("parse",{f.text("{\"a\":[1,null],\"b\":false}")});
    const auto expected=display(f.call("stringify"));
    f.reject("getlongat",{f.text("a/0")},ErrorCode::InvalidArgument);
    f.reject("hasat",{f.text("/a/~2")},ErrorCode::InvalidArgument);
    f.reject("hasat",{f.text("/a/~")},ErrorCode::InvalidArgument);
    f.reject("getlongat",{f.text("/a/01")},ErrorCode::InvalidArgument);
    f.reject("getlongat",{f.text("/a/-")},ErrorCode::InvalidArgument);
    f.reject("getlongat",{f.text("/a/1000000000000000000000000")},ErrorCode::Subscript);
    f.reject("getlongat",{f.text("/a/1")},ErrorCode::TypeMismatch);
    f.reject("hasat",{f.text("/b/key")},ErrorCode::TypeMismatch);
    f.reject("setjsonat",{f.text("/a/0"),f.text("[1,]")},ErrorCode::InvalidArgument);
    f.reject("setlongat",{f.text("/a/2"),int64_t(10)},ErrorCode::Subscript);
    f.reject("setnullat",{f.text("/missing/value")},ErrorCode::Subscript);
    f.reject("removeat",{f.text("")},ErrorCode::InvalidArgument);
    require(display(f.call("stringify"))==expected,"invalid edits leave the tree unchanged");
    f.call("setjsonat",{f.text("/a"),f.text("[9223372036854775808]")});
    f.reject("getlongat",{f.text("/a/0")},ErrorCode::Overflow);

    const std::string deep=std::string(63,'[')+"[]"+std::string(63,']');
    std::string append;
    for(int i=0;i<63;++i)append+="/0";
    append+="/-";
    f.call("parse",{f.text(deep)});
    f.reject("setjsonat",{f.text(append),f.text("[1]")},ErrorCode::ResourceLimit);
    require(display(f.call("stringify"))==deep,"combined depth overflow rolls back append");
    f.call("setlongat",{f.text(append),int64_t(1)});
    require(std::get<int64_t>(f.call("getlongat",{f.text(append.substr(0,append.size()-1)+"0")}))==1,"maximum valid depth is still usable");

    const auto large=std::string(600000,'x');
    f.call("parse",{f.text("{\"big\":\""+large+"\",\"old\":0}")});
    f.reject("setstringat",{f.text("/old"),f.text(large)},ErrorCode::StringLimit);
    require(std::get<int64_t>(f.call("getlongat",{f.text("/old")}))==0,"serialization size overflow restores an overwritten node");
    f.reject("setstringat",{f.text("/new"),f.text(large)},ErrorCode::StringLimit);
    require(!truth(f.call("hasat",{f.text("/new")})),"serialization overflow restores absent key");
}
}
int main(){try{
    language();limitsAndErrors();
    std::cout<<"PASS: Json paths, nested getters and setters, array append/remove, literal keys, exact Long, error distinctions and atomic edits\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
