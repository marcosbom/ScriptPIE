#include "Core/Script.h"
#ifdef _WIN32
#include "Platform.Windows/WindowsNative.h"
#endif
#include <atomic>
#include <iostream>
#include <thread>

using namespace pie;
using namespace std::chrono_literals;
namespace {
void check(bool good,const char* message){if(!good)throw std::runtime_error(message);}
bool noDevice(const std::string&,PropertyInfo&){return false;}
int64_t numberAt(const Runtime& rt,const char* name){return std::get<int64_t>(rt.variables().at(name));}
std::string textAt(const Runtime& rt,const char* name){return display(rt.variables().at(name));}
void waitFor(Runtime& rt,const std::function<bool()>& ready,const char* scenario){
    const auto end=std::chrono::steady_clock::now()+4s;
    do{rt.cycle({});if(ready())return;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<end);
    throw std::runtime_error(std::string("Worker test timed out: ")+scenario);
}
void messaging(){
    const std::string routines=R"(Const Somador As Long = 7
Function Tarefa(ByVal X As Long) As Long
    Dim Mensagem As String
    If Worker.Receive(Mensagem, 2000) Then Worker.Reply(Mensagem & Chr(0))
    While Not Worker.Cancelled
        Worker.Receive(Mensagem, 60000)
    Wend
    Worker.Reply("limpeza")
    Return X + Somador
End Function
)";
    const std::string main=R"(Dim Tempo As Long
Dim W As New Thread
If Tempo = 0 Then
    W.Execute = AddressOf Tarefa
    W.Value = 35
    W.Start
End If
Dim Texto As String
Dim Primeira As String
Dim Ultima As String
Dim Recebidas As Long
Dim Resultado As Long
Dim Estado As String
If Tempo = 0 Then W.Post("ação")
If W.Poll(Texto) Then
    Recebidas++
    If Recebidas = 1 Then
        Primeira = Texto
        W.Cancel
    Else
        Ultima = Texto
    End If
End If
Tempo++
Estado = W.Status
If Estado = "Completed" Then Resultado = W.LastReturn
)";
    Runtime rt(compile(main,routines,noDevice));
    waitFor(rt,[&]{return textAt(rt,"estado")=="Completed"&&numberAt(rt,"recebidas")==2;},"messaging");
    const auto& value=std::get<StringValue>(rt.variables().at("primeira"));
    check(value.length()==5&&value[8]==0&&numberAt(rt,"resultado")==42&&textAt(rt,"ultima")=="limpeza","mailboxes preserve Unicode and NUL; cancel wakes wait and returns result");
}
void isolatedContexts(){
    auto p=compile(R"(Dim A As New Thread
Dim B As New Thread
Dim TextoA As String
Dim TextoB As String
If System.Cycle = 0 Then
    A.Execute = AddressOf Tarefa
    B.Execute = AddressOf Tarefa
    A.Value = 17
    B.Value = 23
    A.Start
    B.Start
    A.Post("primeira")
    B.Post("segunda")
End If
If A.Poll(TextoA) Then A.Cancel
B.Poll(TextoB)
Dim EstadoA As String
Dim EstadoB As String
Dim ResultadoA As Long
Dim ResultadoB As Long
EstadoA = A.Status
EstadoB = B.Status
ResultadoA = A.LastReturn
ResultadoB = B.LastReturn
)",R"(Function Tarefa(ByVal X As Long) As Long
    Dim Mensagem As String = "intacta"
    If Worker.Receive(Mensagem, 60000) Then Worker.Reply(Mensagem)
    If X = 17 Then
        If Worker.Receive(Mensagem, 60000) Then Return -1
        If Not Worker.Cancelled Or Mensagem <> "primeira" Then Return -2
    Else
        If Worker.Cancelled Then Return -3
    End If
    Return X
End Function
)",noDevice);
    Runtime rt(std::move(p));
    waitFor(rt,[&]{return textAt(rt,"estadoa")=="Completed"&&textAt(rt,"estadob")=="Completed"&&!textAt(rt,"textob").empty();},"isolated contexts");
    check(textAt(rt,"textoa")=="primeira"&&textAt(rt,"textob")=="segunda"&&numberAt(rt,"resultadoa")==17&&numberAt(rt,"resultadob")==23,
          "shared entry gets isolated Worker mailboxes, timeout destination and cancellation");
}
void kill(){
    const std::string routines=R"(Function Tarefa(ByVal X As Long) As Long
    On Error Resume Next
    Worker.Reply("pronto")
    Do
        X++
    Loop
    Worker.Reply("impossivel")
    Return X
End Function
)";
    const std::string main=R"(Dim W As New Thread
