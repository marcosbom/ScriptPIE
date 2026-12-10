#include "WindowsGui.h"
#include "WindowsImage.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pie {
namespace {
constexpr UINT WM_PIE_RUN=WM_APP+101;
constexpr wchar_t DispatcherClass[]=L"ScriptPIE.GuiDispatcher";
constexpr wchar_t WindowClass[]=L"ScriptPIE.GuiWindow";
constexpr wchar_t CanvasClass[]=L"ScriptPIE.GuiCanvas";
constexpr wchar_t ControlSubProp[]=L"ScriptPIE.CtrlSub";

std::wstring utf8ToWide(const std::string& utf8){
    if(utf8.empty())return {};
    int needed=MultiByteToWideChar(CP_UTF8,0,utf8.data(),int(utf8.size()),nullptr,0);
    if(needed<=0)return {};
    std::wstring out(size_t(needed),L'\0');
    MultiByteToWideChar(CP_UTF8,0,utf8.data(),int(utf8.size()),out.data(),needed);
    return out;
}
std::string wideToUtf8(const std::wstring& wide){
    if(wide.empty())return {};
    int needed=WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr);
    if(needed<=0)return {};
    std::string out(size_t(needed),'\0');
    WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),out.data(),needed,nullptr,nullptr);
    return out;
}
std::string toCrlf(const std::string& text){
    std::string out;
    out.reserve(text.size()+16);
    for(size_t i=0;i<text.size();++i){
        if(text[i]=='\n'&&(i==0||text[i-1]!='\r'))out.push_back('\r');
        out.push_back(text[i]);
    }
    return out;
}
std::string asciiLower(std::string s){
    for(char& c:s)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    return s;
}
void trackHoverLeave(HWND hwnd){
    TRACKMOUSEEVENT tme{};
    tme.cbSize=sizeof(tme);
    tme.dwFlags=TME_LEAVE;
    tme.hwndTrack=hwnd;
    TrackMouseEvent(&tme);
}
COLORREF argbToColorRef(uint32_t argb){
    return RGB((argb>>16)&0xFFu,(argb>>8)&0xFFu,argb&0xFFu);
}
HFONT createControlFont(const std::string& fontName,int64_t fontSize,bool bold,bool italic,bool crispKeyed=false){
    std::wstring face=utf8ToWide(fontName.empty()?std::string("Segoe UI"):fontName);
    int pt=int(std::clamp<int64_t>(fontSize,4,240));
    int height=-MulDiv(pt,96,72);
    return CreateFontW(height,0,0,0,bold?FW_BOLD:FW_NORMAL,italic?TRUE:FALSE,FALSE,FALSE,
                       DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
                       crispKeyed?NONANTIALIASED_QUALITY:CLEARTYPE_QUALITY,
                       DEFAULT_PITCH|FF_DONTCARE,face.c_str());
}

struct WindowSnapshot {
    std::string title;
    int x=100,y=100,width=320,height=200;
    bool visible=false,borderless=false,topMost=false,noActivate=false,clickThrough=false,resizable=false;
    uint32_t backColor=0xFF1E1E1Eu;
    uint32_t transparentColor=0;
    uint8_t opacity=255;
    bool opacityExplicit=false;
};
struct ControlSnapshot {
    GuiControlKind kind=GuiControlKind::Label;
    uint32_t id=0;
    int x=0,y=0,width=120,height=28;
    bool visible=true,enabled=true;
    uint32_t backColor=0,foreColor=0xFFF0F0F0u;
    std::string fontName="Segoe UI";
    int64_t fontSize=11;
    bool bold=false,italic=false;
    std::string tooltip;
    std::string caption;
    GuiAlign align=GuiAlign::Left;
    bool readOnly=false,multiLine=false,password=false;
    int64_t maxLength=0;
    bool pendingScrollBottom=false;
    bool checked=false;
    std::string group;
    int64_t value=0,minValue=0,maxValue=100,step=1;
    std::vector<std::string> items;
    int64_t selectedIndex=-1;
    uint64_t itemsGeneration=0;
    std::shared_ptr<CanvasSurface> canvas;
};
WindowSnapshot snapshotWindow(const GuiObject& obj){
    WindowSnapshot s;
    s.title=obj.title;
    s.x=int(obj.x);s.y=int(obj.y);s.width=int(std::max<int64_t>(1,obj.width));s.height=int(std::max<int64_t>(1,obj.height));
    s.visible=obj.visible;s.borderless=obj.borderless;s.topMost=obj.topMost;s.noActivate=obj.noActivate;
    s.clickThrough=obj.clickThrough;s.resizable=obj.resizable;
    s.backColor=obj.backColor;s.transparentColor=obj.transparentColor;
    s.opacity=obj.opacity;s.opacityExplicit=obj.opacityExplicit;
    return s;
}
ControlSnapshot snapshotControl(const GuiControlObject& ctrl){
    ControlSnapshot s;
    s.kind=ctrl.kind;s.id=ctrl.id;
    s.x=int(ctrl.x);s.y=int(ctrl.y);s.width=int(std::max<int64_t>(1,ctrl.width));s.height=int(std::max<int64_t>(1,ctrl.height));
    s.visible=ctrl.visible;s.enabled=ctrl.enabled;
    s.backColor=ctrl.backColor;s.foreColor=ctrl.foreColor;
    s.fontName=ctrl.fontName;s.fontSize=ctrl.fontSize;s.bold=ctrl.bold;s.italic=ctrl.italic;
    s.tooltip=ctrl.tooltip;
    s.caption=ctrl.caption;s.align=ctrl.align;
    s.readOnly=ctrl.readOnly;s.multiLine=ctrl.multiLine;s.password=ctrl.password;s.maxLength=ctrl.maxLength;
    s.pendingScrollBottom=ctrl.pendingScrollBottom;
    s.checked=ctrl.checked;s.group=ctrl.group;
    s.value=ctrl.value;s.minValue=ctrl.minValue;s.maxValue=ctrl.maxValue;s.step=ctrl.step;
    s.items=ctrl.items;s.selectedIndex=ctrl.selectedIndex;s.itemsGeneration=ctrl.itemsGeneration;
    s.canvas=ctrl.canvas;
    return s;
}

