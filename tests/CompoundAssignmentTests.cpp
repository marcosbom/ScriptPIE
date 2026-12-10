#include "Core/ProjectSource.h"
#include <iostream>

using namespace pie;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool noDevice(const std::string&,PropertyInfo&){return false;}
int64_t integer(const Runtime& runtime,const char* key){return std::get<int64_t>(runtime.variables().at(key));}
void operators(){
    Runtime runtime(compile(R"(Dim N As Long = 5
N+=2 : N -= 3
N *= 9
N /= 3
N Mod= 5
N <<= 2
N >>= 1
N Or= 1
N And = 7
N Xor= 4
Dim Texto As String = "a"
Texto &= "b"
Dim Curto As Boolean = True
Dim Nao As Boolean = False
Dim Chamadas As Long
Curto Or= Lado()
Nao And= Lado()
Nao Xor= Lado()
Dim B As Byte = 250
Dim W As Wrap Byte = 250
W += 10
On Error Resume Next
B += 10
Dim Overflow As Long = Err.Number
Err.Clear()
N /= 0
Dim Divisao As Long = Err.Number
On Error GoTo 0
)",R"(Function Lado() As Boolean
    Chamadas++
    Return True
End Function
)",noDevice));
    runtime.cycle({});
    check(integer(runtime,"n")==1&&integer(runtime,"divisao")==11,"arithmetic/bitwise assignments and failed division preserve target");
    check(display(runtime.variables().at("texto"))=="ab","concatenation");
    check(truth(runtime.variables().at("curto"))&&truth(runtime.variables().at("nao"))&&integer(runtime,"chamadas")==1,"Boolean And/Or short-circuit and Xor evaluates");
    check(integer(runtime,"b")==250&&integer(runtime,"overflow")==6&&integer(runtime,"w")==4,"checked overflow and explicit Wrap");
}
void indices(){
    Runtime runtime(compile(R"(Dim Buffer(0 To 1) As Long
Dim Chamadas As Long
Dim Lista As New List(Of Long)
Lista.Add(20)
Lista.Add(40)
Buffer(0) = 5
Buffer(1) = 7
Buffer(ObterIndice()) += 10
Lista(ObterIndice()) *= 2
Dim Primeiro As Long = Buffer(0)
Dim Segundo As Long = Buffer(1)
Dim Item As Long = Lista(1)
)",R"(Function ObterIndice() As Long
    Dim R As Long = Chamadas
    Chamadas++
    Return R
End Function
)",noDevice));
    runtime.cycle({});
    check(integer(runtime,"chamadas")==2&&integer(runtime,"primeiro")==15&&integer(runtime,"segundo")==7&&integer(runtime,"item")==80,"array index and collection key run once each");
}
void properties(){
    const SourceUnit alvo{"Alvo.spi",R"(Class Alvo
Public:
    Dado As Long = 10
    Property Get Valor() As Long
        Leu++
        Return This.Dado
    End Property
    Property Let Valor(ByVal Novo As Long)
        Escreveu++
        This.Dado = Novo
    End Property
    Property Get Somente() As Long
        Return This.Dado
    End Property
End Class
Public Leu As Long
Public Escreveu As Long
)",3};
    const SourceUnit raiz{"Fonte.spi",R"(Class Fonte
Public:
    Function Buscar() As Alvo
        Buscas++
        Return Atual
    End Function
    Property Get Filho() As Alvo
        Filhos++
        Return Atual
    End Property
End Class
Public Atual As Alvo
Public Buscas As Long
Public Filhos As Long
)",4};
    const std::string startup=R"(Public Objeto As New Fonte
Public Inicial As New Alvo
Public Outro As New Alvo
Public ConfA As New Timer
Public ConfB As New Timer
Public ConfigAtual As Timer
ConfA.Interval = 50
ConfB.Interval = 50
Set Atual = Inicial
Set ConfigAtual = ConfA
)";
    Runtime runtime(compileSources(R"(Objeto.Buscar().Valor += Trocar()
Objeto.Filho.Valor += 7
ConfigAtual.Interval += TrocarConfig()
Dim Antes As Long = Inicial.Dado
Dim Depois As Long = Outro.Dado
Dim GanhoA As Long = ConfA.Interval
Dim GanhoB As Long = ConfB.Interval
)",R"(Function Trocar() As Long
    Set Atual = Outro
    Return 4
End Function
Function TrocarConfig() As Long
    Set ConfigAtual = ConfB
    Return 25
End Function
)",&startup,{alvo,raiz},noDevice));
    runtime.cycle({});
    const auto watch=runtime.inspectedVariables();
    auto counter=[&](const char* name){return std::get<int64_t>(watch.at(name));};
    check(counter("buscas")==1&&counter("filhos")==1,"method and intermediate getter resolve exactly once");
    check(counter("leu")==2&&counter("escreveu")==2,"one final getter and setter per compound assignment");
    check(integer(runtime,"antes")==14&&integer(runtime,"depois")==17,"RHS cannot retarget a saved destination");
    check(integer(runtime,"ganhoa")==75&&integer(runtime,"ganhob")==50,"integrated property retains its captured receiver");
    bool readonly=false;try{compileSources("Objeto.Buscar().Somente += 1\n","",&startup,{alvo,raiz},noDevice);}catch(const Error&){readonly=true;}check(readonly,"readonly getter rejected at compile time");
}
void diagnostics(){
    for(const char* source:{"Const V = 2\nV += 1\n","Dim A(2) As Long\nA += 1\n","Dim N As Long = 0\nDim M As Long = N += 1\n","Dim N As Long = 1\nN And= True\n"}){
        bool rejected=false;try{compile(source,noDevice);}catch(const Error&){rejected=true;}check(rejected,source);
    }
}
}
int main(){try{operators();indices();properties();diagnostics();
    std::cout<<"PASS: compound operators, array and collection indices, captured receivers, getters/setters and errors\n";return 0;
}catch(const Error& e){std::cerr<<"FAIL BASIC "<<e.where.document<<":"<<e.where.line<<":"<<e.where.column<<": "<<e.what()<<'\n';return 1;}
catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
