#include "Platform.Windows/WindowsUdp.h"
#include <iostream>
#include <thread>

using namespace pie;
using namespace std::chrono_literals;
namespace {
void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
bool resolve(const std::string& name,PropertyInfo& info){info.type=PropertyInfo::Integer;return name=="test.command";}
int64_t numberAt(const Properties& state,const char* name){return std::get<int64_t>(state.at(name));}
void testLoopback(){
    const std::string script=R"(Type Wire Pack 1
    Kind As Byte
    Index As Integer
    Label As String * 4
End Type
Dim A As New UDP
Dim B As New UDP
Dim Packet As Wire
Dim Received As Wire
Dim Raw(-2 To 0) As Byte
Dim Bytes() As Byte
Dim Text As String = "untouched"
Dim TextTwo As String
Dim Cmd As Long
Dim AQueue As Long
Dim BQueue As Long
Dim SeenIndex As Integer
Dim SeenByte As Byte
Dim SeenLabel As String
Dim SeenLen As Long
Dim SeenLower As Long
Dim EmptyRead As Boolean
Dim EmptyPacket As Boolean
Dim SendOk As Boolean
Dim BadCode As Long
Dim Small As Short = 77
Dim SmallSent As Short = 1234
Cmd = Test.Command
Select Case Cmd
Case 1
    A.LocalAddress = "127.0.0.1"
    B.LocalAddress = "127.0.0.1"
    A.Listener = True
    B.Listener = True
    A.TargetAddress = "127.0.0.1"
    B.TargetAddress = "127.0.0.1"
    A.TargetPort = B.BoundPort
    B.TargetPort = A.BoundPort
    UDP.LocalAddress = "127.0.0.1"
    UDP.TargetAddress = "127.0.0.1"
    UDP.TargetPort = A.BoundPort
    EmptyRead = A.ReceiveText(Text)
Case 2
    Packet.Kind = 8
    Packet.Index = 1500
    Packet.Label = "ola"
    Raw(-2) = 45
    Raw(-1) = 0
    Raw(0) = 55
    SendOk = A.Send(Packet) And A.Send(Raw()) And A.SendText("ação") And A.SendText("")
    SendOk = SendOk And B.Send(SmallSent)
Case 3
    B.Receive(Received)
    SeenIndex = Received.Index
    SeenLabel = Received.Label
    B.Receive(Bytes())
    SeenLen = Bytes.Length
    SeenLower = LBound(Bytes)
    SeenByte = Bytes(2)
    B.ReceiveText(Text)
    EmptyPacket = B.ReceiveText(TextTwo)
    A.Receive(Small)
Case 4
    SendOk = UDP.SendText("one") And UDP.SendText("two")
Case 5
    On Error Resume Next
    A.Receive(SmallSent)
    BadCode = Err.Number
Case 6
    A.ReceiveText(TextTwo)
Case 7
    A.Listener = False
Case 8
    UDP.Broadcast = True
    SendOk = UDP.SendText("broadcast flag")
Case 9
    A.Listener = True
    UDP.TargetPort = A.BoundPort
End Select
AQueue = A.Available()
BQueue = B.Available()
)";
    auto program=compile(script,resolve);program.udpServices=windowsUdpServices();Runtime runtime(std::move(program));
    auto step=[&](int64_t command=0){runtime.cycle({{"test.command",command}});};
    auto wait=[&](const auto& ready){
        const auto end=std::chrono::steady_clock::now()+4s;
        do{step();if(ready())return;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<end);
        throw std::runtime_error("UDP loopback timeout");
    };
    auto n=[&](const char* name){return numberAt(runtime.variables(),name);};
    auto flag=[&](const char* name){return truth(runtime.variables().at(name));};
    auto str=[&](const char* name){return display(runtime.variables().at(name));};
    step(1);auto state=runtime.inspectedVariables();
    const auto aPort=numberAt(state,"a.boundport"),bPort=numberAt(state,"b.boundport");
    check(aPort>0&&bPort>0&&aPort!=bPort&&!flag("emptyread")&&str("text")=="untouched","independent ports and empty receive preserves destination");
    step(2);check(flag("sendok"),"loopback send accepts all datagrams");
    wait([&]{return n("aqueue")==1&&n("bqueue")==4;});
    step(3);state=runtime.inspectedVariables();
    check(n("seenindex")==1500&&str("seenlabel").substr(0,3)=="ola","packed Type and fixed string round-trip");
    check(n("seenlen")==3&&n("seenlower")==0&&n("seenbyte")==55,"dynamic Byte array is dimensioned from the datagram");
    check(str("text")==u8"ação"&&flag("emptypacket")&&str("texttwo").empty(),"UTF-8 and empty datagrams preserve boundaries and FIFO");
    check(n("small")==1234&&numberAt(state,"a.lastsize")==2&&numberAt(state,"a.lastsenderport")==bPort&&numberAt(state,"b.lastsenderport")==aPort,"typed scalar size and sender metadata use the listener socket");
    step(4);check(flag("sendok"),"default UDP can send with Listener disabled");
    wait([&]{return n("aqueue")==2;});
    step(5);check(n("badcode")==5&&n("aqueue")==1&&n("smallsent")==1234,"wrong size consumes a datagram without changing the target");
    step(6);check(str("texttwo")=="two","next datagram remains available after bad binary message");
    step(8);wait([&]{return n("aqueue")==1;});
    step(7);state=runtime.inspectedVariables();
    check(n("aqueue")==0&&numberAt(state,"a.boundport")==0&&!truth(state.at("a.listener"))&&truth(state.at("b.listener")),"disabling one listener clears its queue and preserves its peer");
    step(9);state=runtime.inspectedVariables();
    const auto rebound=uint16_t(numberAt(state,"a.boundport"));
    auto sender=windowsUdpServices()->listen("127.0.0.1",0,{});
    for(int i=0;i<100;++i){sender->send("x","127.0.0.1",rebound,false,{});std::this_thread::sleep_for(1ms);}
    wait([&]{return n("aqueue")==64&&numberAt(runtime.inspectedVariables(),"a.dropped")>0;});
    runtime.finishObjects();state=runtime.inspectedVariables();
    check(!truth(state.at("a.listener"))&&!truth(state.at("b.listener")),"runtime shutdown closes all UDP listeners");
    auto reuse=windowsUdpServices()->listen("127.0.0.1",rebound,{});
    check(reuse->port()==rebound,"listener port released on runtime shutdown");
}
void validation(){
    for(const auto* invalid:{"UDP.ReceiveText(\"literal\")\n","UDP.ReceiveText(\"literal\", 3)\n","UDP.Send(\"text\")\n","UDP.LastSize = 2\n","UDP.Open()\n","UDP.SendText(\"x\", \"127.0.0.1\")\n",
                            "Dim S(0 To 1) As String\nUDP.Send(S())\n","UDP.Receive(123)\n"}){
        bool threw=false;try{compile(invalid,resolve);}catch(const Error&){threw=true;}check(threw,"UDP compile contract");
    }
    Runtime runtime(compile("Dim First As String = TypeName(UDP)\nDim U As New UDP\nDim Second As String = TypeName(U)\nDim Queue As Long = U.Available()\n",resolve));
    runtime.cycle({});
    check(display(runtime.variables().at("first"))=="UDP"&&display(runtime.variables().at("second"))=="UDP"&&numberAt(runtime.variables(),"queue")==0,"canonical name and availability before listener");
}
}
int main(){try{
    validation();testLoopback();
    std::cout<<"PASS: UDP typed datagrams, text, FIFO, source address/port, independent ports, empty packets, overflow and cleanup\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
