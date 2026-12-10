#include "Platform.Windows/WindowsControls.h"
#include "Platform.Windows/WindowsDesktop.h"
#include <windows.h>
#include <chrono>
#include <iostream>

using namespace pie;
using namespace std::chrono_literals;
namespace {
constexpr wchar_t FixtureClass[]=L"ScriptPIEControlsFixture";
constexpr wchar_t FixtureTitle[]=L"ScriptPIE Controls Fixture";
void check(bool ok,const char* detail){if(!ok)throw std::runtime_error(std::string(detail)+" (Win32 "+std::to_string(GetLastError())+")");}
bool noDevice(const std::string&,PropertyInfo&){return false;}
int64_t n(const Runtime& rt,const char* key){return std::get<int64_t>(rt.variables().at(key));}
bool b(const Runtime& rt,const char* key){return truth(rt.variables().at(key));}
std::string s(const Runtime& rt,const char* key){return display(rt.variables().at(key));}
Runtime script(const std::string& source){
    auto p=compile(source,noDevice);p.controlService=windowsControlService();p.windowService=windowsWindowService();return Runtime(std::move(p));
}
WNDPROC originalEdit=nullptr;
LRESULT CALLBACK slowEdit(HWND hwnd,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_GETTEXT||message==WM_SETTEXT)Sleep(1600);
    return CallWindowProcW(originalEdit,hwnd,message,wp,lp);
}
LRESULT CALLBACK fixtureWindow(HWND hwnd,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_COMMAND&&LOWORD(wp)==102&&HIWORD(wp)==BN_CLICKED){SetDlgItemTextW(hwnd,103,L"clicked");return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(hwnd,message,wp,lp);
}
HWND child(HWND parent,int id,const wchar_t* cls,const wchar_t* text,DWORD style,int y){
    auto hwnd=CreateWindowExW(0,cls,text,WS_CHILD|style,12,y,230,24,parent,reinterpret_cast<HMENU>(intptr_t(id)),GetModuleHandleW(nullptr),nullptr);
    check(hwnd!=nullptr,"create child control");return hwnd;
}
int fixture(){
    const auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.lpfnWndProc=fixtureWindow;wc.hInstance=instance;wc.lpszClassName=FixtureClass;
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    check(RegisterClassW(&wc)!=0,"register fixture class");
    auto main=CreateWindowExW(0,FixtureClass,FixtureTitle,WS_OVERLAPPEDWINDOW,40,60,350,250,nullptr,nullptr,instance,nullptr);
    check(main!=nullptr,"create fixture window");
    child(main,101,L"EDIT",L"",WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,12);
    child(main,102,L"BUTTON",L"Confirmar",WS_VISIBLE|BS_PUSHBUTTON,42);
    child(main,103,L"STATIC",L"Aguardando",WS_VISIBLE|SS_LEFT,72);
    const auto group=child(main,104,L"STATIC",L"",SS_LEFT,102);
    child(group,105,L"EDIT",L"nested",0,0);
    child(main,106,L"EDIT",L"first duplicate",0,132);
    child(group,106,L"EDIT",L"second duplicate",0,0);
    const auto slow=child(main,107,L"EDIT",L"slow",0,152);
    child(main,108,L"BUTTON",L"Disabled",WS_DISABLED|BS_PUSHBUTTON,182);
    originalEdit=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(slow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(slowEdit)));
    check(originalEdit!=nullptr,"install slow fixture control");
    ShowWindow(main,SW_SHOWNOACTIVATE);
    MSG msg{};int received;
    while((received=GetMessageW(&msg,nullptr,0,0))>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return received<0?1:0;
}
struct Desktop {
    HDESK original=GetThreadDesktop(GetCurrentThreadId()),desktop=nullptr;
    std::wstring name=L"ScriptPIEControlsTest"+std::to_wstring(GetCurrentProcessId());
    Desktop(){
        desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
        if(!desktop||!SetThreadDesktop(desktop)){if(desktop)CloseDesktop(desktop);check(false,"create isolated desktop");}
    }
    ~Desktop(){SetThreadDesktop(original);CloseDesktop(desktop);}
};
struct FixtureProcess {
    HANDLE process=nullptr;
    DWORD pid=0;
    HWND window=nullptr;
    explicit FixtureProcess(Desktop& desktop){
        std::wstring path(32768,L'\0');const auto length=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
        check(length&&length<path.size(),"resolve fixture executable");path.resize(length);
        auto command=L"\""+path+L"\" --fixture";
        STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.lpDesktop=desktop.name.data();
        PROCESS_INFORMATION info{};
        check(CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info)!=FALSE,"launch fixture on isolated desktop");
        process=info.hProcess;pid=info.dwProcessId;CloseHandle(info.hThread);
    }
    ~FixtureProcess(){
        if(window)PostMessageW(window,WM_CLOSE,0,0);
        if(WaitForSingleObject(process,window?2800:0)==WAIT_TIMEOUT){TerminateProcess(process,1);WaitForSingleObject(process,1000);}
        CloseHandle(process);
    }
    void waitForWindow(){
        const auto deadline=std::chrono::steady_clock::now()+5s;
        do{
            auto candidate=FindWindowW(FixtureClass,FixtureTitle);DWORD owner=0;
            if(candidate&&GetWindowThreadProcessId(candidate,&owner)&&owner==pid&&IsWindowVisible(candidate)){window=candidate;return;}
            if(WaitForSingleObject(process,10)==WAIT_OBJECT_0)break;
        }while(std::chrono::steady_clock::now()<deadline);
        check(false,"fixture window did not appear");
    }
};
void validate(){
    for(const auto* invalid:{"Controls.Click()\n","Controls.SetText(1, 2)\n","Controls.FindById(1, \"101\")\n","Controls.List(1)\n","Dim N As Long = Controls.List(1)\n","Dim C As New Controls\n"}){
        bool rejected=false;try{compile(invalid,noDevice);}catch(const Error&){rejected=true;}check(rejected,"compiler validates Controls signatures");
    }
    bool rejected=false;
    try{compile("Dim W As New Thread\nW.Execute = AddressOf Tarefa\n","Function Tarefa(ByVal X As Long) As Long\nReturn Controls.Id(X)\nEnd Function\n",noDevice);}catch(const Error& error){rejected=std::string(error.what()).find("Controls")!=std::string::npos;}
    check(rejected,"worker cannot use Controls");
}
void native(){
    Desktop desktop;FixtureProcess fixture(desktop);fixture.waitForWindow();
    auto rt=script("Dim Pid As Long = "+std::to_string(fixture.pid)+"\n"+R"(Dim Janela As Long = Windows.Find("ScriptPIE Controls Fixture", Pid)
Dim Itens() As Long
Itens = Controls.List(Janela)
Dim Count As Long = Itens.Length
Dim Edit As Long = Controls.FindById(Janela, 101)
Dim Botao As Long = Controls.FindById(Janela, 102)
Dim StatusHwnd As Long = Controls.FindById(Janela, 103)
Dim Nested As Long = Controls.FindById(Janela, 105)
Dim Disabled As Long = Controls.FindById(Janela, 108)
Dim Missing As Long = Controls.FindById(Janela, 999)
Dim Vazio() As Long
Vazio = Controls.List(Nested)
Dim EmptyCount As Long = Vazio.Length
Dim EditId As Long = Controls.Id(Edit)
Dim EditClass As String = Controls.ClassName(Edit)
Dim Initial As String = Controls.GetText(Edit)
Dim Wrote As Boolean = Controls.SetText(Edit, "ação Ω")
Dim ReadBack As String = Controls.GetText(Edit)
Dim Cleared As Boolean = Controls.SetText(Edit, "")
Dim AfterClear As String = Controls.GetText(Edit)
Dim WrongType As Boolean = Controls.Click(Edit)
Dim DisabledClick As Boolean = Controls.Click(Disabled)
Dim Clicked As Boolean = Controls.Click(Botao)
Dim Result As String = Controls.GetText(StatusHwnd)
On Error Resume Next
Controls.FindById(Janela, 106)
Dim Ambiguous As Long = Err.Number
Controls.FindById(Janela, 2147483648)
Dim IdRange As Long = Err.Number
Controls.GetText(0)
Dim Invalid As Long = Err.Number
Controls.Id(Janela)
Dim NotChild As Long = Err.Number
Controls.SetText(Edit, "a" & Chr(0) & "b")
Dim NulText As Long = Err.Number
)");
    rt.cycle({});
    check(n(rt,"count")==9&&n(rt,"nested")!=0&&n(rt,"missing")==0&&n(rt,"emptycount")==0,"list nested and hidden controls; empty and missing forms");
    check(n(rt,"editid")==101&&(s(rt,"editclass")=="Edit"||s(rt,"editclass")=="EDIT"),"inspect control identity");
    check(s(rt,"initial").empty()&&b(rt,"wrote")&&s(rt,"readback")=="ação Ω"&&b(rt,"cleared")&&s(rt,"afterclear").empty(),"Unicode and empty text round trip across processes");
    check(!b(rt,"wrongtype")&&!b(rt,"disabledclick")&&b(rt,"clicked")&&s(rt,"result")=="clicked","click only an enabled button; parent receives BN_CLICKED");
    check(n(rt,"ambiguous")==5&&n(rt,"idrange")==5&&n(rt,"invalid")==52&&n(rt,"notchild")==52&&n(rt,"nultext")==5,"ambiguous ID, invalid handles and NUL rejected");
    auto slow=script("Dim Janela As Long = "+std::to_string(reinterpret_cast<intptr_t>(fixture.window))+"\n"+R"(Dim H As Long = Controls.FindById(Janela, 107)
Dim Wrote As Boolean = True
On Error Resume Next
Controls.GetText(H)
Dim TimeoutError As Long = Err.Number
Wrote = Controls.SetText(H, "late")
)");
    const auto start=std::chrono::steady_clock::now();slow.cycle({});
    check(std::chrono::steady_clock::now()-start<1200ms&&n(slow,"timeouterror")==57&&!b(slow,"wrote"),"hung control does not stall the loop");
}
}
int main(int argc,char** argv){try{
    if(argc==2&&std::string_view(argv[1])=="--fixture")return fixture();
    validate();native();
    std::cout<<"PASS: Controls Win32 descendants, IDs, Unicode, click, errors and bounded cross-process messages\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
