#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace pie;
namespace {
void require(bool condition,const std::string& message){if(!condition)throw std::runtime_error(message);}
bool resolver(const std::string&,PropertyInfo&){return false;}
Runtime makeScript(const std::string& main,const std::string& routines={},const std::string& init={}){
    if(init.empty())return Runtime(compile(main,routines,resolver));
    return Runtime(compile(main,routines,init,resolver));
}
int64_t num(const Runtime& rt,const std::string& name){return std::get<int64_t>(rt.variables().at(name));}
bool flag(const Runtime& rt,const std::string& name){return std::get<bool>(rt.variables().at(name));}
std::string str(const Runtime& rt,const std::string& name){return stringToUtf8(std::get<StringValue>(rt.variables().at(name)),StringCode::Unicode);}
void expectError(const std::function<void()>& action,const std::string& label){
    try{action();}
    catch(const Error&){return;}
    throw std::runtime_error("Expected ScriptPIE error: "+label);
}

void testRgb(){
    auto rt=makeScript(
        "Const Rosa As UInteger = RGB(255, 0, 255)\n"
        "Const Semi As UInteger = RGB(0x12, 0x34, 0x56, 0x78)\n"
        "Const ZeroA As UInteger = RGB(255, 128, 64, 0)\n"
        "Dim R As Byte = 0xAA\n"
        "Dim G As Integer = 0xBB\n"
        "Dim B As Long = 0xCC\n"
        "Dim A As Byte = 0x55\n"
        "Dim C3 As UInteger = RGB(R, G, B)\n"
        "Dim C4 As UInteger = RGB(R, G, B, A)\n"
        "Dim Tipo As String = TypeName(RGB(1, 2, 3))\n"
        "Dim OutRosa As Long = Rosa\n"
        "Dim OutSemi As Long = Semi\n"
        "Dim OutZeroA As Long = ZeroA\n"
        "Dim OutC3 As Long = C3\n"
        "Dim OutC4 As Long = C4\n"
    );
    rt.cycle({});
    require(num(rt,"outrosa")==int64_t(0xFFFF00FFu),"RGB(255, 0, 255) packs 0xFFFF00FF");
    require(num(rt,"outsemi")==int64_t(0x78123456u),"RGB with 4 args packs 0xAARRGGBB");
    require(num(rt,"outzeroa")==int64_t(0x00FF8040u),"RGB with alpha 0 packs 0x00RRGGBB");
    require(num(rt,"outc3")==int64_t(0xFFAABBCCu),"RGB runtime 3 args defaults alpha to 0xFF");
    require(num(rt,"outc4")==int64_t(0x55AABBCCu),"RGB runtime 4 args packs runtime components");
    require(str(rt,"tipo")=="UInteger","RGB returns UInteger");

    for(const auto* bad:{
        "Dim X As UInteger = RGB(256, 0, 0)\n",
        "Dim X As UInteger = RGB(-1, 0, 0)\n",
        "Dim X As UInteger = RGB(0, 0, 0, 256)\n",
        "Dim X As UInteger = RGB(0, 0, 0, -5)\n",
        "Dim X As UInteger = RGB(1.5, 0, 0)\n",
        "Dim X As UInteger = RGB(\"1\", 0, 0)\n",
        "Dim X As UInteger = RGB(1, 2)\n",
        "Dim X As UInteger = RGB(1, 2, 3, 4, 5)\n",
        "Dim X As UInteger = RGB(1, 2, )\n",
        "Const X As UInteger = RGB(300, 0, 0)\n"
    }){
        expectError([&]{auto r=makeScript(bad);r.cycle({});},bad);
    }
}

void testWithBuiltinsAndTypes(){
    const std::string routines=
        "Type Ponto\n"
        "    X As Long\n"
        "    Y As Long\n"
        "    Tag As String * 4\n"
        "End Type\n"
        "Type Caixa\n"
        "    Origem As Ponto\n"
        "    Itens(0 To 2) As Ponto\n"
        "End Type\n"
        "Public IdxCalls As Long\n"
        "Public KeyCalls As Long\n"
        "Public PontoCalls As Long\n"
        "Function ProximoIdx() As Long\n"
        "    IdxCalls++\n"
        "    Return 1\n"
        "End Function\n"
        "Function ProximaChave() As String\n"
        "    KeyCalls++\n"
        "    Return \"alvo\"\n"
        "End Function\n"
        "Function CriarPonto() As Ponto\n"
        "    PontoCalls++\n"
        "    Dim Tmp As Ponto\n"
        "    Tmp.X = 7\n"
        "    Tmp.Y = 9\n"
        "    Return Tmp\n"
        "End Function\n";
    const std::string main=
        "Dim F As New Split\n"
        "With Split\n"
        "    .Text = \"a,b,c\"\n"
        "    .Delimiter = \",\"\n"
        "    Dim Ok1 As Boolean = .Next()\n"
        "    Dim V1 As Long = .Length\n"
        "    .Reset\n"
        "    Dim AfterReset As Boolean = .Success\n"
        "End With\n"
        "Dim F2 As New Split\n"
        "With F\n"
        "    .Text = \"x;y\"\n"
        "    Set F = F2\n"
        "    .Delimiter = \";\"\n"
        "End With\n"
        "Dim F2Delim As String = F2.Delimiter\n"
        "Dim P2 As Ponto\n"
        "P2.Tag = \"OK\"\n"
        "Dim P As Ponto\n"
        "With P\n"
        "    .X = 10\n"
        "    .Y = 20\n"
        "    .X += 5\n"
        "    .Y++\n"
        "    Inc .X\n"
        "    LSet .Tag = P2.Tag\n"
        "    Dim SomaP As Long = .X + .Y\n"
        "    Dim NegX As Long = -.X\n"
        "End With\n"
        "Dim B As Caixa\n"
        "With B\n"
        "    With .Origem\n"
        "        .X = 3\n"
        "        .Y = 4\n"
        "    End With\n"
        "End With\n"
        "Dim Pontos(0 To 2) As Ponto\n"
        "Dim I As Long = 0\n"
        "With Pontos(ProximoIdx())\n"
        "    I = 2\n"
        "    .X = 40\n"
        "    .Y = .X + 2\n"
        "    .Y++\n"
        "End With\n"
        "Dim Lista As New List(Of Ponto)\n"
        "Dim Seed As Ponto\n"
        "Seed.X = 1\n"
        "Lista.Add(Seed)\n"
        "Lista.Add(Seed)\n"
        "With Lista(ProximoIdx())\n"
        "    .X = 77\n"
        "    .Y = 88\n"
        "End With\n"
        "Dim Mapa As New Dictionary(Of String, Ponto)\n"
        "Mapa.AddNew(\"alvo\", Seed)\n"
        "With Mapa(ProximaChave())\n"
        "    .X = 55\n"
        "    .Y = 66\n"
        "End With\n"
        "Dim SomaRval As Long\n"
        "With CriarPonto()\n"
        "    SomaRval = .X + .Y\n"
        "End With\n"
        "Dim Nums(2 To 5) As Long\n"
        "Dim ArrLen As Long\n"
        "Dim ArrLo As Long\n"
        "With Nums\n"
        "    ArrLen = .Length\n"
        "    ArrLo = .LowerBound\n"
        "End With\n"
        "Dim PX As Long = P.X\n"
        "Dim PY As Long = P.Y\n"
        "Dim BX As Long = B.Origem.X\n"
        "Dim BY As Long = B.Origem.Y\n"
        "Dim Arr1X As Long = Pontos(1).X\n"
        "Dim Arr1Y As Long = Pontos(1).Y\n"
        "Dim List1X As Long = Lista(1).X\n"
        "Dim MapX As Long = Mapa(\"alvo\").X\n"
        "Dim OutIdxCalls As Long = IdxCalls\n"
        "Dim OutKeyCalls As Long = KeyCalls\n"
        "Dim OutPontoCalls As Long = PontoCalls\n";
    auto rt=makeScript(main,routines);
    rt.cycle({});
    require(flag(rt,"ok1")&&num(rt,"v1")==1&&!flag(rt,"afterreset"),"With Split .Reset works without parens");
    require(str(rt,"f2delim")!=";","With F keeps original instance when F is reassigned inside body");
    require(num(rt,"px")==16&&num(rt,"py")==21&&num(rt,"somap")==37&&num(rt,"negx")==-16,"With Type supports =, +=, ++, Inc, LSet, unary -");
    require(num(rt,"bx")==3&&num(rt,"by")==4,"Nested With .Origem mutates nested Type field");
    require(num(rt,"arr1x")==40&&num(rt,"arr1y")==43,"With Pontos(ProximoIdx()) mutates element in-place");
    require(num(rt,"list1x")==77&&num(rt,"mapx")==55,"With List/Dictionary Type item mutates in-place");
    require(num(rt,"outidxcalls")==2,"Array and List index expressions evaluated exactly once each");
    require(num(rt,"outkeycalls")==1,"Dictionary key expression evaluated exactly once");
    require(num(rt,"somarval")==16&&num(rt,"outpontocalls")==1,"With rvalue Type function evaluated once");
    require(num(rt,"arrlen")==4&&num(rt,"arrlo")==2,"With array exposes Length and LowerBound");

    for(const auto& [name,val]:rt.inspectedVariables(true)){
        (void)val;
        require(name.rfind("@with$",0)!=0,"Internal @with$ temps must not leak into inspectedVariables");
    }
}

void testWithClassesLifetimeAndControlFlow(){
    const std::string routines=
        "Public CreatedCount As Long\n"
        "Public DestroyedCount As Long\n"
        "Class CaixaObj\n"
        "    Public Valor As Long\n"
        "    Public Filho As CaixaObj\n"
        "    Private Interno As Long\n"
        "    Public Sub Initialize()\n"
        "        CreatedCount++\n"
        "    End Sub\n"
        "    Public Sub Terminate()\n"
        "        DestroyedCount++\n"
        "    End Sub\n"
        "    Public Property Get Dobro() As Long\n"
        "        Return Interno * 2\n"
        "    End Property\n"
        "    Public Property Let Dobro(ByVal V As Long)\n"
        "        Interno = V\n"
        "    End Property\n"
        "    Public Sub Somar(ByVal D As Long)\n"
        "        With This\n"
        "            .Valor += D\n"
        "        End With\n"
        "    End Sub\n"
        "End Class\n"
        "Function CriarCaixa() As CaixaObj\n"
        "    Dim C As New CaixaObj\n"
        "    C.Valor = 10\n"
        "    Return C\n"
        "End Function\n"
        "Module Utils\n"
        "    Public Contador As Long\n"
        "    Public Function Triplo(ByVal N As Long) As Long\n"
        "        Return N * 3\n"
        "    End Function\n"
        "End Module\n"
        "Enum Cor\n"
        "    Vermelho = 10\n"
        "    Verde = 20\n"
        "End Enum\n"
        "Function SomaComReturn() As Long\n"
        "    Dim C As New CaixaObj\n"
        "    With C\n"
        "        .Valor = 33\n"
        "        Return .Valor\n"
        "    End With\n"
        "End Function\n"
        "Function ComDefLocal(ByVal Base As Long) As Long\n"
        "    #DefFunc SomarDois(ByVal V As Long) As Long\n"
        "        Dim C As New CaixaObj\n"
        "        With C\n"
        "            .Valor = V\n"
        "            .Somar 2\n"
        "            Return .Valor\n"
        "        End With\n"
        "    #EndDef\n"
        "    Return SomarDois(Base)\n"
        "End Function\n"
        "Function FalhaObj() As CaixaObj\n"
        "    Dim A As Long = 1\n"
        "    Dim Z As Long = 0\n"
        "    A = A / Z\n"
        "    Return Nothing\n"
        "End Function\n";
    const std::string main=
        "Dim A As New CaixaObj\n"
        "Dim B As New CaixaObj\n"
        "Dim C As New CaixaObj\n"
        "With A\n"
        "    .Valor = 5\n"
        "    .Dobro = 6\n"
        "    .Somar 4\n"
        "    Call .Somar(1)\n"
        "    Set .Filho = C\n"
        "    If .Valor = 10 Then\n"
        "        With .Filho\n"
        "            .Valor = 77\n"
        "        End With\n"
        "    End If\n"
        "    Set A = B\n"
        "    .Valor += 2\n"
        "End With\n"
        "Dim BValor As Long = B.Valor\n"
        "Dim CValor As Long = C.Valor\n"
        "Dim DestroyedBeforeTemp As Long = DestroyedCount\n"
        "Dim TempRead As Long\n"
        "With CriarCaixa()\n"
        "    .Somar 5\n"
        "    TempRead = .Valor\n"
        "End With\n"
        "Dim DestroyedAfterTemp As Long = DestroyedCount\n"
        "Dim I As Long\n"
        "For I = 1 To 3\n"
        "    With CriarCaixa()\n"
        "        If I = 2 Then Exit For\n"
        "    End With\n"
        "Next I\n"
        "Dim DestroyedAfterExitFor As Long = DestroyedCount\n"
        "Dim ModRes As Long\n"
        "With Utils\n"
        "    .Contador = 7\n"
        "    ModRes = .Triplo(.Contador)\n"
        "End With\n"
        "Dim EnumRes As Long\n"
        "With Cor\n"
        "    EnumRes = .Verde\n"
        "End With\n"
        "Dim RetRes As Long = SomaComReturn()\n"
        "Dim DefRes As Long = ComDefLocal(40)\n"
        "Dim RanSkippedBody As Boolean = False\n"
        "On Error Resume Next\n"
        "With FalhaObj()\n"
        "    RanSkippedBody = True\n"
        "End With\n"
        "On Error GoTo 0\n"
        "Dim DestroyedBeforeGoTo As Long = DestroyedCount\n"
        "Dim JumpedOut As Boolean = False\n"
        "With CriarCaixa()\n"
        "    GoTo SaiuDoWith\n"
        "    JumpedOut = False\n"
        "End With\n"
        "SaiuDoWith:\n"
        "JumpedOut = True\n"
        "Dim DestroyedAfterGoTo As Long = DestroyedCount\n";
    auto rt=makeScript(main,routines);
    rt.cycle({});
    require(num(rt,"bvalor")==0&&num(rt,"cvalor")==77,"With Class freezes reference, supports Property/Method/Call/Set/nested With inside If");
    require(num(rt,"tempread")==15,"With CriarCaixa() evaluates factory once");
    require(num(rt,"destroyedaftertemp")==num(rt,"destroyedbeforetemp")+1,"Temporary With Class instance terminates right at End With");
    require(num(rt,"destroyedafterexitfor")==num(rt,"destroyedaftertemp")+2,"Exit For out of With terminates temporary Class instance");
    require(num(rt,"destroyedaftergoto")==num(rt,"destroyedbeforegoto")+1,"GoTo out of With terminates temporary Class instance");
    require(num(rt,"modres")==21,"With Module accesses module variable and routine");
    require(num(rt,"enumres")==20,"With Enum accesses enum constants");
    require(num(rt,"retres")==33,"Return .Valor inside With works");
    require(num(rt,"defres")==42,"With works inside #DefFunc");
    require(!flag(rt,"ranskippedbody"),"On Error Resume Next skips With body when target fails");
    require(flag(rt,"jumpedout"),"GoTo out of With reaches outer label");

    // Multi-tab (Initialization + Loop + Routines)
    auto multi=makeScript(
        "With GlobalP\n"
        "    .X += 1\n"
        "End With\n"
        "Dim OutX As Long = GlobalP.X\n",
        "Type Ponto\n"
        "    X As Long\n"
        "End Type\n",
        "Public GlobalP As Ponto\n"
        "With GlobalP\n"
        "    .X = 10\n"
        "End With\n"
    );
    multi.initialize({});
    multi.cycle({});
    require(num(multi,"outx")==11,"With works across Initialization and Loop tabs");
}

void testWithErrors(){
    expectError([&]{compile(".X = 1\n",resolver);},"leading dot outside With");
    expectError([&]{compile("Dim A As Long = .X\n",resolver);},"leading dot expression outside With");
    expectError([&]{compile("Dim N As Long = 5\nWith N\nEnd With\n",resolver);},"With on scalar primitive");
    expectError([&]{compile("With Split\n    .Text = \"a\"\n",resolver);},"With without End With");
    expectError([&]{compile("If True Then With Split\nEnd With\n",resolver);},"With inside inline If");
    expectError([&]{compile("GoTo Dentro\nWith Split\nDentro:\n    .Reset\nEnd With\n",resolver);},"GoTo into With rejected");
    expectError([&]{compile("With Split\n    Const K = .Length\nEnd With\n",resolver);},"Const using With member rejected");
}
}

int main(){
    try{
        testRgb();
        testWithBuiltinsAndTypes();
        testWithClassesLifetimeAndControlFlow();
        testWithErrors();
        std::cout<<"PASS: RGB and With ... End With\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
