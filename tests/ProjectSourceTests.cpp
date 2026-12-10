#include "Core/ProjectSource.h"
#include "Core/ProjectProperties.h"
#include "Core/Debug.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include <iostream>
#include <filesystem>
#include <fstream>
using namespace pie;
namespace {
void check(bool yes,const char* what){if(!yes)throw std::runtime_error(what);}
bool noDevice(const std::string&,PropertyInfo&){return false;}
void testProjectDependencyPlan(){
    ProjectDependency include;
    include.name="Selecionado.spi";
    ProjectDependency library;
    library.kind=DependencyKind::Library;
    library.name="Marcada.spx";
    auto plan=prepareIncludes("#Include \"primeiro.spi\"\n#Include \"SELECIONADO.SPI\"\n"
                              "#Library \"MARCADA.SPX\"\n#Library \"Outra.spx\"\n");
    applyProjectDependencies(plan,{include,library});
    check(plan.active.size()==2&&plan.active[0].first=="Selecionado.spi"&&plan.active[1].first=="primeiro.spi"&&
          plan.active[0].second.document==ProjectDependencyDocument&&plan.active[1].second.line==1,
          "selected includes precede directives, deduplicate and keep diagnostic origin");
    check(plan.libraries.size()==2&&plan.libraries[0].first=="Marcada.spx"&&plan.libraries[1].first=="Outra.spx",
          "selected SPX deduplicates case-insensitively while preserving order");
    auto inactive=prepareIncludes("#If False Then\n#Include \"selecionado.spi\"\n#EndIf\n");
    applyProjectDependencies(inactive,{include});
    check(inactive.active.size()==1&&inactive.inactive.empty(),"conditional code does not disable an explicit dependency");
    std::string source;
    for(int i=0;i<16;++i)source+="#Library \"Lib"+std::to_string(i)+".spx\"\n";
    auto tooMany=prepareIncludes(source);
    try{applyProjectDependencies(tooMany,{library});}
    catch(const Error& error){
        check(error.where.document==2&&error.where.line==16&&tooMany.libraries.size()==16,
              "combined library limit with original source location");
        return;
    }
    throw std::runtime_error("expected combined SPX limit failure");
}
void testRoutineVisibility(){
    const std::string init="Public Somado As Long\n";
    const std::string code=R"(Private Function Fatorial(ByVal n As Integer) As Long
    If n <= 1 Then
        Fatorial = 1
    Else
        Fatorial = (Long)n * Fatorial(n - 1)
    End If
End Function
Private Sub Somar(ByVal N As Long)
    Somado = Somado + N
End Sub
Public Function Calcular(ByVal N As Integer) As Long
    Calcular = Fatorial(N)
    Somar(Calcular)
End Function
)";
    const SourceUnit include{"Outra.spi",R"(Private Function Fatorial(ByVal N As Integer) As Long
    Return N + 100
End Function
Function Outra() As Long
    Return Fatorial(4)
End Function
)",3};
    const auto loop="Dim A As Long = Calcular(5)\nDim B As Long = Outra()\n";
    Runtime rt(compileSources(loop,code,&init,{include},noDevice));rt.cycle({});
    auto val=[&](const char* name){return std::get<int64_t>(rt.variables().at(name));};
    check(val("a")==120&&val("b")==104&&val("somado")==120,"recursive private function, private Sub and homonyms in different sources");
    auto reject=[&](const auto& main,const auto& startup,std::vector<SourceUnit> units,int document){
        try{compileSources(main,code,&startup,units,noDevice);}catch(const Error& e){check(e.where.document==document,"private routine diagnostics at caller or duplicate source");return;}
        throw std::runtime_error("private routine unexpectedly visible");
    };
    reject("Dim A As Long = Fatorial(3)\n",init,{include},0);
    reject("Somar(3)\n",init,{include},0);
    reject("",init+"Somar(3)\n",{include},2);
    reject("",init,{{"Invalida.spi","Sub DeFora()\nSomar(3)\nEnd Sub\n",3}},3);
    reject("",init,{{"Duplicada.spi","Private Sub X()\nEnd Sub\nPublic Sub X()\nEnd Sub\n",3}},3);
}
void testModuleStateAndPrivateClasses(){
    const SourceUnit one{"Banco.spi",R"(Private Class Auxiliar
Public:
    Function Codigo() As Long
        Return 80
    End Function
End Class
Module Banco
Private Total As Long = 5
Dim Cache() As Long
Dim Regra As New Auxiliar
Public Visitas As Long
    Function Somar() As Long
        Total++
        Visitas++
        If Visitas = 1 Then ReDim Cache(1)
        Cache(0) = Cache(0) + 1
        Return Total + Regra.Codigo() + Cache(0)
    End Function
End Module
)",3};
    const SourceUnit two{"Outra.spi",R"(Private Class Auxiliar
Public:
    Function Codigo() As Long
        Return 200
    End Function
End Class
Function OutroCodigo() As Long
    Dim A As Auxiliar
    Set A = New Auxiliar
    Return A.Codigo()
End Function
)",4};
    const std::string init="Public Inicial As Long = Banco.Somar()\n";
    const std::string code=R"(Dim DoArquivo As Long
Private Segredo As Long
Public Leituras As Long = 10
Function Registrar() As Long
    DoArquivo++
    Segredo++
    Leituras++
    Return DoArquivo + Segredo + Leituras
End Function
)";
    const std::string loop=R"(Dim A As Long = Banco.Somar()