struct WindowState;
struct ControlSubData {
    WNDPROC origProc=nullptr;
    GuiControlKind kind=GuiControlKind::Label;
    bool trackingHover=false;
    std::weak_ptr<GuiObject> owner;
    std::weak_ptr<GuiControlObject> control;
};
LRESULT CALLBACK controlSubProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
    auto* data=reinterpret_cast<ControlSubData*>(GetPropW(hwnd,ControlSubProp));
    if(!data)return DefWindowProcW(hwnd,msg,wParam,lParam);
    auto orig=data->origProc;
    auto updateState=[&](auto&& fn){
        if(auto own=data->owner.lock()){
            if(auto ctrl=data->control.lock()){
                std::lock_guard lock(own->eventMutex);
                fn(*ctrl);
            }
        }
    };
    if(msg==WM_MOUSEMOVE){
        if(!data->trackingHover){
            data->trackingHover=true;
            trackHoverLeave(hwnd);
            updateState([](GuiControlObject& c){c.liveHover=true;});
        }
    }else if(msg==WM_MOUSELEAVE){
        data->trackingHover=false;
        updateState([](GuiControlObject& c){c.liveHover=false;});
    }else if(msg==WM_SETFOCUS){
        updateState([](GuiControlObject& c){c.liveFocused=true;});
    }else if(msg==WM_KILLFOCUS){
        updateState([&](GuiControlObject& c){
            c.liveFocused=false;
            if(data->kind==GuiControlKind::Button)c.liveDown=false;
        });
    }else if(data->kind==GuiControlKind::Button&&(msg==WM_LBUTTONDOWN||(msg==WM_KEYDOWN&&wParam==VK_SPACE))){
        updateState([](GuiControlObject& c){c.liveDown=true;});
    }else if(data->kind==GuiControlKind::Button&&(msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED||(msg==WM_KEYUP&&wParam==VK_SPACE))){
        updateState([](GuiControlObject& c){c.liveDown=false;});
    }else if(msg==WM_NCDESTROY){
        updateState([&](GuiControlObject& c){
            c.liveHover=false;
            c.liveFocused=false;
            if(data->kind==GuiControlKind::Button)c.liveDown=false;
        });
        RemovePropW(hwnd,ControlSubProp);
        SetWindowLongPtrW(hwnd,GWLP_WNDPROC,LONG_PTR(orig));
        delete data;
        return CallWindowProcW(orig,hwnd,msg,wParam,lParam);
    }
    return CallWindowProcW(orig,hwnd,msg,wParam,lParam);
}
void attachControlSubclass(HWND h,GuiControlKind kind,const std::weak_ptr<GuiObject>& owner,const std::shared_ptr<GuiControlObject>& ctrlObj){
    auto* sub=new ControlSubData{};
    sub->origProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h,GWLP_WNDPROC,LONG_PTR(controlSubProc)));
    sub->kind=kind;
    sub->owner=owner;
    sub->control=ctrlObj;
    SetPropW(h,ControlSubProp,HANDLE(sub));
}

struct ChildState {
    uint32_t id=0;
    GuiControlKind kind=GuiControlKind::Label;
    HWND hwnd=nullptr;
    HFONT font=nullptr;
    HBRUSH backBrush=nullptr;
    uint32_t backColor=0;
    uint32_t foreColor=0xFFF0F0F0u;
    std::string fontName;
    int64_t fontSize=0;
    bool bold=false,italic=false,multiLine=false,password=false;
    std::string tooltip;
    bool hasTooltip=false;
    std::string group;
    uint64_t itemsGeneration=0;
    bool trackingHover=false,leftPressed=false,rightPressed=false;
    bool itemsSynced=false;
    std::weak_ptr<GuiObject> owner;
    std::weak_ptr<GuiControlObject> control;
    std::shared_ptr<CanvasSurface> canvas;
    std::atomic<bool> presentPending{false};

    ~ChildState(){
        if(font){DeleteObject(font);font=nullptr;}
        if(backBrush){DeleteObject(backBrush);backBrush=nullptr;}
    }
};

struct WindowState {
    std::weak_ptr<GuiObject> owner;
    HWND hwnd=nullptr;
    HWND tooltipHwnd=nullptr;
    HBRUSH backBrush=nullptr;
    WindowSnapshot state;
    bool suppressEvents=false;
    std::map<uint32_t,std::unique_ptr<ChildState>> childrenById;
    std::map<HWND,ChildState*> childrenByHwnd;

    ~WindowState(){
        childrenByHwnd.clear();
        childrenById.clear();
        if(backBrush){DeleteObject(backBrush);backBrush=nullptr;}
    }
};

DWORD computeWindowStyle(const WindowSnapshot& s){
    DWORD style=WS_CLIPCHILDREN;
    if(s.borderless)style|=WS_POPUP;
    else{
        style|=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
        if(s.resizable)style|=WS_THICKFRAME|WS_MAXIMIZEBOX;
    }
    return style;
}
DWORD computeWindowExStyle(const WindowSnapshot& s){
    DWORD ex=0;
    if(s.topMost)ex|=WS_EX_TOPMOST;
    if(s.noActivate)ex|=WS_EX_NOACTIVATE;
    if(s.noActivate||s.clickThrough||s.borderless)ex|=WS_EX_TOOLWINDOW;
    const bool needLayered=s.transparentColor!=0||s.opacity<255||s.clickThrough;
    if(needLayered)ex|=WS_EX_LAYERED;
    if(s.clickThrough)ex|=WS_EX_TRANSPARENT;
    return ex;
}
void computeOuterRect(const WindowSnapshot& s,DWORD style,DWORD exStyle,int& outW,int& outH){
    RECT rc{0,0,std::max(1,s.width),std::max(1,s.height)};
    if(!s.borderless)AdjustWindowRectEx(&rc,style,FALSE,exStyle);
    outW=std::max(1,int(rc.right-rc.left));
    outH=std::max(1,int(rc.bottom-rc.top));
}
void applyWindowAppearance(WindowState& ws,const WindowSnapshot& snap,bool applyGeometry){
    const bool backChanged=!ws.backBrush||ws.state.backColor!=snap.backColor;
    const bool titleChanged=ws.state.title!=snap.title;
    const bool styleChanged=ws.state.borderless!=snap.borderless||ws.state.resizable!=snap.resizable;
    const bool exChanged=ws.state.topMost!=snap.topMost||ws.state.noActivate!=snap.noActivate||
        ws.state.clickThrough!=snap.clickThrough||ws.state.borderless!=snap.borderless||
        ws.state.transparentColor!=snap.transparentColor||ws.state.opacity!=snap.opacity;
    const bool wasVisible=IsWindowVisible(ws.hwnd)!=FALSE;
    ws.state=snap;

    if(backChanged){
        if(ws.backBrush)DeleteObject(ws.backBrush);
        ws.backBrush=CreateSolidBrush(argbToColorRef(snap.backColor));
    }
    if(titleChanged){
        auto title=utf8ToWide(snap.title);
        SetWindowTextW(ws.hwnd,title.c_str());
    }
    const DWORD style=computeWindowStyle(snap)|(wasVisible?WS_VISIBLE:0u);
    const DWORD exStyle=computeWindowExStyle(snap);
    if(styleChanged)SetWindowLongPtrW(ws.hwnd,GWL_STYLE,LONG_PTR(style));
    if(exChanged)SetWindowLongPtrW(ws.hwnd,GWL_EXSTYLE,LONG_PTR(exStyle));

    if(exStyle&WS_EX_LAYERED){
        DWORD flags=0;
        COLORREF key=0;
        BYTE alpha=snap.opacity;
        if(snap.transparentColor!=0){flags|=LWA_COLORKEY;key=argbToColorRef(snap.transparentColor);}
        if(snap.opacity<255||flags==0){flags|=LWA_ALPHA;}
        SetLayeredWindowAttributes(ws.hwnd,key,alpha,flags);
    }

    int outW=0,outH=0;
    computeOuterRect(snap,style,exStyle,outW,outH);
    UINT swp=SWP_NOACTIVATE;
    if(!applyGeometry&&!styleChanged)swp|=SWP_NOMOVE|SWP_NOSIZE;
    if(styleChanged||exChanged)swp|=SWP_FRAMECHANGED;
    HWND insertAfter=snap.topMost?HWND_TOPMOST:HWND_NOTOPMOST;
    SetWindowPos(ws.hwnd,insertAfter,snap.x,snap.y,outW,outH,swp);
    if(backChanged||styleChanged||exChanged)InvalidateRect(ws.hwnd,nullptr,TRUE);
}

