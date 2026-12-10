#include "Format.h"
#include "Date.h"
#include "Currency.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <charconv>
#include <cmath>
namespace pie::detail {
namespace {
struct Work {
    Location at;const std::function<void()>& pulse;size_t steps=0;
    void check()const{if(pulse)pulse();}void step(){if((++steps&127)==0)check();}
    [[noreturn]] void invalid()const{throw Error(at,"Mascara Format invalida ou nao suportada.");}
    void add(std::string& out,const std::string& s){if(s.size()>4*1024*1024-out.size())throw Error(at,"Format excede o limite de String.",ErrorCode::StringLimit);out+=s;step();}
};
struct Token {char c;bool literal=false;};
using Tokens=std::vector<Token>;
std::vector<Tokens> scan(const std::string& mask,Work& work){
    std::vector<Tokens> out(1);char quote=0;
    for(size_t i=0;i<mask.size();++i){work.step();char c=mask[i];
        if(c=='\\'){if(++i==mask.size())work.invalid();out.back().push_back({mask[i],true});continue;}
        if(quote){if(c==quote){if(i+1<mask.size()&&mask[i+1]==quote){out.back().push_back({c,true});++i;}else quote=0;}else out.back().push_back({c,true});continue;}
        if(c=='\''||c=='"'){quote=c;continue;}if(c==';'){if(out.size()==3)work.invalid();out.emplace_back();continue;}out.back().push_back({c,false});
    }
    if(quote)work.invalid();
    return out;
}
std::string padded(int n,size_t width){auto s=std::to_string(n);if(s.size()<width)s.insert(0,width-s.size(),'0');return s;}
std::string dateFormat(DateValue value,const std::vector<Tokens>& sections,Work& work){
    if(sections.size()!=1)work.invalid();
    auto date=dateParts(value,work.at);const auto& mask=sections[0];std::string out;
    for(size_t i=0;i<mask.size();){work.step();auto token=mask[i];char c=token.c;if(token.literal){work.add(out,std::string(1,c));++i;continue;}
        if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(c=='d'||c=='m'||c=='y'||c=='h'||c=='n'||c=='s'||c=='f'){
            size_t end=i+1;while(end<mask.size()&&!mask[end].literal){char next=mask[end].c;if(next>='A'&&next<='Z')next=char(next-'A'+'a');if(next!=c)break;++end;work.step();}auto count=end-i;std::string part;
            if(c=='y'){if(count==4)part=padded(date.year,4);else if(count==2)part=padded(date.year%100,2);else work.invalid();}
            else if(c=='f'){if(count>3)work.invalid();part=padded(date.millisecond,3).substr(0,count);}
            else{if(count>2)work.invalid();int n=c=='d'?date.day:c=='m'?date.month:c=='h'?date.hour:c=='n'?date.minute:date.second;part=padded(n,count==2?2:1);}
            work.add(out,part);i=end;continue;
        }
        if((c>='a'&&c<='z')||c=='#')work.invalid();
        work.add(out,std::string(1,token.c));++i;
    }
    return out;
}
bool placeholder(const Token& token){return !token.literal&&(token.c=='0'||token.c=='#');}
std::string shortest(const Value& value,const std::string& type,Work& work){
    if(auto p=std::get_if<CurrencyValue>(&value))return currencyText(*p);
    if(auto p=std::get_if<int64_t>(&value))return std::to_string(*p);
    if(auto p=std::get_if<uint64_t>(&value))return std::to_string(*p);
    auto p=std::get_if<double>(&value);if(!p)throw Error(work.at,"Format numerico requer numero.",ErrorCode::TypeMismatch);if(!std::isfinite(*p))throw Error(work.at,"Format requer numero finito.",ErrorCode::Overflow);
    char buffer[128];std::to_chars_result converted;
    if(type=="float")converted=std::to_chars(buffer,buffer+sizeof(buffer),float(*p));else converted=std::to_chars(buffer,buffer+sizeof(buffer),*p);
    if(converted.ec!=std::errc())work.invalid();
    return std::string(buffer,converted.ptr);
}
std::pair<std::string,std::string> rounded(const std::string& token,size_t places,int scale,Work& work){
    std::string digits;size_t i=0;if(token[i]=='-'||token[i]=='+')++i;int before=0;bool fraction=false;
    while(i<token.size()&&token[i]!='e'&&token[i]!='E'){work.step();if(token[i]=='.')fraction=true;else{digits+=token[i];if(!fraction)++before;}++i;}
    int exponent=0;if(i<token.size()){++i;bool minus=false;if(token[i]=='-'||token[i]=='+')minus=token[i++]=='-';while(i<token.size()){work.step();exponent=exponent*10+token[i++]-'0';}if(minus)exponent=-exponent;}
    int point=before+exponent+scale;std::string integer,frac;
    if(point<=0){integer="0";frac.assign(size_t(-point),'0');frac+=digits;}else{integer=digits.substr(0,size_t(point));if(integer.size()<size_t(point))integer.append(size_t(point)-integer.size(),'0');if(size_t(point)<digits.size())frac=digits.substr(size_t(point));}
    bool up=frac.size()>places&&frac[places]>='5';frac.resize(places,'0');std::string all=integer+frac;
    if(up){size_t p=all.size();while(p&&all[p-1]=='9'){work.step();all[--p]='0';}if(p)++all[p-1];else all.insert(all.begin(),'1');}
    integer=all.substr(0,all.size()-places);frac=all.substr(all.size()-places);auto first=integer.find_first_not_of('0');integer=first==std::string::npos?"0":integer.substr(first);return {integer,frac};
}
std::string numericFormat(const Value& value,const std::string& type,const std::vector<Tokens>& sections,Work& work){
    auto token=shortest(value,type,work);bool negative=token[0]=='-';bool zero=std::get_if<CurrencyValue>(&value)?std::get<CurrencyValue>(value).scaled==0:std::get_if<int64_t>(&value)?std::get<int64_t>(value)==0:std::get<double>(value)==0;
    size_t selected=zero&&sections.size()==3?2:negative&&!zero&&sections.size()>1?1:0;const auto& mask=sections[selected];bool sign=negative&&!zero&&sections.size()==1;
    size_t first=0;while(first<mask.size()&&!placeholder(mask[first])){++first;work.step();}if(first==mask.size()){std::string literal;for(auto t:mask)work.add(literal,std::string(1,t.c));return literal;}
    size_t last=mask.size();while(last>first&&!placeholder(mask[last-1]))--last;
    // A trailing decimal marker is permitted, e.g. #.###, for grouped integers.
    if(last<mask.size()&&!mask[last].literal&&(mask[last].c=='.'||mask[last].c==','))++last;
    std::string pattern;size_t dots=0,commas=0,point=std::string::npos;int percent=0;
    for(auto t:mask)if(!t.literal&&t.c=='%')++percent;
    if(percent>1)work.invalid();
    for(size_t i=first;i<last;++i){work.step();auto t=mask[i];if(t.literal||(t.c!='0'&&t.c!='#'&&t.c!='.'&&t.c!=','))work.invalid();pattern+=t.c;if(t.c=='.')++dots;if(t.c==',')++commas;}
    char decimal=0,group=0;
    if(dots&&commas){point=pattern.find_last_of(".,");decimal=pattern[point];group=decimal=='.'?',':'.';if((decimal=='.'?dots:commas)!=1)work.invalid();}
    else if(dots||commas){char sep=dots?'.':',';auto count=dots+commas;auto at=pattern.find(sep);auto tail=pattern.substr(at+1);bool grouped=count>1||(pattern[0]=='#'&&tail.size()==3&&tail.find('#')!=std::string::npos);if(grouped)group=sep;else{point=at;decimal=sep;}}
    std::string intPattern=pattern.substr(0,point),fracPattern=point==std::string::npos?"":pattern.substr(point+1);size_t minInteger=0,minPlaces=0;
    if(intPattern.empty()||fracPattern.size()>30)work.invalid();
    size_t run=0,groups=0;
    for(char c:intPattern){work.step();if(c==group&&group){if(!run||(groups&&run!=3))work.invalid();++groups;run=0;}else if(c=='0'||c=='#'){++run;if(c=='0')++minInteger;}else work.invalid();}if(!run||(groups&&run!=3))work.invalid();
    for(size_t i=0;i<fracPattern.size();++i){work.step();if(fracPattern[i]!='0'&&fracPattern[i]!='#')work.invalid();if(fracPattern[i]=='0')minPlaces=i+1;}
    auto result=rounded(token,fracPattern.size(),percent?2:0,work);bool roundedZero=result.first=="0"&&result.second.find_first_not_of('0')==std::string::npos;
    if(result.first.size()<minInteger)result.first.insert(0,minInteger-result.first.size(),'0');
    if(group){std::string grouped;grouped.reserve(result.first.size()+result.first.size()/3);for(size_t i=0;i<result.first.size();++i){work.step();if(i&&(result.first.size()-i)%3==0)grouped+=group;grouped+=result.first[i];}result.first=std::move(grouped);}
    while(result.second.size()>minPlaces&&result.second.back()=='0')result.second.pop_back();
    std::string out;if(sign&&!roundedZero)out+='-';for(size_t i=0;i<first;++i)work.add(out,std::string(1,mask[i].c));work.add(out,result.first);if(!result.second.empty()){work.add(out,std::string(1,decimal));work.add(out,result.second);}for(size_t i=last;i<mask.size();++i)work.add(out,std::string(1,mask[i].c));return out;
}
}
StringValue formatValue(const Value& value,const std::string& type,const StringValue& mask,StringCode code,Location at,const std::function<void()>& pulse){
    Work work{at,pulse};work.check();auto source=stringToUtf8(mask,code,at);auto sections=scan(source,work);std::string out;
    if(auto date=std::get_if<DateValue>(&value))out=dateFormat(*date,sections,work);
    else if(std::holds_alternative<CurrencyValue>(value)||std::holds_alternative<int64_t>(value)||std::holds_alternative<double>(value))out=numericFormat(value,type,sections,work);
    else throw Error(at,"Format requer Date ou numero.",ErrorCode::TypeMismatch);
    work.check();auto result=encodeString(out,code,at);work.check();return result;
}
}