Dim B As Long = OutroCodigo()
Dim C As Long = Registrar()
Dim Atual As Long = Visitas
Banco.Visitas = Banco.Visitas + 1
)";
    auto make=[&]{return Runtime(compileSources(loop,code,&init,{one,two},noDevice));};
    auto rt=make();rt.cycle({});auto view=rt.inspectedVariables();
    auto val=[](const Properties& p,const char* name){return std::get<int64_t>(p.at(name));};
    check(val(view,"a")==89&&val(view,"b")==200&&val(view,"c")==13&&val(view,"atual")==2&&val(view,"banco.visitas")==3&&val(view,"leituras")==11&&val(view,"inicial")==87,
          "defaults/startup, private module scalars, dynamic arrays, public qualified/simple names and independent private classes");
    check(!view.count("total")&&!view.count("banco.total")&&!view.count("doarquivo")&&!view.count("segredo"),"private variables do not leak to normal Watch");
    rt.cycle({});view=rt.inspectedVariables();check(val(view,"a")==91&&val(view,"c")==16&&val(view,"atual")==4,"module storage persists across cycles");
    auto fresh=make();fresh.cycle({});check(val(fresh.inspectedVariables(),"a")==89,"new Runtime resets module variables");
    Runtime legacy(compile("Dim Primeiro As Long = Registrar()\n",code,noDevice));legacy.cycle({});check(val(legacy.inspectedVariables(),"primeiro")==13,"module variables initialize in legacy projects");
    auto reject=[&](const std::string& main,const std::string& routines,std::vector<SourceUnit> units,int document){
        try{compileSources(main,routines,&init,units,noDevice);}catch(const Error& e){check(e.where.document==document,"visibility error points at original source");return;}
        throw std::runtime_error("expected visibility or ambiguity error");
    };
    reject("Dim X As Long = Banco.Total\n",code,{one,two},0);
    reject("Dim X As Long = DoArquivo\n",code,{one,two},0);
    reject("Dim X As Auxiliar\n",code,{one,two},0);
    reject("Dim X As New Auxiliar\n",code,{one,two},0);
    reject("Dim X As Long = Visitas\n",code,{one,two,{"Terceira.spi","Module Terceiro\nPublic Visitas As Long\nEnd Module\n",5}},0);
    reject("",code,{one,two,{"Exposta.spi","Private Class X\nEnd Class\nPublic Function V() As X\nReturn Nothing\nEnd Function\n",5}},5);
    const auto publicClass=compileSources("Dim X As New Visivel\n","Public Class Visivel\nEnd Class\n",&init,{one,two},noDevice);
    check(publicClass.classes.count("visivel")!=0,"explicit Public Class remains project-visible");
    Runtime order(compile("Dim Ordem As Long = Segundo\n","Public Primeiro As Long = 1\nModule Entre\nPublic Meio As Long = Primeiro + 1\nEnd Module\nPublic Segundo As Long = Meio + 1\n",noDevice));
    order.cycle({});
    check(val(order.inspectedVariables(),"ordem")==3,"explicit initializers follow source order across module boundaries");
}
void testIncludeVariableIsolation(){
    const SourceUnit state{"Estado.spi",R"(Module Inventario
    Public Qtd As Long = 8
    Public Dados() As Long
    Public Caixa As New Registro
End Module
Public Fator As Long = 2
Const Deslocamento As Long = 3
Class Registro
Public:
    Valor As Long = 5
End Class
)",3};
    const std::string startup="Public Externo As Long = 10\nPublic Vetor() As Long\nPublic OutraCaixa As New Registro\n";
    const std::string routines="Public DaAba As Long = 7\n";
    auto reject=[&](const std::string& line){
        try{compileSources("",routines,&startup,{state,{"Consumidor.spi","Sub Testar()\n"+line+"\nEnd Sub\n",4}},noDevice);}
        catch(const Error& e){check(e.where.document==4&&e.where.line==2&&std::string(e.what()).find("Variavel externa em .spi")!=std::string::npos,"external variable is diagnosed in the referencing SPI");return;}
        throw std::runtime_error("external variable accepted: "+line);
    };
    for(const auto* access:{"Dim N As Long = Externo", "Externo++", "For Externo = 1 To 2 : Next Externo",
        "ReDim Vetor(2)", "Dim N As Long = Vetor(0)", "OutraCaixa.Valor += 1",
        "Dim N As Long = DaAba", "Dim N As Long = Qtd", "Inventario.Qtd = 9", "ReDim Dados(2)",
        "Dim N As Long = LBound(Inventario.Dados)", "Inventario.Caixa.Valor = 12", "Dim N As Long = Fator"})reject(access);
    const SourceUnit consumer{"Consumidor.spi",R"(Public Fator As Long = 4
Module Local
    Public Qtd As Long = 6
End Module
Function Transformar(ByVal Externo As Long) As Long
    Dim DaAba As Long = 1
    Return Externo + Fator + Qtd + DaAba
End Function
Sub Preencher(ByRef Destino() As Long)
    ReDim Destino(1)
    Destino(0) = 21
End Sub
Sub Gravar(ByVal Alvo As Registro)
    Alvo.Valor = 17
End Sub
)",4};
    Runtime runtime(compileSources(R"(Dim N As Long = Transformar(Externo)
Preencher(Inventario.Dados)
Gravar(Inventario.Caixa)
Dim Guardado As Long = Inventario.Dados(0) + Inventario.Caixa.Valor + Inventario.Qtd
)",routines,&startup,{state,consumer},noDevice));
    runtime.cycle({});
    check(std::get<int64_t>(runtime.variables().at("n"))==21&&std::get<int64_t>(runtime.variables().at("guardado"))==46,
          "SPI resolves its own same-named state and accepts explicit scalar, ByRef array and reference arguments from the project");
}
void testSpxDeclarations(){
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/ ("scriptpie-spx-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root),"create SPX fixture directory");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    const auto plan=prepareIncludes("#If False Then\n#Library \"Ausente.spx\"\n#EndIf\n#Library \"Teste.spx\"\n#Library \"teste.spx\"\n");
    check(plan.libraries.size()==1&&plan.libraries[0].second.line==4,"SPX conditional selection and duplicate import");
    auto reject=[&](auto run,int line,int document){
        try{run();}catch(const Error& e){check(e.where.line==line&&e.where.document==document,"SPX diagnostic origin");return;}
        throw std::runtime_error("Expected SPX diagnostic");
    };
    reject([&]{loadSpxLibraries(plan,std::string{});},4,2);
    reject([&]{loadSpxLibraries(plan,root.u8string());},4,2);
    std::ofstream(root/"Teste.spx")<<"SPX/2\n";
    reject([&]{loadSpxLibraries(plan,root.u8string());},4,2);
    std::ofstream(root/"Teste.spx")<<"SPX/1\nBinary \"Teste.dll\"\nFunction Somar(ByVal N As Long) As Long Alias \"SomarExport\"\n";
    reject([&]{loadSpxLibraries(plan,root.u8string());},4,2);
    std::ofstream(root/"Teste.dll").put('x'); // An intentionally non-loadable file: the compiler must not execute it.
    std::ofstream(root/"Teste.spx")<<R"(SPX/1
Binary "Teste.dll"
Function Somar(ByVal N As Long) As Long Alias "SomarExport"
Sub Gravar(ByVal N As Long) Alias "GravarExport"
Sub Preencher(ByRef Dados() As Long) Alias "PreencherExport"
Function Dobrar(ByVal Dados() As Long) As Long() Alias "DobrarExport"
Object Contador Create "CriarContador" Destroy "FecharContador"
Function Ler() As Long Alias "LerContador"
Sub Atualizar(ByVal N As Long) Alias "AtualizarContador"
Sub Aplicar(ByRef Dados() As Long) Alias "AplicarContador"
End Object
)";
    const auto declarations=loadSpxLibraries(plan,root.u8string());
    auto compileExample=[&](const std::string& main,const std::string& routines=std::string()){
        return compileSources(main,routines,&plan.initialization,{},noDevice,declarations);
    };
    const auto program=compileExample("Dim Resultado As Long = Somar(41)\n");
    const auto& f=program.routines.at("somar");
    check(f.external&&f.function&&f.entry=="SomarExport"&&fs::u8path(f.library)==root/"Teste.dll","SPX resolves the binary next to the global manifest");
    const auto object=compileExample("Dim O As New Contador\nO.Atualizar(5)\nGravar(O.Ler())\n");
    check(object.classes.count("contador")&&object.routines.at("gravar").external&&!object.routines.at("gravar").function,
          "SPX infers global Function, Sub and native Object from one manifest");
    reject([&]{prepareIncludes("#LoadLibrary \"Teste.spx\"\n");},1,2);
    reject([&]{prepareIncludes("#LoadObject \"Teste.spx\"\n");},1,2);
    reject([&]{prepareIncludes("#Include \"Velho.spbas\"\n");},1,2);
    reject([&]{prepareIncludes("#Include \"Velho.spcls\"\n");},1,2);
    reject([&]{prepareIncludes("#Include \"../Teste.spi\"\n");},1,2);
    reject([&]{compileExample("Dim Resultado As Long = Somar(\"x\")\n");},1,0);
    reject([&]{compileExample("","Function Somar(ByVal X As Long) As Long\nReturn X\nEnd Function\n");},4,2);
    reject([&]{compileExample("Dim Dados(1) As Double\nPreencher(Dados())\n");},2,0);
    reject([&]{compileExample("Dim X As New Contador(1)\n");},1,0);
    reject([&]{compileExample("Dim X As New Contador\nX.Terminate()\n");},2,0);
    check(object.routines.at("contador.ler").external&&object.routines.at("contador.ler").body.empty()&&
          !object.classes.at("contador").spxFactory.empty(),"SPX methods are native bindings with no BASIC wrapper body");
    std::map<int64_t,int64_t> counters;
    int64_t next=9007199254740993LL;
    int created=0,destroyed=0,nativeSteps=0;
    void* first=nullptr;void* second=nullptr;
    const std::string startupArrays="Public Dados(0 To 1) As Long\nPublic Reserva(0 To 1) As Long\n";
    auto native=compileSources(R"(Dim A As New Contador
Dim B As New Contador
Dim C As Contador
Set C = A
A.Atualizar(40)
B.Atualizar(7)
Preencher(Dados())
C.Aplicar(Dados())
B.Aplicar(Reserva())
Dim X As Long = A.Ler()
Dim Y As Long = B.Ler()
Set A = Nothing
Dim Z As Long = C.Ler()
Set C = Nothing
)","",&startupArrays,{},noDevice,declarations);
    native.nativeServices.call=[&](const Routine& routine,auto& args,StringCode,Location,NativeOutcome& outcome)->Value{
        const auto& exportName=routine.entry;
        if(exportName=="CriarContador"){check(args.empty(),"factory has no implicit receiver");++created;counters[next]=0;return next++;}
        if(exportName=="PreencherExport"){
            check(args.size()==1&&args[0].byRef&&args[0].isArray&&args[0].count==2&&args[0].data==first&&args[0].bytes==16,"SPX free Sub passes original numeric array with count");
            static_cast<int64_t*>(args[0].data)[0]=2;return int64_t(0);
        }
        check(!args.empty()&&!args[0].byRef&&args[0].type=="long","SPX method receives the opaque Long as the first argument");
        const auto handle=std::get<int64_t>(args[0].value);
        auto& value=counters.at(handle);
        if(exportName=="FecharContador"){check(args.size()==1,"destructor receives only its handle");++destroyed;counters.erase(handle);return int64_t(0);}
        if(exportName=="LerContador")return value;
        if(exportName=="AtualizarContador"){check(args.size()==2,"declared arguments follow the handle");value=std::get<int64_t>(args[1].value);return int64_t(0);}
        if(exportName=="AplicarContador"){
            check(args.size()==2&&args[1].byRef&&args[1].data==(handle==9007199254740993LL?first:second),"object method forwards original buffer after the handle");
            auto* data=static_cast<int64_t*>(args[1].data);data[0]+=value;outcome.captured=true;outcome.lastError=17;return int64_t(0);
        }
        throw std::runtime_error("unexpected SPX export");
    };
    Runtime rt(std::move(native));rt.initialize(InputFrame{{}, {}, std::chrono::steady_clock::now()});
    rt.withNativeBuffer("Dados",[&](void* p,size_t,size_t,const std::string&){first=p;});
    rt.withNativeBuffer("Reserva",[&](void* p,size_t,size_t,const std::string&){second=p;});
    rt.setDebugHook([&](Runtime&,const DebugPoint& p){if(p.at.document==2)++nativeSteps;});
    rt.cycle({});
    check(nativeSteps==0&&created==2&&destroyed==2&&counters.empty(),"no BASIC step in native methods; lifetime follows the last reference exactly once");
    check(std::get<int64_t>(rt.variables().at("x"))==40&&std::get<int64_t>(rt.variables().at("y"))==7&&
          std::get<int64_t>(rt.variables().at("z"))==40,"independent SPX instances and shared aliases preserve exact handles");
    const auto buffers=rt.arraySnapshots();
    check(std::get<int64_t>(buffers.at("dados").elements[0])==42&&std::get<int64_t>(buffers.at("reserva").elements[0])==7,"native changes appear immediately in the original buffers");
    for(const auto* bad:{"ByRef Dado As Long","ByRef Dados() As Boolean"}){
        std::ofstream(root/"Teste.spx")<<"SPX/1\nBinary \"Teste.dll\"\nSub Alterar("<<bad<<") Alias \"Alterar\"\n";
        reject([&]{loadSpxLibraries(plan,root.u8string());},4,2);
    }
    reject([&]{prepareIncludes("#Library \"../Teste.spx\"\n");},1,2);
}
const SourceUnit guard{"Guarda.spi",R"(Class Guarda
Private:
    Id As Long = 9
Public:
    Sub New(ByVal Id As Long)
        This.Id = Id
        Abertos++
    End Sub
    Sub Destroy()
        Abertos--
        Ordem = Ordem * 10 + Id
    End Sub
    Function Ler() As Long
        Return This.Id
    End Function
End Class
Public Abertos As Long
Public Ordem As Long
)",3};
const SourceUnit tools{"Ferramentas.spi",R"(Module Ferramentas
Private:
    Const Base As Long = 3
    Function Dobro(ByVal x As Long) As Long
        Return x * 2
    End Function
Public:
    Const Versao As Long = Base + 1
    Function Transformar(ByVal x As Long) As Long
        Transformar = Dobro(x) + Versao
    End Function
End Module
)",4};
const std::string startup="Public X As New Guarda(1)\n";
void reject(const std::string& main,const std::string& routines={}){
    try{compileSources(main,routines,&startup,{guard,tools},noDevice);}catch(const Error&){return;}
    throw std::runtime_error("expected compile error: "+main);
}
void testProperties(){
    const SourceUnit unit{"Sintetizador.spi",R"(Class Sintetizador
Private:
    mvarAudioSynth As Long
    TextoInterno As String
Public:
    Sub Initialize(ByVal Inicial As Long)
        mvarAudioSynth = Inicial
        Abertos++
    End Sub
    Sub Terminate()
        Abertos--
        Fechados++
    End Sub
    Property Get AudioSynth() As Long
        AudioSynth = mvarAudioSynth
        Leituras++
    End Property
    Property Let AudioSynth(ByVal vData As Long)
        mvarAudioSynth = vData * 2
        Escritas++
    End Property
    Property Get Texto() As String
        Return TextoInterno
    End Property
    Property Let Texto(ByVal Dado As String)
        TextoInterno = Trim(Dado)
    End Property
    Property Get Total() As Long
        Return mvarAudioSynth
    End Property
    Sub Configurar(ByVal n As Long)
        This.AudioSynth = n
    End Sub
End Class
Public Abertos As Long
Public Fechados As Long
Public Leituras As Long
Public Escritas As Long
)",3};
    const std::string init="Public X As New Sintetizador(10)\n";
    const std::string loop=R"(Dim Inicial As Long = X.AudioSynth
X.AudioSynth = 21
Dim Atual As Long = X.AudioSynth
X.Texto = "  ZZZ  "
Dim TextoVisto As String = X.Texto
Dim Primeiro As String = X.Texto(1)
Dim Anterior As Long = LerLocal()
)";
    const std::string routines=R"(Function LerLocal() As Long
    Dim Guarda As New Sintetizador(3)
    Guarda.Configurar(7)
    Return Guarda.AudioSynth
End Function
)";
    Runtime runtime(compileSources(loop,routines,&init,{unit},noDevice));runtime.cycle({});
    auto integer=[&](const char* key){return std::get<int64_t>(runtime.inspectedVariables().at(key));};
    check(integer("inicial")==10&&integer("atual")==42&&integer("anterior")==14,"Get and Let called automatically, This assignment and instance isolation");
    check(integer("leituras")==3&&integer("escritas")==2,"each access runs exactly once");
    check(display(runtime.variables().at("textovisto"))=="ZZZ"&&display(runtime.variables().at("primeiro"))=="Z","text setter trims and text getter supplies String indexing");
    check(integer("abertos")==1&&integer("fechados")==1,"Initialize and Terminate use routine scope");
    runtime.finishObjects();check(integer("abertos")==0&&integer("fechados")==2,"Terminate of public object runs at shutdown");
    for(const auto source:{"X.Total = 1\n","X.Initialize(2)\n","X.Terminate()\n","X.Texto(1) = \"A\"\n"}){
        bool rejected=false;try{compileSources(source,"",&init,{unit},noDevice);}catch(const Error&){rejected=true;}
        check(rejected,"invalid property assignment or direct lifecycle call rejected");
    }
    for(const auto source:{"Property Get Dado() As Long\nReturn 0\nEnd Property\nProperty Let Dado(ByVal n As String)\nEnd Property\n", "Property Get Dado(ByVal n As Long) As Long\nReturn n\nEnd Property\n", "Property Let Dado(ByRef n() As Long)\nEnd Property\n"}){
        bool rejected=false;auto definition=std::string("Class Outro\nPublic:\n")+source+"End Class\n";
        try{compileSources("","",nullptr,{{"Outro.spi",definition,3}},noDevice);}catch(const Error&){rejected=true;}
        check(rejected,"invalid Property signature rejected");
    }
}
void testObjectReferences(){
    const SourceUnit child{"Filho.spi",R"(Class Filho
Private:
    Numero As Long
Public:
    Sub Initialize(ByVal n As Long)
        Numero = n
        Criados++
    End Sub
    Sub Terminate()
        Fechados++
    End Sub
    Sub Gravar(ByVal n As Long)
        Numero = n
    End Sub
    Function Ler() As Long
        Return Numero
    End Function
End Class
Public Criados As Long
Public Fechados As Long
)",3};
    const SourceUnit branch{"Ramo.spi",R"(Class Ramo
Private:
    Atual As Filho
Public:
    Property Get FilhoAtual() As Filho
        If Atual Is Nothing Then Set Atual = New Filho(8)
        Set FilhoAtual = Atual
    End Property
    Property Set FilhoAtual(ByVal Valor As Filho)
        Set This.Atual = Valor
    End Property
    Property Get SomenteLeitura() As Filho
        Return This.FilhoAtual
    End Property
End Class
)",4};
    const SourceUnit graph{"Arvore.spi",R"(Class Arvore
Private:
    Oculto As Ramo
Public:
    No As Ramo
    Sub Initialize()
        Set No = New Ramo()
    End Sub
    Property Get Portal() As Ramo
        Return No
    End Property
End Class
)",5};
    const std::string init="Public Raiz As New Arvore()\nPublic Fora As Filho\n";
    const std::string loop=R"(Dim Local As Filho
Dim Vazio As Boolean = Local Is Nothing
Dim Inicial As Long = Raiz.Portal.FilhoAtual.Ler()
Set Local = Raiz.No.SomenteLeitura
Dim Mesmo As Boolean = Local Is Raiz.Portal.FilhoAtual
Call Raiz.Portal.FilhoAtual.Gravar(21)
Dim Antes As Long = Local.Ler()
Set Raiz.Portal.FilhoAtual = Novo(42)
Dim Diferente As Boolean = Local Is Not Raiz.No.FilhoAtual
Dim Depois As Long = LerTipo(Raiz.No.FilhoAtual)
Zerar(Local)
Dim Liberados As Long = Fechados
Set Fora = Pegar()
Dim Escapou As Long = Fora.Ler()
Set Fora = Nothing
Dim Codigo As Long
On Error Resume Next
Local.Gravar(20)
Codigo = Err.Number
)";
    const std::string code=R"(Function Novo(ByVal n As Long) As Filho
    Set Novo = New Filho(n)