void applyChildFontAndColors(WindowState& ws,ChildState& child,const ControlSnapshot& snap){
    const bool crispKeyed=ws.state.transparentColor!=0;
    if(!child.font||child.fontName!=snap.fontName||child.fontSize!=snap.fontSize||
       child.bold!=snap.bold||child.italic!=snap.italic){
        HFONT next=createControlFont(snap.fontName,snap.fontSize,snap.bold,snap.italic,crispKeyed);
        if(next){
            if(child.hwnd)SendMessageW(child.hwnd,WM_SETFONT,WPARAM(next),TRUE);
            if(child.font)DeleteObject(child.font);
            child.font=next;
            child.fontName=snap.fontName;child.fontSize=snap.fontSize;child.bold=snap.bold;child.italic=snap.italic;
        }
    }
    const bool transparent=(snap.backColor>>24)==0;
    if(transparent){
        if(child.backBrush){DeleteObject(child.backBrush);child.backBrush=nullptr;}
    }else if(!child.backBrush||child.backColor!=snap.backColor){
        if(child.backBrush)DeleteObject(child.backBrush);
        child.backBrush=CreateSolidBrush(argbToColorRef(snap.backColor));
    }
    child.backColor=snap.backColor;
    child.foreColor=snap.foreColor;
}

void applyChildTooltip(WindowState& ws,ChildState& child,const std::string& tip){
    if(!child.hwnd||child.tooltip==tip)return;
    if(tip.empty()){
        if(ws.tooltipHwnd&&child.hasTooltip){
            TOOLINFOW ti{};
            ti.cbSize=sizeof(ti);
            ti.hwnd=ws.hwnd;
            ti.uId=UINT_PTR(child.hwnd);
            SendMessageW(ws.tooltipHwnd,TTM_DELTOOLW,0,LPARAM(&ti));
        }
        child.hasTooltip=false;
        child.tooltip.clear();
        return;
    }
    if(!ws.tooltipHwnd){
        ws.tooltipHwnd=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,
                                       WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
                                       CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,
                                       ws.hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(ws.tooltipHwnd)SendMessageW(ws.tooltipHwnd,TTM_SETMAXTIPWIDTH,0,420);
    }
    if(!ws.tooltipHwnd)return;
    std::wstring wide=utf8ToWide(tip);
    TOOLINFOW ti{};
    ti.cbSize=sizeof(ti);
    ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
    ti.hwnd=ws.hwnd;
    ti.uId=UINT_PTR(child.hwnd);
    ti.lpszText=wide.data();
    if(!child.hasTooltip){
        SendMessageW(ws.tooltipHwnd,TTM_ADDTOOLW,0,LPARAM(&ti));
        child.hasTooltip=true;
    }else{
        SendMessageW(ws.tooltipHwnd,TTM_UPDATETIPTEXTW,0,LPARAM(&ti));
    }
    child.tooltip=tip;
}

