#include "WindowsDesktop.h"
#include <windows.h>
#include <exception>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>

namespace pie {
namespace {
int64_t token(HWND hwnd){return static_cast<int64_t>(reinterpret_cast<intptr_t>(hwnd));}
HWND window(int64_t token){return reinterpret_cast<HWND>(static_cast<intptr_t>(token));}
[[noreturn]] void failed(const char* action,Location at){
    const auto error=GetLastError();
    if(error==ERROR_INVALID_WINDOW_HANDLE)throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
    throw Error(at,std::string("Windows: ")+action+" (Win32 "+std::to_string(error)+").",ErrorCode::DeviceIo);
}
std::wstring caption(HWND hwnd,Location at){
    SetLastError(ERROR_SUCCESS);
    const auto length=GetWindowTextLengthW(hwnd);
    if(length==0&&GetLastError()!=ERROR_SUCCESS)failed("consultar titulo",at);
    if(length>32767)throw Error(at,"Titulo de janela excede 32767 unidades Unicode.",ErrorCode::StringLimit);
    std::wstring buffer(size_t(length)+1,L'\0');
    SetLastError(ERROR_SUCCESS);
    const auto copied=GetWindowTextW(hwnd,buffer.data(),int(buffer.size()));
    if(copied==0&&GetLastError()!=ERROR_SUCCESS)failed("ler titulo",at);
    buffer.resize(size_t(copied));return buffer;
}
bool contains(std::wstring_view value,std::wstring_view needle){
    if(needle.empty())return true;
    if(needle.size()>value.size())return false;
    for(size_t i=0;i<=value.size()-needle.size();++i)
        if(CompareStringOrdinal(value.data()+i,int(needle.size()),needle.data(),int(needle.size()),TRUE)==CSTR_EQUAL)return true;
    return false;
}
struct Search {
    std::wstring query;
    DWORD pid;
    bool first;
    Location at;
    std::vector<int64_t> found;
    std::exception_ptr error;
};
BOOL CALLBACK visit(HWND hwnd,LPARAM raw){
    auto& search=*reinterpret_cast<Search*>(raw);
    try{
        if(!IsWindowVisible(hwnd))return TRUE;
        DWORD pid=0;if(!GetWindowThreadProcessId(hwnd,&pid))return TRUE;
        if(search.pid&&search.pid!=pid)return TRUE;
        if(!search.query.empty()){
            try{if(!contains(caption(hwnd,search.at),search.query))return TRUE;}
            catch(const Error& error){if(error.code==ErrorCode::BadHandle||error.code==ErrorCode::StringLimit)return TRUE;throw;}
        }
        if(search.found.size()==MaxArrayElements)throw Error(search.at,"Lista de janelas excede o limite de arrays.",ErrorCode::ResourceLimit);
        search.found.push_back(token(hwnd));
        return search.first?FALSE:TRUE;
    }catch(...){search.error=std::current_exception();return FALSE;}
}
struct SavedStyle {LONG style=0,exStyle=0;};
constexpr LONG BorderlessStyleMask=WS_CAPTION|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU;
constexpr LONG BorderlessExStyleMask=WS_EX_DLGMODALFRAME|WS_EX_CLIENTEDGE|WS_EX_STATICEDGE|WS_EX_WINDOWEDGE;
WindowRect checkedRect(const RECT& r,Location at){
    const auto width=int64_t(r.right)-r.left,height=int64_t(r.bottom)-r.top;
    if(width<0||height<0||width>std::numeric_limits<int32_t>::max()||height>std::numeric_limits<int32_t>::max())
        throw Error(at,"Dimensoes da janela fora da faixa.",ErrorCode::Overflow);
    return {int32_t(r.left),int32_t(r.top),int32_t(width),int32_t(height)};
}
class WindowsDesktop final:public WindowService {
    mutable std::mutex styleMutex_;
    mutable std::map<int64_t,SavedStyle> savedStyles_;
public:
    int64_t active()const override{return token(GetForegroundWindow());}
    bool exists(int64_t hwnd)const override{return IsWindow(window(hwnd))!=FALSE;}
    std::vector<int64_t> find(std::string_view query,uint32_t pid,bool first,Location at)const override{
        static_assert(sizeof(wchar_t)==2,"Windows UTF-16 expected");
        if(query.size()%2)throw Error(at,"Trecho Windows UTF-16 incompleto.",ErrorCode::Encoding);
        std::wstring text(query.size()/sizeof(wchar_t),L'\0');
        if(!query.empty())std::memcpy(text.data(),query.data(),query.size());
        Search search{std::move(text),pid,first,at,{},{}};
        SetLastError(ERROR_SUCCESS);
        const auto enumerated=EnumWindows(visit,reinterpret_cast<LPARAM>(&search));
        if(search.error)std::rethrow_exception(search.error);
        if(!enumerated&&!(first&&!search.found.empty()))failed("enumerar janelas",at);
        return std::move(search.found);
    }
    std::string title(int64_t hwnd,Location at)const override{
        auto value=caption(window(hwnd),at);
        return {reinterpret_cast<const char*>(value.data()),value.size()*sizeof(wchar_t)};
    }
    uint32_t processId(int64_t hwnd,Location at)const override{
        DWORD pid=0;
        if(!GetWindowThreadProcessId(window(hwnd),&pid))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        return pid;
    }
    WindowRect rect(int64_t hwnd,Location at)const override{
        RECT r{};if(!GetWindowRect(window(hwnd),&r))failed("obter retangulo",at);
        return checkedRect(r,at);
    }
    WindowRect clientRect(int64_t hwnd,Location at)const override{
        const auto target=window(hwnd);
        RECT r{};if(!GetClientRect(target,&r))failed("obter area cliente",at);
        POINT origin{r.left,r.top};
        if(!ClientToScreen(target,&origin))failed("converter area cliente",at);
        RECT screen{origin.x,origin.y,origin.x+(r.right-r.left),origin.y+(r.bottom-r.top)};
        return checkedRect(screen,at);
    }
    WindowRect monitorRect(int64_t hwnd,Location at)const override{
        HMONITOR monitor=hwnd?MonitorFromWindow(window(hwnd),MONITOR_DEFAULTTONEAREST)
            :MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY);
        if(!monitor)failed("localizar monitor",at);
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfoW(monitor,&info))failed("consultar monitor",at);
        return checkedRect(info.rcMonitor,at);
    }
    bool activate(int64_t hwnd,Location)const override{
        const auto target=window(hwnd);
        if(GetForegroundWindow()!=target)SetForegroundWindow(target);
        return GetForegroundWindow()==target;
    }
    bool move(int64_t hwnd,WindowRect r,Location)const override{
        return SetWindowPos(window(hwnd),nullptr,r.x,r.y,r.width,r.height,
            SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS)!=FALSE;
    }
    bool setBorderless(int64_t hwnd,bool enabled,Location at)const override{
        const auto target=window(hwnd);
        if(!IsWindow(target))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        SetLastError(ERROR_SUCCESS);
        const LONG currentStyle=GetWindowLongW(target,GWL_STYLE);
        if(!currentStyle&&GetLastError()!=ERROR_SUCCESS)failed("ler estilo da janela",at);
        SetLastError(ERROR_SUCCESS);
        const LONG currentExStyle=GetWindowLongW(target,GWL_EXSTYLE);
        if(!currentExStyle&&GetLastError()!=ERROR_SUCCESS)failed("ler estilo estendido da janela",at);
        LONG nextStyle=currentStyle,nextExStyle=currentExStyle;
        {
            std::lock_guard lock(styleMutex_);
            for(auto it=savedStyles_.begin();it!=savedStyles_.end();)
                if(!IsWindow(window(it->first)))it=savedStyles_.erase(it);else ++it;
            if(enabled){
                savedStyles_.try_emplace(hwnd,SavedStyle{currentStyle,currentExStyle});
                nextStyle=currentStyle&~BorderlessStyleMask;
                nextExStyle=currentExStyle&~BorderlessExStyleMask;
            }else{
                if(const auto found=savedStyles_.find(hwnd);found!=savedStyles_.end()){
                    nextStyle=(currentStyle&~BorderlessStyleMask)|(found->second.style&BorderlessStyleMask);
                    nextExStyle=(currentExStyle&~BorderlessExStyleMask)|(found->second.exStyle&BorderlessExStyleMask);
                    savedStyles_.erase(found);
                }else{
                    nextStyle=currentStyle|WS_OVERLAPPEDWINDOW;
                }
            }
        }
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongW(target,GWL_STYLE,nextStyle)&&GetLastError()!=ERROR_SUCCESS)return false;
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongW(target,GWL_EXSTYLE,nextExStyle)&&GetLastError()!=ERROR_SUCCESS)return false;
        return SetWindowPos(target,nullptr,0,0,0,0,
            SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE)!=FALSE;
    }
    bool setTopMost(int64_t hwnd,bool enabled,Location at)const override{
        const auto target=window(hwnd);
        if(!IsWindow(target))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        return SetWindowPos(target,enabled?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
            SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)!=FALSE;
    }
    uint32_t style(int64_t hwnd,bool extended,Location at)const override{
        const auto target=window(hwnd);
        SetLastError(ERROR_SUCCESS);
        const LONG value=GetWindowLongW(target,extended?GWL_EXSTYLE:GWL_STYLE);
        if(!value&&GetLastError()!=ERROR_SUCCESS)failed("ler estilo da janela",at);
        return uint32_t(value);
    }
    bool setStyle(int64_t hwnd,bool extended,uint32_t value,Location at)const override{
        const auto target=window(hwnd);
        if(!IsWindow(target))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongW(target,extended?GWL_EXSTYLE:GWL_STYLE,LONG(value))&&GetLastError()!=ERROR_SUCCESS)return false;
        return SetWindowPos(target,nullptr,0,0,0,0,
            SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE)!=FALSE;
    }
    bool setState(int64_t hwnd,WindowState state,Location at)const override{
        const auto target=window(hwnd);
        if(!IsWindow(target))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        int cmd=SW_SHOW;
        switch(state){
        case WindowState::Hide:cmd=SW_HIDE;break;
        case WindowState::Show:cmd=SW_SHOW;break;
        case WindowState::Minimize:cmd=SW_MINIMIZE;break;
        case WindowState::Maximize:cmd=SW_MAXIMIZE;break;
        case WindowState::Restore:cmd=SW_RESTORE;break;
        }
        if(GetWindowThreadProcessId(target,nullptr)==GetCurrentThreadId()){
            ShowWindow(target,cmd);return IsWindow(target)!=FALSE;
        }
        return ShowWindowAsync(target,cmd)!=FALSE;
    }
    bool setOpacity(int64_t hwnd,uint8_t alpha,Location at)const override{
        const auto target=window(hwnd);
        if(!IsWindow(target))throw Error(at,"Handle de janela invalido.",ErrorCode::BadHandle);
        SetLastError(ERROR_SUCCESS);
        const LONG ex=GetWindowLongW(target,GWL_EXSTYLE);
        if(!ex&&GetLastError()!=ERROR_SUCCESS)failed("ler estilo estendido da janela",at);
        if((ex&WS_EX_LAYERED)==0){
            SetLastError(ERROR_SUCCESS);
            if(!SetWindowLongW(target,GWL_EXSTYLE,ex|WS_EX_LAYERED)&&GetLastError()!=ERROR_SUCCESS)return false;
        }
        return SetLayeredWindowAttributes(target,0,BYTE(alpha),LWA_ALPHA)!=FALSE;
    }
};
}
std::shared_ptr<const WindowService> windowsWindowService(){static const auto service=std::make_shared<WindowsDesktop>();return service;}
}