End Function
Function LerTipo(ByVal item As Filho) As Long
    Return item.Ler()
End Function
Function Pegar() As Filho
    Dim Temp As New Filho(73)
    Return Temp
End Function
Sub Zerar(ByRef item As Filho)
    Set item = Nothing
End Sub
)";
    Runtime rt(compileSources(loop,code,&init,{child,branch,graph},noDevice));rt.cycle({});
    auto n=[&](const char* key){return std::get<int64_t>(rt.inspectedVariables().at(key));};
    auto b=[&](const char* key){return std::get<bool>(rt.variables().at(key));};
    check(b("vazio")&&b("mesmo")&&b("diferente"),"reference defaults, identity and replacement");
    check(n("inicial")==8&&n("antes")==21&&n("depois")==42&&n("escapou")==73,"chained fields/getters/calls and class parameters and returns");
    check(n("liberados")==1&&n("fechados")==2&&n("codigo")==91,"last release runs Terminate; Nothing dereference is error 91");
    rt.finishObjects();check(n("criados")==3&&n("fechados")==3,"child held by the tree survives until shutdown");
    for(const char* bad:{"Dim Item As Filho\nItem = Raiz.No.FilhoAtual\n", "Set Raiz.No.SomenteLeitura = Nothing\n",
        "Set Raiz.No.FilhoAtual = Raiz.No\n", "Set Raiz.No.FilhoAtual = 2\n", "Set Raiz.Oculto.FilhoAtual = Nothing\n", "Raiz.Oculto.FilhoAtual.Gravar(1)\n",
        "Dim Itens() As Filho\n", "Dim Dado As Long\nSet Dado = Nothing\n", "Set Raiz.No.FilhoAtual.Ler = Nothing\n"}){
        bool rejected=false;try{compileSources(bad,code,&init,{child,branch,graph},noDevice);}catch(const Error&){rejected=true;}
        check(rejected,bad);
    }
    const SourceUnit cycle{"Elo.spi",R"(Class Elo
Public:
    Par As Elo
    Sub Terminate()
        Fechados++
    End Sub
End Class
Public Fechados As Long
)",3};
    const std::string count;
    Runtime cyclic(compileSources("Dim A As New Elo()\nDim B As New Elo()\nSet A.Par = B\nSet B.Par = A\n","",&count,{cycle},noDevice));
    cyclic.cycle({});check(std::get<int64_t>(cyclic.inspectedVariables().at("fechados"))==0,"strong references in a cycle retain both objects");
    cyclic.finishObjects();cyclic.finishObjects();check(std::get<int64_t>(cyclic.inspectedVariables().at("fechados"))==2,"cyclic finalization at shutdown is once per object");
}
void testCollections(){
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto base=std::filesystem::temp_directory_path()/("spie-collections-"+std::to_string(stamp));
    std::filesystem::create_directory(base);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{base};
    auto file=[&](const char* name){return "\""+(base/name).u8string()+"\"";};
    {std::ofstream bad(base/"bad.dat",std::ios::binary);bad<<"SPIECOL1";}
    const std::string code=R"(Type Produto
    Nome As String * 8
    Estoque As Long
End Type
)";
    const std::string loop=R"(Dim Catalogo As New Dictionary(Of Long, Produto)