HWND createChildHwnd(WindowState& ws,ChildState& child,const ControlSnapshot& snap,const std::shared_ptr<GuiControlObject>& ctrlObj){
    HINSTANCE hInst=GetModuleHandleW(nullptr);
    DWORD style=WS_CHILD|WS_CLIPSIBLINGS|(snap.visible?WS_VISIBLE:0u);
    DWORD exStyle=0;
    const wchar_t* cls=L"STATIC";
    std::wstring text=utf8ToWide(snap.caption);
    int createH=snap.height;
    switch(snap.kind){
    case GuiControlKind::Label:
        cls=L"STATIC";
        style|=SS_NOTIFY;
        if(snap.align==GuiAlign::Center)style|=SS_CENTER;
        else if(snap.align==GuiAlign::Right)style|=SS_RIGHT;
        else style|=SS_LEFT;
        break;
    case GuiControlKind::Button:
        cls=L"BUTTON";
        style|=WS_TABSTOP|BS_PUSHBUTTON;
        break;
    case GuiControlKind::TextBox:
        cls=L"EDIT";
        style|=WS_TABSTOP|WS_BORDER;
        if(snap.readOnly)style|=ES_READONLY;
        if(snap.multiLine){
            style|=ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL;
            text=utf8ToWide(toCrlf(snap.caption));
        }else{
            style|=ES_AUTOHSCROLL;
        }
        break;
    case GuiControlKind::CheckBox:
        cls=L"BUTTON";
        style|=WS_TABSTOP|BS_AUTOCHECKBOX;
        break;
    case GuiControlKind::Slider:
        cls=TRACKBAR_CLASSW;
        style|=WS_TABSTOP|TBS_HORZ|TBS_AUTOTICKS;
        text.clear();
        break;
    case GuiControlKind::Progress:
        cls=PROGRESS_CLASSW;
        style|=PBS_SMOOTH;
        text.clear();
        break;
    case GuiControlKind::Canvas:
        cls=CanvasClass;
        text.clear();
        break;
    case GuiControlKind::Frame:
        cls=L"BUTTON";
        style|=BS_GROUPBOX;
        exStyle|=WS_EX_TRANSPARENT;
        break;
    case GuiControlKind::ComboBox:
        cls=L"COMBOBOX";
        style|=WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST|CBS_HASSTRINGS;
        text.clear();
        createH=std::max(snap.height,220);
        break;
    case GuiControlKind::ListBox:
        cls=L"LISTBOX";
        style|=WS_TABSTOP|WS_BORDER|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT;
        text.clear();
        break;
    case GuiControlKind::Radio:
        cls=L"BUTTON";
        style|=WS_TABSTOP|BS_RADIOBUTTON;
        break;
    }
    HWND h=CreateWindowExW(exStyle,cls,text.c_str(),style,
                           snap.x,snap.y,snap.width,createH,
                           ws.hwnd,HMENU(UINT_PTR(snap.id)),hInst,
                           snap.kind==GuiControlKind::Canvas?static_cast<void*>(&child):nullptr);
    if(!h)return nullptr;
    child.hwnd=h;
    child.owner=ws.owner;
    child.multiLine=snap.multiLine;
    child.password=snap.password;
    child.group=snap.group;
    ws.childrenByHwnd[h]=&child;
    if(snap.kind==GuiControlKind::Frame){
        SetWindowPos(h,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    if(!snap.enabled)EnableWindow(h,FALSE);
    applyChildFontAndColors(ws,child,snap);
    applyChildTooltip(ws,child,snap.tooltip);

    if(snap.kind!=GuiControlKind::Canvas&&snap.kind!=GuiControlKind::Frame){
        attachControlSubclass(h,snap.kind,ws.owner,ctrlObj);
    }
    ws.suppressEvents=true;
    switch(snap.kind){
    case GuiControlKind::TextBox:
        if(snap.maxLength>0)SendMessageW(h,EM_SETLIMITTEXT,WPARAM(snap.maxLength),0);
        if(!snap.multiLine&&snap.password)SendMessageW(h,EM_SETPASSWORDCHAR,WPARAM(0x2022),0);
        break;
    case GuiControlKind::CheckBox:
    case GuiControlKind::Radio:
        SendMessageW(h,BM_SETCHECK,snap.checked?BST_CHECKED:BST_UNCHECKED,0);
        break;
    case GuiControlKind::Slider:{
        int lo=int(std::clamp<int64_t>(snap.minValue,-32768,32767));
        int hi=int(std::clamp<int64_t>(std::max<int64_t>(snap.minValue,snap.maxValue),-32768,32767));
        int val=int(std::clamp<int64_t>(snap.value,lo,hi));
        int step=int(std::clamp<int64_t>(snap.step,1,32767));
        SendMessageW(h,TBM_SETRANGE,FALSE,MAKELPARAM(lo,hi));
        SendMessageW(h,TBM_SETLINESIZE,0,LPARAM(step));
        SendMessageW(h,TBM_SETPAGESIZE,0,LPARAM(step));
        SendMessageW(h,TBM_SETPOS,TRUE,LPARAM(val));
        break;
    }
    case GuiControlKind::Progress:{
        int lo=int(std::clamp<int64_t>(snap.minValue,INT_MIN,INT_MAX));
        int hi=int(std::clamp<int64_t>(std::max<int64_t>(snap.minValue,snap.maxValue),INT_MIN,INT_MAX));
        int val=int(std::clamp<int64_t>(snap.value,lo,hi));
        SendMessageW(h,PBM_SETRANGE32,WPARAM(lo),LPARAM(hi));
        SendMessageW(h,PBM_SETPOS,WPARAM(val),0);
        break;
    }
    case GuiControlKind::ComboBox:{
        for(const auto& item:snap.items){
            auto w=utf8ToWide(item);
            SendMessageW(h,CB_ADDSTRING,0,LPARAM(w.c_str()));
        }
        child.itemsGeneration=snap.itemsGeneration;
        child.itemsSynced=true;
        if(snap.selectedIndex>=0&&size_t(snap.selectedIndex)<snap.items.size())
            SendMessageW(h,CB_SETCURSEL,WPARAM(snap.selectedIndex),0);
        break;
    }
    case GuiControlKind::ListBox:{
        for(const auto& item:snap.items){
            auto w=utf8ToWide(item);
            SendMessageW(h,LB_ADDSTRING,0,LPARAM(w.c_str()));
        }
        child.itemsGeneration=snap.itemsGeneration;
        child.itemsSynced=true;
        if(snap.selectedIndex>=0&&size_t(snap.selectedIndex)<snap.items.size())
            SendMessageW(h,LB_SETCURSEL,WPARAM(snap.selectedIndex),0);
        break;
    }
    default:break;
    }
    ws.suppressEvents=false;
    return h;
}

void syncChildHwnd(WindowState& ws,ChildState& child,const ControlSnapshot& snap){
    if(!child.hwnd)return;
    if(snap.kind==GuiControlKind::TextBox&&child.multiLine!=snap.multiLine){
        auto ctrlObj=child.control.lock();
        applyChildTooltip(ws,child,"");
        ws.childrenByHwnd.erase(child.hwnd);
        DestroyWindow(child.hwnd);
        child.hwnd=nullptr;
        createChildHwnd(ws,child,snap,ctrlObj);
        return;
    }
    applyChildFontAndColors(ws,child,snap);
    applyChildTooltip(ws,child,snap.tooltip);
    child.group=snap.group;
    EnableWindow(child.hwnd,snap.enabled?TRUE:FALSE);
    ShowWindow(child.hwnd,snap.visible?SW_SHOWNOACTIVATE:SW_HIDE);

    ws.suppressEvents=true;
    switch(snap.kind){
    case GuiControlKind::Label:{
        LONG_PTR style=GetWindowLongPtrW(child.hwnd,GWL_STYLE);
        LONG_PTR alignBits=snap.align==GuiAlign::Center?SS_CENTER:snap.align==GuiAlign::Right?SS_RIGHT:SS_LEFT;
        LONG_PTR nextStyle=(style&~(SS_LEFT|SS_CENTER|SS_RIGHT))|alignBits;
        if(nextStyle!=style)SetWindowLongPtrW(child.hwnd,GWL_STYLE,nextStyle);
        auto text=utf8ToWide(snap.caption);
        SetWindowTextW(child.hwnd,text.c_str());
        if((snap.backColor>>24)==0){
            RECT rc{snap.x,snap.y,snap.x+snap.width,snap.y+snap.height};
            InvalidateRect(ws.hwnd,&rc,TRUE);
        }
        InvalidateRect(child.hwnd,nullptr,TRUE);
        break;
    }
    case GuiControlKind::Button:{
        auto text=utf8ToWide(snap.caption);
        SetWindowTextW(child.hwnd,text.c_str());
        InvalidateRect(child.hwnd,nullptr,TRUE);
        break;
    }
    case GuiControlKind::TextBox:{
        auto text=utf8ToWide(snap.multiLine?toCrlf(snap.caption):snap.caption);
        int curLen=GetWindowTextLengthW(child.hwnd);
        std::wstring current(size_t(std::max(0,curLen))+1,L'\0');
        int copied=GetWindowTextW(child.hwnd,current.data(),int(current.size()));
        current.resize(size_t(std::max(0,copied)));
        if(current!=text)SetWindowTextW(child.hwnd,text.c_str());
        SendMessageW(child.hwnd,EM_SETREADONLY,snap.readOnly?TRUE:FALSE,0);
        SendMessageW(child.hwnd,EM_SETLIMITTEXT,WPARAM(snap.maxLength>0?snap.maxLength:0),0);
        if(!snap.multiLine&&child.password!=snap.password){
            SendMessageW(child.hwnd,EM_SETPASSWORDCHAR,snap.password?WPARAM(0x2022):0,0);
            child.password=snap.password;
        }
        if(snap.pendingScrollBottom){
            int end=GetWindowTextLengthW(child.hwnd);
            SendMessageW(child.hwnd,EM_SETSEL,WPARAM(end),LPARAM(end));
            SendMessageW(child.hwnd,EM_SCROLLCARET,0,0);
        }
        InvalidateRect(child.hwnd,nullptr,TRUE);
        break;
    }
    case GuiControlKind::CheckBox:
    case GuiControlKind::Radio:{
        auto text=utf8ToWide(snap.caption);
        SetWindowTextW(child.hwnd,text.c_str());
        SendMessageW(child.hwnd,BM_SETCHECK,snap.checked?BST_CHECKED:BST_UNCHECKED,0);
        InvalidateRect(child.hwnd,nullptr,TRUE);
        break;
    }
    case GuiControlKind::Slider:{
        int lo=int(std::clamp<int64_t>(snap.minValue,-32768,32767));
        int hi=int(std::clamp<int64_t>(std::max<int64_t>(snap.minValue,snap.maxValue),-32768,32767));
        int val=int(std::clamp<int64_t>(snap.value,lo,hi));
        int step=int(std::clamp<int64_t>(snap.step,1,32767));
        SendMessageW(child.hwnd,TBM_SETRANGE,FALSE,MAKELPARAM(lo,hi));
        SendMessageW(child.hwnd,TBM_SETLINESIZE,0,LPARAM(step));
        SendMessageW(child.hwnd,TBM_SETPAGESIZE,0,LPARAM(step));
        SendMessageW(child.hwnd,TBM_SETPOS,TRUE,LPARAM(val));
        break;
    }
    case GuiControlKind::Progress:{
        int lo=int(std::clamp<int64_t>(snap.minValue,INT_MIN,INT_MAX));
        int hi=int(std::clamp<int64_t>(std::max<int64_t>(snap.minValue,snap.maxValue),INT_MIN,INT_MAX));
        int val=int(std::clamp<int64_t>(snap.value,lo,hi));
        SendMessageW(child.hwnd,PBM_SETRANGE32,WPARAM(lo),LPARAM(hi));
        SendMessageW(child.hwnd,PBM_SETPOS,WPARAM(val),0);
        break;
    }
    case GuiControlKind::Canvas:
        InvalidateRect(child.hwnd,nullptr,FALSE);
        break;
    case GuiControlKind::Frame:{
        auto text=utf8ToWide(snap.caption);
        SetWindowTextW(child.hwnd,text.c_str());
        RECT rc{snap.x,snap.y,snap.x+snap.width,snap.y+snap.height};
        InvalidateRect(ws.hwnd,&rc,TRUE);
        InvalidateRect(child.hwnd,nullptr,TRUE);
        break;
    }
    case GuiControlKind::ComboBox:{
        if(!child.itemsSynced||child.itemsGeneration!=snap.itemsGeneration){
            SendMessageW(child.hwnd,CB_RESETCONTENT,0,0);
            for(const auto& item:snap.items){
                auto w=utf8ToWide(item);
                SendMessageW(child.hwnd,CB_ADDSTRING,0,LPARAM(w.c_str()));
            }
            child.itemsGeneration=snap.itemsGeneration;
            child.itemsSynced=true;
        }
        SendMessageW(child.hwnd,CB_SETCURSEL,WPARAM(snap.selectedIndex),0);
        break;
    }
    case GuiControlKind::ListBox:{
        if(!child.itemsSynced||child.itemsGeneration!=snap.itemsGeneration){
            SendMessageW(child.hwnd,LB_RESETCONTENT,0,0);
            for(const auto& item:snap.items){
                auto w=utf8ToWide(item);
                SendMessageW(child.hwnd,LB_ADDSTRING,0,LPARAM(w.c_str()));
            }
            child.itemsGeneration=snap.itemsGeneration;
            child.itemsSynced=true;
        }
        SendMessageW(child.hwnd,LB_SETCURSEL,WPARAM(snap.selectedIndex),0);
        break;
    }
    }
    ws.suppressEvents=false;
}

LRESULT CALLBACK canvasWndProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
    if(msg==WM_NCCREATE){
        auto* cs=reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(cs->lpCreateParams));
        return TRUE;
    }
    auto* child=reinterpret_cast<ChildState*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_ERASEBKGND)return 1;
    if(child&&(msg==WM_MOUSEMOVE||msg==WM_MOUSELEAVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||
               msg==WM_RBUTTONDOWN||msg==WM_RBUTTONUP||msg==WM_CAPTURECHANGED||
               msg==WM_SETFOCUS||msg==WM_KILLFOCUS)){
        auto update=[&](auto&& fn){
            if(auto own=child->owner.lock()){
                if(auto ctrl=child->control.lock()){
                    std::lock_guard lock(own->eventMutex);
                    fn(*ctrl);
                }
            }
        };
        auto insideClient=[&](int mx,int my){
            RECT rc{};GetClientRect(hwnd,&rc);
            return mx>=0&&my>=0&&mx<rc.right&&my<rc.bottom;
        };
        if(msg==WM_MOUSEMOVE){
            const int mx=int(short(LOWORD(lParam))),my=int(short(HIWORD(lParam)));
            if(!child->trackingHover){child->trackingHover=true;trackHoverLeave(hwnd);}
            update([&](GuiControlObject& c){c.liveMouseX=mx;c.liveMouseY=my;c.liveMouseOver=true;c.liveHover=true;});
            return 0;
        }
        if(msg==WM_MOUSELEAVE){
            child->trackingHover=false;
            update([](GuiControlObject& c){c.liveMouseOver=false;c.liveHover=false;});
            return 0;
        }
        if(msg==WM_LBUTTONDOWN){
            const int mx=int(short(LOWORD(lParam))),my=int(short(HIWORD(lParam)));
            child->leftPressed=true;
            SetCapture(hwnd);
            update([&](GuiControlObject& c){c.liveMouseX=mx;c.liveMouseY=my;c.liveMouseOver=true;c.liveHover=true;c.liveMouseDown=true;});
            return 0;
        }
        if(msg==WM_LBUTTONUP){
            const int mx=int(short(LOWORD(lParam))),my=int(short(HIWORD(lParam)));
            const bool wasPressed=child->leftPressed;
            child->leftPressed=false;
            if(GetCapture()==hwnd)ReleaseCapture();
            const bool clicked=wasPressed&&insideClient(mx,my);
            update([&](GuiControlObject& c){c.liveMouseX=mx;c.liveMouseY=my;c.liveMouseDown=false;if(clicked)c.pendingMouseClicked=true;});
            return 0;
        }
        if(msg==WM_RBUTTONDOWN){
            const int mx=int(short(LOWORD(lParam))),my=int(short(HIWORD(lParam)));
            child->rightPressed=true;
            update([&](GuiControlObject& c){c.liveMouseX=mx;c.liveMouseY=my;c.liveMouseOver=true;c.liveHover=true;});
            return 0;
        }
        if(msg==WM_RBUTTONUP){
            const int mx=int(short(LOWORD(lParam))),my=int(short(HIWORD(lParam)));
            const bool clicked=child->rightPressed&&insideClient(mx,my);
            child->rightPressed=false;
            update([&](GuiControlObject& c){c.liveMouseX=mx;c.liveMouseY=my;if(clicked)c.pendingMouseRightClicked=true;});
            return 0;
        }
        if(msg==WM_CAPTURECHANGED){
            child->leftPressed=false;
            update([](GuiControlObject& c){c.liveMouseDown=false;});
            return 0;
        }
        if(msg==WM_SETFOCUS){
            update([](GuiControlObject& c){c.liveFocused=true;});
            return 0;
        }
        if(msg==WM_KILLFOCUS){
            update([](GuiControlObject& c){c.liveFocused=false;});
            return 0;
        }
    }
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};
        HDC hdc=BeginPaint(hwnd,&ps);
        if(child&&child->canvas){
            std::lock_guard lock(child->canvas->frontMutex);
            const int fw=child->canvas->frontWidth;
            const int fh=child->canvas->frontHeight;
            if(fw>0&&fh>0&&child->canvas->front.size()>=size_t(fw)*size_t(fh)){
                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth=fw;
                bmi.bmiHeader.biHeight=-fh; // top-down
                bmi.bmiHeader.biPlanes=1;
                bmi.bmiHeader.biBitCount=32;
                bmi.bmiHeader.biCompression=BI_RGB;
                SetDIBitsToDevice(hdc,0,0,DWORD(fw),DWORD(fh),0,0,0,UINT(fh),
                                  child->canvas->front.data(),&bmi,DIB_RGB_COLORS);
            }
        }
        EndPaint(hwnd,&ps);
        return 0;
    }
    if(msg==WM_NCDESTROY){
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
    }
    return DefWindowProcW(hwnd,msg,wParam,lParam);
}

