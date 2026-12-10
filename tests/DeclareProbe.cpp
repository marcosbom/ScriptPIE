#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#define API extern "C" __declspec(dllexport)
#pragma pack(push,1)
struct Packed {uint8_t tag;int32_t value;};
#pragma pack(pop)
API double ProbeMixed(int32_t a,int64_t b,float c,double d,int16_t e,uint8_t f,int32_t g,double h){return a+double(b)+c+d+e+f+g+h;}
API uint32_t ProbeDword(){return 0xFFFFFFFFu;}
API uint64_t ProbeLong(uint64_t value){return value;}
API int16_t ProbeShort(int16_t value){return value;}
API uint8_t ProbeByte(uint8_t value){return value;}
API float ProbeFloat(float value){return value;}
API double ProbeDouble(double value){return value;}
API uint8_t ProbeBool(uint8_t value){return value?1:0;}
API void ProbeRef(int32_t* value){*value+=7;}
API int32_t ProbeAlias(int32_t* a,int32_t* b){*a=7;*b+=3;return a==b;}
API void ProbeArray(int32_t* values,int32_t count){for(int32_t i=0;i<count;++i)values[i]+=10;}
API void ProbeRecord(Packed* value){value->tag=77;value->value+=100;}
API const char* ProbeStringA(char* text){if(std::strlen(text)<8)return "capacity";std::strcpy(text,"retorno");SetLastError(4321);return text+2;}
API const wchar_t* ProbeStringW(wchar_t* text){if(std::wcslen(text)<8)return L"capacity";std::wcscpy(text,L"a\u00e7\u00e3o");SetLastError(8765);return text+1;}
API const char* ProbeValueA(char* text){std::strcpy(text,"mudou");return text;}
API const char* ProbeRepeatA(char* a,char* b){if(a==b)return "alias";std::strcpy(a,"primeiro");std::strcpy(b,"ultimo");return "ok";}
API const wchar_t* ProbeRepeatW(wchar_t* a,wchar_t* b){if(a==b)return L"alias";std::wcscpy(a,L"primeiro");std::wcscpy(b,L"ultimo");return L"ok";}
API const char* ProbeNull(char* text){std::strcpy(text,"mudou");return nullptr;}
API const char* ProbeAnsi(){static char text[32];WideCharToMultiByte(CP_ACP,0,L"a\u00e7\u00e3o",-1,text,sizeof(text),nullptr,nullptr);SetLastError(12345);return text;}
API const wchar_t* ProbeUnicode(){SetLastError(23456);return L"a\u00e7\u00e3o \U0001f600";}
API const char* ProbeBadPointer(){SetLastError(6543);return reinterpret_cast<const char*>(uintptr_t(1));}
API int32_t ProbeError(){SetLastError(0x80000001u);return 1;}
API void ProbeSleep(uint32_t ms){Sleep(ms);SetLastError(9876);}
API int32_t ProbeCapacityA(char* text){auto length=std::strlen(text);if(text[length]!=0)return -1;return int32_t(length);}
API int32_t ProbeCapacityW(wchar_t* text){auto length=std::wcslen(text);if(text[length]!=0)return -1;return int32_t(length*2);}

API uint32_t ProbeHeader(const void* text){uint32_t length;std::memcpy(&length,static_cast<const uint8_t*>(text)-4,4);return length;}
API uintptr_t ProbePointer(void* text){return reinterpret_cast<uintptr_t>(text);}
API uint32_t ProbeCutA(char* text){auto length=ProbeHeader(text);if(length>=3){text[0]='X';text[1]=0;text[2]='Y';}return ProbeHeader(text);}
API uint32_t ProbeCutW(wchar_t* text){auto length=ProbeHeader(text);if(length>=6){text[0]=L'X';text[1]=0;text[2]=L'Y';}return ProbeHeader(text);}

API double ProbeDateEcho(double value){SetLastError(1234);return value;}
API void ProbeDateAdvance(double* first,double* alias){*first+=1;*alias+=.25;}

API int64_t ProbeCurrencyEcho(int64_t value){SetLastError(5678);return value;}
API void ProbeCurrencyAdvance(int64_t* a,int64_t* b){*a+=1000;*b+=1;}