Dim Item As Produto
Item.Nome = "Sensor"
Item.Estoque = 12
Catalogo.AddNew(1042, Item)
Catalogo(1042).Estoque = 0
Dim Estoque As Long = Catalogo(1042).Estoque
Dim ChaveAchada As Long
For Each ID As Long In Catalogo.Keys
    If Catalogo(ID).Estoque = 0 Then ChaveAchada = ID
Next
Dim Copia As Produto
Dim Achou As Boolean = Catalogo.TryGet(1042, Copia)
Dim Ausente As Boolean = Catalogo.TryGet(7, Copia)
Dim Nome As String = Copia.Nome
Dim NaoRemoveu As Boolean = Catalogo.Delete(7)
Dim Removeu As Boolean = Catalogo.Delete(1042)
Dim Vazio As Long = Catalogo.Count
Dim Exato As New Dictionary(Of String, Long)
Exato.AddNew("Debug", 2)
Exato.AddNew("debug", 3)
Dim ContagemExata As Long = Exato.Count
Dim Juntas As New Dictionary(Of String, Long)(vbTextCompare)
Juntas.AddNew("Debug", 9)
Dim Encontrou As Long = Juntas("debug")
Dim Codigo As String
For Each Chave As String In Juntas.Keys
    Codigo = Chave
Next
Dim Lista As New List(Of Long)
Lista.Add(5)
Lista.Insert(0, 2)
Lista.Add(9)
Lista.RemoveAt(2)
Dim Soma As Long
For Each Valor As Long In Lista
    Soma = Soma * 10 + Valor