LRESULT CALLBACK guiWndProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
    if(msg==WM_NCCREATE){
        auto* cs=reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* ws=reinterpret_cast<WindowState*>(cs->lpCreateParams);
        if(ws)ws->hwnd=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(ws));
        return TRUE;
    }
    auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!ws)return DefWindowProcW(hwnd,msg,wParam,lParam);

    switch(msg){
    case WM_ERASEBKGND:{
        HDC hdc=HDC(wParam);
        RECT rc{};
        GetClientRect(hwnd,&rc);
        if(ws->backBrush)FillRect(hdc,&rc,ws->backBrush);
        return 1;
    }
    case WM_MOUSEACTIVATE:
        if(ws->state.noActivate)return MA_NOACTIVATE;
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:{
        HDC hdc=HDC(wParam);
        HWND childHwnd=HWND(lParam);
        auto it=ws->childrenByHwnd.find(childHwnd);
        if(it!=ws->childrenByHwnd.end()){
            auto* child=it->second;
            SetTextColor(hdc,argbToColorRef(child->foreColor));
            if((child->backColor>>24)==0){
                if(msg==WM_CTLCOLORSTATIC&&ws->backBrush&&!ws->state.transparentColor){
                    SetBkMode(hdc,OPAQUE);
                    SetBkColor(hdc,argbToColorRef(ws->state.backColor));
                    return LRESULT(ws->backBrush);
                }
                SetBkMode(hdc,TRANSPARENT);
                return LRESULT(GetStockObject(HOLLOW_BRUSH));
            }
            SetBkMode(hdc,OPAQUE);
            SetBkColor(hdc,argbToColorRef(child->backColor));
            if(child->backBrush)return LRESULT(child->backBrush);
        }
        break;
    }
    case WM_COMMAND:{
        if(ws->suppressEvents)return 0;
        HWND childHwnd=HWND(lParam);
        WORD code=HIWORD(wParam);
        auto it=ws->childrenByHwnd.find(childHwnd);
        if(it!=ws->childrenByHwnd.end()){
            auto* child=it->second;
            if(auto own=ws->owner.lock()){
                if(auto ctrl=child->control.lock()){
                    if(child->kind==GuiControlKind::Button&&code==BN_CLICKED){
                        std::lock_guard lock(own->eventMutex);
                        ctrl->pendingClicked=true;
                    }else if(child->kind==GuiControlKind::CheckBox&&code==BN_CLICKED){
                        bool checked=SendMessageW(childHwnd,BM_GETCHECK,0,0)==BST_CHECKED;
                        std::lock_guard lock(own->eventMutex);
                        ctrl->liveChecked=checked;ctrl->hasLiveChecked=true;ctrl->pendingChanged=true;
                    }else if(child->kind==GuiControlKind::Radio&&code==BN_CLICKED){
                        const std::string groupKey=asciiLower(child->group);
                        ws->suppressEvents=true;
                        SendMessageW(childHwnd,BM_SETCHECK,BST_CHECKED,0);
                        for(auto& [otherId,other]:ws->childrenById){
                            if(other.get()==child||other->kind!=GuiControlKind::Radio||!other->hwnd)continue;
                            if(asciiLower(other->group)==groupKey)SendMessageW(other->hwnd,BM_SETCHECK,BST_UNCHECKED,0);
                        }
                        ws->suppressEvents=false;
                        std::lock_guard lock(own->eventMutex);
                        const bool wasChecked=ctrl->hasLiveChecked?ctrl->liveChecked:ctrl->checked;
                        ctrl->liveChecked=true;ctrl->hasLiveChecked=true;
                        if(!wasChecked)ctrl->pendingChanged=true;
                        for(const auto& otherCtrl:own->controls){
                            if(otherCtrl.get()==ctrl.get()||otherCtrl->kind!=GuiControlKind::Radio)continue;
                            if(asciiLower(otherCtrl->group)==groupKey){
                                otherCtrl->liveChecked=false;otherCtrl->hasLiveChecked=true;
                            }
                        }
                    }else if(child->kind==GuiControlKind::ComboBox&&code==CBN_SELCHANGE){
                        LRESULT sel=SendMessageW(childHwnd,CB_GETCURSEL,0,0);
                        std::lock_guard lock(own->eventMutex);
                        ctrl->liveSelectedIndex=(sel==CB_ERR)?int64_t(-1):int64_t(sel);
                        ctrl->hasLiveSelectedIndex=true;
                        ctrl->pendingChanged=true;
                    }else if(child->kind==GuiControlKind::ListBox&&code==LBN_SELCHANGE){
                        LRESULT sel=SendMessageW(childHwnd,LB_GETCURSEL,0,0);
                        std::lock_guard lock(own->eventMutex);
                        ctrl->liveSelectedIndex=(sel==LB_ERR)?int64_t(-1):int64_t(sel);
                        ctrl->hasLiveSelectedIndex=true;
                        ctrl->pendingChanged=true;
                    }else if(child->kind==GuiControlKind::TextBox&&code==EN_CHANGE){
                        int len=GetWindowTextLengthW(childHwnd);
                        std::wstring wide(size_t(std::max(0,len))+1,L'\0');
                        int copied=GetWindowTextW(childHwnd,wide.data(),int(wide.size()));
                        wide.resize(size_t(std::max(0,copied)));
                        auto utf8=wideToUtf8(wide);
                        std::lock_guard lock(own->eventMutex);
                        ctrl->liveText=std::move(utf8);ctrl->hasLiveText=true;ctrl->pendingChanged=true;
                    }
                }
            }
        }
        return 0;
    }
    case WM_HSCROLL:{
        if(ws->suppressEvents)return 0;
        HWND childHwnd=HWND(lParam);
        auto it=ws->childrenByHwnd.find(childHwnd);
        if(it!=ws->childrenByHwnd.end()&&it->second->kind==GuiControlKind::Slider){
            int64_t pos=int64_t(SendMessageW(childHwnd,TBM_GETPOS,0,0));
            if(auto own=ws->owner.lock()){
                if(auto ctrl=it->second->control.lock()){
                    std::lock_guard lock(own->eventMutex);
                    ctrl->liveValue=pos;ctrl->hasLiveValue=true;ctrl->pendingChanged=true;
                }
            }
        }
        return 0;
    }
    case WM_CLOSE:{
        if(auto own=ws->owner.lock()){
            std::lock_guard lock(own->eventMutex);
            own->pendingClosed=true;
        }
        ShowWindow(hwnd,SW_HIDE);
        return 0;
    }
    case WM_NCDESTROY:{
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
        ws->hwnd=nullptr;
        delete ws;
        return 0;
    }
    default:break;
    }
    return DefWindowProcW(hwnd,msg,wParam,lParam);
}

