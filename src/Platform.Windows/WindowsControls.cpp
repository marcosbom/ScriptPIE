#include "WindowsControls.h"
#include <windows.h>
#include <cstring>
#include <exception>
#include <optional>

namespace pie {
namespace {
constexpr UINT MessageTimeoutMs=200;
static_assert(sizeof(wchar_t)==2,"Windows UTF-16 expected");
int64_t token(HWND hwnd){return static_cast<int64_t>(reinterpret_cast<intptr_t>(hwnd));}
[[noreturn]] void badHandle(Location at){throw Error(at,"Handle de Controls invalido.",ErrorCode::BadHandle);}
[[noreturn]] void failed(const char* action,DWORD error,Location at){
    if(error==ERROR_INVALID_WINDOW_HANDLE)badHandle(at);
    throw Error(at,std::string("Controls: ")+action+" (Win32 "+std::to_string(error)+").",ErrorCode::DeviceIo);
}
HWND checkedWindow(int64_t value,Location at,DWORD* pid=nullptr){
    const auto hwnd=reinterpret_cast<HWND>(static_cast<intptr_t>(value));
    if(!value||token(hwnd)!=value||!GetWindowThreadProcessId(hwnd,pid))badHandle(at);
    return hwnd;
}
LONG_PTR windowValue(HWND hwnd,int index,Location at){
    SetLastError(ERROR_SUCCESS);
    const auto result=GetWindowLongPtrW(hwnd,index);
    if(!result&&GetLastError()!=ERROR_SUCCESS)failed("consultar controle",GetLastError(),at);
    return result;
}
HWND checkedControl(int64_t value,Location at,DWORD* pid=nullptr){
    const auto hwnd=checkedWindow(value,at,pid);
    if(!(windowValue(hwnd,GWL_STYLE,at)&WS_CHILD))badHandle(at);
    return hwnd;
}
std::wstring classOf(HWND hwnd,Location at){
    wchar_t name[256]{};
    const auto count=GetClassNameW(hwnd,name,int(sizeof(name)/sizeof(*name)));
    if(!count)failed("ler classe",GetLastError(),at);
    return {name,size_t(count)};
}
bool isClass(const std::wstring& actual,const wchar_t* expected){return CompareStringOrdinal(actual.c_str(),-1,expected,-1,TRUE)==CSTR_EQUAL;}
bool supportsText(HWND hwnd,Location at){
    const auto name=classOf(hwnd,at);
    if(isClass(name,L"Edit")||isClass(name,L"Button"))return true;
    if(!isClass(name,L"Static"))return false;
    const auto style=windowValue(hwnd,GWL_STYLE,at)&SS_TYPEMASK;
    return style==SS_LEFT||style==SS_CENTER||style==SS_RIGHT||style==SS_SIMPLE||style==SS_LEFTNOWORDWRAP;
}
std::string bytes(std::wstring_view text){return {reinterpret_cast<const char*>(text.data()),text.size()*sizeof(wchar_t)};}
int32_t idOf(HWND hwnd,Location at){
    SetLastError(ERROR_SUCCESS);
    const auto id=GetDlgCtrlID(hwnd);
    if(!id&&GetLastError()!=ERROR_SUCCESS)failed("ler ID",GetLastError(),at);
    return id;
}
struct Search {
    Location at;
    std::optional<int32_t> id;
    std::vector<int64_t> list;
    int64_t match=0;
    std::exception_ptr error;
};
BOOL CALLBACK visit(HWND hwnd,LPARAM raw){
    auto& result=*reinterpret_cast<Search*>(raw);
    try{
        if(!(windowValue(hwnd,GWL_STYLE,result.at)&WS_CHILD))return TRUE;
        if(result.id){
            if(idOf(hwnd,result.at)==*result.id){
                if(result.match)throw Error(result.at,"ID de controle ambiguo na janela.");
                result.match=token(hwnd);
            }
        }else{
            if(result.list.size()==MaxArrayElements)throw Error(result.at,"Lista de controles excede o limite de arrays.",ErrorCode::ResourceLimit);
            result.list.push_back(token(hwnd));
        }
        return TRUE;
    }catch(const Error& error){
        if(error.code==ErrorCode::BadHandle)return TRUE;
        result.error=std::current_exception();return FALSE;
    }catch(...){result.error=std::current_exception();return FALSE;}
}
Search descendants(int64_t value,std::optional<int32_t> id,Location at){
    const auto root=checkedWindow(value,at);
    Search result{at,id,{},0,{}};
    EnumChildWindows(root,visit,reinterpret_cast<LPARAM>(&result));
    if(result.error)std::rethrow_exception(result.error);
    checkedWindow(value,at);
    return result;
}
bool send(HWND hwnd,DWORD pid,UINT message,WPARAM wParam,LPARAM lParam,DWORD_PTR& result,DWORD& error){
    // Across processes, Windows marshals pointers in these system messages.
    // Within this process a timed-out window proc could still use our buffer.
    if(pid==GetCurrentProcessId()){error=ERROR_NOT_SUPPORTED;return false;}
    SetLastError(ERROR_SUCCESS);
    if(SendMessageTimeoutW(hwnd,message,wParam,lParam,SMTO_BLOCK|SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,MessageTimeoutMs,&result))return true;
    error=GetLastError();return false;
}
class WindowsControls final:public ControlService {
public:
    std::vector<int64_t> list(int64_t hwnd,Location at)const override{return descendants(hwnd,{},at).list;}
    int64_t findById(int64_t hwnd,int32_t id,Location at)const override{return descendants(hwnd,id,at).match;}
    int32_t id(int64_t hwnd,Location at)const override{return idOf(checkedControl(hwnd,at),at);}
    std::string className(int64_t hwnd,Location at)const override{return bytes(classOf(checkedControl(hwnd,at),at));}
    std::string getText(int64_t value,Location at)const override{
        DWORD pid=0;const auto hwnd=checkedControl(value,at,&pid);
        if(!supportsText(hwnd,at))failed("ler texto de classe nao suportada",ERROR_NOT_SUPPORTED,at);
        // Request one extra character so a truncated response never appears valid.
        std::wstring text(MaxControlTextUnits+2,L'\0');
        DWORD_PTR copied=0;DWORD error=0;
        if(!send(hwnd,pid,WM_GETTEXT,WPARAM(text.size()),reinterpret_cast<LPARAM>(text.data()),copied,error))failed("ler texto",error,at);
        if(copied>MaxControlTextUnits)throw Error(at,"Texto de Controls excede 32767 unidades UTF-16.",ErrorCode::StringLimit);
        text.resize(size_t(copied));return bytes(text);
    }
    bool setText(int64_t value,std::string_view utf16,Location at)const override{
        DWORD pid=0;const auto hwnd=checkedControl(value,at,&pid);
        if(!supportsText(hwnd,at))return false;
        if(utf16.size()%2)throw Error(at,"Controls recebeu UTF-16 incompleto.",ErrorCode::Encoding);
        if(utf16.size()/2>MaxControlTextUnits)throw Error(at,"Texto de Controls excede 32767 unidades UTF-16.",ErrorCode::StringLimit);
        std::wstring text(utf16.size()/2,L'\0');
        if(!utf16.empty())std::memcpy(text.data(),utf16.data(),utf16.size());
        if(text.find(L'\0')!=text.npos)throw Error(at,"Texto de Controls.SetText contem NUL.");
        DWORD_PTR result=0;DWORD error=0;
        return send(hwnd,pid,WM_SETTEXT,0,reinterpret_cast<LPARAM>(text.c_str()),result,error)&&result==TRUE;
    }
    bool click(int64_t value,Location at)const override{
        DWORD pid=0;const auto hwnd=checkedControl(value,at,&pid);
        if(!isClass(classOf(hwnd,at),L"Button")||!IsWindowEnabled(hwnd))return false;
        DWORD_PTR result=0;DWORD error=0;
        return send(hwnd,pid,BM_CLICK,0,0,result,error);
    }
};
}
std::shared_ptr<const ControlService> windowsControlService(){static const auto service=std::make_shared<WindowsControls>();return service;}
}