Next
Dim Dados(-2 To 0) As Long
Dados(-2) = 42
Dim Tabelas As New Dictionary(Of String, Long())
Tabelas.AddNew("DADOS", Dados)
Dados(-2) = 99
Dim Original As Long = Tabelas("DADOS")(-2)
Dim Lidos() As Long
Lidos = Tabelas("DADOS")
Lidos(-2) = 77
Dim Preservado As Long = Tabelas("DADOS")(-2)
Tabelas("DADOS")(-1) = 56
)";
    const std::string persist="Tabelas.Save("+file("array.dat")+")\nJuntas.Save("+file("keys.dat")+")\nLista.Save("+file("list.dat")+")\n"
        "Catalogo.AddNew(-4, Copia)\nCatalogo.Save("+file("reg.dat")+")\nCatalogo.Clear()\nCatalogo.Load("+file("reg.dat")+")\n"
        "Dim NomeLido As String = Catalogo(-4).Nome\n"
        "Dim Textos As New List(Of String)\nTextos.Add(\"A\" & Chr(0) & \"B\")\nTextos.Save("+file("text.dat")+")\nTextos.Clear()\nTextos.Load("+file("text.dat")+")\n"
        "Dim TextoLido As String = Textos(0)\n"
        "Tabelas.Clear()\nTabelas.Load("+file("array.dat")+")\nExato.Load("+file("keys.dat")+")\nLista.Clear()\nLista.Load("+file("list.dat")+")\n"
        "Dim Restaurado As Long = Tabelas(\"DADOS\")(-1)\nDim Modo As Long = Exato(\"DEBUG\")\nDim ListaLida As Long = Lista(1)\n"
        "Dim Falha As Long\nDim FalhaTipo As Long\nDim Duplicada As Long\nDim AtualizarAusente As Long\nOn Error Resume Next\n"
        "Exato.Load("+file("bad.dat")+")\nFalha = Err.Number\nExato.Load("+file("array.dat")+")\nFalhaTipo = Err.Number\n"
        "Exato.AddNew(\"debug\", 42)\nDuplicada = Err.Number\nExato(\"novo\") = 1\nAtualizarAusente = Err.Number\nDim AindaVale As Long = Exato(\"DEBUG\")\n";
    Runtime runtime(compile(loop+persist,code,noDevice));runtime.cycle({});
    auto n=[&](const char* key){return std::get<int64_t>(runtime.variables().at(key));};
    auto b=[&](const char* key){return std::get<bool>(runtime.variables().at(key));};
    check(n("estoque")==0&&n("chaveachada")==1042&&b("achou")&&!b("ausente")&&display(runtime.variables().at("nome")).substr(0,6)=="Sensor","record lookup, chained mutation, traversal and TryGet");
    check(!b("naoremoveu")&&b("removeu")&&n("vazio")==0&&n("contagemexata")==2&&n("encontrou")==9&&display(runtime.variables().at("codigo"))=="Debug","delete, binary versus text comparison and typed String keys");
    check(display(runtime.variables().at("nomelido")).substr(0,6)=="Sensor"&&
          std::get<StringValue>(runtime.variables().at("textolido"))==StringValue::bytes(std::string("A\0\0\0B\0",6),StringCode::Unicode),"record and dynamic String including embedded zero round-trip");
    Runtime incompatible(compile("Dim D As New Dictionary(Of Long, Produto)\nDim Erro As Long\nOn Error Resume Next\nD.Load("+file("reg.dat")+")\nErro = Err.Number\n",
                                 "Type Produto\nNome As String * 8\nCodigo As Long\nEnd Type\n",noDevice));
    incompatible.cycle({});
    check(std::get<int64_t>(incompatible.variables().at("erro"))==13,"same-width record with changed field name fails schema check");
    check(n("soma")==25&&n("listalida")==5&&n("original")==42&&n("preservado")==42&&n("restaurado")==56,"list order, copied arrays with negative lower bound and persisted data");
    check(n("modo")==9&&n("falha")!=0&&n("falhatipo")==13&&n("duplicada")!=0&&n("atualizarausente")==9&&n("aindavale")==9,"Load is atomic, restores comparer, refuses mismatched types; AddNew is explicit");
    for(const auto* invalid:{"Dim D As New Dictionary(Of Double, Long)\n", "Dim D As New List(Of ClasseInexistente)\n", "Dim D As New Dictionary(Of Long, String)\nD.AddNew(\"x\", \"y\")\n", "Dim D As New Dictionary(Of String, Long)\nFor Each K As Long In D.Keys\nNext\n"}){
        bool rejected=false;try{compile(invalid,noDevice);}catch(const Error&){rejected=true;}
        check(rejected,"collection signature rejects invalid types");
    }
}
void testLocalDefinitions(){
    const std::string startup="Public Avaliacoes As Long\n";
    const std::string routines=R"(Public Sub BubbleSort(ByRef arr() As Long, Optional ByVal ascending As Boolean = True)
    Dim i As Long
    Dim j As Long
    Dim Temp As Long = 17
    #DefSub Troca(ByRef A As Long, ByRef B As Long)
        Dim Temp As Long = A
        A = B
        B = Temp
    #EndDef
    For i = LBound(arr) To UBound(arr) - 1
        For j = LBound(arr) To UBound(arr) - 1 - (i - LBound(arr))
            If (ascending And arr(j) > arr(j + 1)) Or _
               (Not ascending And arr(j) < arr(j + 1)) Then
                Troca(arr(j), arr(j + 1))
            End If
        Next j
    Next i
    If Temp <> 17 Then Debug.Print("Temp do chamador foi alterado")
End Sub
Function Avaliar() As Long
    Dim dados(1 To 2) As Long
    dados(1) = 10
    dados(2) = 20
    If False Then Troca(dados(1), dados(2)) Else dados(1) = 11
    Troca(dados(Indice(1)), dados(Indice(2)))
    Return dados(1) * 100 + Ajuste(dados(2))
    #DefSub Troca(ByRef A As Long, ByRef B As Long)
        Dim Temp As Long = A
        A = B
        B = Temp
    #EndDef
    #DefFunc Indice(ByVal i As Long) As Long
        Avaliacoes++
        Return i
    #EndDef
    #DefFunc Ajuste(ByVal N As Long) As Long
        Ajuste = N + Incremento
    #EndDef
    #DefFunc Incremento() As Long
        Return 3
    #EndDef
End Function
)";
    const std::string loop=R"(Dim Dados(1 To 3) As Long