class GuiUiThread {
public:
    GuiUiThread(){
        std::promise<bool> ready;
        auto fut=ready.get_future();
        thread_=std::thread([this,p=std::move(ready)]()mutable{run(std::move(p));});
        if(!fut.get()){
            if(thread_.joinable())thread_.join();
            throw std::runtime_error("Nao foi possivel iniciar a thread Win32 de Gui.");
        }
    }
    ~GuiUiThread(){
        shutdown();
    }
    void shutdown(){
        bool expected=false;
        if(!stopping_.compare_exchange_strong(expected,true))return;
        if(dispatcher_)PostMessageW(dispatcher_,WM_QUIT,0,0);
        if(thread_.joinable()){
            if(std::this_thread::get_id()==thread_.get_id())thread_.detach();
            else thread_.join();
        }
    }
    void postAsync(std::function<void()> task){
        if(stopping_.load())return;
        {
            std::lock_guard lock(queueMutex_);
            queue_.push_back(std::move(task));
        }
        if(dispatcher_)PostMessageW(dispatcher_,WM_PIE_RUN,0,0);
    }
    void invokeSync(std::function<void()> task){
        if(stopping_.load())return;
        if(std::this_thread::get_id()==thread_.get_id()){task();return;}
        auto done=std::make_shared<std::promise<void>>();
        auto fut=done->get_future();
        postAsync([fn=std::move(task),done]()mutable{
            try{fn();done->set_value();}
            catch(...){done->set_exception(std::current_exception());}
        });
        fut.get();
    }
private:
    std::atomic<bool> stopping_{false};
    HWND dispatcher_=nullptr;
    std::mutex queueMutex_;
    std::deque<std::function<void()>> queue_;
    std::thread thread_;

