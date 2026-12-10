#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Version.h"
#include <iostream>
#include <stdexcept>
#include <functional>
using namespace pie;
int checks=0;
void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
bool resolve(const std::string& name,PropertyInfo& i){
    if(name=="keyboard.a"||name=="keyboard.b"){i.writable=true;i.type=PropertyInfo::Boolean;return true;}
    if(name=="mouse.x"){i.writable=true;i.type=PropertyInfo::Number;i.minimum=-32767;i.maximum=32767;return true;}return false;
}
Runtime script(const std::string& source){return Runtime(compile(source,resolve));}
void error(const std::function<void()>& action,int line){try{action();throw std::runtime_error("expected error");}catch(const Error& e){require(e.where.line==line,"error location");}}
void objectReferences(){
    for(const std::string type:{"Split","Stream","Json","Serial","HID","Timer","Thread","UDP"}){
        auto rt=script("Dim Slot As "+type+"\nDim Empty As Boolean = Slot Is Nothing\nSet Slot = "+type+
            "\nDim Shared As Boolean = Slot Is "+type+"\nSet Slot = New "+type+"\nDim Independent As Boolean = Slot Is Not "+type+
            "\nSet Slot = Nothing\nDim Cleared As Boolean = Slot Is Nothing\n");
        rt.cycle({});
        for(const auto* flag:{"empty","shared","independent","cleared"})require(truth(rt.variables().at(flag)),type.c_str());
    }
    auto idle=script("Dim S As Split\nDim T As Thread\n");idle.cycle({});
    require(!idle.inspectedVariables().count("split.success")&&!idle.inspectedVariables().count("thread.status"),"unused defaults are not created by inspection");
    auto scoped=Runtime(compile(R"(Dim S As New Split
Split.Delimiter = ","
Split.Text = "aa,bb"
Ref.Next()
S.Text = "x"
Dim Separate As Boolean = S.Token(1) = "x" And Split.Value = "aa"
)","",R"(Public Ref As Split
Set Ref = Split
)",resolve));
    scoped.cycle({});scoped.cycle({});
    auto snapshot=scoped.inspectedVariables();
    require(truth(snapshot.at("separate"))&&display(snapshot.at("split.value"))=="aa","default Split persists across cycles independently of a named Split");
    auto late=script(R"(Dim R As List(Of Long)
Dim D As Dictionary(Of String, Long)
Dim Empty As Boolean = R Is Nothing And D Is Nothing
Set R = New List(Of Long)
Set D = New Dictionary(Of String, Long)
R.Add(12)
D.AddNew("x", 31)
Dim Total As Long = R(0) + D("x")
Set R = Nothing
Dim Cleared As Boolean = R Is Nothing And D Is Not Nothing
)");
    late.cycle({});
    require(truth(late.variables().at("empty"))&&truth(late.variables().at("cleared"))&&number(late.variables().at("total"))==43,"collections can be allocated with late Set");
    error([]{script("Dim S As Split\nSet S = New Profile\n");},2);
    error([]{script("Set Split = New Split\n");},1);
    error([]{script("Dim C As New Clipboard\n");},1);
    error([]{auto rt=script("Dim S As Split\nDim N As Long = S.Length\n");rt.cycle({});},2);
    for(const char* extracted:{
        "Dim F As New Filter\n",
        "Dim M As Long = FilterMode.Smooth\n",
        "Dim M As New Mahony\n",
        "Dim D As New Madgwick\n",
        "Dim R As New Regex\n",
        "Regex.Text = \"abc\"\n",
        "Dim H As New Http\n",
        "Http.TimeoutMs = 1000\n",
        "Dim P As New Profile\n",
        "Profile.File = \"C:\\a.ini\"\n"
    })error([&]{script(extracted);},1);
}
int main(){try{
    objectReferences();
    const std::string setup="Public Const Limite As Long = 3\nPublic Total As Long = 10\nPublic Dados() As Long\nDim temporario As Long = Limite\nConst localConst = 4\nReDim Dados(0 To temporario)\nDados(0) = localConst\nTotal = Total + Ajustar(temporario)\nDebug.Print(Total)\n";
    const std::string procedures="Const Acrescimo = 2\nFunction Ajustar(ByVal n As Long) As Long\nReturn n + Limite + Acrescimo\nEnd Function\n";
    auto program=compile("Static contador As Long = 0\nConst Parcela = 2\ncontador++\nTotal = Total + Parcela + Dados(0)\n",procedures,setup,resolve);
    Runtime initialized(program);auto first=initialized.cycle({});auto second=initialized.cycle({});
    auto get=[&](const char* name){return std::get<int64_t>(initialized.variables().at(name));};
    require(first.logs==std::vector<std::string>{"18"}&&second.logs.empty()&&get("total")==30&&get("contador")==2,"startup runs once, public state survives and loop Static persists");
    require(!initialized.inspectedVariables().count("temporario")&&!initialized.inspectedVariables().count("localconst"),"initializer locals disappear after startup");
    Runtime restarted(program);require(restarted.cycle({}).logs==first.logs,"new runtime repeats startup");
    Runtime cycleScope(compile(
        "Dim n As Long = Proxima()\nDim semInicializador As Long\nStatic acumulado As Long = 100\n"
        "Dim fixo(0) As Long\nStatic guardado(0) As Long\nDim dinamico() As Long\nStatic persistente() As Long\n"
        "If guardado(0) = 0 Then ReDim persistente(2)\n"
        "If Keyboard.A Then\nReDim dinamico(2)\ndinamico(0) = 42\nEnd If\n"
        "semInicializador++\nacumulado++\nfixo(0)++\nguardado(0)++\npersistente(0)++\n"
        "For Each item As Long In dinamico\nNext item\n",
        "Function Proxima() As Long\nChamadas++\nReturn Chamadas\nEnd Function\n", "Public Chamadas As Long\n",resolve));
    cycleScope.cycle({{"keyboard.a",true}});
    auto cycleOne=cycleScope.arraySnapshots();
    require(cycleOne.at("dinamico").elements.size()==3&&number(cycleScope.variables().at("n"))==1,"first cycle initializes Dim and dimensions its dynamic array");
    bool cleanAtEntry=false;
    cycleScope.setDebugHook([&](Runtime& runtime,const DebugPoint& point){
        if(point.cycle==1&&point.at.document==0&&point.at.line==1)
            cleanAtEntry=!runtime.variables().count("n")&&!runtime.variables().count("item")&&!runtime.arraySnapshots().count("dinamico");
    });
    cycleScope.cycle({{"keyboard.a",false}});
    const auto& vars=cycleScope.variables();auto cycleTwo=cycleScope.arraySnapshots();
    require(cleanAtEntry,"cycle temporaries are discarded before the next breakpoint");
    require(number(vars.at("n"))==2&&number(vars.at("chamadas"))==2&&number(vars.at("seminicializador"))==1&&number(vars.at("acumulado"))==102,"Dim initializes each cycle and Static and Public retain their values");
    require(number(cycleTwo.at("fixo").elements.at(0))==1&&number(cycleTwo.at("guardado").elements.at(0))==2&&number(cycleTwo.at("persistente").elements.at(0))==2,"Dim fixed arrays reset and Static arrays retain data and dimensions");
    require(cycleTwo.at("dinamico").elements.empty(),"Dim dynamic arrays start each cycle without dimensions");
    auto scopedError=[&](std::string main,std::string functions,std::string init,int document){
        try{compile(main,functions,init,resolve);throw std::runtime_error("expected scope error");}
        catch(const Error& e){require(e.where.document==document,e.what());}
    };
    scopedError("Debug.Print(LocalInit)\n","","Dim LocalInit As Long\n",0);
    scopedError("Dim privada As Long\nF()\n","Sub F()\nprivada = 7\nEnd Sub\n","",1);
    scopedError("Dim privada(0) As Long\nF()\n","Sub F()\nDebug.Print(privada(0))\nEnd Sub\n","",1);
    scopedError("Const privada = 7\nF()\n","Sub F()\nDebug.Print(privada)\nEnd Sub\n","",1);
    scopedError("Debug.Print(oculta)\n","Const oculta = 7\n","",0);
    scopedError("Dim privada As Long\n","","Debug.Print(privada)\n",2);
    scopedError("","","If True Then : Public x As Long : End If\n",2);
    scopedError("Public x As Long\n","","",0);
    auto persistent=script("dim n as long = 4\nn = n + 1\n");persistent.cycle({});persistent.cycle({});require(std::get<int64_t>(persistent.variables().at("n"))==6,"DIM persists");
    auto loop=script("dim i as long\ndim total as long\nfor i = 0 to 15\n total = total + 1\nnext i\n");loop.cycle({});require(std::get<int64_t>(loop.variables().at("total"))==16,"inclusive FOR");
    auto descending=script("dim i as integer\ndim n as integer\nfor i = 3 to 1 step -1\n n = n + 1\nnext\n");descending.cycle({});require(std::get<int64_t>(descending.variables().at("n"))==3,"negative STEP");
    auto mapping=script("if Keyboard.A then\n Keyboard.B = true\nelse\n Keyboard.B = false\nendif\n");require(std::get<bool>(mapping.cycle({{"keyboard.a",true}}).outputs.at("keyboard.b")),"mapping down");require(!std::get<bool>(mapping.cycle({{"keyboard.a",false}}).outputs.at("keyboard.b")),"mapping up");
    auto fresh=script("if Keyboard.A then Keyboard.B = true\n");require(fresh.cycle({{"keyboard.a",true}}).outputs.size()==1,"conditional down");require(fresh.cycle({{"keyboard.a",false}}).outputs.empty(),"unassigned outputs reset per cycle");
    auto last=script("Keyboard.B = true\nKeyboard.B = false\n");require(!std::get<bool>(last.cycle({}).outputs.at("keyboard.b")),"last assignment wins");
    auto chars=script("dim a as long = 'A'\ndim b as long = 'é'\ndim c as long = '😀'\n/* comment to EOF\nKeyboard.B = true\n");require(chars.cycle({}).outputs.empty(),"unclosed block comment valid");require(std::get<int64_t>(chars.variables().at("a"))==65,"ASCII character");require(std::get<int64_t>(chars.variables().at("b"))==233,"Unicode character");require(std::get<int64_t>(chars.variables().at("c"))==128512,"Unicode code point");
    auto comments=script("dim s as string = \"// /* literal */\" // ignored\n/* before\n comment */\ns = s & \"!\"\n");comments.cycle({});require(pie::display(comments.variables().at("s"))=="// /* literal */!","comments excluded inside strings");
    auto boolean=script("dim a as boolean\na = false and (1 / 0 = 0)\na = true or (1 / 0 = 0)\n");boolean.cycle({});require(std::get<bool>(boolean.variables().at("a")),"logical short circuit");
    auto exact=script("dim n as long = 9007199254740993\nn = n + 2\n");exact.cycle({});require(std::get<int64_t>(exact.variables().at("n"))==9007199254740995LL,"Long arithmetic exact beyond double precision");
    for(const auto& form:std::vector<std::pair<std::string,int>>{{"x++",1},{"x--",-1},{"INC X",1},{"dEc X",-1}}){
        auto counter=script("dim x as long = 10\n"+form.first+"\n");counter.cycle({});counter.cycle({});
        require(std::get<int64_t>(counter.variables().at("x"))==10+2*form.second,"increment/decrement persists between cycles");
    }
    for(const auto& type:{"byte","integer","long","float","double"}){
        auto numeric=script(std::string("dim x as ")+type+" = 2\nx++\n");numeric.cycle({});
        require(number(numeric.variables().at("x"))==3,"numeric type increment");
    }
    auto fractional=script("dim x as float = 2.5\ndim y as double = -0.5\nx--\nInc y\n");fractional.cycle({});
    require(number(fractional.variables().at("x"))==1.5 && number(fractional.variables().at("y"))==0.5,"fractional values preserved");
    auto exactIncrement=script("dim x as long = 9007199254740993\nx++\n");exactIncrement.cycle({});
    require(std::get<int64_t>(exactIncrement.variables().at("x"))==9007199254740994LL,"increment retains Long precision");
    auto conditionalIncrement=script("dim x as long = 4\nif Keyboard.A then x++\nif not Keyboard.A then Dec x\n");
    conditionalIncrement.cycle({{"keyboard.a",true}});require(std::get<int64_t>(conditionalIncrement.variables().at("x"))==5,"short IF increments");
    conditionalIncrement.cycle({{"keyboard.a",false}});require(std::get<int64_t>(conditionalIncrement.variables().at("x"))==4,"short IF decrements");
    auto whileIncrement=script("dim x as long\nwhile x < 3\ninc x\nwend\n");whileIncrement.cycle({});require(std::get<int64_t>(whileIncrement.variables().at("x"))==3,"increment in WHILE");
    auto commentedIncrement=script("dim x as long\nx++/* comment */\n//x--\n");commentedIncrement.cycle({});require(std::get<int64_t>(commentedIncrement.variables().at("x"))==1,"comments adjacent to postfix");
    error([]{script("dim x as byte = 255\nx++\n").cycle({});},2);
    error([]{script("dim x as byte\nx--\n").cycle({});},2);
    error([]{script("dim x as integer = 2147483647\nInc x\n").cycle({});},2);
    error([]{script("dim x as integer = -2147483648\nDec x\n").cycle({});},2);
    error([]{script("dim x as long = 9223372036854775807\nx++\n").cycle({});},2);
    error([]{script("dim x as long = -9223372036854775807 - 1\nx--\n").cycle({});},2);
    error([]{script("dim x as string\ninc x\n");},2);
    error([]{script("dim x as boolean\nx--\n");},2);
    for(const auto& invalid:{"x++", "inc x", "inc 1", "Keyboard.A++", "Mouse.X--", "++x", "--x"})error([&]{script(invalid);},1);
    error([]{script("dim x as long\ndim y as long = x++\n");},2);
    error([]{script("dim x as long\nx++ + 1\n");},2);
    auto failedIncrement=script("dim x as byte = 255\nKeyboard.B = true\nx++\n");CycleResult failedResult;
    error([&]{failedResult=failedIncrement.cycle({});},3);require(failedResult.outputs.empty(),"overflowing increment discards pending outputs");
    require(std::get<int64_t>(failedIncrement.variables().at("x"))==255,"overflow does not wrap or modify variable");
    error([]{script("dim b as byte = 256\n").cycle({});},1);
    auto width=script("dim n as integer = 2147483647\n");width.cycle({});require(std::get<int64_t>(width.variables().at("n"))==2147483647LL,"Integer has 32-bit signed range");
    error([]{script("dim n as long = 9223372036854775807\nn = n + 1\n").cycle({});},2);
    error([]{script("dim n as long = 1.5\n").cycle({});},1);
    error([]{script("Keyboard.B = -3\n").cycle({});},1);
    auto numericBoolean=script("Keyboard.B = (Boolean)-3\n");
    require(std::get<bool>(numericBoolean.cycle({}).outputs.at("keyboard.b")),"explicit Boolean cast turns nonzero number into True on Boolean output");
    error([]{script("Mouse.X = true\n").cycle({});},1);
    error([]{script("Mouse.X = 40000\n").cycle({});},1);
    error([]{std::string expression="dim x as long\nx = 1";for(int i=0;i<100;++i)expression+=" + 1";script(expression);},2);
    error([]{script("dim s as string = \"ab\"\ndim i as long\nfor i = 0 to 20\ns = s & s\nnext\n").cycle({});},4);
    error([]{script("Keyboard.B = false\nKeyboard.B = true\nMouse.X = 1.0 / 0.0\n").cycle({});},3);
    auto transaction=script("Keyboard.B = true\nMouse.X = 1.0 / 0.0\n");CycleResult result;error([&]{result=transaction.cycle({});},2);require(result.outputs.empty(),"no partial cycle returned");
    error([]{script("while true\nwend\n").cycle({});},1);
    std::atomic_bool cancelled{true};auto cancellation=script("dim n as long\n");error([&]{cancellation.cycle({},&cancelled);},1);
    for(const auto& malformed:{"dim", "dim n as", "Keyboard.B =", "if", "if true then\n", "while true", "Debug.Print(", "dim n as long = (", "dim x as long = '\\"})error([&]{script(malformed);},std::string(malformed)=="if true then\n"?2:1);
    error([]{script("Keyboard.Unknown = true\n");},1);
    error([]{script("dim n as long\nn = Mystery(1)\n");},2);
    {
        const std::string expectedVer=std::to_string(pie::appVersionMajor())+"."+std::to_string(pie::appVersionMinor())+"."+std::to_string(pie::appVersionPatch());
        require(std::string(pie::appVersion())==expectedVer,"pie::appVersion matches major.minor.patch");
        auto verRt=script("Dim v As String\nDim ch As String\nWith System\n    v = .Version\nEnd With\nch = System.Version(1)\n");
        verRt.cycle({});
        require(pie::stringToUtf8(std::get<pie::StringValue>(verRt.variables().at("v")),pie::StringCode::Unicode)==expectedVer,"System.Version returns appVersion");
        require(pie::stringToUtf8(std::get<pie::StringValue>(verRt.variables().at("ch")),pie::StringCode::Unicode)==expectedVer.substr(0,1),"System.Version supports 1-based string indexing");
        auto watch=verRt.inspectedVariables();
        require(watch.count("system.version")==1&&pie::stringToUtf8(std::get<pie::StringValue>(watch.at("system.version")),pie::StringCode::Unicode)==expectedVer,"Watch exposes system.version");
        error([]{script("System.Version = \"9.9.9\"\n");},1);
    }
    std::cout<<"PASS: "<<checks<<" language/runtime checks\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
