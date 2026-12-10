#include "Json.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <array>
#include <charconv>
#include <cmath>

namespace pie {
namespace {
constexpr size_t MaxBytes=1024*1024, MaxNodes=32768, MaxDepth=64;
struct Number {std::string token;};
struct Node {
    using Array=std::vector<Node>;
    using Object=std::map<std::string,Node>;
    std::variant<std::nullptr_t,bool,Number,std::string,Array,Object> value=nullptr;
};
void sizeCheck(size_t size,Location at){if(size>MaxBytes)throw Error(at,"JSON excede 1 MiB de texto UTF-8.",ErrorCode::StringLimit);}
class Parser {
    std::string_view text;
    Location at;
    const std::function<void()>& pulse;
    size_t pos=0,nodes=0;
    [[noreturn]] void fail(const char* message) const {
        throw Error(at,"JSON (byte "+std::to_string(pos+1)+"): "+message);
    }
    char peek()const{return pos<text.size()?text[pos]:'\0';}
    bool eat(char ch){if(pos==text.size()||text[pos]!=ch)return false;++pos;return true;}
    static bool digit(char ch){return ch>='0'&&ch<='9';}
    void spaces(){while(peek()==' '||peek()=='\n'||peek()=='\r'||peek()=='\t'){if((++pos&4095)==0)pulse();}}
    void literal(std::string_view word){if(text.substr(pos,word.size())!=word)fail("literal invalido.");pos+=word.size();}
    uint32_t hexWord(){
        uint32_t v=0;
        for(int i=0;i<4;++i){
            const char ch=peek();const int d=digit(ch)?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:ch>='A'&&ch<='F'?ch-'A'+10:-1;
            if(d<0)fail("escape Unicode invalido.");
            ++pos;v=(v<<4)|uint32_t(d);
        }
        return v;
    }
    std::string quoted(){
        if(!eat('"'))fail("esperada uma String entre aspas.");
        std::string result;
        while(pos<text.size()){
            if((pos&4095)==0)pulse();
            const char ch=text[pos++];
            if(ch=='"')return result;
            if(static_cast<unsigned char>(ch)<32)fail("caractere de controle sem escape.");
            if(ch!='\\'){result+=ch;continue;}
            if(pos==text.size())fail("escape incompleto.");
            switch(text[pos++]){
            case '"':result+='"';break;
            case '\\':result+='\\';break;
            case '/':result+='/';break;
            case 'b':result+='\b';break;
            case 'f':result+='\f';break;
            case 'n':result+='\n';break;
            case 'r':result+='\r';break;
            case 't':result+='\t';break;
            case 'u':{
                auto cp=hexWord();
                if(cp>=0xD800&&cp<=0xDBFF){
                    if(!eat('\\')||!eat('u'))fail("par substituto Unicode incompleto.");
                    const auto low=hexWord();if(low<0xDC00||low>0xDFFF)fail("par substituto Unicode invalido.");
                    cp=0x10000+((cp-0xD800)<<10)+(low-0xDC00);
                }else if(cp>=0xDC00&&cp<=0xDFFF)fail("substituto Unicode isolado.");
                result+=stringToUtf8(encodeCharacter(cp,StringCode::Unicode,at),StringCode::Unicode,at);
                break;
            }
            default:fail("escape invalido.");
            }
        }
        fail("String sem fechamento.");
    }
    Number number(){
        const auto start=pos;
        eat('-');
        auto digits=[&]{if(!digit(peek()))fail("esperado digito.");do{if((++pos&4095)==0)pulse();}while(digit(peek()));};
        if(eat('0')){if(digit(peek()))fail("zero inicial em numero.");}else digits();
        if(eat('.'))digits();
        if(eat('e')||eat('E')){if(!eat('+'))eat('-');digits();}
        return {std::string(text.substr(start,pos-start))};
    }
    Node node(size_t depth){
        if(depth>MaxDepth||++nodes>MaxNodes)throw Error(at,"Limite de profundidade ou de elementos JSON excedido.",ErrorCode::ResourceLimit);
        if((nodes&255)==0)pulse();
        spaces();
        if(eat('{')){
            Node::Object obj;spaces();
            if(!eat('}'))for(;;){
                spaces();auto key=quoted();spaces();if(!eat(':'))fail("esperados dois pontos apos a chave.");
                auto val=node(depth+1);
                if(!obj.emplace(std::move(key),std::move(val)).second)fail("chave duplicada.");
                spaces();if(eat('}'))break;if(!eat(','))fail("esperados virgula ou fim do objeto.");
            }
            return {std::move(obj)};
        }
        if(eat('[')){
            Node::Array arr;spaces();
            if(!eat(']'))for(;;){arr.push_back(node(depth+1));spaces();if(eat(']'))break;if(!eat(','))fail("esperados virgula ou fim do array.");}
            return {std::move(arr)};
        }
        if(peek()=='"')return {quoted()};
        if(peek()=='t'){literal("true");return {true};}
        if(peek()=='f'){literal("false");return {false};}
        if(peek()=='n'){literal("null");return {nullptr};}
        if(peek()=='-'||digit(peek()))return {number()};
        fail("esperado valor.");
    }
public:
    Parser(std::string_view source,Location location,const std::function<void()>& checkpoint):text(source),at(location),pulse(checkpoint){}
    Node parse(){auto root=node(0);spaces();if(pos!=text.size())fail("texto depois do documento.");return root;}
};
class Writer {
    std::string out;
    bool pretty;
    Location at;
    const std::function<void()>& pulse;
    size_t nodes=0;
    void add(std::string_view text){sizeCheck(out.size()+text.size(),at);out.append(text);}
    void indent(size_t depth){if(pretty){add("\n");sizeCheck(out.size()+depth*2,at);out.append(depth*2,' ');}}
    void quoted(std::string_view text){
        add("\"");
        constexpr char hex[]="0123456789abcdef";
        size_t start=0;
        for(size_t i=0;i<text.size();++i){
            if((i&4095)==4095)pulse();
            const auto ch=static_cast<unsigned char>(text[i]);
            if(ch!='"'&&ch!='\\'&&ch>=32)continue;
            add(text.substr(start,i-start));
            if(ch=='"')add("\\\"");else if(ch=='\\')add("\\\\");
            else {char escaped[]={'\\','u','0','0',hex[ch>>4],hex[ch&15]};add({escaped,sizeof escaped});}
            start=i+1;
        }
        add(text.substr(start));add("\"");
    }
    void node(const Node& n,size_t depth){
        if(depth>MaxDepth||++nodes>MaxNodes)throw Error(at,"Limite de profundidade ou de elementos JSON excedido.",ErrorCode::ResourceLimit);
        if((nodes&255)==0)pulse();
        if(auto obj=std::get_if<Node::Object>(&n.value)){
            add("{");bool first=true;
            for(const auto& [key,value]:*obj){if(!first)add(",");first=false;indent(depth+1);quoted(key);add(pretty?": ":":");node(value,depth+1);}
            if(!first)indent(depth);
            add("}");
        }else if(auto arr=std::get_if<Node::Array>(&n.value)){
            add("[");bool first=true;
            for(const auto& value:*arr){if(!first)add(",");first=false;indent(depth+1);node(value,depth+1);}
            if(!first)indent(depth);
            add("]");
        }else if(auto s=std::get_if<std::string>(&n.value))quoted(*s);
        else if(auto num=std::get_if<Number>(&n.value))add(num->token);
        else if(auto b=std::get_if<bool>(&n.value))add(*b?"true":"false");
        else add("null");
    }
public:
    Writer(bool formatted,Location location,const std::function<void()>& checkpoint):pretty(formatted),at(location),pulse(checkpoint){}
    std::string write(const Node& value){node(value,0);return std::move(out);}
};
std::string utf8(const Value& value,StringCode code,Location at,const std::function<void()>& pulse){
    const auto* text=std::get_if<StringValue>(&value);
    if(!text)throw Error(at,"Json requer String.",ErrorCode::TypeMismatch);
    auto result=stringToUtf8(*text,code,at);sizeCheck(result.size(),at);validateUtf8(result,at,pulse);return result;
}
[[noreturn]] void wrongType(Location at){throw Error(at,"Tipo do valor JSON incompativel.",ErrorCode::TypeMismatch);}
}

namespace {
using Path=std::vector<std::string>;
Path pointer(std::string_view text,Location at,const std::function<void()>& pulse){
    Path result;
    if(text.empty())return result;
    if(text.front()!='/')throw Error(at,"Caminho JSON deve ser vazio ou comecar com '/'.");
    for(size_t pos=1;;){
        const auto end=text.find('/',pos);
        const auto part=text.substr(pos,end==text.npos?text.npos:end-pos);
        std::string key;key.reserve(part.size());
        for(size_t i=0;i<part.size();++i){
            if((i&4095)==4095)pulse();
            if(part[i]!='~'){key+=part[i];continue;}
            if(++i==part.size()||(part[i]!='0'&&part[i]!='1'))throw Error(at,"Escape invalido no caminho JSON; use ~0 ou ~1.");
            key+=part[i]=='0'?'~':'/';
        }
        result.push_back(std::move(key));
        if(result.size()>MaxDepth)throw Error(at,"Caminho JSON excede 64 niveis.",ErrorCode::ResourceLimit);
        if(end==text.npos)return result;
        pos=end+1;
    }
}
size_t indexAt(const std::string& segment,Location at){
    if(segment.empty()||(segment.size()>1&&segment.front()=='0'))throw Error(at,"Indice JSON requer inteiro decimal base zero.");
    for(const auto ch:segment)if(ch<'0'||ch>'9')throw Error(at,"Indice JSON requer inteiro decimal base zero.");
    size_t index=0;
    const auto parsed=std::from_chars(segment.data(),segment.data()+segment.size(),index);
    // An index larger than size_t cannot identify a node in a bounded array.
    return parsed.ec==std::errc::result_out_of_range?MaxNodes:index;
}
Node* locate(Node& root,const Path& path,size_t end,Location at){
    auto node=&root;
    for(size_t pos=0;pos<end;++pos){
        const auto& segment=path[pos];
        if(auto obj=std::get_if<Node::Object>(&node->value)){
            auto found=obj->find(segment);
            if(found==obj->end())return nullptr;
            node=&found->second;
        }else if(auto arr=std::get_if<Node::Array>(&node->value)){
            const auto index=indexAt(segment,at);
            if(index>=arr->size())return nullptr;
            node=&(*arr)[index];
        }else wrongType(at);
    }
    return node;
}
[[noreturn]] void missing(Location at){throw Error(at,"Caminho ou chave JSON nao encontrado.",ErrorCode::Subscript);}
Value readNode(std::string_view member,const Node& node,StringCode code,Location at,const std::function<void()>& pulse){
    const auto& value=node.value;
    if(member=="getjson")return encodeString(Writer(false,at,pulse).write(node),code,at);
    if(member=="type"){
        static constexpr const char* names[]{"Null","Boolean","Number","String","Array","Object"};
        return encodeString(names[value.index()],code,at);
    }
    if(member=="count"){
        if(auto arr=std::get_if<Node::Array>(&value))return int64_t(arr->size());
        if(auto obj=std::get_if<Node::Object>(&value))return int64_t(obj->size());
        wrongType(at);
    }
    if(member=="isnull")return std::holds_alternative<std::nullptr_t>(value);
    if(member=="getstring"){if(auto text=std::get_if<std::string>(&value))return encodeString(*text,code,at);wrongType(at);}
    if(member=="getboolean"){if(auto flag=std::get_if<bool>(&value))return *flag;wrongType(at);}
    const auto num=std::get_if<Number>(&value);if(!num)wrongType(at);
    const auto first=num->token.data(),last=first+num->token.size();
    if(member=="getlong"){
        if(num->token.find_first_of(".eE")!=std::string::npos)wrongType(at);
        int64_t integer=0;const auto result=std::from_chars(first,last,integer);
        if(result.ec!=std::errc{}||result.ptr!=last)throw Error(at,"Inteiro JSON fora do intervalo de Long.",ErrorCode::Overflow);
        return integer;
    }
    double real=0;const auto result=std::from_chars(first,last,real,std::chars_format::general);
    if(result.ec!=std::errc{}||result.ptr!=last||!std::isfinite(real))throw Error(at,"Numero JSON fora do intervalo de Double.",ErrorCode::Overflow);
    return real;
}
Node replacement(std::string_view member,const std::vector<Value>& args,StringCode code,Location at,const std::function<void()>& pulse){
    if(member=="setnull")return {nullptr};
    if(member=="setjson"){
        const auto text=utf8(args.at(1),code,at,pulse);
        return Parser(text,at,pulse).parse();
    }
    const auto& input=args.at(1);
    if(member=="setstring")return {utf8(input,code,at,pulse)};
    if(member=="setboolean"){
        const auto flag=std::get_if<bool>(&input);if(!flag)wrongType(at);
        return {*flag};
    }
    if(member=="setlong"){
        if(!std::holds_alternative<int64_t>(input)&&!std::holds_alternative<uint64_t>(input))wrongType(at);
        return {Number{std::to_string(std::get<int64_t>(detail::convert(input,"long",at)))}};
    }
    const auto d=std::get<double>(detail::convert(input,"double",at));
    std::array<char,64> bytes{};const auto result=std::to_chars(bytes.data(),bytes.data()+bytes.size(),d,std::chars_format::general);
    if(result.ec!=std::errc{})throw Error(at,"Numero JSON nao representavel.",ErrorCode::Overflow);
    std::string token(bytes.data(),result.ptr);if(token.find_first_of(".eE")==std::string::npos)token+=".0";
    return {Number{std::move(token)}};
}
void writeAt(Node& root,const Path& path,Node replacement,Location at,const std::function<void()>& pulse){
    const auto validate=[&]{(void)Writer(false,at,pulse).write(root);pulse();};
    const auto replace=[&](Node& target){
        std::swap(target,replacement);
        try{validate();}catch(...){std::swap(target,replacement);throw;}
    };
    if(path.empty()){replace(root);return;}
    auto parent=locate(root,path,path.size()-1,at);if(!parent)missing(at);
    const auto& key=path.back();
    if(auto obj=std::get_if<Node::Object>(&parent->value)){
        auto found=obj->find(key);
        if(found!=obj->end()){replace(found->second);return;}
        auto inserted=obj->emplace(key,std::move(replacement)).first;
        try{validate();}catch(...){obj->erase(inserted);throw;}
        return;
    }
    if(auto arr=std::get_if<Node::Array>(&parent->value)){
        if(key=="-"){
            arr->push_back(std::move(replacement));
            try{validate();}catch(...){arr->pop_back();throw;}
            return;
        }
        const auto index=indexAt(key,at);if(index>=arr->size())missing(at);
        replace((*arr)[index]);return;
    }
    wrongType(at);
}
bool removeAt(Node& root,const Path& path,Location at){
    if(path.empty())throw Error(at,"Use Json.Clear ou Json.SetJsonAt para substituir a raiz.");
    auto parent=locate(root,path,path.size()-1,at);if(!parent)return false;
    const auto& key=path.back();
    if(auto obj=std::get_if<Node::Object>(&parent->value))return obj->erase(key)!=0;
    if(auto arr=std::get_if<Node::Array>(&parent->value)){
        const auto index=indexAt(key,at);if(index>=arr->size())return false;
        arr->erase(arr->begin()+index);return true;
    }
    wrongType(at);
}
}
struct JsonState::Impl {Node root{Node::Object{}};};
JsonState::JsonState():impl_(std::make_unique<Impl>()){}
JsonState::~JsonState()=default;
const JsonSignature* jsonSignature(std::string_view member){
    static constexpr JsonSignature table[]={{"parse","boolean","s",1},{"stringify","string","b",0},{"clear","boolean","",0},
        {"has","boolean","s",1},{"isnull","boolean","s",1},{"remove","boolean","s",1},
        {"getstring","string","s",1},{"getlong","long","s",1},{"getdouble","double","s",1},{"getboolean","boolean","s",1},
        {"setstring","boolean","ss",2},{"setlong","boolean","sl",2},{"setdouble","boolean","sd",2},{"setboolean","boolean","sb",2},{"setnull","boolean","s",1},
        {"hasat","boolean","s",1},{"isnullat","boolean","s",1},{"removeat","boolean","s",1},
        {"typeat","string","s",0},{"countat","long","s",0},{"getjsonat","string","s",1},{"setjsonat","boolean","ss",2},
        {"getstringat","string","s",1},{"getlongat","long","s",1},{"getdoubleat","double","s",1},{"getbooleanat","boolean","s",1},
        {"setstringat","boolean","ss",2},{"setlongat","boolean","sl",2},{"setdoubleat","boolean","sd",2},{"setbooleanat","boolean","sb",2},{"setnullat","boolean","s",1}};
    for(const auto& method:table)if(member==method.name)return &method;
    return nullptr;
}
bool jsonMember(const std::string& name,const Program& p,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return owner=="json"||detail::symbolType(p,scope,owner)=="json";
}
Value JsonState::call(std::string_view member,const std::vector<Value>& args,StringCode code,Location at,const std::function<void()>& pulse){
    pulse();
    auto& root=impl_->root;
    if(member=="parse"){
        const auto text=utf8(args[0],code,at,pulse);auto candidate=Parser(text,at,pulse).parse();
        pulse();root=std::move(candidate);return true;
    }
    if(member=="stringify"){
        if(!args.empty()&&!std::holds_alternative<bool>(args[0]))wrongType(at);
        return encodeString(Writer(!args.empty()&&std::get<bool>(args[0]),at,pulse).write(root),code,at);
    }
    if(member=="clear"){root.value=Node::Object{};return true;}
    Path path;
    if(member.size()>2&&member.substr(member.size()-2)=="at"){
        member.remove_suffix(2);
        if(!args.empty())path=pointer(utf8(args[0],code,at,pulse),at,pulse);
    }else{
        if(!std::holds_alternative<Node::Object>(root.value))throw Error(at,"Acesso por chave requer objeto JSON na raiz.",ErrorCode::TypeMismatch);
        path.push_back(utf8(args[0],code,at,pulse));
    }
    if(member=="remove")return removeAt(root,path,at);
    if(member.substr(0,3)=="set"){
        writeAt(root,path,replacement(member,args,code,at,pulse),at,pulse);return true;
    }
    const auto node=locate(root,path,path.size(),at);
    if(member=="has")return node!=nullptr;
    if(!node)missing(at);
    return readNode(member,*node,code,at,pulse);
}
}