    void drain(){
        for(;;){
            std::function<void()> task;
            {
                std::lock_guard lock(queueMutex_);
                if(queue_.empty())return;
                task=std::move(queue_.front());
                queue_.pop_front();
            }
            try{task();}catch(...){}
        }
    }
    static LRESULT CALLBACK dispatcherProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
        if(msg==WM_NCCREATE){
            auto* cs=reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(cs->lpCreateParams));
            return TRUE;
        }
        auto* self=reinterpret_cast<GuiUiThread*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(msg==WM_PIE_RUN&&self){self->drain();return 0;}
        return DefWindowProcW(hwnd,msg,wParam,lParam);
    }
    void run(std::promise<bool> ready){
        INITCOMMONCONTROLSEX icc{sizeof(icc),ICC_WIN95_CLASSES|ICC_BAR_CLASSES|ICC_PROGRESS_CLASS|ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&icc);
        HINSTANCE hInst=GetModuleHandleW(nullptr);
        auto registerOnce=[&](const wchar_t* name,WNDPROC proc,UINT style,HCURSOR cursor){
            WNDCLASSW wc{};
            wc.style=style;
            wc.lpfnWndProc=proc;
            wc.hInstance=hInst;
            wc.hCursor=cursor;
            wc.lpszClassName=name;
            return RegisterClassW(&wc)!=0||GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
        };
        HCURSOR arrow=LoadCursorW(nullptr,IDC_ARROW);
        if(!registerOnce(DispatcherClass,dispatcherProc,0,nullptr)||
           !registerOnce(WindowClass,guiWndProc,CS_HREDRAW|CS_VREDRAW|CS_DBLCLKS,arrow)||
           !registerOnce(CanvasClass,canvasWndProc,CS_HREDRAW|CS_VREDRAW,arrow)){
            ready.set_value(false);return;
        }
        dispatcher_=CreateWindowExW(0,DispatcherClass,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,hInst,this);
        if(!dispatcher_){ready.set_value(false);return;}
        ready.set_value(true);
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        drain();
        if(dispatcher_){DestroyWindow(dispatcher_);dispatcher_=nullptr;}
    }
};

class WindowsGuiHandle final : public GuiWindowHandle {
public:
    WindowsGuiHandle(std::shared_ptr<GuiUiThread> ui,const std::shared_ptr<GuiObject>& owner)
        :ui_(std::move(ui)),owner_(owner){
        auto snap=snapshotWindow(*owner);
        struct InitControl { ControlSnapshot snap; std::shared_ptr<GuiControlObject> obj; };
        std::vector<InitControl> initial;
        initial.reserve(owner->controls.size());
        for(const auto& c:owner->controls)initial.push_back({snapshotControl(*c),c});

        ui_->invokeSync([this,snap,owner,initial=std::move(initial)]()mutable{
            auto* ws=new WindowState{};
            ws->owner=owner;
            ws->state=snap;
            ws->backBrush=CreateSolidBrush(argbToColorRef(snap.backColor));
            const DWORD style=computeWindowStyle(snap);
            const DWORD exStyle=computeWindowExStyle(snap);
            int outW=0,outH=0;
            computeOuterRect(snap,style,exStyle,outW,outH);
            auto title=utf8ToWide(snap.title);
            HWND h=CreateWindowExW(exStyle,WindowClass,title.c_str(),style,
                                   snap.x,snap.y,outW,outH,nullptr,nullptr,GetModuleHandleW(nullptr),ws);
            if(!h){delete ws;return;}
            hwnd_.store(reinterpret_cast<intptr_t>(h));
            applyWindowAppearance(*ws,snap,true);
            for(auto& item:initial){
                auto child=std::make_unique<ChildState>();
                child->id=item.snap.id;child->kind=item.snap.kind;
                child->control=item.obj;child->canvas=item.snap.canvas;
                auto* raw=child.get();
                ws->childrenById[item.snap.id]=std::move(child);
                createChildHwnd(*ws,*raw,item.snap,item.obj);
            }
        });
        if(hwnd_.load()==0)throw std::runtime_error("Nao foi possivel criar janela Gui.");
    }
    ~WindowsGuiHandle()override{
        try{close();}catch(...){}
    }
    int64_t hwnd()const override{return int64_t(hwnd_.load());}
    void show()override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        auto own=owner_.lock();
        if(!own)return;
        auto snap=snapshotWindow(*own);
        ui_->invokeSync([h,snap]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(ws)applyWindowAppearance(*ws,snap,true);
            ShowWindow(h,snap.noActivate?SW_SHOWNOACTIVATE:SW_SHOW);
            if(!snap.noActivate)SetForegroundWindow(h);
            UpdateWindow(h);
        });
    }
    void hide()override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        ui_->invokeSync([h]{if(IsWindow(h))ShowWindow(h,SW_HIDE);});
    }
    void close()override{
        intptr_t raw=hwnd_.exchange(0);
        if(!raw)return;
        HWND h=HWND(raw);
        ui_->invokeSync([h]{if(IsWindow(h))DestroyWindow(h);});
    }
    void syncWindow()override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        auto own=owner_.lock();
        if(!own)return;
        auto snap=snapshotWindow(*own);
        ui_->postAsync([h,snap]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(ws)applyWindowAppearance(*ws,snap,false);
        });
    }
    void syncGeometry()override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        auto own=owner_.lock();
        if(!own)return;
        auto snap=snapshotWindow(*own);
        ui_->postAsync([h,snap]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(ws)applyWindowAppearance(*ws,snap,true);
        });
    }
    void addControl(const std::shared_ptr<GuiControlObject>& control)override{
        auto h=HWND(hwnd_.load());
        if(!h||!control)return;
        auto snap=snapshotControl(*control);
        ui_->invokeSync([h,snap,control]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto child=std::make_unique<ChildState>();
            child->id=snap.id;child->kind=snap.kind;
            child->control=control;child->canvas=snap.canvas;
            auto* raw=child.get();
            ws->childrenById[snap.id]=std::move(child);
            createChildHwnd(*ws,*raw,snap,control);
        });
    }
    void removeControl(uint32_t id)override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        ui_->invokeSync([h,id]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto it=ws->childrenById.find(id);
            if(it==ws->childrenById.end())return;
            if(it->second->hwnd){
                applyChildTooltip(*ws,*it->second,"");
                ws->childrenByHwnd.erase(it->second->hwnd);
                DestroyWindow(it->second->hwnd);
            }
            ws->childrenById.erase(it);
            InvalidateRect(h,nullptr,TRUE);
        });
    }
    void clearControls()override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        ui_->invokeSync([h]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            for(auto& [id,child]:ws->childrenById){
                if(child->hwnd){
                    applyChildTooltip(*ws,*child,"");
                    DestroyWindow(child->hwnd);
                }
            }
            ws->childrenByHwnd.clear();
            ws->childrenById.clear();
            InvalidateRect(h,nullptr,TRUE);
        });
    }
    void syncControl(const std::shared_ptr<GuiControlObject>& control)override{
        auto h=HWND(hwnd_.load());
        if(!h||!control)return;
        auto snap=snapshotControl(*control);
        ui_->postAsync([h,snap]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto it=ws->childrenById.find(snap.id);
            if(it!=ws->childrenById.end())syncChildHwnd(*ws,*it->second,snap);
        });
    }
    void syncControlGeometry(const std::shared_ptr<GuiControlObject>& control)override{
        auto h=HWND(hwnd_.load());
        if(!h||!control)return;
        auto snap=snapshotControl(*control);
        ui_->postAsync([h,snap]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto it=ws->childrenById.find(snap.id);
            if(it==ws->childrenById.end()||!it->second->hwnd)return;
            int hVal=snap.kind==GuiControlKind::ComboBox?std::max(snap.height,220):snap.height;
            SetWindowPos(it->second->hwnd,nullptr,snap.x,snap.y,snap.width,hVal,SWP_NOZORDER|SWP_NOACTIVATE);
            if((snap.kind==GuiControlKind::Label||snap.kind==GuiControlKind::Frame)&&(snap.backColor>>24)==0)
                InvalidateRect(h,nullptr,TRUE);
        });
    }
    void focusControl(uint32_t id)override{
        auto h=HWND(hwnd_.load());
        if(!h)return;
        ui_->postAsync([h,id]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto it=ws->childrenById.find(id);
            if(it!=ws->childrenById.end()&&it->second->hwnd)SetFocus(it->second->hwnd);
        });
    }
    void presentCanvas(const std::shared_ptr<GuiControlObject>& control)override{
        auto h=HWND(hwnd_.load());
        if(!h||!control)return;
        const uint32_t id=control->id;
        ui_->postAsync([h,id]{
            if(!IsWindow(h))return;
            auto* ws=reinterpret_cast<WindowState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if(!ws)return;
            auto it=ws->childrenById.find(id);
            if(it==ws->childrenById.end()||!it->second->hwnd)return;
            InvalidateRect(it->second->hwnd,nullptr,FALSE);
        });
    }
    void drawCanvasText(const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int size)override{
        bool crispKeyed=false;
        if(auto own=owner_.lock())crispKeyed=own->transparentColor!=0;
        renderCanvasTextGdi(control,x,y,utf8,color,size,crispKeyed);
    }
    static void renderCanvasTextGdi(const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int size,bool crispKeyed){
        if(!control||!control->canvas||utf8.empty())return;
        auto& surface=*control->canvas;
        if(surface.width<=0||surface.height<=0)return;
        std::wstring wide=utf8ToWide(utf8);
        if(wide.empty())return;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc)return;
        HFONT font=createControlFont(control->fontName,size,control->bold,control->italic,crispKeyed);
        HGDIOBJ oldFont=font?SelectObject(dc,font):nullptr;
        SIZE ext{};
        GetTextExtentPoint32W(dc,wide.c_str(),int(wide.size()),&ext);
        const int tw=std::max(1,int(ext.cx)+4);
        const int th=std::max(1,int(ext.cy)+2);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth=tw;
        bmi.bmiHeader.biHeight=-th;
        bmi.bmiHeader.biPlanes=1;
        bmi.bmiHeader.biBitCount=32;
        bmi.bmiHeader.biCompression=BI_RGB;
        uint32_t* bits=nullptr;
        HBITMAP dib=CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,reinterpret_cast<void**>(&bits),nullptr,0);
        if(dib&&bits){
            HGDIOBJ oldBmp=SelectObject(dc,dib);
            std::fill_n(bits,size_t(tw)*size_t(th),0u);
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,RGB(255,255,255));
            TextOutW(dc,0,0,wide.c_str(),int(wide.size()));
            GdiFlush();
            const uint32_t srcA=(color>>24)&0xFFu;
            const uint32_t rgb=color&0x00FFFFFFu;
            for(int py=0;py<th;++py){
                const int dy=y+py;
                if(dy<0||dy>=surface.height)continue;
                for(int px=0;px<tw;++px){
                    const int dx=x+px;
                    if(dx<0||dx>=surface.width)continue;
                    const uint32_t cov=bits[size_t(py)*size_t(tw)+size_t(px)]&0xFFu;
                    if(cov==0)continue;
                    const uint32_t effA=(srcA*cov+127u)/255u;
                    if(effA>0)surface.pixel(dx,dy,(effA<<24)|rgb);
                }
            }
            SelectObject(dc,oldBmp);
            DeleteObject(dib);
        }
        if(oldFont)SelectObject(dc,oldFont);
        if(font)DeleteObject(font);
        DeleteDC(dc);
    }