Dados(1) = 5000000000
Dados(2) = -8000000000
Dados(3) = 9
BubbleSort(Dados)
Dim Primeiro As Long = Dados(1)
Dim Terceiro As Long = Dados(3)
BubbleSort(Dados, False)
Dim PrimeiroDesc As Long = Dados(1)
Dim Resultado As Long = Avaliar()
)";
    auto program=compile(loop,routines,startup,noDevice);
    check(program.routines.size()==3&&program.routines.count("bubblesort")&&program.routines.count("avaliar"),"local definitions don't appear in the ordinary routine table");
    bool helperSite=false;for(auto at:debugLocations(program))helperSite=helperSite||(at.document==1&&at.line==7);
    check(helperSite,"local expansion retains original executable source line");
    Runtime rt(std::move(program));auto result=rt.cycle({});
    auto n=[&](const char* key){return std::get<int64_t>(rt.variables().at(key));};
    check(n("primeiro")==-8000000000LL&&n("terceiro")==5000000000LL&&n("primeirodesc")==5000000000LL&&result.logs.empty(),"BubbleSort mutates Long array elements and its macro does not overwrite caller's Temp");
    check(n("resultado")==2014&&n("avaliacoes")==2,"single statement in inline If; each indexed ByRef actual evaluated once; sibling and parameterless DefFunc");
    auto rejected=[&](const std::string& main,const std::string& code){
        try{compile(main,code,startup,noDevice);}catch(const Error&){return;}
        throw std::runtime_error("local definition should be rejected: "+main+code);
    };
    rejected("Dim A As Long\nTroca(A, A)\n",routines);
    rejected("#DefSub Fora()\n#EndDef\n","");
    const auto invalid=[&](const std::string& body){rejected("", "Sub Fora()\n"+body+"\nEnd Sub\n");};
    invalid("#DefSub A()\nA()\n#EndDef");
    invalid("#DefSub A()\nB()\n#EndDef\n#DefSub B()\nA()\n#EndDef");
    invalid("#DefSub Troca(ByRef X As Long)\nX = 1\n#EndDef\nTroca(4)");
    invalid("#DefSub Troca(ByRef X As Long)\nX = 1\n#EndDef\nDim X As Integer\nTroca(X)");
    invalid("#DefSub A()\n#EndDef\nDim A As Long");
    invalid("Dim Externo As Long\n#DefSub A()\nExterno = 1\n#EndDef");
    invalid("#DefSub A()\n#EndDef\nDim X As Long = A()");
    invalid("#DefSub A()\n");
    invalid("If True Then\n#DefSub A()\n#EndDef\nEnd If");
}
void testMacroConditions(){
    const auto plan=prepareIncludes(R"(#Define Revisao = -2
#Define Logs = 7
#Define Testes = False
#If Revisao >= 2 Or Testes
#Include "Completo.spi"
#ElseIf Revisao <= -2 aNd (Logs Xor Testes) Then // perfil ativo
#Include "Logs.spi"
#If (True Or False) And (Logs <> 0)
Public Perfil As Long = 2
#ElseIf Inexistente
#Include "Interno.spi"
#EndIf
#ElseIf TambemInexistente
#Include "Reserva.spi"
#Else
#Include "Basico.spi"
#EndIf
)");
    check(plan.active.size()==1&&plan.active[0].first=="Logs.spi"&&plan.active[0].second.line==7,"only first matching branch includes its file at the original line");
    check(plan.inactive.size()==4&&plan.inactive.count("interno.spi")&&plan.inactive.count("basico.spi"),"other branches stay inactive even after a nested conditional or additional ElseIf");
    check(plan.initialization.find("Public Perfil As Long = 2")!=std::string::npos,"chosen branch contributes ordinary startup code");
    const std::string branches=R"(#IfDef Ausente
#Define Escolha = 1
#ElseIf False
#Define Escolha = 2
#ElseIf True Or False And False
#Define Escolha = 3
#Else
#Define Escolha = 4
#EndIf
#If Escolha = 3 And (True Or False Xor True) = False And (2 And 4)
Public Resultado As Long = 73
#Else
Public Resultado As Long = 99
#EndIf
)";
    const auto startup=prepareIncludes(branches).initialization;
    Runtime rt(compile("Dim Capturado As Long = Resultado\n","",startup,noDevice));rt.cycle({});
    check(std::get<int64_t>(rt.variables().at("capturado"))==73,"comparison, And, Or and Xor precedence matches BASIC; logical ops accept any nonzero input");
    const auto nested=prepareIncludes("#If False\n#If False\n#ElseIf NaoDefinida And (\n#Include \"Pulada.spi\"\n#EndIf\n#ElseIf True\tThen\n#Include \"Rodou.spi\"\n#EndIf\n");
    check(nested.active.size()==1&&nested.active[0].second.line==7&&nested.inactive.count("pulada.spi"),"inactive outer branch skips nested ElseIf expression");
    for(const auto& [source,line]:std::vector<std::pair<std::string,int>>{
        {"#ElseIf True\n",1}, {"#If True\n#Else\n#ElseIf True\n#EndIf\n",3},
        {"#If False\n#If False\n#Else\n#ElseIf True\n#EndIf\n#EndIf\n",4},
        {"#If False\n#ElseIf True And\n#EndIf\n",2},
        {"#If (True Or False\n#EndIf\n",1}, {"#If 1 < 2 < 3\n#EndIf\n",1},
        {"#If True Or NaoDefinida\n#EndIf\n",1},
        {"#If "+std::string(33,'(')+"True"+std::string(33,')')+"\n#EndIf\n",1}}){
        bool failed=false;try{prepareIncludes(source);}catch(const Error& error){failed=error.where.document==2&&error.where.line==line;}
        check(failed,"invalid conditional is reported at its original source line");
    }
}
void testEnums(){
    const SourceUnit layout{"Modos.spi",R"(Module Modos
Private:
    Const Base As Long = 0x10
    Enum Interno
        Oculto = 999
    End Enum
Public:
    Enum Estado
        Parado
        Ligado = Base
        Proximo
        Mascara = Ligado Or 3
        AliasDaMascara = Mascara
        Grande = 0x100000001
    End Enum
    Function Soma() As Long
        Return Estado.Proximo + Interno.Oculto
    End Function
End Module
)",3};
    const std::string init="Public Enum Ajuste\n    Pequeno = 9\nEnd Enum\n";
    const std::string loop=R"(Enum Sinal
    Negativo = -2
    Seguinte
    Zero
End Enum
Dim B As Byte = Modos.Estado.Proximo
Dim I As Integer = Ajuste.Pequeno
Dim S As Short = (Sinal.Seguinte)
Dim L As Long = Modos.Estado.Grande
Dim Tamanho(0 To Modos.Estado.Mascara) As Byte
Dim Soma As Long = Modos.Soma()
Dim AliasOk As Boolean = Modos.Estado.AliasDaMascara = Modos.Estado.Mascara
Dim Codigo As Long
On Error Resume Next
B = Modos.Estado.Grande
Codigo = Err.Number
)";
    Runtime rt(compileSources(loop,"",&init,{layout},noDevice));rt.cycle({});
    auto integer=[&](const char* key){return std::get<int64_t>(rt.variables().at(key));};
    check(integer("b")==17&&integer("i")==9&&integer("s")==-1&&integer("l")==4294967297LL,"Enum members assign to Byte, Short, Integer and Long within destination range");
    check(std::get<int64_t>(rt.variables().at("modos.estado.parado"))==0&&std::get<int64_t>(rt.variables().at("sinal.zero"))==0,"first implicit member and subsequent numbering");
    check(rt.arraySnapshots().at("tamanho").upper==19&&truth(rt.variables().at("aliasok"))&&integer("soma")==1016,"Enum expressions, aliases, array bounds and module visibility");
    check(integer("codigo")==6&&integer("b")==17,"checked conversion leaves Byte unchanged on overflow");
    for(const auto& source:{std::string("Dim n As Long = Modos.Interno.Oculto\n"),std::string("Modos.Estado.Ligado = 42\n"),
                           std::string("Enum Teste\n A = 1.5\nEnd Enum\n"),std::string("Enum Teste\n A = 9223372036854775807\n B\nEnd Enum\n"),
                           std::string("Enum Teste\n A\n a\nEnd Enum\n"),std::string("Enum Teste\nEnd Enum\n"),
                           std::string("Enum Teste\n A = B\n B = A\nEnd Enum\n"),std::string("Enum Teste\n A\nEnd Enum\nDim Teste As Long\n")}){
        bool rejected=false;try{compileSources(source,"",&init,{layout},noDevice);}catch(const Error&){rejected=true;}
        check(rejected,"invalid enum, assignment or private access rejected");
    }
    std::string many="Enum Lista\n";for(int i=0;i<160;++i)many+="M"+std::to_string(i)+"\n";
    many+="End Enum\nDim n As Long = Lista.M159\n";
    Runtime longEnum(compile(many,noDevice));longEnum.cycle({});
    check(std::get<int64_t>(longEnum.variables().at("n"))==159,"auto numbering follows declaration order beyond dependency limit");
}
void testHierarchicalResolution(){
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("scriptpie-hier-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directories(root/"Project"/"Include")&&fs::create_directories(root/"Project"/"Library")&&
          fs::create_directories(root/"Project"/"Forms")&&fs::create_directories(root/"Global"/"Include")&&
          fs::create_directories(root/"Global"/"Library"),"create hierarchical fixture directories");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    auto touch=[](const fs::path& p,const std::string& content="x"){std::ofstream out(p,std::ios::binary);out<<content;};

    // .spi files at all three levels + subfolder
    touch(root/"Project"/"A.spi","// root A");
    touch(root/"Project"/"Include"/"A.spi","// local include A");
    touch(root/"Global"/"Include"/"A.spi","// global A");
    touch(root/"Project"/"Include"/"B.spi","// local include B");
    touch(root/"Global"/"Include"/"B.spi","// global B");
    touch(root/"Global"/"Include"/"C.spi","// global C");
    touch(root/"Project"/"Forms"/"Hud.spi","// forms hud");

    ProjectPaths saved{(root/"Project").u8string(),(root/"Global"/"Include").u8string(),(root/"Global"/"Library").u8string()};
    ProjectPaths unsaved{"",(root/"Global"/"Include").u8string(),(root/"Global"/"Library").u8string()};

    auto aSaved=resolveIncludeFile("A.spi",saved);
    auto bSaved=resolveIncludeFile("B.spi",saved);
    auto cSaved=resolveIncludeFile("C.spi",saved);
    auto hudSaved=resolveIncludeFile("Forms/Hud.spi",saved);
    check(aSaved&&aSaved->origin==ResourceOrigin::ProjectRoot&&fs::u8path(aSaved->path)==root/"Project"/"A.spi","project root .spi shadows ./Include and global");
    check(bSaved&&bSaved->origin==ResourceOrigin::ProjectSubdir&&fs::u8path(bSaved->path)==root/"Project"/"Include"/"B.spi","project ./Include .spi shadows global");
    check(cSaved&&cSaved->origin==ResourceOrigin::Global&&fs::u8path(cSaved->path)==root/"Global"/"Include"/"C.spi","global .spi fallback");
    check(hudSaved&&hudSaved->origin==ResourceOrigin::ProjectRoot,"safe relative subfolder .spi resolves");
    check(!resolveIncludeFile("../A.spi",saved)&&!resolveIncludeFile("/A.spi",saved),"traversal and absolute paths rejected");

    auto aUnsaved=resolveIncludeFile("A.spi",unsaved);
    auto hudUnsaved=resolveIncludeFile("Forms/Hud.spi",unsaved);
    check(aUnsaved&&aUnsaved->origin==ResourceOrigin::Global&&fs::u8path(aUnsaved->path)==root/"Global"/"Include"/"A.spi","unsaved project skips local .spi and uses global");
    check(!hudUnsaved,"unsaved project does not resolve project-local files");

    auto listedInc=listAvailableIncludes(saved);
    check(listedInc.size()==3&&listedInc[0].name=="A.spi"&&listedInc[0].origin==ResourceOrigin::ProjectRoot&&
          listedInc[1].name=="B.spi"&&listedInc[1].origin==ResourceOrigin::ProjectSubdir&&
          listedInc[2].name=="C.spi"&&listedInc[2].origin==ResourceOrigin::Global,"listAvailableIncludes deduplicates with local precedence");
    check(prepareIncludes("#Include \"Forms/Hud.spi\"\n").active.size()==1,"prepareIncludes accepts safe relative subfolder .spi");

    // .spx manifests and DLLs at project root, ./Library, Global/Library and System
    touch(root/"Project"/"Mod.spx","SPX/1\nBinary \"Local.dll\"\nFunction F() As Long Alias \"f_root\"\n");
    touch(root/"Project"/"Local.dll","x");
    touch(root/"Project"/"Library"/"Mod.spx","SPX/1\nBinary \"Sub.dll\"\nFunction F() As Long Alias \"f_sub\"\n");
    touch(root/"Project"/"Library"/"Sub.dll","x");
    touch(root/"Global"/"Library"/"Mod.spx","SPX/1\nBinary \"Glob.dll\"\nFunction F() As Long Alias \"f_glob\"\n");
    touch(root/"Global"/"Library"/"Glob.dll","x");
    touch(root/"Project"/"Library"/"OnlySub.spx","SPX/1\nBinary \"Glob.dll\"\nFunction G() As Long Alias \"g_sub\"\n");

    const auto modPlan=prepareIncludes("#Library \"Mod.spx\"\n");
    const auto declSaved=loadSpxLibraries(modPlan,saved);
    check(declSaved.size()==1&&declSaved[0].manifestOrigin==ResourceOrigin::ProjectRoot&&
          declSaved[0].binaryOrigin==ResourceOrigin::ProjectRoot&&fs::u8path(declSaved[0].binaryPath)==root/"Project"/"Local.dll",
          "saved project #Library prefers project root .spx and DLL");
    const auto declUnsaved=loadSpxLibraries(modPlan,unsaved);
    check(declUnsaved.size()==1&&declUnsaved[0].manifestOrigin==ResourceOrigin::Global&&
          declUnsaved[0].binaryOrigin==ResourceOrigin::Global&&fs::u8path(declUnsaved[0].binaryPath)==root/"Global"/"Library"/"Glob.dll",
          "unsaved project #Library resolves only from global Library");

    const auto subPlan=prepareIncludes("#Library \"OnlySub.spx\"\n");
    const auto declSub=loadSpxLibraries(subPlan,saved);
    check(declSub.size()==1&&declSub[0].manifestOrigin==ResourceOrigin::ProjectSubdir&&
          declSub[0].binaryOrigin==ResourceOrigin::Global,"./Library .spx can resolve its DLL from Global/Library");

#ifdef _WIN32
    touch(root/"Project"/"SysApi.spx","SPX/1\nBinary \"kernel32.dll\"\nFunction Tick() As Integer Alias \"GetTickCount\"\n");
    const auto sysPlan=prepareIncludes("#Library \"SysApi.spx\"\n");
    const auto declSys=loadSpxLibraries(sysPlan,saved);
    check(declSys.size()==1&&declSys[0].binaryOrigin==ResourceOrigin::System,"DLL falls back to Windows system locations when absent locally and globally");
#endif
    auto listedLib=listAvailableLibraries(saved);
    check(listedLib.size()>=2&&listedLib[0].name=="Mod.spx"&&listedLib[0].origin==ResourceOrigin::ProjectRoot,"listAvailableLibraries deduplicates with local precedence");
}
void testSpxStringsAndProperties(){
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("scriptpie-spxstr-core-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root),"create SPX string core dir");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    std::ofstream(root/"Demo.dll").put('x');
    const auto plan=prepareIncludes("#Library \"Demo.spx\"\n");
    auto rejectManifest=[&](const std::string& content,const char* label){
        std::ofstream(root/"Demo.spx")<<content;
        bool threw=false;try{loadSpxLibraries(plan,root.u8string());}catch(const Error&){threw=true;}
        check(threw,label);
    };
    rejectManifest("SPX/1\nBinary \"Demo.dll\"\nFunction Eco(ByVal S As String) As String Alias \"eco\"\n","String without StringCode rejected");
    rejectManifest("SPX/1\nBinary \"Demo.dll\"\nStringCode UTF8\nSub Mutar(ByRef S As String) Alias \"m\"\n","ByRef String on StringCode UTF8 rejected");
    rejectManifest("SPX/1\nBinary \"Demo.dll\"\nStringCode Unicode\nSub Arr(ByRef S() As String) Alias \"a\"\n","String array in SPX rejected");
    rejectManifest("SPX/1\nBinary \"Demo.dll\"\nStringCode UTF8\nStringCode ANSI\nFunction F() As Long Alias \"f\"\n","duplicate StringCode rejected");
    rejectManifest("SPX/1\nBinary \"Demo.dll\"\nProperty Get X() As Long Alias \"x\"\n","Property Get outside Object rejected");

    std::ofstream(root/"Demo.spx")<<R"(SPX/1
Binary "Demo.dll"
StringCode UTF8
Object MiniRegex Create "rx_new" Destroy "rx_del"
Property Let Pattern(ByVal P As String) Alias "rx_set"
Property Get Pattern() As String Alias "rx_get"
Function Matches(ByVal Texto As String) As Boolean Alias "rx_match"
End Object
)";
    const auto decls=loadSpxLibraries(plan,root.u8string());
    auto prog=compileSources("Dim R As New MiniRegex\nR.Pattern = \"abc\"\nDim Pat As String = R.Pattern\nDim Ok As Boolean = R.Matches(\"xxabcyy\")\n","",&plan.initialization,{},noDevice,decls);
    std::string storedPattern;
    int created=0,destroyed=0;
    prog.nativeServices.call=[&](const Routine& routine,auto& args,StringCode code,Location at,NativeOutcome&)->Value{
        if(routine.entry=="rx_new"){++created;return int64_t(42);}
        if(routine.entry=="rx_del"){++destroyed;return int64_t(0);}
        check(routine.utf8&&!routine.unicode,"UTF8 SPX routine carries utf8 flag");
        check(std::get<int64_t>(args[0].value)==42,"receiver handle forwarded");
        if(routine.entry=="rx_set"){storedPattern=std::string(static_cast<const char*>(args[1].data),args[1].bytes);return int64_t(0);}
        if(routine.entry=="rx_get")return encodeString(storedPattern,code,at);
        if(routine.entry=="rx_match"){
            std::string hay(static_cast<const char*>(args[1].data),args[1].bytes);
            return hay.find(storedPattern)!=std::string::npos;
        }
        throw std::runtime_error("unexpected export");
    };
    Runtime rt(std::move(prog));rt.cycle({});
    check(display(rt.variables().at("pat"))=="abc"&&truth(rt.variables().at("ok")),"SPX Object Property Get/Let and String method work end-to-end");
    check(created==1&&destroyed==1,"SPX Object with properties destroyed cleanly");
}
void testSpxModesModulesEnumsAndStub(){
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("scriptpie-spxmodes-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root),"create SPX modes dir");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    std::ofstream(root/"Ext.dll").put('x');
    const std::string manifest=R"(// Biblioteca de teste SPX/1 evoluido
SPX/1
Binary "Ext.dll"
StringCode UTF8

// Modos do motor
Enum ModoExt
    Rapido
    Preciso = 10
    Maximo
End Enum

// Utilitarios sem estado
Module CalcExt
    // Soma com passo opcional
    Function Somar(ByVal A As Long, Optional ByVal B As Long = 5) As Long Alias "calc_sum"
    Sub Ping(Optional ByVal Msg As String = "ok") Alias "calc_ping"
End Module

// Instanciavel apenas
Object SomenteNovo Create "o_new" Destroy "o_del"
    Property Get Valor() As Long Alias "o_get"
    Property Let Valor(ByVal V As Long) Alias "o_set"
End Object

// Instancia padrao + As New
Object Canal Create "c_new" Destroy "c_del"
    Property Get Nivel() As Long Alias "c_get"
    Function Escalar(ByVal X As Long, Optional ByVal Fator As Long = 2) As Long Alias "c_scale"
End Object

// Instancia padrao + As New explicita
Object CanalPadrao Default Create "d_new" Destroy "d_del"
    Property Get Nivel() As Long Alias "d_get"
    Function Escalar(ByVal X As Long, Optional ByVal Fator As Long = 2) As Long Alias "d_scale"
End Object

// Singleton puro
Object Unico Singleton Create "s_new" Destroy "s_del"
    Property Get Contador() As Long Alias "s_get"
    Sub Somar(Optional ByVal Delta As Long = 1) Alias "s_add"
End Object
)";
    std::ofstream(root/"Ext.spx")<<manifest;
    const auto plan=prepareIncludes("#Library \"Ext.spx\"\n");
    const auto decls=loadSpxLibraries(plan,root.u8string());

    // Verify spxIdeStub generates accurate virtual BASIC declarations and markers
    const auto stub=spxIdeStub(manifest,"Ext.spx");
    check(stub.find("// @spx-library: Ext.spx")!=std::string::npos,"stub carries library marker");
    check(stub.find("Enum ModoExt")!=std::string::npos&&stub.find("Preciso = 10")!=std::string::npos,"stub emits Enum");
    check(stub.find("Module CalcExt")!=std::string::npos&&stub.find("Optional ByVal B As Long = 5")!=std::string::npos,"stub emits Module and Optional");
    check(stub.find("// @spx-default\nClass CanalPadrao")!=std::string::npos,"stub marks Default class");
    check(stub.find("// @spx-singleton\nClass Unico")!=std::string::npos,"stub marks Singleton class");

    // Valid usage of Enum, Module, Optional, Default, Singleton and Watch snapshots
    auto prog=compileSources(R"(Dim E As Long = ModoExt.Rapido + ModoExt.Preciso + ModoExt.Maximo
Dim M1 As Long = CalcExt.Somar(3)
Dim M2 As Long = CalcExt.Somar(3, 7)
CalcExt.Ping()
Dim P1 As Long = CanalPadrao.Escalar(4)
Dim P2 As Long = CanalPadrao.Escalar(4, 3)
Static Outro As New CanalPadrao
Dim P3 As Long = Outro.Escalar(5)
Dim N As New SomenteNovo
N.Valor = 99
Dim NV As Long = N.Valor
With Unico
    .Somar()
    .Somar(4)
    Dim UC As Long = .Contador
End With
)","",&plan.initialization,{},noDevice,decls);
    std::map<int64_t,int64_t> state;
    int64_t nextH=100;
    std::string pinged;
    int destroyed=0;
    prog.nativeServices.call=[&](const Routine& routine,auto& args,StringCode,Location,NativeOutcome&)->Value{
        if(routine.entry=="calc_sum")return std::get<int64_t>(args[0].value)+std::get<int64_t>(args[1].value);
        if(routine.entry=="calc_ping"){pinged=std::string(static_cast<const char*>(args[0].data),args[0].bytes);return int64_t(0);}
        if(routine.entry=="o_new"||routine.entry=="d_new"||routine.entry=="s_new"){state[nextH]=0;return nextH++;}
        if(routine.entry=="o_del"||routine.entry=="d_del"||routine.entry=="s_del"){++destroyed;state.erase(std::get<int64_t>(args[0].value));return int64_t(0);}
        const auto h=std::get<int64_t>(args[0].value);
        if(routine.entry=="o_set"){state[h]=std::get<int64_t>(args[1].value);return int64_t(0);}
        if(routine.entry=="o_get"||routine.entry=="d_get"||routine.entry=="s_get")return state[h];
        if(routine.entry=="d_scale"){state[h]=std::get<int64_t>(args[1].value)*std::get<int64_t>(args[2].value);return state[h];}
        if(routine.entry=="s_add"){state[h]+=std::get<int64_t>(args[1].value);return int64_t(0);}
        throw std::runtime_error("unexpected export: "+routine.entry);
    };
    Runtime rt(std::move(prog));
    rt.cycle({});
    auto val=[&](const char* k){return std::get<int64_t>(rt.variables().at(k));};
    check(val("e")==21&&val("m1")==8&&val("m2")==10&&pinged=="ok","SPX Enum, Module and Optional scalar/String defaults");
    check(val("p1")==8&&val("p2")==12&&val("p3")==10&&val("nv")==99&&val("uc")==5,"SPX Instantiable, Default and Singleton execution");
    const auto watch=rt.inspectedVariables();
    check(std::get<int64_t>(watch.at("canalpadrao.nivel"))==12&&std::get<int64_t>(watch.at("outro.nivel"))==10&&std::get<int64_t>(watch.at("unico.contador"))==5,
          "generic Watch snapshots cover Default, As New and Singleton SPX objects");
    rt.finishObjects();
    check(state.empty()&&destroyed==4,"all SPX instances including Default and Singleton are destroyed cleanly");

    // Compile-time rejections for Instantiable-only, Default and Singleton constraints
    for(const auto* bad:{
        "Dim X As Long = SomenteNovo.Valor\n",
        "Set CanalPadrao = Nothing\n",
        "Dim U As New Unico\n",
        "Dim U As Unico\n",
        "Set Unico = Nothing\n"
    }){
        bool rejected=false;
        try{compileSources(bad,"",&plan.initialization,{},noDevice,decls);}
        catch(const Error&){rejected=true;}
        check(rejected,bad);
    }
    for(const auto* badRoutine:{
        "Sub F(ByVal U As Unico)\nEnd Sub\n",
        "Function F() As Unico\nEnd Function\n",
        "Class Holder\nPublic:\n    U As Unico\nEnd Class\n"
    }){
        bool rejected=false;
        try{compileSources("",badRoutine,&plan.initialization,{},noDevice,decls);}
        catch(const Error&){rejected=true;}
        check(rejected,badRoutine);
    }
    // Manifest validation rejections
    auto rejectSpx=[&](const std::string& content,const char* label){
        std::ofstream(root/"Ext.spx")<<content;
        bool threw=false;try{loadSpxLibraries(plan,root.u8string());}catch(const Error&){threw=true;}
        check(threw,label);
    };
    rejectSpx("SPX/1\nBinary \"Ext.dll\"\nEnum Vazio\nEnd Enum\n","empty SPX Enum rejected");
    rejectSpx("SPX/1\nBinary \"Ext.dll\"\nModule Vazio\nEnd Module\n","empty SPX Module rejected");
    rejectSpx("SPX/1\nBinary \"Ext.dll\"\nFunction F(Optional ByVal A As Long = 1, ByVal B As Long) As Long Alias \"f\"\n","required param after Optional rejected");
    rejectSpx("SPX/1\nBinary \"Ext.dll\"\nFunction F(Optional ByVal A As Long = \"x\") As Long Alias \"f\"\n","mismatched Optional default type rejected");
}
}
int main(){try{
    auto plan=prepareIncludes("#Define X\n#IfDef X Then\n#Include \"Guarda.spi\"\n#EndIf\n#Define X = -1\n#If X >= 0 Then\n#Include \"Ausente.spi\"\n#Else\n#Include \"Ferramentas.spi\"\n#EndIf\nDim n As Long\n");
    check(plan.active.size()==2&&plan.active[0].first=="Guarda.spi"&&plan.active[0].second.line==3&&plan.active[1].first=="Ferramentas.spi","flags, numeric conditions and else decide includes");
    check(plan.inactive.count("ausente.spi")&&plan.initialization.find("Ausente")==std::string::npos,"inactive include not in compilation text");
    check(prepareIncludes("#If 0\n#If DESCONHECIDA\n#Include \"nada.spi\"\n#EndIf\n#EndIf\n").active.empty(),"inactive conditions do not evaluate nested expressions");
    for(const auto text:{"#Else\n","#If 1\n","#Include \"..\\Seu.spi\"\n"}){bool failed=false;try{prepareIncludes(text);}catch(const Error& error){failed=error.where.document==2&&error.where.line==1;}check(failed,"macro diagnostics carry initialization coordinates");}
    const std::string loop=R"(Dim Resultado As Long
Dim I As Long
Dim Falha As Long
Dim Y As New Guarda(2)
Resultado = Ferramentas.Transformar(X.Ler()) + Y.Ler()
I = Usar()
On Error Resume Next
Quebrar()
Falha = Err.Number
)";
    const std::string routines=R"(Function Usar() As Long
    Dim A As New Guarda(3)
    Dim B As New Guarda(4)
    Return A.Ler() + B.Ler()
End Function
Sub Quebrar()
    Dim A As New Guarda(5)
    Dim n As Double
    n = 1.0 / 0.0
End Sub
)";
    auto program=compileSources(loop,routines,&startup,{guard,tools},noDevice);
    bool points=false;for(auto at:debugLocations(program))if(at.document==3&&at.line==7)points=true;
    check(points,"external executable positions retain document id");
    Runtime rt(std::move(program));rt.cycle({});auto number=[&](const char* name){return std::get<int64_t>(rt.inspectedVariables().at(name));};
    check(number("resultado")==8&&number("i")==7,"public class and module methods, separate objects and function name return");
    check(number("falha")==11&&number("abertos")==1&&number("ordem")==4352,"Destroy on Return and error in reverse order, then end of cycle");
    rt.finishObjects();check(number("abertos")==0&&number("ordem")==43521,"public instance survives cycle and is destroyed at end of run");
    reject("Dim Y As New Guarda(2)\nY = X\n");reject("Dim n As Long = X.Id\n");
    reject("X.Destroy()\n");reject("Dim n As Long = Ferramentas.Dobro(1)\n");reject("Dim n As Long = Ferramentas.Base\n");
    reject("Salvar(X)\n","Sub Salvar(ByVal n As Any)\nEnd Sub\n");
    auto mixed=compileSources("","",&startup,{{"Outro.spi",guard.text+tools.text,7}},noDevice);
    check(mixed.classes.count("guarda")&&mixed.modules.count("ferramentas"),"one SPI accepts both a class and a module with independent names");
    testProperties();
    testObjectReferences();
    testEnums();
    testMacroConditions();
    testLocalDefinitions();
    testCollections();
    testSpxDeclarations();
    testHierarchicalResolution();
    testProjectDependencyPlan();
    testSpxStringsAndProperties();
    testSpxModesModulesEnumsAndStub();
    testRoutineVisibility();
    testModuleStateAndPrivateClasses();
    testIncludeVariableIsolation();
    std::cout<<"PASS: conditional includes, external positions, modules, shared class references, property accessors and object lifetime\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
