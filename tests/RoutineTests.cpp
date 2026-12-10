#include "Core/Script.h"
#include "Core/Joystick.h"
#include <cmath>
#include <iostream>
#include <functional>
using namespace pie;
int checks=0;
void require(bool value,const char* name){++checks;if(!value)throw std::runtime_error(name);}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="keyboard.a"||name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}
    return false;
}
Runtime script(const std::string& main,const std::string& routines){return Runtime(compile(main,routines,resolver));}
void error(const std::function<void()>& action,int document,int line,const std::string& fragment={}){
    try{action();throw std::runtime_error("expected error");}catch(const Error& e){require(e.where.document==document&&e.where.line==line,"error document/line");if(!fragment.empty())require(std::string(e.what()).find(fragment)!=std::string::npos,"error description");}
}
int64_t integer(const Runtime& r,const char* name){return std::get<int64_t>(r.variables().at(name));}
int main(){try{
    auto basic=script("Dim x As Double = Twice(3)\n","Function Twice(ByVal value As Double) As Double\nReturn value * 2\nEnd Function\n");basic.cycle({});require(number(basic.variables().at("x"))==6,"ByVal function return");
    auto reference=script("Dim x As Long = 2\nIncrease(x)\nCall Increase(x)\nIncrease x\n","Sub Increase(value As Long)\nvalue++\nEnd Sub\n");reference.cycle({});require(integer(reference,"x")==5,"ByRef default and three call syntaxes");reference.cycle({});require(integer(reference,"x")==8,"ByRef mutates persistent caller across cycles");
    auto copies=script("Dim x As Long = 2\nDim y As Long = Copy(x)\n","Function Copy(ByVal x As Long) As Long\nx++\nReturn x\nEnd Function\n");copies.cycle({});require(integer(copies,"x")==2&&integer(copies,"y")==3,"ByVal isolates caller");
    auto aliases=script("Dim x As Long = 2\nBoth(x, x)\n","Sub Both(a As Long, b As Long)\na++\nb = b + a\nEnd Sub\n");aliases.cycle({});require(integer(aliases,"x")==6,"two ByRef parameters alias the same storage");
    auto forwarding=script("Dim x As Long\nOuter(x)\n","Sub Outer(n As Long)\nInner(n)\nEnd Sub\nSub Inner(ByRef value As Long)\nvalue = value + 7\nEnd Sub\n");forwarding.cycle({});require(integer(forwarding,"x")==7,"nested ByRef forwarding");
    auto words=script("Dim s As String = \"hello\"\nDim flag As Boolean\nChange(s, flag)\n","Sub Change(ByRef text As String, ByRef state As Boolean)\ntext = text & \"!\"\nstate = True\nEnd Sub\n");words.cycle({});require(pie::display(words.variables().at("s"))=="hello!"&&truth(words.variables().at("flag")),"ByRef String and Boolean");
    struct RoutineJoy final : JoystickService {
        JoystickSnapshot snapshot() override { JoystickSnapshot s; JoystickDeviceSnapshot d; d.deviceKey=1; d.standardAxes[1]=0.25; s.devices={d}; return s; }
    };
    auto tempProg=compile("Dim x As Double = 4\nDim a As Double = Shift((x))\nDim b As Double = Shift(1.0 + 2.0)\nDim c As Double = Shift(Joystick.Y)\n","Function Shift(value As Double) As Double\nvalue = value + 0.5\nReturn value\nEnd Function\n",resolver);
    tempProg.joystickService=std::make_shared<RoutineJoy>();
    Runtime temporary(std::move(tempProg));
    temporary.cycle({});require(number(temporary.variables().at("x"))==4&&number(temporary.variables().at("a"))==4.5&&number(temporary.variables().at("b"))==3.5&&number(temporary.variables().at("c"))==0.75,"ByRef expressions/grouped variables/device inputs use typed temporaries");
    auto inputCopy=script("Change(Keyboard.A)\n","Sub Change(value As Boolean)\nvalue = True\nEnd Sub\n");auto inputResult=inputCopy.cycle({{"keyboard.a",false}});require(inputResult.outputs.empty(),"ByRef input temporary never publishes a device output");
    auto optional=script("Dim a As Long = Sum()\nDim b As Long = Sum(, 4)\nDim c As Long = Sum(1,)\nDim d As Long = Sum\n","Function Sum(Optional ByVal a As Long = 2, Optional ByVal b As Long = 3) As Long\nReturn a + b\nEnd Function\n");optional.cycle({});require(integer(optional,"a")==5&&integer(optional,"b")==6&&integer(optional,"c")==4&&integer(optional,"d")==5,"Optional omitted/trailing/empty slots and implicit zero-argument function");
    auto defaults=script("Dim a As Long = DefaultValue()\nDim b As Long = DefaultValue()\nDim s As String = Text()\nDim t As String = Text()\n","Function DefaultValue(Optional value As Long = 1 + 2 * 3) As Long\nvalue++\nReturn value\nEnd Function\nFunction Text(Optional value As String = \"a\") As String\nvalue = value & \"!\"\nReturn value\nEnd Function\n");defaults.cycle({});require(integer(defaults,"a")==8&&integer(defaults,"b")==8,"Optional ByRef defaults are fresh temporary values");require(pie::display(defaults.variables().at("s"))=="a!"&&pie::display(defaults.variables().at("t"))=="a!","String defaults are not shared mutable state");
    auto assignment=script("Dim x As Long = Result()\n","Function Result() As Long\nResult = 4\nResult++\nExit Function\nResult = 99\nEnd Function\n");assignment.cycle({});require(integer(assignment,"x")==5,"function-name assignment continues and Exit Function returns current result");
    auto blankReturn=script("Dim x As Long = Result()\n","Function Result() As Long\nResult = 8\nReturn\nResult = 99\nEnd Function\n");blankReturn.cycle({});require(integer(blankReturn,"x")==8,"bare Return returns function-name slot");
    auto returnReference=script("Dim x As Long = Result()\n","Function Result() As Long\nFill(Result)\nExit Function\nEnd Function\nSub Fill(value As Long)\nvalue = 12\nEnd Sub\n");returnReference.cycle({});require(integer(returnReference,"x")==12,"function result slot can be passed ByRef");
    auto hiddenLocal=script("Dim x As Long = LocalValue()\n","Function LocalValue() As Long\nIf False Then Dim n As Long = 99\nn++\nReturn n\nEnd Function\n");hiddenLocal.cycle({});require(integer(hiddenLocal,"x")==1,"procedure locals exist with typed defaults before conditional declarations");
    auto defaultResult=script("Dim a As Long = Choose(True)\nDim b As Long = Choose(False)\nDim s As String = EmptyText()\nDim flag As Boolean = EmptyFlag()\n","Function Choose(ByVal enabled As Boolean) As Long\nIf enabled Then Choose = 9\nEnd Function\nFunction EmptyText() As String\nEnd Function\nFunction EmptyFlag() As Boolean\nEnd Function\n");defaultResult.cycle({});require(integer(defaultResult,"a")==9&&integer(defaultResult,"b")==0,"return slot resets per invocation");require(pie::display(defaultResult.variables().at("s")).empty()&&!truth(defaultResult.variables().at("flag")),"typed default return values");
    auto exits=script("Dim x As Long\nLeaveSub(x)\nDim a As Long = LeaveFor()\nDim b As Long = LeaveWhile()\n","Sub LeaveSub(x As Long)\nx = 3\nIf True Then Exit Sub\nx = 99\nEnd Sub\nFunction LeaveFor() As Long\nDim i As Long\nFor i = 0 To 15\nIf i = 2 Then Return i\nNext i\nEnd Function\nFunction LeaveWhile() As Long\nWhile True\nLeaveWhile = 7\nExit Function\nWend\nEnd Function\n");exits.cycle({});require(integer(exits,"x")==3&&integer(exits,"a")==2&&integer(exits,"b")==7,"early exit propagates through IF/FOR/WHILE");
    auto subReturn=script("Dim x As Long\nSetValue(x)\n","Sub SetValue(x As Long)\nx = 11\nReturn\nx = 99\nEnd Sub\n");subReturn.cycle({});require(integer(subReturn,"x")==11,"bare Return exits Sub");
    auto local=script("Dim count As Long = 50\nDim a As Long = LocalCount()\nDim b As Long = LocalCount()\n","Function LocalCount() As Long\nDim count As Long\ncount++\nReturn count\nEnd Function\n");local.cycle({});require(integer(local,"count")==50&&integer(local,"a")==1&&integer(local,"b")==1,"Dim locals reset per call and shadow globals");
    auto state=script("Dim a As Long\nDim b As Long\na = Counter()\nb = Counter()\n","Function Counter() As Long\nStatic n As Long\nn++\nReturn n\nEnd Function\n");state.cycle({});require(integer(state,"a")==1&&integer(state,"b")==2,"Static persists between calls");state.cycle({});require(integer(state,"a")==3&&integer(state,"b")==4,"Static persists between cycles");
    auto staticInitial=script("Dim a As Long = First(10)\nDim b As Long = First(20)\n","Function First(ByVal value As Long) As Long\nStatic initial As Long = value\nReturn initial\nEnd Function\n");staticInitial.cycle({});require(integer(staticInitial,"a")==10&&integer(staticInitial,"b")==10,"Static initializer executes once");
    auto separate=script("Dim first As Long = A()\nDim second As Long = B()\nDim third As Long = A()\n","Function A() As Long\nStatic n As Long\nn++\nReturn n\nEnd Function\nFunction B() As Long\nStatic n As Long = 100\nn++\nReturn n\nEnd Function\n");separate.cycle({});require(integer(separate,"first")==1&&integer(separate,"second")==101&&integer(separate,"third")==2,"Static state isolated by routine");
    auto globals=script("Dim total As Long = 1\nTouch\nDim x As Long = ReadTotal\n","Sub Touch()\ntotal = total + 2\nEnd Sub\nFunction ReadTotal() As Long\nReturn total\nEnd Function\n");globals.cycle({});require(integer(globals,"total")==3&&integer(globals,"x")==3,"routines access globals and no-argument Sub calls");
    auto recursive=script("Dim answer As Long = Factorial(6)\n","Function Factorial(ByVal n As Long) As Long\nIf n <= 1 Then Return 1\nReturn n * Factorial(n - 1)\nEnd Function\n");recursive.cycle({});require(integer(recursive,"answer")==720,"recursive calls keep independent parameter/result frames");
    auto order=script("Dim sequence As Long\nDim result As Long = Pair(NextValue(), NextValue())\n","Function NextValue() As Long\nsequence++\nReturn sequence\nEnd Function\nFunction Pair(ByVal a As Long, ByVal b As Long) As Long\nReturn a * 10 + b\nEnd Function\n");order.cycle({});require(integer(order,"result")==12&&integer(order,"sequence")==2,"arguments evaluated left-to-right");
    auto originalMedia=script("Dim a As Double = Media(2)\nDim b As Double = Media(4)\n","Function Media(ByVal x As Double) As Double\nStatic soma As Double\nStatic count As Long\ncount++\nsoma = soma + x\nMedia = soma / (Double)count\nExit Function\nEnd Function\n");originalMedia.cycle({});require(number(originalMedia.variables().at("a"))==2&&number(originalMedia.variables().at("b"))==3,"user running-average pattern works");
    auto output=script("Map(Keyboard.A)\n","Sub Map(ByVal state As Boolean)\nKeyboard.B = state\nEnd Sub\n");require(truth(output.cycle({{"keyboard.a",true}}).outputs.at("keyboard.b")),"Sub publishes through same cycle output buffer");
    auto failed=script("Crash()\n","Sub Crash()\nKeyboard.B = True\nDim x As Long = 1 / 0\nEnd Sub\n");CycleResult failedResult;error([&]{failedResult=failed.cycle({});},1,3);require(failedResult.outputs.empty(),"routine failure never returns partial outputs");
    error([]{script("Dim x As Long = 1\nChange(x)\n","Sub Change(x As Double)\nEnd Sub\n");},0,2,"ByRef");
    error([]{script("","Function F(Optional x As Long) As Long\nEnd Function\n");},1,1,"padrao");
    error([]{script("","Sub S(Optional x As Long = 0, y As Long)\nEnd Sub\n");},1,1,"Optional");
    error([]{script("","Sub S(x As Long = 1)\nEnd Sub\n");},1,1,"Optional");
    error([]{script("","Sub S(ByVal ByRef x As Long)\nEnd Sub\n");},1,1,"ByVal");
    error([]{script("","Sub S(Optional x As Long = \"bad\")\nEnd Sub\n");},1,1);
    error([]{script("Dim global As Long\n","Sub S(Optional x As Long = global)\nEnd Sub\n");},1,1,"constante");
    error([]{script("Dim flag As Boolean\n","Sub S(Optional x As Boolean = False And flag)\nEnd Sub\n");},1,1,"constante");
    error([]{script("","Function F()\nEnd Function\n");},1,1,"as");
    error([]{script("S()\n","Sub S(x As Long)\nEnd Sub\n");},0,1,"ausente");
    error([]{script("S(, 2)\n","Sub S(x As Long, Optional y As Long = 0)\nEnd Sub\n");},0,1,"ausente");
    error([]{script("S(1)\n","Sub S()\nEnd Sub\n");},0,1,"excesso");
    error([]{script("Dim x As Long = S()\n","Sub S()\nEnd Sub\n");},0,1,"Sub");
    error([]{script("Dim x As Long = S\n","Sub S()\nEnd Sub\n");},0,1,"Sub");
    error([]{script("Return 1\n","");},0,1);
    error([]{script("Exit Function\n","");},0,1);
    error([]{script("Static x As Long\n","");},0,1);
    error([]{script("Function F() As Long\nEnd Function\n","");},0,1);
    error([]{script("Dim y As Long = x\n","Dim x As Long\n");},0,1);
    error([]{script("","Sub S()\nReturn 1\nEnd Sub\n");},1,2);
    error([]{script("","Function F() As Long\nExit Sub\nEnd Function\n");},1,2);
    error([]{script("","Sub S(x As Long)\nDim x As Long\nEnd Sub\n");},1,2);
    error([]{script("","Function F() As Long\nDim F As Long\nEnd Function\n");},1,2);
    error([]{script("","Sub S(x As Long, X As Long)\nEnd Sub\n");},1,1);
    error([]{script("","Sub S()\nEnd Sub\nSub s()\nEnd Sub\n");},1,3);
    error([]{script("Dim F As Long\n","Function F() As Long\nEnd Function\n");},1,1);
    error([]{script("Dim x As Byte = F()\n","Function F() As Byte\nReturn 256\nEnd Function\n").cycle({});},1,2);
    error([]{script("F()\n","Function F() As Long\nReturn F()\nEnd Function\n").cycle({});},1,2,"32");
    error([]{script("F()\n","Sub F()\nWhile True\nWend\nEnd Sub\n").cycle({});},1,2,"Limite");
    error([]{script("F()\n","Function F() As Long\nStatic n As Long = F()\nReturn n\nEnd Function\n").cycle({});},1,2,"circular");
    auto sources=compile("Map()\n","Sub Map()\nKeyboard.B = Keyboard.A\nEnd Sub\n",resolver);require(sources.inputs.count("keyboard.a")==1&&sources.inputs.at("keyboard.a").document==1,"device references include routine bodies and their source tab");
    std::cout<<"PASS: "<<checks<<" Sub/Function checks (ByVal/ByRef, Optional, returns, scopes, Static, recursion, diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