private:
    std::shared_ptr<GuiUiThread> ui_;
    std::weak_ptr<GuiObject> owner_;
    std::atomic<intptr_t> hwnd_{0};
};

class WindowsGuiService final : public GuiService {
public:
    std::shared_ptr<GuiWindowHandle> createWindow(const std::shared_ptr<GuiObject>& owner,Location at)const override{
        try{
            auto ui=ensureThread();
            return std::make_shared<WindowsGuiHandle>(std::move(ui),owner);
        }catch(const std::exception& e){
            throw Error(at,e.what(),ErrorCode::Internal);
        }
    }
    void drawCanvasText(const std::shared_ptr<GuiObject>& owner,const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int size)const override{
        WindowsGuiHandle::renderCanvasTextGdi(control,x,y,utf8,color,size,owner&&owner->transparentColor!=0);
    }
    bool drawCanvasImage(const std::shared_ptr<GuiObject>&,const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& pathUtf8,int width,int height)const override{
        if(!control||!control->canvas||pathUtf8.empty())return false;
        namespace fs=std::filesystem;
        std::error_code ec;
        auto p=fs::u8path(pathUtf8);
        if(!fs::is_regular_file(p,ec))return false;
        const auto fsize=fs::file_size(p,ec);
        const auto mtime=fs::last_write_time(p,ec);
        std::shared_ptr<CachedImage> cached;
        {
            std::lock_guard lock(imageMutex_);
            auto it=imageCache_.find(pathUtf8);
            if(it!=imageCache_.end()&&it->second->fileSize==fsize&&it->second->mtime==mtime){
                cached=it->second;
            }
        }
        if(!cached){
            int imgW=0,imgH=0;
            std::vector<uint32_t> imgPixels;
            if(!decodeImageToArgb32(utf8ToWide(pathUtf8),imgW,imgH,imgPixels)||imgW<=0||imgH<=0)return false;
            auto entry=std::make_shared<CachedImage>();
            entry->width=imgW;
            entry->height=imgH;
            entry->fileSize=fsize;
            entry->mtime=mtime;
            entry->pixels=std::move(imgPixels);
            std::lock_guard lock(imageMutex_);
            if(imageCache_.size()>=64)imageCache_.clear();
            imageCache_[pathUtf8]=entry;
            cached=std::move(entry);
        }
        control->canvas->blitArgb(x,y,cached->pixels.data(),cached->width,cached->height,width,height);
        return true;
    }
    bool anchorWindowRect(const std::shared_ptr<GuiObject>& owner,GuiAnchor anchor,int64_t marginX,int64_t marginY,bool fullScreen,int64_t& outX,int64_t& outY)const override{
        if(!owner)return false;
        auto snap=snapshotWindow(*owner);
        const DWORD style=computeWindowStyle(snap);
        const DWORD exStyle=computeWindowExStyle(snap);
        int outW=0,outH=0;
        computeOuterRect(snap,style,exStyle,outW,outH);
        HMONITOR mon=nullptr;
        if(owner->handle&&owner->handle->hwnd())
            mon=MonitorFromWindow(HWND(owner->handle->hwnd()),MONITOR_DEFAULTTONEAREST);
        if(!mon)mon=MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize=sizeof(mi);
        if(!GetMonitorInfoW(mon,&mi))return false;
        const RECT& area=fullScreen?mi.rcMonitor:mi.rcWork;
        const int64_t areaW=int64_t(area.right)-int64_t(area.left);
        const int64_t areaH=int64_t(area.bottom)-int64_t(area.top);
        computeGuiAnchorPosition(int64_t(area.left),int64_t(area.top),areaW,areaH,outW,outH,anchor,marginX,marginY,outX,outY);
        return true;
    }
private:
    struct CachedImage {
        int width=0,height=0;
        uintmax_t fileSize=0;
        std::filesystem::file_time_type mtime{};
        std::vector<uint32_t> pixels;
    };
    mutable std::mutex mutex_;
    mutable std::shared_ptr<GuiUiThread> ui_;
    mutable std::mutex imageMutex_;
    mutable std::map<std::string,std::shared_ptr<CachedImage>> imageCache_;
    std::shared_ptr<GuiUiThread> ensureThread()const{
        std::lock_guard lock(mutex_);
        if(!ui_)ui_=std::make_shared<GuiUiThread>();
        return ui_;
    }
};
}

std::shared_ptr<const GuiService> windowsGuiService(){
    return std::make_shared<WindowsGuiService>();
}
}