// Real SPX String / Object probes (UTF8, Unicode, ANSI)
struct SpxTextBox { std::string text; };
API int64_t SpxUtf8Create(){return reinterpret_cast<int64_t>(new SpxTextBox{});}
API void SpxUtf8Destroy(int64_t h){delete reinterpret_cast<SpxTextBox*>(h);}
API void SpxUtf8SetText(int64_t h,const char* s){reinterpret_cast<SpxTextBox*>(h)->text=s?s:"";}
API const char* SpxUtf8GetText(int64_t h){return reinterpret_cast<SpxTextBox*>(h)->text.c_str();}
API uint8_t SpxUtf8Contains(int64_t h,const char* needle){
    if(!needle)return 0;
    return reinterpret_cast<SpxTextBox*>(h)->text.find(needle)!=std::string::npos?1:0;
}
API const char* SpxUtf8Emoji(){return "a\xC3\xA7\xC3\xA3o \xF0\x9F\x98\x80";}
API const char* SpxUtf8Invalid(){return "\xFF\xFE";}
API const wchar_t* SpxUnicodeMutate(wchar_t* buf){
    if(!buf||std::wcslen(buf)<4)return L"short";
    buf[0]=L'O';buf[1]=L'K';buf[2]=L'!';buf[3]=L'\0';
    return buf;
}
API const wchar_t* SpxUnicodeEcho(const wchar_t* text){
    static std::wstring copy;copy=text?text:L"";return copy.c_str();
}

// Real SPX Module / Optional / Default / Singleton / spx_last_error probes
namespace {
thread_local int32_t gSpxErrCode=0;
thread_local std::string gSpxErrMsg;
}
API int32_t spx_last_error(const char** message){
    if(message)*message=gSpxErrMsg.c_str();
    const int32_t code=gSpxErrCode;
    gSpxErrCode=0;
    return code;
}
API int64_t SpxModAdd(int64_t a,int64_t b){gSpxErrCode=0;return a+b;}
API void SpxModFail(int32_t code){
    gSpxErrCode=code;
    gSpxErrMsg="Erro SPX simulado";
}
struct SpxCounter { int64_t value=0; };
API int64_t SpxCntCreate(){gSpxErrCode=0;return reinterpret_cast<int64_t>(new SpxCounter{});}
API void SpxCntDestroy(int64_t h){delete reinterpret_cast<SpxCounter*>(h);}
API int64_t SpxCntGet(int64_t h){gSpxErrCode=0;return reinterpret_cast<SpxCounter*>(h)->value;}
API void SpxCntAdd(int64_t h,int64_t delta){gSpxErrCode=0;reinterpret_cast<SpxCounter*>(h)->value+=delta;}

// Real SPX/1 Array ABI probes: zero-copy (T* data, int64_t count) + (const T** outData, int64_t* outCount)
API void SpxArrScale(int64_t* data,int64_t count,int64_t factor){
    gSpxErrCode=0;
    if(!data||count<=0)return;
    for(int64_t i=0;i<count;++i)data[i]*=factor;
}
API int64_t SpxArrSum(const int64_t* data,int64_t count){
    gSpxErrCode=0;
    int64_t total=0;
    if(data)for(int64_t i=0;i<count;++i)total+=data[i];
    return total;
}
API void SpxArrMakeLongs(int64_t n,const int64_t** outData,int64_t* outCount){
    gSpxErrCode=0;
    thread_local std::vector<int64_t> buf;
    buf.clear();
    for(int64_t i=0;i<n;++i)buf.push_back((i+1)*10);
    *outData=buf.empty()?nullptr:buf.data();
    *outCount=int64_t(buf.size());
}
API void SpxArrMakeWords(const char* prefix,const char* const** outItems,int64_t* outCount){
    gSpxErrCode=0;
    thread_local std::vector<std::string> owned;
    thread_local std::vector<const char*> ptrs;
    owned={std::string(prefix?prefix:"")+"-1",std::string(prefix?prefix:"")+"-ação"};
    ptrs={owned[0].c_str(),owned[1].c_str()};
    *outItems=ptrs.data();*outCount=int64_t(ptrs.size());
}

