#include "Split.h"
#include "Symbols.h"
#include "StringEncoding.h"
#include <algorithm>
namespace pie {
const SplitProperty* splitProperty(const std::string& member){
    static const SplitProperty entries[]={{"text","string",true},{"delimiter","string",true},{"compare","long",true},{"value","string",false},{"index","long",false},{"length","long",false},{"success","boolean",false}};
    for(const auto& entry:entries)if(member==entry.name)return &entry;
    return nullptr;
}
const SplitSignature* splitSignature(const std::string& member){
    static const SplitSignature entries[]={{"next","boolean",0},{"reset","void",0},{"token","string",1}};
    for(const auto& entry:entries)if(member==entry.name)return &entry;
    return nullptr;
}
bool splitMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member){
    auto dot=name.find('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);return owner=="split"||detail::symbolType(program,scope,owner)=="split";
}
namespace {
struct Work {const SplitState::Pulse& pulse;size_t count=0;explicit Work(const SplitState::Pulse& p):pulse(p){if(pulse)pulse();}void step(){if((++count&63)==0&&pulse)pulse();}};
uint16_t unit(const StringValue& text,size_t index){auto p=reinterpret_cast<const uint8_t*>(text.data())+index*text.unitWidth();return text.unitWidth()==1?p[0]:uint16_t(p[0])|(uint16_t(p[1])<<8);}
uint16_t lowerUnit(uint16_t c){if((c>='A'&&c<='Z')||(c>=0xC0&&c<=0xD6)||(c>=0xD8&&c<=0xDE))return uint16_t(c+32);if(c==0x178)return 0xFF;return c;}
// NLS returns UTF-16 offsets. Translate a valid UTF-8 prefix without creating a
// second BASIC String whose payload might exceed the managed String limit.
size_t utf8Offset(const std::string& text,size_t units,Location at,Work& work){
    size_t i=0,n=0;while(i<text.size()&&n<units){work.step();auto first=uint8_t(text[i]);size_t bytes=first<0x80?1:first<0xE0?2:first<0xF0?3:4;size_t take=bytes==4?2:1;if(n+take>units||bytes>text.size()-i)throw Error(at,"Posicao NLS corta unidade Unicode.",ErrorCode::Encoding);i+=bytes;n+=take;}
    if(n!=units)throw Error(at,"Posicao NLS fora do texto.",ErrorCode::Internal);
    return i;
}
}
SplitState::SplitState(StringCode code):text_(StringValue::bytes("",code)),delimiter_(encodeString(" ",code)){}
void SplitState::reset()noexcept{next_=0;exhausted_=false;success_=false;result_={};}
void SplitState::invalidate(){tokens_.clear();failure_.clear();scan_=0;scanned_=false;prepared_=false;reset();}
void SplitState::set(const std::string& member,const Value& value,Location at){
    if(member=="text"||member=="delimiter"){
        auto text=std::get_if<StringValue>(&value);if(!text)throw Error(at,"Split.Text/Delimiter requer String.",ErrorCode::TypeMismatch);
        if(member=="text"){text_=*text;invalidate();}else if(delimiter_!=*text){delimiter_=*text;invalidate();}return;
    }
    if(member=="compare"){
        auto mode=std::get_if<int64_t>(&value);if(!mode)throw Error(at,"Split.Compare requer inteiro.",ErrorCode::TypeMismatch);
        if(*mode< -1||*mode>1)throw Error(at,"Split.Compare aceita vbBinaryCompare, vbTextCompare ou vbUseCompareOption.");
        if(compare_!=*mode){compare_=*mode;invalidate();}return;
    }
    throw Error(at,"Propriedade Split somente leitura ou desconhecida: "+member);
}
Value SplitState::get(const std::string& member,Location at)const{
    if(member=="text")return text_;
    if(member=="delimiter")return delimiter_;
    if(member=="compare")return compare_;
    if(member=="success")return success_;
    if(member=="index")return int64_t(success_?result_.index+1:0);
    if(member=="length")return int64_t(success_?result_.length:0);
    if(member=="value"){if(!success_)return StringValue::bytes("",text_.code());if(result_.index==0&&result_.length==text_.length())return text_;return text_.substr(result_.index*text_.unitWidth(),result_.length*text_.unitWidth());}
    throw Error(at,"Propriedade Split desconhecida: "+member);
}
void SplitState::prepare(const Pulse& pulse){
    if(prepared_)return;
    Work work(pulse);std::vector<size_t> failure(delimiter_.length(),0);
    for(size_t i=1,j=0;i<failure.size();++i){work.step();while(j&&unit(delimiter_,i)!=unit(delimiter_,j)){j=failure[j-1];work.step();}if(unit(delimiter_,i)==unit(delimiter_,j))++j;failure[i]=j;}
    failure_=std::move(failure);prepared_=true;
}
TextMatch SplitState::find(size_t begin,const TextServices& services,Location at,const Pulse& pulse){
    Work work(pulse);auto count=text_.length(),length=delimiter_.length();if(begin>count||!length)return {};if(compare_!=1&&length>count-begin)return {};
    if(compare_==1&&services.find){
        auto rest=text_.substr(begin*text_.unitWidth());auto hay=stringToUtf8(rest,text_.code(),at),needle=stringToUtf8(delimiter_,delimiter_.code(),at);
        auto found=services.find(hay,needle,false,at);if(pulse)pulse();if(found.index<0)return {};
        if(found.length<=0)throw Error(at,"Separador textual nao consumiu unidades.",ErrorCode::Internal);
        size_t index=size_t(found.index),size=size_t(found.length);
        if(text_.code()==StringCode::Ansi){auto first=utf8Offset(hay,index,at,work),end=utf8Offset(hay,index+size,at,work);index=encodeString(hay.substr(0,first),StringCode::Ansi,at).size();size=encodeString(hay.substr(first,end-first),StringCode::Ansi,at).size();}
        if(index>count-begin||size>count-begin-index)throw Error(at,"Resultado NLS fora de Split.Text.",ErrorCode::Internal);
        return {int64_t(begin+index),int64_t(size)};
    }
    if(compare_==1){
        if(length>count-begin)return {};
        for(size_t i=begin;i<=count-length;++i){bool same=true;for(size_t j=0;j<length;++j){work.step();if(lowerUnit(unit(text_,i+j))!=lowerUnit(unit(delimiter_,j))){same=false;break;}}if(same)return {int64_t(i),int64_t(length)};}return {};
    }
    prepare(pulse);
    for(size_t i=begin,j=0;i<count;++i){work.step();while(j&&unit(text_,i)!=unit(delimiter_,j)){j=failure_[j-1];work.step();}if(unit(text_,i)==unit(delimiter_,j))++j;if(j==length)return {int64_t(i+1-length),int64_t(length)};}
    return {};
}
bool SplitState::ensure(size_t index,const TextServices& services,Location at,const Pulse& pulse){
    Work work(pulse);
    while(tokens_.size()<=index&&!scanned_){
        work.step();if(text_.empty()){scanned_=true;break;}
        if(delimiter_.empty()){tokens_.push_back({0,text_.length()});scanned_=true;break;}
        auto match=find(scan_,services,at,pulse);
        if(match.index<0){tokens_.push_back({scan_,text_.length()-scan_});scanned_=true;break;}
        auto start=size_t(match.index),length=size_t(match.length);tokens_.push_back({scan_,start-scan_});scan_=start+length;
    }
    return index<tokens_.size();
}
bool SplitState::next(const TextServices& services,Location at,const Pulse& pulse){
    if(pulse)pulse();
    if(exhausted_)return false;
    if(!ensure(next_,services,at,pulse)){success_=false;result_={};exhausted_=true;return false;}
    result_=tokens_[next_++];success_=true;return true;
}
StringValue SplitState::token(int64_t index,const TextServices& services,Location at,const Pulse& pulse){
    if(index<1||uint64_t(index)>SIZE_MAX)throw Error(at,"Split.Token requer indice base 1 existente.",ErrorCode::Subscript);
    auto offset=size_t(index-1);if(!ensure(offset,services,at,pulse))throw Error(at,"Indice de token fora de Split.Text.",ErrorCode::Subscript);
    const auto& span=tokens_[offset];if(span.index==0&&span.length==text_.length())return text_;return text_.substr(span.index*text_.unitWidth(),span.length*text_.unitWidth());
}
Properties SplitState::snapshot(const std::string& owner)const{Properties out;for(const auto& member:{"text","delimiter","compare","value","index","length","success"})out[owner+"."+member]=get(member);return out;}
}