Dim Texto As String = "intacto"
Dim Rodadas As Long
Dim Estado As String
If Rodadas = 0 Then
    W.Execute = AddressOf Tarefa
    W.Start
End If
If W.Poll(Texto) Then W.Stop
Estado = W.Status
Rodadas++
)";
    Runtime rt(compile(main,routines,noDevice));
    waitFor(rt,[&]{return textAt(rt,"estado")=="Stopped";},"stop BASIC loop");
    check(textAt(rt,"texto")=="pronto"&&numberAt(rt,"rodadas")>1,"Stop escapes pure BASIC loops and On Error; no Return");
}
void nativeKill(){
    auto entered=std::make_shared<std::atomic_bool>(false),released=std::make_shared<std::atomic_bool>(false),returned=std::make_shared<std::atomic_bool>(false);
    struct Release {std::shared_ptr<std::atomic_bool> flag;~Release(){*flag=true;}} cleanup{released};
    const auto main=R"(Dim W As New Thread
If System.Cycle = 0 Then
    W.Execute = AddressOf Tarefa
    W.Start
End If
Dim Pedir As Boolean = False
Pedir = Test.Kill
If Pedir Then W.Stop
Dim Estado As String
Estado = W.Status
Dim Texto As String = "intacto"
W.Poll(Texto)
)";
    auto p=compile(main,R"(Declare Sub Espera Lib "worker-probe.dll" ()
Function Tarefa(ByVal X As Long) As Long
    Espera()
    Worker.Reply("A DLL voltou")
    Return X
End Function
)",[](const std::string& name,PropertyInfo& info){info.type=PropertyInfo::Boolean;return name=="test.kill";});
    p.nativeServices.independent=[entered,released,returned](NativeServices& target){
        target.call=[entered,released,returned](const Routine&,std::vector<NativeArgument>&,StringCode,Location,NativeOutcome&)->Value{
            *entered=true;while(!*released)std::this_thread::sleep_for(1ms);*returned=true;return int64_t(0);
        };
    };
    Runtime rt(std::move(p));
    rt.cycle({{"test.kill",false}});
    auto until=std::chrono::steady_clock::now()+3s;
    while(!*entered&&std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(1ms);
    check(*entered,"worker entered native code");
    for(int i=0;i<5;++i)rt.cycle({{"test.kill",true}});
    check(textAt(rt,"estado")=="Stopping"&&!*returned,"kill does not wait for or interrupt the DLL");
    *released=true;
    do{rt.cycle({{"test.kill",false}});if(textAt(rt,"estado")=="Stopped")break;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<until);
    check(*returned&&textAt(rt,"estado")=="Stopped"&&textAt(rt,"texto")=="intacto","first native return checkpoint prevents further BASIC work");
}
void objectLifecycle(){
    auto p=compile(R"(Dim W As New Thread
Dim Command As Long
Dim Text As String = "initial"
Dim Received As Long
Dim Posted As Boolean
Dim StateRead As String
Dim ResultRead As Long
Dim ErrorRead As String
Command = Test.Command
Select Case Command
Case 1
    W.Value = 35
    W.Execute = AddressOf Work
    W.Start
Case 2
    W.Pause
Case 3
    Posted = W.Post("echo")
Case 4
    W.Resume
Case 5
    W.Cancel
Case 6
    W.Stop
Case 7
    W.Value = 91
    W.Start
Case 8
    W.Start
Case 9
    W.Execute = AddressOf Fault
    W.Start
End Select
If W.Poll(Text) Then Received++
StateRead = W.Status
ResultRead = W.LastReturn
ErrorRead = W.Error
)",R"(Function Work(ByVal X As Long) As Long
    Worker.Reply("ready")
    Dim Item As String
    Do Until Worker.Cancelled
        If Worker.Receive(Item, 60000) Then Worker.Reply(Item)
    Loop
    Worker.Reply("cleanup")
    Return X + 7
End Function
Function Fault(ByVal X As Long) As Long
    Return X / 0
End Function
)",[](const std::string& name,PropertyInfo& info){info.type=PropertyInfo::Integer;return name=="test.command";});
    Runtime rt(std::move(p));
    auto step=[&](int64_t command=0){rt.cycle({{"test.command",command}});};
    auto wait=[&](const std::function<bool()>& ready){
        const auto end=std::chrono::steady_clock::now()+4s;
        do{step();if(ready())return;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<end);
        throw std::runtime_error("Thread object timeout: "+textAt(rt,"stateread"));
    };
    auto status=[&](const char* expected){return textAt(rt,"stateread")==expected;};
    step();check(status("Idle")&&textAt(rt,"text")=="initial","Idle Poll preserves the destination");
    step(1);wait([&]{return numberAt(rt,"received")==1;});
    step(2);wait([&]{return status("Paused");});
    step(7); // Update the next argument; Start while paused should be a no-op.
    step(3);check(truth(rt.variables().at("posted")),"Post accepts data while paused");
    for(int i=0;i<4;++i)step();
    check(status("Paused")&&numberAt(rt,"received")==1,"pause retains messages without consuming them");
    step(4);wait([&]{return numberAt(rt,"received")==2;});
    check(textAt(rt,"text")=="echo","Resume continues the same worker and mailbox");
    step(2);wait([&]{return status("Paused");});
    step(5);wait([&]{return status("Completed")&&numberAt(rt,"received")==3;});
    check(numberAt(rt,"resultread")==42&&textAt(rt,"text")=="cleanup","Cancel wakes pause and cooperates; the starting argument is copied");
    const auto snapshot=rt.inspectedVariables();
    check(display(snapshot.at("w.status"))=="Completed"&&std::get<int64_t>(snapshot.at("w.lastreturn"))==42,"Thread properties appear in Watch");
    step(8);wait([&]{return numberAt(rt,"received")==4;});
    check(status("Running")&&numberAt(rt,"resultread")==0,"Start after completion creates a fresh run");
    step(2);wait([&]{return status("Paused");});
    step(6);wait([&]{return status("Stopped");});
    check(numberAt(rt,"resultread")==0&&numberAt(rt,"received")==4,"Stop wakes pause and does not allow a cleanup reply or return");
    step(9);wait([&]{return status("Failed");});
    check(!textAt(rt,"errorread").empty()&&numberAt(rt,"resultread")==0,"callback errors produce Failed and Error");
}
void objectNativePause(){
    auto entered=std::make_shared<std::atomic_bool>(false),released=std::make_shared<std::atomic_bool>(false);
    struct Release {std::shared_ptr<std::atomic_bool> flag;~Release(){*flag=true;}} cleanup{released};
    auto p=compile("Dim W As New Thread\nIf System.Cycle = 0 Then\nW.Execute = AddressOf Work\nW.Start\nEnd If\nIf Test.Pause Then W.Pause\nIf Test.Resume Then W.Resume\nDim StateRead As String\nStateRead = W.Status\n",
        "Declare Sub Espera Lib \"thread-probe.dll\" ()\nFunction Work(ByVal X As Long) As Long\nEspera()\nReturn -1\nEnd Function\n",
        [](const std::string& name,PropertyInfo& info){info.type=PropertyInfo::Boolean;return name=="test.pause"||name=="test.resume";});
    p.nativeServices.independent=[entered,released](NativeServices& services){
        services.call=[entered,released](const Routine&,std::vector<NativeArgument>&,StringCode,Location,NativeOutcome&)->Value{
            *entered=true;while(!*released)std::this_thread::sleep_for(1ms);return int64_t(0);
        };
    };
    Runtime rt(std::move(p));rt.cycle({{"test.pause",false},{"test.resume",false}});
    const auto deadline=std::chrono::steady_clock::now()+4s;
    while(!*entered&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
    check(*entered,"object entered the native call");
    rt.cycle({{"test.pause",true},{"test.resume",false}});
    check(textAt(rt,"stateread")=="Pausing","pause is pending while the DLL has not returned");
    *released=true;
    auto wait=[&](const char* expected,bool resume){
        const auto end=std::chrono::steady_clock::now()+4s;
        do{rt.cycle({{"test.pause",false},{"test.resume",resume}});if(textAt(rt,"stateread")==expected)return;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<end);
        throw std::runtime_error(std::string("expected Thread status ")+expected);
    };
    wait("Paused",false);wait("Completed",true);
    check(std::get<int64_t>(rt.inspectedVariables().at("w.lastreturn"))==-1,"-1 is a valid Thread result");
}
void defaultThread(){
    Runtime rt(compile(R"(If System.Cycle = 0 Then
    Thread.Execute = AddressOf Tarefa
    Thread.Value = 41
    Thread.Start
End If
Dim Estado As String
Dim Resultado As Long
Dim Texto As String
Thread.Poll(Texto)
Estado = Thread.Status
Resultado = Thread.LastReturn
)",R"(Function Tarefa(ByVal X As Long) As Long
    Worker.Reply("ok")
    Return X + 1
End Function
)",noDevice));
    waitFor(rt,[&]{return textAt(rt,"estado")=="Completed"&&textAt(rt,"texto")=="ok";},"default Thread");
    check(numberAt(rt,"resultado")==42&&display(rt.inspectedVariables().at("thread.status"))=="Completed","default Thread runs Worker entry and appears in Watch");
}
void reject(){
    const std::string launch="Dim W As New Thread\nW.Execute = AddressOf Tarefa\n";
    const std::string start="Function Tarefa(ByVal X As Long) As Long\n";
    const std::string uses=start+"If Worker.Cancelled Then Return X\nReturn X + 1\nEnd Function\n";
    auto invalid=[&](const std::string& main,const std::string& code,const std::string& expected={}){
        bool threw=false;try{compile(main,code,noDevice);}catch(const Error& e){threw=std::string(e.what()).find(expected)!=std::string::npos;}
        check(threw,"compile-time worker diagnostic");
    };
    invalid(launch,"Function Tarefa(ByRef X As Long) As Long\nReturn X\nEnd Function\n");
    invalid("Dim Acao As Long = AddressOf Tarefa\n",start+"Return X\nEnd Function\n");
    invalid("Dim Fora As Long\n"+launch,start+"Return Aux()\nEnd Function\nFunction Aux() As Long\nReturn Fora\nEnd Function\n");
    invalid("Dim Fora(0) As Long\n"+launch,start+"Fora(0) = X\nReturn X\nEnd Function\n");
    invalid("Dim Fora As New Json\n"+launch,start+"Fora.Clear()\nReturn X\nEnd Function\n");
    invalid(launch,start+"#DefFunc Aux() As Long\nReturn System.Fps\n#EndDef\nReturn Aux()\nEnd Function\n");
    invalid("Worker.Reply(\"x\")\n","","assinatura");
    invalid("Dim Pare As Boolean = Worker.Cancelled\n","","assinatura");
    invalid("Dim W As New Worker\n","");
    invalid("","Function Tarefa(X As Long) As Long\nIf Worker.Cancelled Then Return X\nEnd Function\n","assinatura");
    invalid("",uses,"vinculada");
    invalid("Dim X As Long = Tarefa(42)\n"+launch,uses,"usa Worker");
    invalid(launch+"Tarefa(42)\n",uses,"usa Worker");
    invalid(launch,uses+"Function Aux() As Long\nReturn Tarefa(42)\nEnd Function\n","usa Worker");
    invalid(launch,start+"If X <> 0 Then Return Tarefa(0)\nWorker.Reply(\"x\")\nReturn X\nEnd Function\n","usa Worker");
    invalid(launch+"Timer.Execute = AddressOf Tarefa\n",uses,"usa Worker");
    invalid(launch,start+"#DefFunc Aux() As Long\nWorker.Reply(\"x\")\nReturn 0\n#EndDef\nReturn Aux()\nEnd Function\n","assinatura");
    invalid(launch,start+"Worker.Receive(\"x\", 100)\nReturn X\nEnd Function\n","gravavel");
    invalid(launch,start+"Worker.Cancelled = False\nReturn X\nEnd Function\n","gravaveis");
    invalid(launch,start+"If Worker.Cancelled() Then Return X\nEnd Function\n","propriedade");
    for(const auto* old:{"CreateThread(0, 0)","CancelThread(0)","KillThread(0)","ThreadPost(0, \"\")","ThreadPoll(0, S)","ThreadReceive(S)","ThreadReply(\"\")","ThreadCancelled()","ThreadDone(0)","ThreadStatus(0)","ThreadResult(0)","ThreadError(0)","ThreadRelease(0)"})
        invalid(std::string("Dim S As String\n")+old+"\n","","desconhecida");
    // The signature by itself remains usable for ordinary BASIC functions.
    compile(launch+"Dim X As Long = Tarefa(42)\n",start+"Return X\nEnd Function\n",noDevice);
    invalid("Dim W As New Thread\nW.Execute = AddressOf Job\n","Function Job(ByRef X As Long) As Long\nReturn X\nEnd Function\n");
    invalid("Dim W As New Thread\nW.Execute = AddressOf Job\n","Function Job(ByVal X As Long) As Long\nDim Nested As New Thread\nReturn X\nEnd Function\n");
    invalid("Dim W As New Thread\nW.Status = \"Paused\"\n","");
    invalid("Dim W As New Thread\nW.Poll(\"literal\")\n","");
    invalid("Dim W As New Thread\nW.Start(1)\n","");
}
void windowsSleep(){
#ifdef _WIN32
    auto p=compile(R"(Dim W As New Thread
If System.Cycle = 0 Then
    W.Execute = AddressOf Tarefa
    W.Start
End If
Dim Texto As String
Dim Estado As String
If W.Poll(Texto) Then W.Stop
Estado = W.Status
)",R"(Declare Sub Sleep Lib "kernel32.dll" (ByVal Milissegundos As Integer)
Function Tarefa(ByVal X As Long) As Long
    Worker.Reply("ok")
    Do
        Sleep(10)
    Loop
End Function
)",noDevice);
    p.nativeServices=windowsNativeServices();Runtime rt(std::move(p));
    waitFor(rt,[&]{return textAt(rt,"estado")=="Stopped";},"stop after Win32 Sleep");
    check(textAt(rt,"texto")=="ok","Windows Declare available to worker with an independent native service");
#endif
}
}
int main(){try{
    reject();defaultThread();messaging();isolatedContexts();kill();nativeKill();windowsSleep();objectLifecycle();objectNativePause();
    std::cout<<"PASS: isolated workers and Thread objects, FIFO, pause/resume, cooperative cancel, stop, result and DLL return\n";return 0;
}catch(const std::exception& failure){std::cerr<<"FAIL: "<<failure.what()<<'\n';return 1;}}
