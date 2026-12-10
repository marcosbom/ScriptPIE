#include "Core/Script.h"
#include <functional>
#include <iostream>
#include <stdexcept>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="keyboard.a"||name=="keyboard.b"){info.type=PropertyInfo::Boolean;info.writable=true;return true;}return false;}
Runtime script(const std::string& main,const std::string& routines={}){return Runtime(compile(main,routines,resolver));}
int64_t integer(const Runtime& runtime,const char* name){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int document,int line,const std::string& fragment={}){
    try{action();throw std::runtime_error("expected Const/array error");}
    catch(const Error& e){if(e.where.document!=document||e.where.line!=line)std::cerr<<"Expected "<<document<<":"<<line<<"; got "<<e.where.document<<":"<<e.where.line<<":"<<e.where.column<<" "<<e.what()<<"\n";require(e.where.document==document&&e.where.line==line,"error source document/line");if(!fragment.empty())require(std::string(e.what()).find(fragment)!=std::string::npos,"error description");}
}
}
int main(){try{
    auto constants=script("Const Count = Last + 1\nConst Last As Byte = 3\nConst Label As String = \"a\" & \"b\"\nConst Ready = True And Not False\nConst Ratio = 0.5\nDim result As Long = COUNT\nDim length As Long = Len(Label)\n");
    constants.cycle({});require(integer(constants,"count")==4&&integer(constants,"result")==4,"forward named constants and case-insensitive reads");require(integer(constants,"length")==2&&pie::display(constants.variables().at("label"))=="ab","constant strings and String properties");require(truth(constants.variables().at("ready"))&&number(constants.variables().at("ratio"))==0.5,"Boolean and floating inferred constants");
    auto shifts=script("Const B As Byte = 128\nConst Wrapped As Byte = B << 1\nDim n As Long = B >> 7\n");shifts.cycle({});require(integer(shifts,"wrapped")==0&&integer(shifts,"n")==1,"typed constants retain shift width during compile and execution");
    auto compileTime=script("If False Then Const Hidden = 7\nDim n As Long = Hidden\n");compileTime.cycle({});require(integer(compileTime,"n")==7,"Const available independently of execution path");
    auto tabs=script("Dim n As Long = Capacity\nDim result As Long = F()\n","Const Capacity As Long = 4\nFunction F(Optional ByVal value As Long = Capacity + 1) As Long\nConst Local = Capacity * 2\nReturn Local + value\nEnd Function\n");tabs.cycle({});require(integer(tabs,"n")==4&&integer(tabs,"result")==13,"module constants in routines tab, local constants and named Optional defaults");
    auto shadow=script("Const N = 20\nDim x As Long\nDim a As Long = F()\nDim b As Long = G(3)\n","Function F() As Long\nConst N = 2\nConst x = N + 1\nReturn x\nEnd Function\nFunction G(ByVal N As Long) As Long\nReturn N\nEnd Function\n");shadow.cycle({});require(integer(shadow,"a")==3&&integer(shadow,"b")==3&&integer(shadow,"n")==20,"local constants and parameters shadow globals without leaking");
    auto constCopy=script("Const N As Byte = 7\nChange(N)\nDim result As Long = N\n","Sub Change(value As Long)\nvalue = 99\nEnd Sub\n");constCopy.cycle({});require(integer(constCopy,"result")==7,"Const passed to scalar ByRef uses a converted temporary");
    for(const std::string type:{"Byte","Short","Integer","Long","Float","Double","Boolean","String"}){
        auto defaults=script("Dim a(-2 To 2) As "+type+"\nDim low As Long = LBound(a)\nDim high As Long = UBound(a())\nDim count As Long = a.Length\n");defaults.cycle({});auto values=defaults.arraySnapshots().at("a");
        require(integer(defaults,"low")==-2&&integer(defaults,"high")==2&&integer(defaults,"count")==5,"array inclusive bounds and metadata");
        for(const auto& value:values.elements)require(type=="String"?pie::display(value).empty():type=="Boolean"?!truth(value):number(value)==0,"typed initial array elements");
    }
    auto basic=script("Const Last = 3\nDim a(Last) As Long\nDim i As Long\nFor i = a.LowerBound To a.UpperBound\na(i) = i * 2\nNext i\na(0)++\nInc a(1)\na(2)--\nDec a(3)\nDim total As Long\nFor i = LBound(a) To UBound(a)\ntotal = total + a(i)\nNext i\n");basic.cycle({});require(integer(basic,"total")==12,"indexed assignment/read and four increment forms");auto initial=basic.arraySnapshots();require(initial.at("a").elements.size()==4&&std::get<int64_t>(initial.at("a").elements[3])==5,"single bound means inclusive zero-based array");basic.cycle({});require(std::get<int64_t>(initial.at("a").elements[3])==5,"snapshots are independent copies");
    auto persistence=script("Dim a(1 To 1) As Long\na(1)++\nDim n As Long\nn = a(1)\n");persistence.cycle({});auto saved=persistence.arraySnapshots();persistence.cycle({});require(integer(persistence,"n")==2,"global array persists across cycles");require(std::get<int64_t>(saved.at("a").elements[0])==1,"snapshot does not alias later array writes");
    auto order=script("Dim a(2) As Long\nDim calls As Long\na(Index()) = RHS()\na(Index())++\nDim n As Long = a(1)\n","Function Index() As Long\ncalls = calls * 10 + 1\nReturn 1\nEnd Function\nFunction RHS() As Long\ncalls = calls * 10 + 2\nReturn 9\nEnd Function\n");order.cycle({});require(integer(order,"calls")==121&&integer(order,"n")==10,"assignment index before RHS; indexed increment evaluates index once");
    auto reference=script("Dim a(-1 To 1) As Long\na(-1) = 4\nChange(a)\nForward(a())\nDim n As Long = a(-1)\n","Sub Change(values() As Long)\nvalues(LBound(values))++\nEnd Sub\nSub Forward(ByRef values() As Long)\nChange(values)\nEnd Sub\n");reference.cycle({});require(integer(reference,"n")==6,"whole arrays ByRef by default and reference forwarding preserve negative bounds");
    auto copy=script("Dim a(4 To 5) As Long\na(4) = 8\nDim result As Long = Change(a)\nDim original As Long = a(4)\n","Function Change(ByVal values() As Long) As Long\nvalues(4)++\nReturn LBound(values) * 100 + UBound(values) * 10 + values.Length + values(4)\nEnd Function\n");copy.cycle({});require(integer(copy,"result")==461&&integer(copy,"original")==8,"ByVal deep copy preserves bounds/count and isolates caller");
    auto aliases=script("Dim a(0) As Long\nBoth(a, a)\nDim n As Long = a(0)\n","Sub Both(first() As Long, second() As Long)\nfirst(0) = 3\nsecond(0) = second(0) + first(0)\nEnd Sub\n");aliases.cycle({});require(integer(aliases,"n")==6,"two array references alias same storage");
    auto element=script("Dim a(0) As Long\nDim calls As Long\nChange(a(Index()))\nDim n As Long = a(0)\n","Sub Change(value As Long)\nvalue = 7\nEnd Sub\nFunction Index() As Long\ncalls++\nReturn 0\nEnd Function\n");element.cycle({});require(integer(element,"n")==7&&integer(element,"calls")==1,"array element bound to scalar ByRef, index evaluated once");
    auto grouped=script("Dim a(0) As Long\na(0) = 2\nChange((a(0)))\nDim n As Long = a(0)\n","Sub Change(value As Long)\nvalue = 9\nEnd Sub\n");grouped.cycle({});require(integer(grouped,"n")==2,"grouped element forces scalar temporary");
    auto scopes=script("Dim a(0) As Long\na(0) = 20\nDim x As Long = Local()\nDim y As Long = Local()\nDim first As Long\nDim second As Long\nfirst = Counter()\nsecond = Counter()\n","Function Local() As Long\nConst Upper = 1\nIf False Then Dim a(0 To Upper) As Long\na(0)++\nReturn a(0)\nEnd Function\nFunction Counter() As Long\nStatic saved(0) As Long\nsaved(0)++\nReturn saved(0)\nEnd Function\n");scopes.cycle({});require(integer(scopes,"x")==1&&integer(scopes,"y")==1&&integer(scopes,"first")==1&&integer(scopes,"second")==2,"local arrays start fresh, conditional declarations have defaults, Static persists");scopes.cycle({});require(integer(scopes,"first")==3&&integer(scopes,"second")==4,"Static array persists between cycles");
    auto recursive=script("Dim a(0) As Long\nDim n As Long = Recur(a, 4)\n","Function Recur(ByVal values() As Long, ByVal depth As Long) As Long\nvalues(0)++\nIf depth = 0 Then Return values(0)\nReturn Recur(values, depth - 1)\nEnd Function\n");recursive.cycle({});require(integer(recursive,"n")==5&&std::get<int64_t>(recursive.arraySnapshots().at("a").elements[0])==0,"recursive ByVal arrays have independent storage");
    for(const std::string code:{"Unicode","ANSI"}){
        auto strings=script("Option String Code "+code+"\nConst Text As String = \"ação€\"\nDim words(1) As String\nwords(0) = Text\nCopy(words)\nDim n As Long = Len(words(0))\nDim bytes As Long = LenB(words(0))\nDebug.Print(words(1))\n","Sub Copy(ByVal values() As String)\nvalues(0) = \"changed\"\nEnd Sub\n");auto result=strings.cycle({});require(integer(strings,"n")==5&&integer(strings,"bytes")== (code=="ANSI"?5:10),"String array element properties respect encoding");require(result.logs.at(0).empty(),"String array defaults and logging");
    }
    auto byteShift=script("Dim a(0) As Byte\na(0) = 128\nDim n As Long = a(0) << 1\n");byteShift.cycle({});require(integer(byteShift,"n")==0,"array element retains Byte shift width");
    auto extreme=script("Dim a(9223372036854775806 To 9223372036854775807) As Long\na(9223372036854775807) = 7\nDim n As Long = a(9223372036854775807)\nDim b(-9223372036854775807 - 1 To -9223372036854775807) As Long\nb(-9223372036854775807 - 1) = 8\nDim m As Long = b(-9223372036854775807 - 1)\n");extreme.cycle({});require(integer(extreme,"n")==7&&integer(extreme,"m")==8,"extreme signed bounds and offsets do not overflow");
    auto inspect=reference.inspectedVariables();require(integer(reference,"n")==6&&std::get<int64_t>(inspect.at("a.length"))==3&&std::get<int64_t>(inspect.at("a.lowerbound"))==-1,"monitor exposes array summary and metadata");
    for(const std::string statement:{"N = 2","N++","Inc N","For N = 1 To 2 : Next N"})error([&]{script("Const N = 1\n"+statement+"\n");},0,2,"Const");
    error([]{script("Const N = X\nDim X As Long\n");},0,1,"constante");
    error([]{script("Const N = Abs(1)\n");},0,1,"constante");
    error([]{script("Const N = False And Missing\n");},0,1,"constante");
    error([]{script("Const A = B\nConst B = A\n");},0,1,"circular");
    error([]{script("Const N As Byte = 256\n");},0,1,"Overflow");
    error([]{script("Const N = 1 / 0\n");},0,1,"zero");
    error([]{script("Const N = 1\nDim n As Long\n");},0,2,"declarada");
    error([]{script("Dim n(0) As Long\nConst N = 1\n");},0,2,"declarada");
    error([]{script("Const N = 1\n","Sub N()\nEnd Sub\n");},1,1,"Nome");
    error([]{script("","Sub S(ByVal n As Long)\nConst N = 1\nEnd Sub\n");},1,2,"local");
    error([]{script("Const N = 1\n","Sub S(ByVal N As Long)\nConst X = N\nEnd Sub\n");},1,2,"constante");
    error([]{script("Dim a(1 To 0) As Long\n");},0,1,"Limites");
    error([]{script("Dim a(16384) As Long\n");},0,1,"16384");
    error([]{script("Dim a(-9223372036854775807 - 1 To 9223372036854775807) As Long\n");},0,1,"Limites");
    error([]{script("Dim n As Long = 2\nDim a(n) As Long\n");},0,2,"constante");
    error([]{script("Dim a(2.0) As Long\n");},0,1,"inteiras");
    error([]{script("Dim a(1, 2) As Long\n");},0,1);
    auto dynamicDeclaration=script("Dim a() As Long\n");dynamicDeclaration.cycle({});require(dynamicDeclaration.arraySnapshots().at("a").elements.empty(),"empty bounds declare an unallocated dynamic descriptor");
    error([]{script("Dim a(1) As Long = 0\n");},0,1,"indice");
    for(const std::string index:{"-1","2","9223372036854775807"})error([&]{script("Dim a(1) As Long\na("+index+") = 1\n").cycle({});},0,2,"fora dos limites");
    for(const std::string index:{"0.0","0.5","True","\"0\""})error([&]{script("Dim a(1) As Long\nDim n As Long = a("+index+")\n").cycle({});},0,2,"inteiro");
    error([]{script("Dim a(1) As Long\nDim n As Long = a()\n");},0,2,"indice");
    error([]{script("Dim a(1) As Long\nDim n As Long = a(0, 1)\n");},0,2,"indice");
    error([]{script("Dim a(1) As Long\na = 0\n");},0,2,"indice");
    error([]{script("Dim a(1) As Long\nDim n As Long = a\n");},0,2,"indice");
    error([]{script("Dim a(1) As Long\na.Length = 0\n");},0,2,"leitura");
    error([]{script("Dim a(0) As Byte\na(0) = 255\na(0)++\n").cycle({});},0,3,"Overflow");
    error([]{script("Dim a(0) As String\na(0)++\n");},0,2,"numerica");
    error([]{script("Dim a(0) As Long\na(0) = \"x\"\n").cycle({});},0,2,"numerico");
    error([]{script("Dim a(0) As Long\nS(a)\n","Sub S(value As Long)\nEnd Sub\n");},0,2,"indice");
    error([]{script("Dim a(0) As Long\nS(a(0))\n","Sub S(values() As Long)\nEnd Sub\n");},0,2,"array inteiro");
    error([]{script("Dim a(0) As Byte\nS(a)\n","Sub S(ByVal values() As Long)\nEnd Sub\n");},0,2,"mesmo tipo");
    error([]{script("Dim a(0) As Byte\nS(a(0))\n","Sub S(value As Long)\nEnd Sub\n");},0,2,"ByRef");
    error([]{script("","Sub S(Optional values() As Long = 0)\nEnd Sub\n");},1,1,"Optional");
    error([]{script("Dim n As Long\nDim x As Long = LBound(n)\n");},0,2,"array inteiro");
    error([]{script("Dim n As Long = UBound(a)\nDim a(0) As Long\n").cycle({});},0,1,"inicializado");
    auto failed=script("Dim a(0) As Long\nKeyboard.B = True\na(1) = 9\n");CycleResult partial;error([&]{partial=failed.cycle({});},0,3,"fora dos limites");require(partial.outputs.empty(),"bounds error discards partial outputs");
    error([]{script("S()\n","Sub S()\nDim a(0) As Long\na(1) = 9\nEnd Sub\n").cycle({});},1,3,"fora dos limites");
    error([]{script("Dim a(16383) As Long\nDim b(16383) As Long\nDim c(16383) As Long\nDim d(16383) As Long\nDim e(0) As Long\n").cycle({});},0,4,"Limite");
    auto capacity=script("Dim stage As Long\nstage++\nIf stage = 1 Then Dim a(16383) As Long\nIf stage = 2 Then Dim b(16383) As Long\nIf stage = 3 Then Dim c(16383) As Long\nIf stage = 4 Then Dim d(16383) As Long\nIf stage = 5 Then Dim e(0) As Long\n");for(int i=0;i<4;++i)capacity.cycle({});error([&]{capacity.cycle({});},0,7,"65536");
    // Frames release ordinary local arrays after every call, including ByVal copies.
    auto released=script("Dim a(1023) As Long\nDim i As Long\nFor i = 1 To 12\nS(a)\nNext i\n","Sub S(ByVal values() As Long)\nDim local(1023) As Long\nvalues(0)++\nEnd Sub\n");released.cycle({});require(std::get<int64_t>(released.arraySnapshots().at("a").elements[0])==0,"ordinary and ByVal arrays released between calls");
    std::cout<<"PASS: "<<checks<<" Const/array checks (compile-time scopes, types, bounds, references/copies, Static, indexing, encodings, budgets, diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
