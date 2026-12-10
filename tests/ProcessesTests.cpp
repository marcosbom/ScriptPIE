#include "Platform.Windows/WindowsProcesses.h"
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <cstring>
#include <iostream>
#include <thread>

using namespace pie;
using namespace std::chrono_literals;
namespace {
namespace fs=std::filesystem;
void check(bool good,const char* detail){if(!good)throw std::runtime_error(detail);}
struct ArgumentList {
    int count=0;
    wchar_t** values=CommandLineToArgvW(GetCommandLineW(),&count);
    ~ArgumentList(){if(values)LocalFree(values);}
};
struct TempDir {
    fs::path root=fs::temp_directory_path()/("scriptpie-processes-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    TempDir(){check(fs::create_directory(root),"create test working directory");}
    ~TempDir(){std::error_code error;fs::remove_all(root,error);}
};
struct Handle {HANDLE value;~Handle(){if(value)CloseHandle(value);}};
fs::path self(){
    std::wstring path(32768,L'\0');
    const auto length=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    check(length&&length<path.size(),"resolve fixture executable");path.resize(length);return path;
}
std::string quoted(const fs::path& path){return "\""+path.u8string()+"\"";}
void mark(const fs::path& path){std::ofstream file(path);file<<'1';check(bool(file),"write fixture gate");}
int waitForGate(const wchar_t* filename,int code){
    const auto deadline=std::chrono::steady_clock::now()+8s;
    while(std::chrono::steady_clock::now()<deadline){
        if(GetFileAttributesW(filename)!=INVALID_FILE_ATTRIBUTES)return code;
        std::this_thread::sleep_for(5ms);
    }
    return 70;
}
#pragma pack(push,1)
struct MemoryProbeData {
    uint8_t u8=0xA5;
    int8_t i8=-42;
    int16_t i16=-12345;
    uint16_t u16=54321;
    int32_t i32=-123456789;
    uint32_t u32=3123456789U;
    int64_t i64=-9000000000000LL;
    uint64_t u64=18000000000000000000ULL;
    float f32=-125.5f;
    double f64=3.1415926535;
    int32_t arr[4]{10,20,30,40};
    char ansi[16]{'B','a','s','q','u','e','t','e',0,'X','Y','Z',0,0,0,0};
    char ansiNoNull[8]{'A','B','C','D','E','F','G','H'};
    wchar_t wide[16]{L'H',L'O',L'T',L'D',L'3',L'_',0x00E9,0,L'Z',0};
    int32_t leafValue=777;
};
#pragma pack(pop)
int memoryProbeFixture(){
    MemoryProbeData data{};
    struct Node2 { int32_t pad=0; int32_t* leaf=nullptr; } node2{0,&data.leafValue};
    struct Node1 { int32_t pad=0; Node2* next=nullptr; } node1{0,&node2};
    Node1* root=&node1;
    Node1* nullRoot=nullptr;
    auto* pages=static_cast<uint8_t*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if(!pages)return 80;
    pages[4093]='O';pages[4094]='K';pages[4095]=0;
    DWORD oldProt=0;
    if(!VirtualProtect(pages+4096,4096,PAGE_NOACCESS,&oldProt))return 81;
    auto* roPage=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if(!roPage)return 82;
    roPage[0]=0x5A;
    if(!VirtualProtect(roPage,4096,PAGE_READONLY,&oldProt))return 83;
    std::ofstream out("probe-addrs.txt");
    out<<uintptr_t(&data)<<'\n'<<uintptr_t(&root)<<'\n'<<uintptr_t(&nullRoot)<<'\n'
       <<uintptr_t(pages+4093)<<'\n'<<uintptr_t(pages+4096)<<'\n'<<uintptr_t(roPage)<<'\n'
       <<int64_t(offsetof(Node1,next))<<'\n'<<int64_t(offsetof(Node2,leaf))<<'\n';
    out.close();
    if(!out)return 84;
    const int code=waitForGate(L"mem.go",55);
    VirtualFree(pages,0,MEM_RELEASE);
    VirtualFree(roPage,0,MEM_RELEASE);
    return code;
}
int fixture(const ArgumentList& args){
    if(std::wstring_view(args.values[1])==L"--released")return waitForGate(L"release.go",42);
    if(std::wstring_view(args.values[1])==L"--memory-probe")return memoryProbeFixture();
    if(std::wstring_view(args.values[1])!=L"--probe"||args.count!=8)return 71;
    const wchar_t* expected[]{L"",L"a b",L"C:\\dados\\",L"a\"b",L"prévia",L"&|%XYZ%"};
    for(int i=0;i<6;++i)if(std::wstring_view(args.values[i+2])!=expected[i])return 72+i;
    if(!std::ofstream("verified.txt").put('1'))return 79;
    return waitForGate(L"run.go",259);
}
bool resolve(const std::string& name,PropertyInfo& info){info.type=PropertyInfo::Integer;return name=="test.command";}
Runtime script(const std::string& source){auto program=compile(source,resolve);program.processService=windowsProcessService();return Runtime(std::move(program));}
int64_t number(const Runtime& rt,const char* name){return std::get<int64_t>(rt.variables().at(name));}
bool boolean(const Runtime& rt,const char* name){return truth(rt.variables().at(name));}
void lifecycle(){
    TempDir temporary;
    const auto main=std::string(R"(Dim Args(-2 To 4) As String
Dim App As New Process
Dim Observer As Process
Dim Cmd As Long
Dim Pid As Long
Dim InitialRunning As Boolean
Dim Running As Boolean
Dim EndCode As Long
Dim TooEarly As Long
Dim Released As Boolean
Dim ReleasedAgain As Boolean
Dim Untracked As Long
Dim EarlyRestart As Long
Dim Opened As Boolean
Cmd = Test.Command
Select Case Cmd
Case 1
    Args(-2) = "--probe"
    Args(-1) = ""
    Args(0) = "a b"
    Args(1) = "C:\dados\"
    Args(2) = "a""b"
    Args(3) = "prévia"
    Args(4) = "&|%XYZ%"
    App.Executable = )")+quoted(self())+"\n    App.Directory = "+quoted(temporary.root)+R"(
    Pid = App.Start(Args())
    InitialRunning = App.Running
    Set Observer = New Process
    Opened = Observer.Open(Pid)
    On Error Resume Next
    Dim Code As Long = App.ExitCode
    TooEarly = Err.Number
    App.Start(Args())
    EarlyRestart = Err.Number
    On Error GoTo 0
Case 2
    Released = App.Close()
    ReleasedAgain = App.Close()
    On Error Resume Next
    Dim Unbound As Long = App.ExitCode
    Untracked = Err.Number
    On Error GoTo 0
End Select
If App.Pid > 0 Then
    Running = App.Running
    If Not Running And Not Observer.Running Then EndCode = Observer.ExitCode
End If
)";
    auto rt=script(main);auto step=[&](int64_t command=0){rt.cycle({{"test.command",command}});};
    step(1);
    check(number(rt,"pid")>0&&boolean(rt,"initialrunning")&&boolean(rt,"opened")&&number(rt,"tooearly")==52&&number(rt,"earlyrestart")==52,"Start and Open share the target; running process cannot be replaced");
    mark(temporary.root/"run.go");
    const auto end=std::chrono::steady_clock::now()+6s;
    do{step();if(number(rt,"endcode")==259)break;std::this_thread::sleep_for(5ms);}while(std::chrono::steady_clock::now()<end);
    check(!boolean(rt,"running")&&number(rt,"endcode")==259&&fs::exists(temporary.root/"verified.txt"),"native argv, working directory and exit code 259 survive roundtrip");
    step(2);check(boolean(rt,"released")&&!boolean(rt,"releasedagain")&&number(rt,"untracked")==52,"release clears tracking and is idempotent");
}
void releaseRunning(bool finishRuntime){
    TempDir temporary;
    auto rt=script("Dim Args(0 To 0) As String\nArgs(0) = \"--released\"\nProcess.Executable = "+quoted(self())+"\nProcess.Directory = "+quoted(temporary.root)+
        "\nDim Pid As Long = Process.Start(Args())\n"+
        (finishRuntime?"":"Dim Released As Boolean = Process.Close()\n"));
    rt.cycle({});
    Handle observer{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(number(rt,"pid")))};
    check(observer.value!=nullptr,"open independent observer handle");
    if(finishRuntime)rt.finishObjects();else check(boolean(rt,"released"),"release active process handle");
    check(WaitForSingleObject(observer.value,0)==WAIT_TIMEOUT,"process stays alive after tracking ends");
    mark(temporary.root/"release.go");
    DWORD code=0;
    check(WaitForSingleObject(observer.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(observer.value,&code)&&code==42,"untracked process continues normally");
}
void validation(){
    for(const auto* invalid:{"Processes.Start()\n","Process.Start(\"arg\")\n","Dim A(0) As Long\nProcess.Start(A())\n","Process.Open(\"10\")\n",
        "Processes.Find()\n","Processes.List()\n","Process.Running = True\n","Dim S As New Processes\n",
        "Process.LaunchAccess = True\n","Process.Memory.PointerSize = 4\n","Dim M As New Process.Memory\n",
        "Dim M As Process\nSet M = Process.Memory\n","Dim M As Process\nSet M = Process.Debug\n",
        "Dim N As Long = Process.PointerSize\n","Dim N As Long = Process.Debug.PointerSize\n",
        "Dim N As Long = Process.Memory.PointerSize()\n",
        "System.ProcessId = 1\n","System.Affinity = 1.5\n","Process.Affinity = True\n","Processes.SystemAffinity(1)\n","Process.Open(1, \"Control\")\n",
        "Processes.Kill()\n","Processes.Kill(\"10\")\n","Process.Memory.ReadByte()\n","Process.Memory.ReadByte(\"0\")\n",
        "Process.Memory.WriteByte(1)\n","Process.Memory.WriteFloat(1, \"x\")\n","Process.Memory.ReadString(1)\n","Process.Memory.ReadString(1, 8, 1)\n",
        "Dim S(0) As String\nProcess.Memory.ResolvePointer(1, S())\n","Dim S(0) As String\nProcess.Memory.ReadArray(1, S())\n",
        "Process.Memory.ReadType(1, 123)\n","Process.Memory.WriteType(1, 123)\n","Process.Memory.WriteString(1, \"a\")\n",
        "Process.Memory.IsReadable(1)\n","Process.Memory.ModuleBase(123)\n"}){
        bool rejected=false;try{compile(invalid,resolve);}catch(const Error&){rejected=true;}check(rejected,"compiler validates Process and Processes signatures");
    }
    auto rt=script("On Error Resume Next\nProcess.Executable = \"relative.exe\"\nProcess.Start()\nDim PathError As Long = Err.Number\nProcess.Executable = \"C:\\unknown.exe\" & Chr(0)\nDim NulError As Long = Err.Number\n");
    rt.cycle({});check(number(rt,"patherror")==5&&number(rt,"nulerror")==5,"path and NUL validation happen before launch");
}
void discover(){
    auto rt=script("Dim W As Process\nSet W = New Process\nDim Found As Long = Processes.Find(\"PrOcEsSeS_TeStS\")\nDim Pids() As Long\n"
        "Pids = Processes.List(\"PrOcEsSeS_TeStS\")\nDim Match As Boolean\nFor Each Item As Long In Pids\n"
        "If Item = Found Then Match = True\nNext Item\nDim Opened As Boolean = W.Open("+std::to_string(GetCurrentProcessId())+")\n"
        "Dim Active As Boolean = W.Running\nDim Observed As Long = W.Pid\nDim Missing() As Long\nMissing = Processes.List(\"__spie_absent_fixture__\")\n"
        "Dim EmptyCount As Long = Missing.Length\nDim MissingPid As Long = Processes.Find(\"__spie_absent_fixture__\")\nW.Close()\n");
    rt.cycle({});
    check(boolean(rt,"match")&&number(rt,"found")>0,"case-insensitive List/Find snapshot matches executable names");
    check(boolean(rt,"opened")&&boolean(rt,"active")&&number(rt,"observed")==GetCurrentProcessId(),"Process.Open tracks an existing PID");
    check(number(rt,"emptycount")==0&&number(rt,"missingpid")==0,"discovery returns empty results for absent names");
}
void inventory(){
    TempDir temporary;
    auto rt=script("Process.Executable = "+quoted(self())+"\nProcess.Directory = "+quoted(temporary.root)+R"(
Dim Args(0 To 0) As String
Args(0) = "--released"
Dim Id As Long = Process.Start(Args())
Dim Present As Boolean = Processes.Exists(Id)
Dim ZeroExists As Boolean = Processes.Exists(0)
Dim Image As String = Processes.Name(Id)
Dim FullPath As String = Processes.Path(Id)
Dim Parent As Long = Processes.ParentPid(Id)
Dim ParentImage As String = Processes.ParentName(Id)
Dim ParentPath As String = Processes.ParentPath(Id)
Dim Command As String = Processes.CommandLine(Id)
Dim ThreadTotal As Long = Processes.Threads(Id)
Dim Account As String = Processes.User(Id)
Dim Working As ULong = Processes.Memory(Id)
Dim ExplicitWorking As ULong = Processes.Memory(Id, MemoryKind.Working)
Dim Commit As ULong = Processes.Memory(Id, MemoryKind.Commit)
Dim Created As Date = Processes.CreatedAt(Id)
Dim CpuMs As Double = Processes.CpuTimeMs(Id)
Dim Session As Long = Processes.SessionId(Id)
On Error Resume Next
Err.Clear()
Dim ResidentPrivate As ULong = Processes.Memory(Id, MemoryKind.Private)
Dim PrivateError As Long = Err.Number
Dim PrivateDetail As String = Err.Description
Err.Clear()
Dim ResidentShared As ULong = Processes.Memory(Id, MemoryKind.Shared)
Dim SharedError As Long = Err.Number
Err.Clear()
Processes.Memory(Id, 99)
Dim InvalidKind As Long = Err.Number
Err.Clear()
Processes.Name(4294967295)
Dim MissingError As Long = Err.Number
)");
    rt.cycle({});
    Handle child{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(number(rt,"id")))};
    mark(temporary.root/"release.go");
    DWORD code=0;check(child.value&&WaitForSingleObject(child.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(child.value,&code)&&code==42,"inventory fixture exits normally");
    const auto& v=rt.variables();
    check(boolean(rt,"present")&&!boolean(rt,"zeroexists")&&lower(display(v.at("image")))==lower(self().filename().u8string())&&
          fs::equivalent(fs::u8path(display(v.at("fullpath"))),self()),"name and path match the fixture");
    check(number(rt,"parent")==GetCurrentProcessId()&&lower(display(v.at("parentimage")))==lower(self().filename().u8string())&&
          fs::equivalent(fs::u8path(display(v.at("parentpath"))),self()),"parent identity matches the test process");
    DWORD session=0;check(ProcessIdToSessionId(GetCurrentProcessId(),&session)&&number(rt,"session")==session&&number(rt,"threadtotal")>0&&
          !display(v.at("account")).empty()&&display(v.at("command")).find("--released")!=std::string::npos,"session, threads, user and command line");
    check(std::holds_alternative<DateValue>(v.at("created"))&&std::get<double>(v.at("cpums"))>=0,"creation and cumulative CPU types");
    check(std::get<uint64_t>(v.at("working"))>0&&std::get<uint64_t>(v.at("explicitworking"))>0&&std::get<uint64_t>(v.at("commit"))>0,"memory returns bytes as ULong");
    const auto unavailable=number(rt,"privateerror");check(unavailable==number(rt,"sharederror")&&(unavailable==0||unavailable==57),"EX2 availability is reported");
    if(unavailable==0)check(std::get<uint64_t>(v.at("residentprivate"))>0&&std::holds_alternative<uint64_t>(v.at("residentshared")),"private and shared resident counters");
    else std::cout<<"INFO: private working set not supplied by Windows: "<<display(v.at("privatedetail"))<<'\n';
    check(number(rt,"invalidkind")==5&&number(rt,"missingerror")==52,"invalid kind and absent PID are distinct");
}
void affinity(){
    auto pid=script("Dim Id As Long = System.ProcessId\n");pid.cycle({});
    check(number(pid,"id")==GetCurrentProcessId(),"System.ProcessId identifies the host");
    if(GetActiveProcessorGroupCount()!=1){
        auto unsupported=script("On Error Resume Next\nProcesses.SystemAffinity()\nDim Code As Long = Err.Number\n");unsupported.cycle({});
        check(number(unsupported,"code")==57,"multi-group affinity reports unavailable");return;
    }
    DWORD_PTR original=0,active=0;
    check(GetProcessAffinityMask(GetCurrentProcess(),&original,&active)&&original&&active,"native host affinity");
    struct Restore {DWORD_PTR mask;~Restore(){SetProcessAffinityMask(GetCurrentProcess(),mask);}} restore{original};
    const auto selected=uint64_t(original)&(uint64_t(0)-uint64_t(original));
    auto host=script("Dim Target As ULong = "+std::to_string(selected)+R"(UL
Dim Available As ULong = Processes.SystemAffinity()
Dim Before As ULong = System.Affinity
System.Affinity = Target
Dim During As ULong = System.Affinity
Dim AvailableDuring As ULong = Processes.SystemAffinity()
On Error Resume Next
System.Affinity = 0
Dim Invalid As Long = Err.Number
On Error GoTo 0
System.Affinity = Before
Dim After As ULong = System.Affinity
)");
    host.cycle({});const auto& hv=host.variables();
    auto mask=[](const Properties& v,const char* key){return std::get<uint64_t>(v.at(key));};
    check(mask(hv,"before")==original&&mask(hv,"during")==selected&&mask(hv,"after")==original,"System.Affinity applies and restores the host mask");
    check(mask(hv,"available")==active&&mask(hv,"availableduring")==active,"system-wide mask does not depend on host restrictions");
    check(number(host,"invalid")==5,"zero affinity mask rejected");
    TempDir temporary;
    auto child=script("Process.Executable = "+quoted(self())+"\nProcess.Directory = "+quoted(temporary.root)+
        "\nDim Target As ULong = "+std::to_string(selected)+R"(UL
Dim Args(0 To 0) As String
Args(0) = "--released"
Dim Id As Long = Process.Start(Args())
Dim Watcher As New Process
Dim Opened As Boolean = Watcher.Open(Id)
Dim Before As ULong = Watcher.Affinity
On Error Resume Next
Watcher.Affinity = Target
Dim Denied As Long = Err.Number
Err.Clear()
Dim InvalidOpen As New Process
InvalidOpen.Open(Id, 8)
Dim AccessError As Long = Err.Number
On Error GoTo 0
Watcher.Close()
Dim Controlled As Boolean = Watcher.Open(Id, ProcessAccess.Control)
Watcher.Affinity = Target
Dim During As ULong = Process.Affinity
Process.Affinity = Before
Dim After As ULong = Watcher.Affinity
)");
    child.cycle({});
    Handle observer{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(number(child,"id")))};
    mark(temporary.root/"release.go");
    DWORD result=0;
    check(observer.value&&WaitForSingleObject(observer.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(observer.value,&result)&&result==42,"affinity fixture exits normally");
    const auto& cv=child.variables();
    check(boolean(child,"opened")&&boolean(child,"controlled")&&number(child,"denied")==57&&number(child,"accesserror")==5,"Observe and Control enforce distinct permissions");
    check(mask(cv,"during")==selected&&mask(cv,"after")==mask(cv,"before"),"affinity applies and restores on the retained handle");
    if(const uint64_t outside=~uint64_t(active);outside){
        const auto bit=outside&(uint64_t(0)-outside);
        auto invalid=script("On Error Resume Next\nSystem.Affinity = "+std::to_string(bit)+"UL\nDim Code As Long = Err.Number\nDim Current As ULong = System.Affinity\n");
        invalid.cycle({});check(number(invalid,"code")==5&&mask(invalid.variables(),"current")==original,"unavailable CPU rejected without changing affinity");
    }
}
void launchAccessAndBranches(){
    TempDir temporary;
    auto rt=script("Dim App As New Process\nApp.Executable = "+quoted(self())+"\nApp.Directory = "+quoted(temporary.root)+R"(
Dim DefaultMode As Long = App.LaunchAccess
Dim Args(0) As String
Args(0) = "--released"
App.LaunchAccess = ProcessAccess.Observe
On Error Resume Next
App.LaunchAccess = -1
Dim Invalid As Long = Err.Number
On Error GoTo 0
Dim Configured As Long = App.LaunchAccess
Dim ChildId As Long = App.Start(Args())
Dim Width As Long = App.Memory.PointerSize
Dim Opened As Boolean = Process.Open(ChildId)
Dim OpenWidth As Long = Process.Memory.PointerSize
Dim DefaultConfig As Long = Process.LaunchAccess
App.LaunchAccess = ProcessAccess.Control
On Error Resume Next
Err.Clear()
App.Kill()
Dim KillDenied As Long = Err.Number
Err.Clear()
App.Affinity = 1UL
Dim AffinityDenied As Long = Err.Number
App.Close()
Err.Clear()
Dim MissingWidth As Long = App.Memory.PointerSize
Dim AfterClose As Long = Err.Number
On Error GoTo 0
)");
    rt.cycle({});
    Handle child{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(number(rt,"childid")))};
    mark(temporary.root/"release.go");
    DWORD code=0;
    check(child.value&&WaitForSingleObject(child.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(child.value,&code)&&code==42,"Observe child resumes and exits normally");
    check(number(rt,"defaultmode")==1&&number(rt,"invalid")==5&&number(rt,"configured")==0&&number(rt,"defaultconfig")==1,"LaunchAccess is per instance, validated and not overwritten by Open");
    check(boolean(rt,"opened")&&number(rt,"width")==int64_t(sizeof(void*))&&number(rt,"openwidth")==int64_t(sizeof(void*)),"PointerSize uses each retained process handle");
    check(number(rt,"killdenied")==57&&number(rt,"affinitydenied")==57&&number(rt,"afterclose")==52,"Observe remains in force after editing LaunchAccess; Close clears the branch target");
}
void terminateFixture(){
    TempDir temporary;
    auto rt=script("Dim App As New Process\nDim Args(0 To 0) As String\nDim WasKilled As Boolean\nDim Done As Boolean\nDim Code As Long\n"
        "If Test.Command = 1 Then\nArgs(0) = \"--released\"\nApp.Executable = "+quoted(self())+"\nApp.Directory = "+quoted(temporary.root)+
        "\nApp.Start(Args())\nWasKilled = App.Kill()\nEnd If\nIf App.Pid <> 0 And Not App.Running Then\nCode = App.ExitCode\nDone = True\nEnd If\n");
    rt.cycle({{"test.command",int64_t(1)}});
    const auto until=std::chrono::steady_clock::now()+4s;
    while(!boolean(rt,"done")&&std::chrono::steady_clock::now()<until){std::this_thread::sleep_for(5ms);rt.cycle({{"test.command",int64_t(0)}});}
    check(boolean(rt,"waskilled")&&boolean(rt,"done")&&number(rt,"code")==1,"Kill requests termination and ExitCode reports completion asynchronously");
}
void killByPid(){
    TempDir temporary;
    auto rt=script("Dim App As New Process\nDim Args(0 To 0) As String\nArgs(0) = \"--released\"\nApp.Executable = "+quoted(self())+
        "\nApp.Directory = "+quoted(temporary.root)+R"(
Dim Pid As Long = App.Start(Args())
Dim Killed As Boolean = Processes.Kill(Pid, 77)
Dim Missing As Boolean = Processes.Kill(4294967295)
On Error Resume Next
Processes.Kill(Pid, -1)
Dim BadCode As Long = Err.Number
On Error GoTo 0
)");
    rt.cycle({});
    Handle child{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(number(rt,"pid")))};
    DWORD code=0;
    check(child.value&&WaitForSingleObject(child.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(child.value,&code)&&code==77,"Processes.Kill terminates target with custom exit code");
    check(boolean(rt,"killed")&&!boolean(rt,"missing")&&number(rt,"badcode")==5,"Processes.Kill reports success, absent PID and invalid exit code");
    auto dead=script("Dim Again As Boolean = Processes.Kill("+std::to_string(number(rt,"pid"))+")\n");
    dead.cycle({});
    check(!boolean(dead,"again"),"Processes.Kill returns False for already exited PID");
}
void memoryAccess(){
    TempDir temporary;
    auto launcher=script("Dim App As New Process\nDim Args(0 To 0) As String\nArgs(0) = \"--memory-probe\"\n"
        "App.Executable = "+quoted(self())+"\nApp.Directory = "+quoted(temporary.root)+"\n"
        "App.LaunchAccess = ProcessAccess.Control Or ProcessAccess.MemoryRead Or ProcessAccess.MemoryWrite\n"
        "Dim Pid As Long = App.Start(Args())\n");
    launcher.cycle({});
    const auto pid=DWORD(number(launcher,"pid"));
    check(pid>0,"launch memory probe fixture");
    const auto addrsFile=temporary.root/"probe-addrs.txt";
    const auto deadline=std::chrono::steady_clock::now()+6s;
    while(!fs::exists(addrsFile)&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(5ms);
    uint64_t dataAddr=0,rootAddr=0,nullRootAddr=0,pageEdgeAddr=0,noAccessAddr=0,roAddr=0;
    int64_t off1=0,off2=0;
    bool loaded=false;
    while(!loaded&&std::chrono::steady_clock::now()<deadline){
        std::ifstream in(addrsFile);
        if(in>>dataAddr>>rootAddr>>nullRootAddr>>pageEdgeAddr>>noAccessAddr>>roAddr>>off1>>off2)loaded=true;
        else std::this_thread::sleep_for(5ms);
    }
    check(loaded,"read memory probe addresses");
    const auto baseOff=[&](size_t off){return std::to_string(dataAddr+off)+"UL";};
    const std::string code=
        "Type PairData\n    A As Integer\n    B As UInteger\nEnd Type\n"
        "Dim Reader As New Process\nDim Writer As New Process\nDim RW As New Process\nDim Obs As New Process\n"
        "Dim OpenR As Boolean = Reader.Open("+std::to_string(pid)+", ProcessAccess.MemoryRead)\n"
        "Dim OpenW As Boolean = Writer.Open("+std::to_string(pid)+", ProcessAccess.MemoryWrite)\n"
        "Dim OpenRW As Boolean = RW.Open("+std::to_string(pid)+", ProcessAccess.MemoryRead Or ProcessAccess.MemoryWrite)\n"
        "Dim OpenObs As Boolean = Obs.Open("+std::to_string(pid)+", ProcessAccess.Observe)\n"
        "On Error Resume Next\n"
        "Dim E1 As Long\nObs.Memory.ReadByte("+baseOff(offsetof(MemoryProbeData,u8))+") : E1 = Err.Number : Err.Clear()\n"
        "Dim E2 As Long\nReader.Memory.WriteByte("+baseOff(offsetof(MemoryProbeData,u8))+", 1) : E2 = Err.Number : Err.Clear()\n"
        "Dim E3 As Long\nWriter.Memory.ReadByte("+baseOff(offsetof(MemoryProbeData,u8))+") : E3 = Err.Number : Err.Clear()\n"
        "On Error GoTo 0\n"
        "Dim MainBase As ULong = RW.Memory.ModuleBase()\n"
        "Dim SelfBase As ULong = RW.Memory.ModuleBase("+quoted(self().filename())+")\n"
        "Dim MainSize As ULong = RW.Memory.ModuleSize()\n"
        "Dim KernelBase As ULong = RW.Memory.ModuleBase(\"KERNEL32.DLL\")\n"
        "Dim MissingMod As ULong = RW.Memory.ModuleBase(\"__missing_mod__.dll\")\n"
        "Dim CanReadData As Boolean = RW.Memory.IsReadable("+baseOff(0)+", "+std::to_string(sizeof(MemoryProbeData))+")\n"
        "Dim CanReadNoAccess As Boolean = RW.Memory.IsReadable("+std::to_string(noAccessAddr)+"UL, 4)\n"
        "Dim CanReadZero As Boolean = RW.Memory.IsReadable(0UL, 4)\n"
        "Dim R_U8 As Byte = RW.Memory.ReadByte("+baseOff(offsetof(MemoryProbeData,u8))+")\n"
        "Dim R_I8 As SByte = RW.Memory.ReadSByte("+baseOff(offsetof(MemoryProbeData,i8))+")\n"
        "Dim R_I16 As Short = RW.Memory.ReadShort("+baseOff(offsetof(MemoryProbeData,i16))+")\n"
        "Dim R_U16 As UShort = RW.Memory.ReadUShort("+baseOff(offsetof(MemoryProbeData,u16))+")\n"
        "Dim R_I32 As Integer = RW.Memory.ReadInteger("+baseOff(offsetof(MemoryProbeData,i32))+")\n"
        "Dim R_U32 As UInteger = RW.Memory.ReadUInteger("+baseOff(offsetof(MemoryProbeData,u32))+")\n"
        "Dim R_I64 As Long = RW.Memory.ReadLong("+baseOff(offsetof(MemoryProbeData,i64))+")\n"
        "Dim R_U64 As ULong = RW.Memory.ReadULong("+baseOff(offsetof(MemoryProbeData,u64))+")\n"
        "Dim R_F32 As Float = RW.Memory.ReadFloat("+baseOff(offsetof(MemoryProbeData,f32))+")\n"
        "Dim R_F64 As Double = RW.Memory.ReadDouble("+baseOff(offsetof(MemoryProbeData,f64))+")\n"
        "Dim W_Ok1 As Boolean = RW.Memory.WriteByte("+baseOff(offsetof(MemoryProbeData,u8))+", 0x3C)\n"
        "Dim W_Ok2 As Boolean = RW.Memory.WriteSByte("+baseOff(offsetof(MemoryProbeData,i8))+", 19)\n"
        "Dim W_Ok3 As Boolean = RW.Memory.WriteShort("+baseOff(offsetof(MemoryProbeData,i16))+", 22222)\n"
        "Dim W_Ok4 As Boolean = RW.Memory.WriteUShort("+baseOff(offsetof(MemoryProbeData,u16))+", 60000)\n"
        "Dim W_Ok5 As Boolean = RW.Memory.WriteInteger("+baseOff(offsetof(MemoryProbeData,i32))+", 987654321)\n"
        "Dim W_Ok6 As Boolean = RW.Memory.WriteUInteger("+baseOff(offsetof(MemoryProbeData,u32))+", 4000000000)\n"
        "Dim W_Ok7 As Boolean = RW.Memory.WriteLong("+baseOff(offsetof(MemoryProbeData,i64))+", 12345678901234)\n"
        "Dim W_Ok8 As Boolean = RW.Memory.WriteULong("+baseOff(offsetof(MemoryProbeData,u64))+", 17000000000000000000UL)\n"
        "Dim W_Ok9 As Boolean = RW.Memory.WriteFloat("+baseOff(offsetof(MemoryProbeData,f32))+", 296.25)\n"
        "Dim W_Ok10 As Boolean = RW.Memory.WriteDouble("+baseOff(offsetof(MemoryProbeData,f64))+", -42.125)\n"
        "Dim W_RoFail As Boolean = RW.Memory.WriteByte("+std::to_string(roAddr)+"UL, 1)\n"
        "Dim W_ZeroFail As Boolean = RW.Memory.WriteInteger(0UL, 1)\n"
        "Dim V_U8 As Byte = RW.Memory.ReadByte("+baseOff(offsetof(MemoryProbeData,u8))+")\n"
        "Dim V_I8 As SByte = RW.Memory.ReadSByte("+baseOff(offsetof(MemoryProbeData,i8))+")\n"
        "Dim V_I16 As Short = RW.Memory.ReadShort("+baseOff(offsetof(MemoryProbeData,i16))+")\n"
        "Dim V_U16 As UShort = RW.Memory.ReadUShort("+baseOff(offsetof(MemoryProbeData,u16))+")\n"
        "Dim V_I32 As Integer = RW.Memory.ReadInteger("+baseOff(offsetof(MemoryProbeData,i32))+")\n"
        "Dim V_U32 As UInteger = RW.Memory.ReadUInteger("+baseOff(offsetof(MemoryProbeData,u32))+")\n"
        "Dim V_I64 As Long = RW.Memory.ReadLong("+baseOff(offsetof(MemoryProbeData,i64))+")\n"
        "Dim V_U64 As ULong = RW.Memory.ReadULong("+baseOff(offsetof(MemoryProbeData,u64))+")\n"
        "Dim V_F32 As Float = RW.Memory.ReadFloat("+baseOff(offsetof(MemoryProbeData,f32))+")\n"
        "Dim V_F64 As Double = RW.Memory.ReadDouble("+baseOff(offsetof(MemoryProbeData,f64))+")\n"
        "Dim S_Ansi As String = RW.Memory.ReadString("+baseOff(offsetof(MemoryProbeData,ansi))+", 16)\n"
        "Dim S_Cap As String = RW.Memory.ReadString("+baseOff(offsetof(MemoryProbeData,ansiNoNull))+", 5, False)\n"
        "Dim S_Edge As String = RW.Memory.ReadString("+std::to_string(pageEdgeAddr)+"UL, 64, False)\n"
        "Dim S_Wide As String = RW.Memory.ReadString("+baseOff(offsetof(MemoryProbeData,wide))+", 16, True)\n"
        "Dim S_Empty As String = RW.Memory.ReadString("+baseOff(offsetof(MemoryProbeData,ansi))+", 0)\n"
        "Dim Buf(0 To 3) As Integer\n"
        "Dim ArrReadOk As Boolean = RW.Memory.ReadArray("+baseOff(offsetof(MemoryProbeData,arr))+", Buf())\n"
        "Dim ArrSum1 As Long = Buf(0) + Buf(1) + Buf(2) + Buf(3)\n"
        "Buf(0) = 100 : Buf(1) = 200\n"
        "Dim ArrWriteOk As Boolean = RW.Memory.WriteArray("+baseOff(offsetof(MemoryProbeData,arr))+", Buf(), 2)\n"
        "Dim Buf2(0 To 3) As Integer\n"
        "Dim ArrRead2Ok As Boolean = RW.Memory.ReadArray("+baseOff(offsetof(MemoryProbeData,arr))+", Buf2())\n"
        "Dim ArrSum2 As Long = Buf2(0) + Buf2(1) + Buf2(2) + Buf2(3)\n"
        "Dim ArrFail As Boolean = RW.Memory.ReadArray("+std::to_string(noAccessAddr)+"UL, Buf2())\n"
        "Dim Rec As PairData\n"
        "Dim RecReadOk As Boolean = RW.Memory.ReadType("+baseOff(offsetof(MemoryProbeData,i32))+", Rec)\n"
        "Dim RecA1 As Integer = Rec.A : Dim RecB1 As UInteger = Rec.B\n"
        "Rec.A = -55 : Rec.B = 123456\n"
        "Dim RecWriteOk As Boolean = RW.Memory.WriteType("+baseOff(offsetof(MemoryProbeData,i32))+", Rec)\n"
        "Dim Rec2 As PairData\n"
        "Dim RecRead2Ok As Boolean = RW.Memory.ReadType("+baseOff(offsetof(MemoryProbeData,i32))+", Rec2)\n"
        "Dim RecA2 As Integer = Rec2.A : Dim RecB2 As UInteger = Rec2.B\n"
        "Dim RecFail As Boolean = RW.Memory.WriteType("+std::to_string(roAddr)+"UL, Rec2)\n"
        "Dim Offs(0 To 2) As Long\n"
        "Offs(0) = "+std::to_string(off1)+" : Offs(1) = "+std::to_string(off2)+" : Offs(2) = 0\n"
        "Dim LeafAddr As ULong = RW.Memory.ResolvePointer("+std::to_string(rootAddr)+"UL, Offs())\n"
        "Dim LeafVal As Integer = RW.Memory.ReadInteger(LeafAddr)\n"
        "Dim NullResolved As ULong = RW.Memory.ResolvePointer("+std::to_string(nullRootAddr)+"UL, Offs())\n"
        "Dim ZeroResolved As ULong = RW.Memory.ResolvePointer(0UL, Offs())\n";
    auto rt=script(code);
    rt.cycle({});
    mark(temporary.root/"mem.go");
    Handle child{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)};
    DWORD exitCode=0;
    check(child.value&&WaitForSingleObject(child.value,5000)==WAIT_OBJECT_0&&GetExitCodeProcess(child.value,&exitCode)&&exitCode==55,"memory probe fixture exits normally");
    const auto& v=rt.variables();
    auto u64=[&](const char* k){return std::get<uint64_t>(v.at(k));};
    auto f64=[&](const char* k){return std::get<double>(v.at(k));};
    check(boolean(rt,"openr")&&boolean(rt,"openw")&&boolean(rt,"openrw")&&boolean(rt,"openobs"),"open with MemoryRead/MemoryWrite flags");
    check(number(rt,"e1")==57&&number(rt,"e2")==57&&number(rt,"e3")==57,"MemoryRead and MemoryWrite permissions are enforced");
    check(u64("mainbase")>0&&u64("mainbase")==u64("selfbase")&&u64("mainsize")>0&&u64("kernelbase")>0&&u64("missingmod")==0,"ModuleBase and ModuleSize resolve target modules");
    check(boolean(rt,"canreaddata")&&!boolean(rt,"canreadnoaccess")&&!boolean(rt,"canreadzero"),"IsReadable distinguishes valid, NOACCESS and null ranges");
    check(number(rt,"r_u8")==0xA5&&number(rt,"r_i8")==-42&&number(rt,"r_i16")==-12345&&number(rt,"r_u16")==54321&&
          number(rt,"r_i32")==-123456789&&number(rt,"r_u32")==3123456789LL&&number(rt,"r_i64")==-9000000000000LL&&
          u64("r_u64")==18000000000000000000ULL&&std::abs(f64("r_f32")-(-125.5))<1e-4&&std::abs(f64("r_f64")-3.1415926535)<1e-9,"all 10 scalar memory reads match");
    check(boolean(rt,"w_ok1")&&boolean(rt,"w_ok2")&&boolean(rt,"w_ok3")&&boolean(rt,"w_ok4")&&boolean(rt,"w_ok5")&&
          boolean(rt,"w_ok6")&&boolean(rt,"w_ok7")&&boolean(rt,"w_ok8")&&boolean(rt,"w_ok9")&&boolean(rt,"w_ok10")&&
          !boolean(rt,"w_rofail")&&!boolean(rt,"w_zerofail"),"all 10 scalar memory writes return True; RO/null return False");
    check(number(rt,"v_u8")==0x3C&&number(rt,"v_i8")==19&&number(rt,"v_i16")==22222&&number(rt,"v_u16")==60000&&
          number(rt,"v_i32")==987654321&&number(rt,"v_u32")==4000000000LL&&number(rt,"v_i64")==12345678901234LL&&
          u64("v_u64")==17000000000000000000ULL&&std::abs(f64("v_f32")-296.25)<1e-4&&std::abs(f64("v_f64")-(-42.125))<1e-9,"written scalar values round-trip accurately");
    check(display(v.at("s_ansi"))=="Basquete"&&display(v.at("s_cap"))=="ABCDE"&&display(v.at("s_edge"))=="OK"&&
          display(v.at("s_wide"))=="HOTD3_\xC3\xA9"&&display(v.at("s_empty")).empty(),"ReadString handles ANSI, cap, page boundary, UTF-16LE and zero length");
    check(boolean(rt,"arrreadok")&&number(rt,"arrsum1")==100&&boolean(rt,"arrwriteok")&&boolean(rt,"arrread2ok")&&
          number(rt,"arrsum2")==370&&!boolean(rt,"arrfail"),"ReadArray/WriteArray full, partial and failure preservation");
    check(boolean(rt,"recreadok")&&number(rt,"reca1")==987654321&&number(rt,"recb1")==4000000000LL&&
          boolean(rt,"recwriteok")&&boolean(rt,"recread2ok")&&number(rt,"reca2")==-55&&number(rt,"recb2")==123456&&
          !boolean(rt,"recfail"),"ReadType/WriteType round-trip and failure return False");
    check(u64("leafaddr")==dataAddr+offsetof(MemoryProbeData,leafValue)&&number(rt,"leafval")==777&&
          u64("nullresolved")==0&&u64("zeroresolved")==0,"ResolvePointer walks multi-level chains and returns 0 on null/broken chain");
}
}
int main(){try{
    ArgumentList args;check(args.values!=nullptr,"parse fixture command line");
    if(args.count>1)return fixture(args);
    validation();discover();inventory();lifecycle();releaseRunning(false);releaseRunning(true);terminateFixture();killByPid();affinity();launchAccessAndBranches();memoryAccess();
    std::cout<<"PASS: Processes inventory, lifecycle, Kill, affinity, LaunchAccess and Process.Memory\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
