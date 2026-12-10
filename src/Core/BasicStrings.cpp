#include "BasicStrings.h"
#include "NumericText.h"
#include "Date.h"
#include "TypeInfo.h"
#include "Timer.h"
#include "Clipboard.h"
#include "ProcessService.h"
#include "WindowsService.h"
#include "GuiService.h"
#include "DialogService.h"
#include "Math.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <set>

namespace pie::detail {
const BasicStringSignature* basicStringSignature(const std::string& name){
    static const std::map<std::string,BasicStringSignature> signatures{
        {"left",{2,2,"string"}},{"right",{2,2,"string"}},{"mid",{2,3,"string"}},
        {"val",{1,1,"double"}},{"chr",{1,1,"string"}},{"asc",{1,1,"long"}},{"len",{1,1,"long"}},{"lenb",{1,1,"long"}},
        {"trim",{1,1,"string"}},{"ltrim",{1,1,"string"}},{"rtrim",{1,1,"string"}},
        {"lcase",{1,1,"string"}},{"ucase",{1,1,"string"}},{"strreverse",{1,1,"string"}},
        {"instr",{2,4,"long"}},{"instrrev",{2,4,"long"}},{"strcomp",{2,3,"long"}},
        {"replace",{3,6,"string"}},{"space",{1,1,"string"}},{"string",{2,2,"string"}}
    };
    auto found=signatures.find(name);return found==signatures.end()?nullptr:&found->second;
}
const char* basicStringArgument(const std::string& name,size_t index,size_t count){
    if(name=="chr"||name=="space")return "number";
    if(name=="string")return index==0?"number":"character";
    if(name=="left"||name=="right"||name=="mid")return index==0?"string":"number";
    if(name=="instr")return count==2||index==1||index==2?"string":"number";
    if(name=="instrrev"||name=="strcomp")return index<2?"string":"number";
    if(name=="replace")return index<3?"string":"number";
    return "string";
}
bool basicStringOptional(const std::string& name,size_t index,size_t count){
    return (name=="mid"&&index==2)||(name=="instr"&&count>2&&(index==0||index==3))||((name=="instrrev"||name=="strcomp")&&index>=2)||(name=="replace"&&index>=3);
}
bool basicConstantName(const std::string& name){
    if(name=="vbtimercancel"||clipboardConstant(name)||processMemoryConstant(name)||processAccessConstant(name)||windowStateConstant(name)||guiAlignConstant(name)||guiAnchorConstant(name)||dialogConstant(name)||typeConstantName(name)||dateConstantName(name)||mathConstantName(name))return true;
    static const std::set<std::string> names{"vbbinarycompare","vbtextcompare","vbusecompareoption","vbcr","vblf","vbcrlf","vbnewline","vbtab","vbnullstring","vbnullchar","vbback","vbformfeed","vbverticaltab"};return names.count(name)>0;
}
ConstantInfo basicConstant(const std::string& name,StringCode code,Location at){
    if(typeConstantName(name))return typeConstant(name,at);
    if(dateConstantName(name))return dateConstant(name,at);
    if(mathConstantName(name))return mathConstant(name,at);
    ConstantInfo result;result.at=at;result.state=2;
    if(const auto value=clipboardConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=processMemoryConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=processAccessConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=windowStateConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=guiAlignConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=guiAnchorConstant(name)){result.type="long";result.value=*value;return result;}
    if(const auto value=dialogConstant(name)){result.type="long";result.value=*value;return result;}
    if(name=="vbtimercancel"){result.type="long";result.value=TimerCancel;return result;}
    if(name=="vbbinarycompare"||name=="vbtextcompare"||name=="vbusecompareoption"){
        result.type="long";result.value=int64_t(name=="vbtextcompare"?1:name=="vbusecompareoption"?-1:0);return result;
    }
    static const std::map<std::string,std::string> values{{"vbcr","\r"},{"vblf","\n"},{"vbcrlf","\r\n"},{"vbnewline","\r\n"},{"vbtab","\t"},{"vbnullstring",""},{"vbnullchar",std::string(1,'\0')},{"vbback","\b"},{"vbformfeed","\f"},{"vbverticaltab","\v"}};
    auto found=values.find(name);if(found==values.end())throw Error(at,"Constante BASIC desconhecida.",ErrorCode::Internal);
    result.type="string";result.value=encodeString(found->second,code,at);return result;
}
namespace {
constexpr size_t maximum=1024*1024;
// Portable fallback for ASCII/Latin-1/Windows-1252. The Windows backend supplies native NLS services.
uint32_t casePoint(uint32_t cp,bool upper){
    if(upper){
        if((cp>='a'&&cp<='z')||(cp>=0xE0&&cp<=0xF6)||(cp>=0xF8&&cp<=0xFE))return cp-32;
        if(cp==0xFF)return 0x178;
        if(cp==0x153)return 0x152;
        if(cp==0x161)return 0x160;
        if(cp==0x17E)return 0x17D;
    }else{
        if((cp>='A'&&cp<='Z')||(cp>=0xC0&&cp<=0xD6)||(cp>=0xD8&&cp<=0xDE))return cp+32;
        if(cp==0x178)return 0xFF;
        if(cp==0x152)return 0x153;
        if(cp==0x160)return 0x161;
        if(cp==0x17D)return 0x17E;
    }
    return cp;
}
struct Context {
    StringCode code;Location at;const std::function<void()>& pulse;const TextServices& services;size_t work=0;
    void check(){if(pulse)pulse();}
    void step(){if((++work&127)==0)check();}
    [[noreturn]] void invalid(const char* message)const{throw Error(at,message);}
    int64_t integer(const Value& value)const{return std::get<int64_t>(convert(value,"long",at));}
    const StringValue& text(const Value& value)const{auto string=std::get_if<pie::StringValue>(&value);if(!string)throw Error(at,"Funcao BASIC requer String.",ErrorCode::TypeMismatch);if(string->size()>maximum)throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);return *string;}
    void append(std::string& result,const std::string& part){if(part.size()>maximum-result.size())throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);result+=part;step();}
    StringValue ansiCharacter(int64_t value){if(value<0||value>255)invalid("Chr requer codigo de 0 a 255.");auto raw=StringValue::bytes(std::string(1,char(uint8_t(value))),StringCode::Ansi);return code==StringCode::Ansi?raw:encodeString(stringToUtf8(raw,StringCode::Ansi,at),code,at);}
};
struct Text {
    Context& context;const StringValue& bytes;std::vector<size_t> offsets;std::vector<uint32_t> points;
    Text(Context& c,const StringValue& value):context(c),bytes(value){
        offsets.reserve(bytes.size()+1);points.reserve(bytes.size());
        size_t position=0;while(position<bytes.size()){offsets.push_back(position);points.push_back(readStringCharacter(bytes,c.code,position,c.at));c.step();}offsets.push_back(bytes.size());
    }
    size_t size()const{return points.size();}
    std::string slice(size_t first,size_t count)const{count=std::min(count,size()-first);return bytes.substr(offsets[first],offsets[first+count]-offsets[first]);}
    std::string utf8(size_t first,size_t count)const{
        context.check();return stringToUtf8(StringValue::bytes(slice(first,count),context.code),context.code,context.at);
    }
};
bool textComparison(Context& c,int64_t compare){if(compare==-1||compare==0)return false;if(compare==1)return true;c.invalid("Compare deve ser vbBinaryCompare (0), vbTextCompare (1) ou vbUseCompareOption (-1).");}
TextMatch findMatch(Context& c,const Text& hay,const Text& needle,size_t begin,size_t end,bool reverse,bool textual){
    if(textual&&c.services.find){
        auto segment=hay.utf8(begin,end-begin),pattern=needle.utf8(0,needle.size());c.check();auto match=c.services.find(segment,pattern,reverse,c.at);c.check();
        if(match.index>=0&&c.code==StringCode::Ansi){auto wide=encodeString(segment,StringCode::Unicode,c.at);if(match.index<0||match.length<0||uint64_t(match.index)+uint64_t(match.length)>wide.length())throw Error(c.at,"Resultado NLS fora do texto.",ErrorCode::Internal);auto prefix=wide.substr(0,size_t(match.index)*2),part=wide.substr(size_t(match.index)*2,size_t(match.length)*2);match.index=int64_t(encodeString(stringToUtf8(prefix,StringCode::Unicode,c.at),StringCode::Ansi,c.at).size());match.length=int64_t(encodeString(stringToUtf8(part,StringCode::Unicode,c.at),StringCode::Ansi,c.at).size());}
        if(match.index>=0){if(uint64_t(match.index)>end-begin||match.length<0||uint64_t(match.length)>end-begin-size_t(match.index))throw Error(c.at,"Resultado de busca textual invalido.",ErrorCode::Internal);match.index+=int64_t(begin);}return match;
    }
    if(needle.size()>end-begin)return {};
    auto matches=[&](size_t position){for(size_t i=0;i<needle.size();++i){c.step();auto a=hay.points[position+i],b=needle.points[i];if(textual){a=casePoint(a,false);b=casePoint(b,false);}if(a!=b)return false;}return true;};
    if(reverse){for(size_t i=end-needle.size()+1;i>begin;){--i;if(matches(i))return {int64_t(i),int64_t(needle.size())};}}
    else for(size_t i=begin;i<=end-needle.size();++i)if(matches(i))return {int64_t(i),int64_t(needle.size())};
    return {};
}
}
Value basicString(const std::string& name,const std::vector<std::optional<Value>>& args,StringCode code,Location at,const std::function<void()>& pulse,const TextServices& services){
    auto signature=basicStringSignature(name);if(!signature)throw Error(at,"Funcao BASIC desconhecida: "+name,ErrorCode::Internal);
    if(args.size()<size_t(signature->minimum)||args.size()>size_t(signature->maximum))throw Error(at,"Quantidade de argumentos BASIC invalida: "+name);
    for(size_t i=0;i<args.size();++i)if(!args[i]&&!basicStringOptional(name,i,args.size()))throw Error(at,"Argumento BASIC obrigatorio ausente: "+name);
    Context c{code,at,pulse,services};c.check();
    auto argument=[&](size_t i)->const Value&{if(i>=args.size()||!args[i])throw Error(at,"Argumento BASIC obrigatorio ausente: "+name);return *args[i];};
    auto number=[&](size_t i,int64_t fallback){return i<args.size()&&args[i]?c.integer(*args[i]):fallback;};
    auto string=[&](size_t i)->const StringValue&{return c.text(argument(i));};
    auto finish=[&](Value value){if(auto text=std::get_if<StringValue>(&value);text&&text->transport())value=StringValue::bytes(text->str(),code);c.check();return value;};
    if(name=="chr")return finish(c.ansiCharacter(c.integer(argument(0))));
    if(name=="space"||name=="string"){
        int64_t count=c.integer(argument(0));if(count<0)c.invalid("Quantidade de caracteres nao pode ser negativa.");
        std::string unit=encodeString(" ",code,at);
        if(name=="string"){
            if(std::holds_alternative<pie::StringValue>(argument(1))){Text character(c,string(1));if(!character.size())c.invalid("String requer caractere nao vazio.");unit=character.slice(0,1);}
            else{auto value=c.integer(argument(1));unit=c.ansiCharacter(int64_t(uint64_t(value)&255));}
        }
        if(uint64_t(count)>maximum/unit.size())throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);
        std::string result;result.reserve(size_t(count)*unit.size());for(int64_t i=0;i<count;++i)c.append(result,unit);return finish(std::move(result));
    }
    const auto& source=string(name=="instr"&&args.size()>2?1:0);
    if(name=="val")return finish(valText(source,at,pulse));
    if(name=="lenb")return finish(int64_t(source.size()));
    Text text(c,source);
    if(name=="trim"||name=="ltrim"||name=="rtrim"){
        size_t first=0,last=text.size();if(name!="rtrim")while(first<last&&text.points[first]==32){++first;c.step();}if(name!="ltrim")while(last>first&&text.points[last-1]==32){--last;c.step();}return finish(text.slice(first,last-first));
    }
    if(name=="len")return finish(int64_t(text.size()));
    if(name=="asc"){
        if(!text.size())c.invalid("Asc requer String nao vazia.");
        if(code==StringCode::Ansi)return finish(int64_t(uint8_t(source[0])));
        auto ansi=encodeString(text.utf8(0,1),StringCode::Ansi,at);if(ansi.size()!=1)throw Error(at,"Asc requer caractere ANSI de um byte.",ErrorCode::Encoding);return finish(int64_t(uint8_t(ansi[0])));
    }
    if(name=="left"||name=="right"||name=="mid"){
        if(name=="mid"){
            auto start=c.integer(argument(1)),count=number(2,INT64_MAX);if(start<1||count<0)c.invalid("Mid requer inicio >= 1 e quantidade >= 0.");
            if(uint64_t(start)>text.size()||!count)return finish(std::string());
            return finish(text.slice(size_t(start-1),size_t(std::min<uint64_t>(uint64_t(count),text.size()-size_t(start-1)))));
        }
        auto count=c.integer(argument(1));if(count<0)c.invalid("Left/Right requer quantidade >= 0.");size_t take=size_t(std::min<uint64_t>(uint64_t(count),text.size()));return finish(text.slice(name=="left"?0:text.size()-take,take));
    }
    if(name=="strreverse"){
        std::string result;result.reserve(source.size());for(size_t i=text.size();i>0;--i)c.append(result,text.slice(i-1,1));return finish(std::move(result));
    }
    if(name=="ucase"||name=="lcase"){
        bool upper=name=="ucase";std::string result;
        if(services.changeCase){auto utf8=text.utf8(0,text.size());c.check();auto mapped=services.changeCase(utf8,upper,at);c.check();result=encodeString(mapped,code,at);if(result.size()>maximum)throw Error(at,"String excede 1 MiB.",ErrorCode::StringLimit);}
        else for(auto cp:text.points)c.append(result,encodeCharacter(casePoint(cp,upper),code,at));
        return finish(std::move(result));
    }
    if(name=="strcomp"){
        Text other(c,string(1));bool textual=textComparison(c,number(2,0));int order=0;
        if(services.compare){auto left=text.utf8(0,text.size()),right=other.utf8(0,other.size());c.check();order=services.compare(left,right,textual,at);}
        else{size_t common=std::min(text.size(),other.size());for(size_t i=0;i<common;++i){c.step();auto a=text.points[i],b=other.points[i];if(textual){a=casePoint(a,false);b=casePoint(b,false);}if(a!=b){order=a<b?-1:1;break;}}if(!order)order=text.size()<other.size()?-1:text.size()>other.size()?1:0;}
        return finish(int64_t(order<0?-1:order>0?1:0));
    }
    if(name=="instr"||name=="instrrev"){
        size_t needleIndex=name=="instr"&&args.size()>2?2:1;Text needle(c,string(needleIndex));
        int64_t start=name=="instrrev"?number(2,-1):args.size()>2?number(0,1):1;
        bool textual=textComparison(c,number(3,0));
        if(name=="instrrev"){if(start==-1)start=int64_t(text.size());else if(start<1)c.invalid("InStrRev requer inicio >= 1 ou -1.");}
        else if(start<1)c.invalid("InStr requer inicio >= 1.");
        if(!text.size()||uint64_t(start)>text.size())return finish(int64_t(0));
        if(!needle.size())return finish(start);
        auto match=findMatch(c,text,needle,name=="instrrev"?0:size_t(start-1),name=="instrrev"?size_t(start):text.size(),name=="instrrev",textual);
        return finish(match.index<0?int64_t(0):match.index+1);
    }
    if(name=="replace"){
        Text needle(c,string(1));const auto& replacement=string(2);auto start=number(3,1),count=number(4,-1);bool textual=textComparison(c,number(5,0));
        if(start<1||count<-1)c.invalid("Replace requer inicio >= 1 e count >= -1.");
        if(uint64_t(start)>text.size())return finish(std::string());
        size_t cursor=size_t(start-1);if(!needle.size()||!count)return finish(text.slice(cursor,text.size()-cursor));
        std::string result;
        while(cursor<text.size()&&count!=0){auto match=findMatch(c,text,needle,cursor,text.size(),false,textual);if(match.index<0)break;if(match.length<=0)throw Error(at,"Busca textual sem progresso.",ErrorCode::Internal);size_t index=size_t(match.index);c.append(result,text.slice(cursor,index-cursor));c.append(result,replacement);cursor=index+size_t(match.length);if(count>0)--count;}
        c.append(result,text.slice(cursor,text.size()-cursor));return finish(std::move(result));
    }
    throw Error(at,"Funcao BASIC sem implementacao: "+name,ErrorCode::Internal);
}
}
