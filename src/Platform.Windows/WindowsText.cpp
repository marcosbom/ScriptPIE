#include "WindowsText.h"
#include "WindowsBackend.h"

namespace pie {
namespace {
std::wstring wide(const std::string& text,Location at){
    if(text.empty())return {};
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    if(!size)throw Error(at,"Texto UTF-8 invalido.",ErrorCode::Encoding);
    std::wstring result(size,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size);return result;
}
std::string utf8(const std::wstring& text,Location at){
    if(text.empty())return {};
    int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    if(!size)throw Error(at,"Resultado Unicode invalido.",ErrorCode::Encoding);
    std::string result(size,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size,nullptr,nullptr);return result;
}
std::string changeCase(const std::string& source,bool upper,Location at){
    auto text=wide(source,at);if(text.empty())return {};
    DWORD flags=upper?LCMAP_UPPERCASE:LCMAP_LOWERCASE;
    int size=LCMapStringEx(LOCALE_NAME_USER_DEFAULT,flags,text.data(),int(text.size()),nullptr,0,nullptr,nullptr,0);
    if(!size)throw Error(at,"Falha de conversao de caixa do Windows.");
    std::wstring result(size,L'\0');if(!LCMapStringEx(LOCALE_NAME_USER_DEFAULT,flags,text.data(),int(text.size()),result.data(),size,nullptr,nullptr,0))throw Error(at,"Falha de conversao de caixa do Windows.");return utf8(result,at);
}
int compare(const std::string& left,const std::string& right,bool textual,Location at){
    auto a=wide(left,at),b=wide(right,at);
    if(a.empty()||b.empty())return a.empty()?(b.empty()?0:-1):1;
    int result=textual?CompareStringEx(LOCALE_NAME_USER_DEFAULT,NORM_IGNORECASE,a.data(),int(a.size()),b.data(),int(b.size()),nullptr,nullptr,0):CompareStringOrdinal(a.data(),int(a.size()),b.data(),int(b.size()),FALSE);
    if(!result)throw Error(at,"Falha de comparacao textual do Windows.");
    return result-CSTR_EQUAL;
}
TextMatch find(const std::string& source,const std::string& pattern,bool reverse,Location at){
    auto text=wide(source,at),needle=wide(pattern,at);if(text.empty()||needle.empty())return {};
    int length=0;SetLastError(ERROR_SUCCESS);
    int index=FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,NORM_IGNORECASE|(reverse?FIND_FROMEND:FIND_FROMSTART),text.data(),int(text.size()),needle.data(),int(needle.size()),&length,nullptr,nullptr,0);
    if(index<0){if(GetLastError()!=ERROR_SUCCESS)throw Error(at,"Falha de busca textual do Windows.");return {};}
    if(length<=0){
        // BASIC searches require actual consumed text, including an explicitly present ignorable character.
        auto literal=reverse?text.rfind(needle):text.find(needle);
        if(literal==std::wstring::npos)return {};
        index=int(literal);length=int(needle.size());
    }
    return {index,length};
}
}
TextServices windowsTextServices(){
    // Resolve locale tables before entering the cooperatively timed script cycle.
    changeCase("a",true,{});compare("a","b",true,{});find("abc","b",false,{});
    return {changeCase,compare,find};
}
TextServices WindowsBackend::textServices()const{return windowsTextServices();}
}
