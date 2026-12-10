#include "DialogService.h"
#include <algorithm>
#include <cctype>
#include <map>

namespace pie {
namespace {
std::string foldAscii(std::string_view s){
    std::string out;out.reserve(s.size());
    for(unsigned char c:s)out.push_back(char(std::tolower(c)));
    return out;
}
bool isMaskToken(char c){
    return c=='9'||c=='#'||c=='A'||c=='L'||c=='?';
}
bool isMaskRequired(char c){
    return c=='9'||c=='A'||c=='L'||c=='?';
}
bool matchesMaskChar(char token,unsigned char ch){
    if(token=='9'||token=='#')return std::isdigit(ch)!=0;
    if(token=='A')return std::isalpha(ch)!=0;
    if(token=='L')return std::isalnum(ch)!=0;
    if(token=='?')return ch>=32&&ch!=127;
    return false;
}
int daysInMonth(int year,int month){
    static const int days[12]{31,28,31,30,31,30,31,31,30,31,30,31};
    if(month<1||month>12)return 0;
    if(month==2&&((year%4==0&&year%100!=0)||year%400==0))return 29;
    return days[month-1];
}
}

std::optional<int64_t> dialogConstant(std::string_view name){
    static const std::map<std::string_view,int64_t> table{
        {"dialogbuttons.ok",int64_t(DialogButtons::Ok)},
        {"dialogbuttons.okcancel",int64_t(DialogButtons::OkCancel)},
        {"dialogbuttons.yesno",int64_t(DialogButtons::YesNo)},
        {"dialogbuttons.yesnocancel",int64_t(DialogButtons::YesNoCancel)},
        {"dialogbuttons.retrycancel",int64_t(DialogButtons::RetryCancel)},
        {"dialogicon.none",int64_t(DialogIcon::None)},
        {"dialogicon.info",int64_t(DialogIcon::Info)},
        {"dialogicon.question",int64_t(DialogIcon::Question)},
        {"dialogicon.warning",int64_t(DialogIcon::Warning)},
        {"dialogicon.error",int64_t(DialogIcon::Error)},
        {"dialogresult.none",int64_t(DialogResult::None)},
        {"dialogresult.ok",int64_t(DialogResult::Ok)},
        {"dialogresult.cancel",int64_t(DialogResult::Cancel)},
        {"dialogresult.yes",int64_t(DialogResult::Yes)},
        {"dialogresult.no",int64_t(DialogResult::No)},
        {"dialogresult.retry",int64_t(DialogResult::Retry)},
        {"dialoginputmode.text",int64_t(DialogInputMode::Text)},
        {"dialoginputmode.password",int64_t(DialogInputMode::Password)},
        {"dialoginputmode.combo",int64_t(DialogInputMode::Combo)},
        {"dialoginputmode.combolist",int64_t(DialogInputMode::ComboList)},
        {"dialoginputmode.list",int64_t(DialogInputMode::List)},
        {"dialogvalidation.none",int64_t(DialogValidation::None)},
        {"dialogvalidation.date",int64_t(DialogValidation::Date)},
        {"dialogvalidation.number",int64_t(DialogValidation::Number)}
    };
    auto it=table.find(name);
    return it==table.end()?std::optional<int64_t>{}:it->second;
}

const DialogPropertyInfo* dialogProperty(std::string_view name){
    static const std::map<std::string_view,DialogPropertyInfo> table{
        {"dialog.running",{"boolean",false}},
        {"dialog.done",{"boolean",false}},
        {"dialog.accepted",{"boolean",false}},
        {"dialog.result",{"long",false}},
        {"dialog.text",{"string",false}},
        {"dialog.rawtext",{"string",false}},
        {"dialog.selectedindex",{"long",false}},
        {"dialog.colorvalue",{"uinteger",false}},
        {"dialog.itemcount",{"long",false}},
        {"dialog.inputmode",{"long",true}},
        {"dialog.validation",{"long",true}},
        {"dialog.autocomplete",{"boolean",true}},
        {"dialog.mask",{"string",true}}
    };
    auto it=table.find(name);
    return it==table.end()?nullptr:&it->second;
}

// Argument kind codes: 's'=string, 'i'=integer, 'u'=color/integer, 'I'=string or string()
const DialogSignature* dialogSignature(std::string_view name){
    static const std::map<std::string_view,DialogSignature> table{
        {"dialog.message",{"long","ssii",1}},
        {"dialog.openfile",{"string","sss",0}},
        {"dialog.savefile",{"string","sss",0}},
        {"dialog.selectfolder",{"string","ss",0}},
        {"dialog.color",{"uinteger","u",0}},
        {"dialog.input",{"string","ssss",1}},
        {"dialog.startmessage",{"boolean","ssii",1}},
        {"dialog.startopenfile",{"boolean","sss",0}},
        {"dialog.startsavefile",{"boolean","sss",0}},
        {"dialog.startselectfolder",{"boolean","ss",0}},
        {"dialog.startcolor",{"boolean","u",0}},
        {"dialog.startinput",{"boolean","ssss",1}},
        {"dialog.cancel",{"void","",0}},
        {"dialog.reset",{"void","",0}},
        {"dialog.clearitems",{"void","",0}},
        {"dialog.additem",{"void","s",1}},
        {"dialog.setitems",{"void","I",1}}
    };
    auto it=table.find(name);
    return it==table.end()?nullptr:&it->second;
}

void dialogParseMaskSpec(std::string_view spec,DialogValidation fallbackValidation,std::string& outMask,DialogValidation& outValidation){
    outValidation=fallbackValidation;
    outMask.assign(spec.begin(),spec.end());
    auto trim=[](std::string_view v){
        while(!v.empty()&&std::isspace(static_cast<unsigned char>(v.front())))v.remove_prefix(1);
        while(!v.empty()&&std::isspace(static_cast<unsigned char>(v.back())))v.remove_suffix(1);
        return v;
    };
    auto trimmed=trim(spec);
    auto semi=trimmed.find(';');
    if(semi!=std::string_view::npos){
        auto tag=foldAscii(trim(trimmed.substr(0,semi)));
        auto rest=trim(trimmed.substr(semi+1));
        if(tag=="data"||tag=="date"){outValidation=DialogValidation::Date;outMask.assign(rest.begin(),rest.end());}
        else if(tag=="num"||tag=="number"||tag=="numero"){outValidation=DialogValidation::Number;outMask.assign(rest.begin(),rest.end());}
    }else{
        auto tag=foldAscii(trimmed);
        if(tag=="data"||tag=="date"){outValidation=DialogValidation::Date;outMask.clear();}
        else if(tag=="num"||tag=="number"||tag=="numero"){outValidation=DialogValidation::Number;outMask.clear();}
    }
    if(outValidation==DialogValidation::Date&&outMask.empty())outMask="99/99/9999";
}

DialogMaskResult dialogApplyMask(std::string_view input,std::string_view mask){
    DialogMaskResult res;
    if(mask.empty()){
        res.formatted.assign(input.begin(),input.end());
        res.raw=res.formatted;
        res.complete=true;
        return res;
    }
    size_t inPos=0;
    std::string pendingLiterals;
    bool allRequiredFilled=true;
    for(size_t m=0;m<mask.size();++m){
        const char token=mask[m];
        if(!isMaskToken(token)){
            pendingLiterals.push_back(token);
            if(inPos<input.size()&&input[inPos]==token)++inPos;
            continue;
        }
        bool matched=false;
        while(inPos<input.size()){
            unsigned char ch=static_cast<unsigned char>(input[inPos++]);
            if(matchesMaskChar(token,ch)){
                res.formatted+=pendingLiterals;
                pendingLiterals.clear();
                res.formatted.push_back(char(ch));
                res.raw.push_back(char(ch));
                matched=true;
                break;
            }
        }
        if(!matched){
            if(isMaskRequired(token))allRequiredFilled=false;
            // Check if any remaining slots are required.
            for(size_t k=m+1;k<mask.size();++k){
                if(isMaskRequired(mask[k])){allRequiredFilled=false;break;}
            }
            break;
        }
    }
    if(allRequiredFilled&&!pendingLiterals.empty()&&!res.raw.empty())res.formatted+=pendingLiterals;
    res.complete=allRequiredFilled;
    return res;
}

bool dialogValidateInput(std::string_view formatted,std::string_view raw,std::string_view mask,DialogValidation validation,std::string& errorUtf8){
    std::string maskedText,maskedRaw;
    if(!mask.empty()){
        auto applied=dialogApplyMask(formatted,mask);
        if(!applied.complete){
            errorUtf8="Preencha a mascara: "+std::string(mask);
            return false;
        }
        maskedText=std::move(applied.formatted);
        maskedRaw=std::move(applied.raw);
        formatted=maskedText;
        raw=maskedRaw;
    }
    if(validation==DialogValidation::Date){
        // Extract numeric parts separated by non-digits
        std::vector<int> parts;
        std::vector<int> lengths;
        size_t i=0;
        while(i<formatted.size()){
            while(i<formatted.size()&&!std::isdigit(static_cast<unsigned char>(formatted[i])))++i;
            if(i>=formatted.size())break;
            size_t start=i;
            int val=0;
            while(i<formatted.size()&&std::isdigit(static_cast<unsigned char>(formatted[i]))){
                if(i-start<6)val=val*10+(formatted[i]-'0');
                ++i;
            }
            parts.push_back(val);
            lengths.push_back(int(i-start));
        }
        if(parts.size()!=3){errorUtf8="Data invalida.";return false;}
        int day=0,month=0,year=0;
        const bool yearFirst=(mask.size()>=4&&mask.substr(0,4)=="9999")||lengths[0]==4;
        if(yearFirst){year=parts[0];month=parts[1];day=parts[2];}
        else{day=parts[0];month=parts[1];year=parts[2];}
        if(year<1||year>9999||month<1||month>12||day<1||day>daysInMonth(year,month)){
            errorUtf8="Data invalida.";
            return false;
        }
        errorUtf8.clear();
        return true;
    }
    if(validation==DialogValidation::Number){
        std::string_view text=formatted;
        while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.front())))text.remove_prefix(1);
        while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.back())))text.remove_suffix(1);
        if(text.empty()){errorUtf8="Digite um numero valido.";return false;}
        size_t pos=0;
        if(text[pos]=='+'||text[pos]=='-')++pos;
        bool hasDigit=false,hasSep=false;
        for(;pos<text.size();++pos){
            unsigned char ch=static_cast<unsigned char>(text[pos]);
            if(std::isdigit(ch)){hasDigit=true;}
            else if((ch=='.'||ch==',')&&!hasSep){hasSep=true;}
            else{errorUtf8="Digite um numero valido.";return false;}
        }
        if(!hasDigit){errorUtf8="Digite um numero valido.";return false;}
        errorUtf8.clear();
        return true;
    }
    (void)raw;
    errorUtf8.clear();
    return true;
}

int dialogFindAutoComplete(const std::vector<std::string>& items,std::string_view prefix){
    if(prefix.empty())return -1;
    auto needle=foldAscii(prefix);
    for(size_t i=0;i<items.size();++i){
        auto hay=foldAscii(items[i]);
        if(hay.size()>=needle.size()&&hay.compare(0,needle.size(),needle)==0)return int(i);
    }
    return -1;
}

std::vector<int> dialogFilterItems(const std::vector<std::string>& items,std::string_view query){
    std::vector<int> indices;
    auto needle=foldAscii(query);
    for(size_t i=0;i<items.size();++i){
        if(needle.empty()||foldAscii(items[i]).find(needle)!=std::string::npos)indices.push_back(int(i));
    }
    return indices;
}

void DialogState::resetConfig(){
    inputMode=DialogInputMode::Text;
    validation=DialogValidation::None;
    autoComplete=true;
    mask.clear();
    items.clear();
}

void DialogState::applyOutcome(const DialogOutcome& out){
    running=false;
    accepted=out.accepted;
    result=out.result;
    text=out.text;
    rawText=out.rawText;
    selectedIndex=out.selectedIndex;
    colorValue=out.colorValue;
}
}
