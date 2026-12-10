#include "Platform.Windows/WindowsDesktop.h"
#include <windows.h>
#include <iostream>

using namespace pie;
namespace {
void check(bool good,const char* reason){if(!good)throw std::runtime_error(std::string(reason)+" (Win32 "+std::to_string(GetLastError())+")");}
bool noDevice(const std::string&,PropertyInfo&){return false;}
int64_t n(const Runtime& rt,const char* key){return std::get<int64_t>(rt.variables().at(key));}
bool b(const Runtime& rt,const char* key){return truth(rt.variables().at(key));}
std::string s(const Runtime& rt,const char* key){return display(rt.variables().at(key));}
Runtime script(const std::string& source,std::shared_ptr<const WindowService> service){
    auto p=compile(source,noDevice);p.windowService=std::move(service);return Runtime(std::move(p));
}
class ActiveFixture final:public WindowService {
public:
    int64_t foreground=85;
    int64_t active()const override{return foreground;}
    bool exists(int64_t hwnd)const override{return hwnd==85;}
    std::vector<int64_t> find(std::string_view,uint32_t,bool,Location)const override{return {};}
    std::string title(int64_t,Location)const override{return std::string("a\0b\0c\0",6);}
    uint32_t processId(int64_t,Location)const override{return 100;}
    WindowRect rect(int64_t,Location)const override{return {-25,40,240,160};}
    WindowRect clientRect(int64_t,Location)const override{return {-17,71,224,121};}
    WindowRect monitorRect(int64_t,Location)const override{return {0,0,1920,1080};}
    bool activate(int64_t,Location)const override{return false;}
    bool move(int64_t,WindowRect,Location)const override{return true;}
    bool setBorderless(int64_t,bool,Location)const override{return true;}
    bool setTopMost(int64_t,bool,Location)const override{return true;}
    uint32_t style(int64_t,bool,Location)const override{return 0x10CF0000u;}
    bool setStyle(int64_t,bool,uint32_t,Location)const override{return true;}
    bool setState(int64_t,WindowState,Location)const override{return true;}
    bool setOpacity(int64_t,uint8_t,Location)const override{return true;}
};
void optionalHandle(){
    auto service=std::make_shared<ActiveFixture>();
    auto rt=script(R"(Dim T As String
Dim Pid As Long
Dim X As Long = 3
Dim Y As Long = 4
Dim Width As Long = 5
Dim Height As Long = 6
Dim ReadOk As Boolean
Dim CliX As Long = 7 : Dim CliY As Long = 8 : Dim CliW As Long = 9 : Dim CliH As Long = 10
Dim CliOk As Boolean
Dim MonX As Long : Dim MonY As Long : Dim MonW As Long : Dim MonH As Long
Dim MonOk As Boolean
Dim Activation As Boolean
Dim BadTitle As Long
Dim BadMove As Long
T = Windows.Title()
Pid = Windows.ProcessId()
ReadOk = Windows.GetRect(X,Y,Width,Height)
CliOk = Windows.GetClientRect(CliX,CliY,CliW,CliH)
MonOk = Windows.GetMonitorRect(MonX,MonY,MonW,MonH)
Activation = Windows.Activate(85)
On Error Resume Next
Windows.Title(0)
BadTitle = Err.Number
Windows.Move(85,0,0,0,100)
BadMove = Err.Number
)",service);
    rt.cycle({});
    check(s(rt,"t")=="abc"&&n(rt,"pid")==100&&b(rt,"readok")&&n(rt,"x")==-25&&n(rt,"height")==160,"omitted HWND uses the active window for all queries");
    check(b(rt,"cliok")&&n(rt,"clix")==-17&&n(rt,"clih")==121&&b(rt,"monok")&&n(rt,"monw")==1920&&n(rt,"monh")==1080,"GetClientRect and GetMonitorRect support omitted HWND");
    check(n(rt,"badtitle")==52&&n(rt,"badmove")==5&&!b(rt,"activation"),"explicit zero is invalid; move dimensions are validated; refused activation is false");
    service->foreground=0;rt.cycle({});
    check(s(rt,"t").empty()&&n(rt,"pid")==0&&!b(rt,"readok")&&n(rt,"x")==-25&&n(rt,"height")==160,"no active window preserves rectangle destinations");
    check(!b(rt,"cliok")&&n(rt,"clix")==-17&&b(rt,"monok")&&n(rt,"monw")==1920,"GetClientRect returns False without active window while GetMonitorRect falls back to primary monitor");
}
struct Desktop {
    HDESK original=GetThreadDesktop(GetCurrentThreadId()),desktop=nullptr;
    Desktop(){
        const auto name=L"ScriptPIEWindowsTest"+std::to_wstring(GetCurrentProcessId());
        desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
        if(!desktop||!SetThreadDesktop(desktop)){
            if(desktop)CloseDesktop(desktop);
            check(false,"create isolated desktop");
        }
    }
    ~Desktop(){SetThreadDesktop(original);CloseDesktop(desktop);}
};
struct Window {
    HWND hwnd;
    explicit Window(const wchar_t* title,bool visible=true):hwnd(CreateWindowExW(0,L"STATIC",title,WS_OVERLAPPEDWINDOW,50,60,300,220,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)){
        check(hwnd!=nullptr,"create fixture window");if(visible)ShowWindow(hwnd,SW_SHOWNOACTIVATE);
    }
    ~Window(){if(hwnd)DestroyWindow(hwnd);}
    int64_t id()const{return int64_t(reinterpret_cast<intptr_t>(hwnd));}
};
void nativeWindows(){
    Desktop isolated;Window first(L"ScriptPIE visor ação I"),second(L"ScriptPIE VISOR II"),hidden(L"ScriptPIE visor hidden",false),other(L"Independent fixture");
    const auto pid=std::to_string(GetCurrentProcessId());
    const std::string main="Dim Pid As Long = "+pid+"\n"+R"(Dim Matches() As Long
Matches = Windows.FindAll("vIsOr", Pid)
Dim Picked As Long = Windows.Find("Visor", Pid)
Dim Count As Long = Matches.Length
Dim FirstMatch As Long = Matches(0)
Dim SecondMatch As Long = Matches(1)
Dim AllWindows() As Long
AllWindows = Windows.List(Pid)
Dim Total As Long = AllWindows.Length
Dim DefaultMatch As Long = Windows.Find("", Pid)
Dim Missing As Long = Windows.Find("No match here", Pid)
Dim OtherPid As Long = Windows.Find("visor", 4294967295)
Dim EmptySet() As Long
EmptySet = Windows.FindAll("missing item", Pid)
Dim EmptyLength As Long = EmptySet.Length
Dim LastTitle As String = Windows.Title(SecondMatch)
Dim CurrentPid As Long = Windows.ProcessId(Picked)
Dim X As Long
Dim Y As Long
Dim Width As Long
Dim Height As Long
Dim Moved As Boolean = Windows.Move(Picked, -10, 22, 250, 180)
Dim ReadOk As Boolean = Windows.GetRect(X,Y,Width,Height,Picked)
Dim Present As Boolean = Windows.Exists(Picked)
Dim CliX As Long : Dim CliY As Long : Dim CliW As Long : Dim CliH As Long
Dim CliBefore As Boolean = Windows.GetClientRect(CliX, CliY, CliW, CliH, Picked)
Dim MonX As Long : Dim MonY As Long : Dim MonW As Long : Dim MonH As Long
Dim MonOk As Boolean = Windows.GetMonitorRect(MonX, MonY, MonW, MonH, Picked)
Dim StyleBefore As UInteger = Windows.GetStyle(Picked)
Dim BorderlessOn As Boolean = Windows.SetBorderless(Picked, True)
Dim StyleBorderless As UInteger = Windows.GetStyle(Picked)
Dim BCliX As Long : Dim BCliY As Long : Dim BCliW As Long : Dim BCliH As Long
Dim BWinX As Long : Dim BWinY As Long : Dim BWinW As Long : Dim BWinH As Long
Windows.GetClientRect(BCliX, BCliY, BCliW, BCliH, Picked)
Windows.GetRect(BWinX, BWinY, BWinW, BWinH, Picked)
Dim BorderlessOff As Boolean = Windows.SetBorderless(Picked, False)
Dim StyleRestored As UInteger = Windows.GetStyle(Picked)
Dim TopOn As Boolean = Windows.SetTopMost(Picked, True)
Dim ExTopOn As UInteger = Windows.GetExStyle(Picked)
Dim TopOff As Boolean = Windows.SetTopMost(Picked, False)
Dim ExTopOff As UInteger = Windows.GetExStyle(Picked)
Dim OpacityOk As Boolean = Windows.SetOpacity(Picked, 180)
Dim ExLayered As UInteger = Windows.GetExStyle(Picked)
On Error Resume Next
Windows.SetState(Picked, 99)
Dim BadState As Long = Err.Number
On Error GoTo 0
)";
    auto service=windowsWindowService();auto rt=script(main,service);rt.cycle({});
    check(n(rt,"count")==2&&n(rt,"firstmatch")==n(rt,"picked")&&n(rt,"firstmatch")!=n(rt,"secondmatch"),"Find returns first in FindAll without ambiguity error");
    check((n(rt,"picked")==first.id()||n(rt,"picked")==second.id())&&n(rt,"total")==3,"titles match as case-insensitive substring, hidden window excluded");
    check(n(rt,"defaultmatch")!=0&&n(rt,"missing")==0&&n(rt,"otherpid")==0&&n(rt,"emptylength")==0,"empty query, absent title, PID filter and empty array");
    check(s(rt,"lasttitle").find("ScriptPIE")==0&&n(rt,"currentpid")==GetCurrentProcessId()&&b(rt,"present"),"explicit title, PID and handle validity");
    check(b(rt,"moved")&&b(rt,"readok")&&n(rt,"x")==-10&&n(rt,"y")==22&&n(rt,"width")==250&&n(rt,"height")==180,"Move and GetRect agree including negative coordinates");
    check(b(rt,"clibefore")&&n(rt,"cliw")<n(rt,"width")&&n(rt,"clih")<n(rt,"height")&&n(rt,"clix")>n(rt,"x")&&n(rt,"cliy")>n(rt,"y"),"GetClientRect measures inner area inside frame");
    check(b(rt,"monok")&&n(rt,"monw")>0&&n(rt,"monh")>0,"GetMonitorRect returns valid monitor bounds");
    check(b(rt,"borderlesson")&&(n(rt,"stylebefore")&WS_CAPTION)!=0&&(n(rt,"styleborderless")&WS_CAPTION)==0&&(n(rt,"styleborderless")&WS_THICKFRAME)==0,"SetBorderless(True) clears caption and frame styles");
    check(n(rt,"bcliw")==n(rt,"bwinw")&&n(rt,"bclih")==n(rt,"bwinh")&&n(rt,"bclix")==n(rt,"bwinx")&&n(rt,"bcliy")==n(rt,"bwiny"),"borderless window client rect matches outer rect");
    check(b(rt,"borderlessoff")&&(n(rt,"stylerestored")&WS_CAPTION)==(n(rt,"stylebefore")&WS_CAPTION),"SetBorderless(False) restores saved styles");
    check(b(rt,"topon")&&(n(rt,"extopon")&WS_EX_TOPMOST)!=0&&b(rt,"topoff")&&(n(rt,"extopoff")&WS_EX_TOPMOST)==0,"SetTopMost toggles WS_EX_TOPMOST");
    check(b(rt,"opacityok")&&(n(rt,"exlayered")&WS_EX_LAYERED)!=0,"SetOpacity enables WS_EX_LAYERED");
    BYTE alpha=0;DWORD flags=0;
    check(GetLayeredWindowAttributes(reinterpret_cast<HWND>(intptr_t(n(rt,"picked"))),nullptr,&alpha,&flags)&&alpha==180&&(flags&LWA_ALPHA)!=0,"SetOpacity applies requested alpha");
    check(n(rt,"badstate")==5,"invalid WindowState rejected");
    // Verify SetState and raw SetStyle/SetExStyle on fixture window.
    const auto idStr=std::to_string(first.id());
    auto stateRt=script(
        "Dim H As Long = "+idStr+"\n"
        "Dim S0 As UInteger = Windows.GetStyle(H)\n"
        "Dim SetOk As Boolean = Windows.SetStyle(H, S0 And (Not 0x00010000))\n"
        "Dim S1 As UInteger = Windows.GetStyle(H)\n"
        "Dim RestoreStyle As Boolean = Windows.SetStyle(H, S0)\n"
        "Dim HiddenOk As Boolean = Windows.SetState(H, WindowState.Hide)\n"
        "Dim VisAfterHide As Long = Windows.Find(\"ação\", "+pid+")\n"
        "Dim Shown As Boolean = Windows.SetState(H, WindowState.Show)\n"
        "Dim MinOk As Boolean = Windows.SetState(H, WindowState.Minimize)\n"
        "Dim RestOk As Boolean = Windows.SetState(H, WindowState.Restore)\n",service);
    stateRt.cycle({});
    check(b(stateRt,"setok")&&(n(stateRt,"s1")&WS_MAXIMIZEBOX)==0&&b(stateRt,"restorestyle"),"SetStyle applies and restores raw style bits");
    check(b(stateRt,"hiddenok")&&n(stateRt,"visafterhide")==0&&b(stateRt,"shown")&&b(stateRt,"minok")&&b(stateRt,"restok")&&IsWindowVisible(first.hwnd)&&!IsIconic(first.hwnd),"SetState transitions Hide/Show/Minimize/Restore");
    const auto closed=other.id();DestroyWindow(other.hwnd);other.hwnd=nullptr;
    auto invalid=script("Dim Pending As Boolean = Windows.Exists("+std::to_string(closed)+")\n",service);
    invalid.cycle({});check(!b(invalid,"pending"),"closed window handle is invalid");
}
void syntax(){
    for(const auto* invalid:{"Dim V As Long\nWindows.GetRect(V,V,V,1)\n","Dim V As Integer\nWindows.GetRect(V,V,V,V)\n","Windows.Find(10)\n","Dim N As Long = Windows.FindAll(\"name\")\n","Windows.Move(1,2,3,4)\n",
        "Windows.SetBorderless(1, 1)\n","Windows.SetTopMost(1)\n","Windows.GetStyle()\n","Windows.SetStyle(1, \"x\")\n","Windows.SetState(1)\n","Windows.SetOpacity(1, \"x\")\n"}){
        bool rejected=false;try{compile(invalid,noDevice);}catch(const Error&){rejected=true;}check(rejected,"malformed Windows call rejected");
    }
}
}
int main(){try{
    syntax();optionalHandle();nativeWindows();
    std::cout<<"PASS: Windows search, geometry, monitor/client rects, borderless, topmost, styles, state and opacity\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
