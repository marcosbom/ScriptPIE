#include "Core/Script.h"
#include <functional>
#include <iostream>
#include <stdexcept>
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolver(const std::string& name,PropertyInfo& info){if(name=="keyboard.a"||name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}if(name=="input.text")return true;return false;}
Runtime script(const std::string& main,const std::string& routines={}){return Runtime(compile(main,routines,resolver));}
int64_t integer(const Runtime& runtime,const char* name){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int document,int line,const std::string& fragment={},int number=0){
    try{action();throw std::runtime_error("expected error");}
    catch(const Error& e){if(line&& (e.where.document!=document||e.where.line!=line))std::cerr<<"Expected "<<document<<":"<<line<<" got "<<e.where.document<<":"<<e.where.line<<" "<<e.what()<<"\n";if(line)require(e.where.document==document&&e.where.line==line,"error source");if(!fragment.empty())require(std::string(e.what()).find(fragment)!=std::string::npos,"error description");if(number)require(int(e.code)==number,"stable error number");}
}
}
int main(){try{
    auto jump=script("Dim n As Long\nGoTo Work\nn = 99\nWork: n++\nIf n < 3 Then GoTo Work\n");jump.cycle({});require(integer(jump,"n")==3,"forward/backward GoTo and label followed by statement");
    auto scoped=script("Dim n As Long = F()\nGoTo Done\nWork: n = 99\nDone:\n","Function F() As Long\nGoTo Work\nWork: Return 7\nEnd Function\n");scoped.cycle({});require(integer(scoped,"n")==7,"labels are isolated per routine");
    auto exitBlocks=script("Dim i As Long\nDim n As Long\nFor i = 1 To 3\nDo\nSelect Case i\nCase 1\nGoTo After\nEnd Select\nLoop\nNext i\nAfter: n = i\n");exitBlocks.cycle({});require(integer(exitBlocks,"n")==1,"GoTo exits nested Select/Do/For and drops loop state");
    auto reenter=script("Dim i As Long\nDim starts As Long\nAgain: starts++\nFor i = 1 To 2\nIf starts = 1 Then GoTo Again\nNext i\n");reenter.cycle({});require(integer(reenter,"starts")==2&&integer(reenter,"i")==3,"backward jump to loop header reinitializes For");
    auto inlineNext=script("Dim value As Long = 7\nDim after As Long\nOn Error Resume Next\nvalue = 1 / 0 : after = 1\nDim code As Long = Err.Number\nDim line As Long = Err.Line\nDim column As Long = Err.Column\nDim doc As Long = Err.Document\nDim source As String = Err.Source\nDim description As String = Err.Description\n");inlineNext.cycle({});require(number(inlineNext.variables().at("value"))==7&&integer(inlineNext,"after")==1,"Resume Next skips only failed colon-separated instruction");require(integer(inlineNext,"code")==11&&integer(inlineNext,"line")==4&&integer(inlineNext,"column")==11&&integer(inlineNext,"doc")==0,"Err number/line/column/document");require(pie::display(inlineNext.variables().at("source"))=="Loop Principal"&&pie::display(inlineNext.variables().at("description")).find("zero")!=std::string::npos,"Err description/source");
    auto repair=script("Dim divisor As Long\nDim result As Long\nDim repairs As Long\nDim saved As Long\nOn Error GoTo Repair\nresult = 10 / divisor\nGoTo Done\nRepair:\nsaved = Err.Number\nrepairs++\ndivisor = 2\nResume\nDone:\nDim cleared As Long = Err.Number\n");repair.cycle({});require(number(repair.variables().at("result"))==5&&integer(repair,"repairs")==1&&integer(repair,"saved")==11&&integer(repair,"cleared")==0,"handler fixes input and bare Resume retries failed statement");
    auto next=script("Dim n As Long\nDim d As Long\nOn Error GoTo Handler\nd = 1 / 0\nn++\nGoTo Done\nHandler:\nResume Next\nDone:\n");next.cycle({});require(integer(next,"n")==1,"Resume Next from label handler resumes continuation");
    auto label=script("Dim n As Long\nDim d As Long\nOn Error GoTo Handler\nd = 1 / 0\nn = 99\nFinish: n++\nGoTo Done\nHandler:\nResume Finish\nDone:\n");label.cycle({});require(integer(label,"n")==1,"Resume label chooses explicit continuation");
    auto loops=script("Dim i As Long\nDim j As Long\nDim hits As Long\nDim count As Long\nDim d As Long\nOn Error GoTo Handler\nFor i = 1 To 3\nFor j = 1 To 2\nd = 1 / 0\ncount++\nNext j\nNext i\nGoTo Done\nHandler:\nhits++\nResume Next\nDone:\n");loops.cycle({});require(integer(loops,"hits")==6&&integer(loops,"count")==6&&integer(loops,"i")==4&&integer(loops,"j")==3,"Resume Next restores nested For limits/steps and body continuation");
    auto retryFor=script("Dim i As Long\nDim stepValue As Long\nDim n As Long\nOn Error GoTo Handler\nFor i = 1 To 3 Step stepValue\nn++\nNext i\nGoTo Done\nHandler:\nstepValue = 1\nResume\nDone:\n");retryFor.cycle({});require(integer(retryFor,"n")==3&&integer(retryFor,"i")==4,"Resume retries failed For initialization");
    auto skipFor=script("Dim i As Long\nDim n As Long\nOn Error Resume Next\nFor i = 1 To 3 Step 0\nn = 99\nNext i\nn++\n");skipFor.cycle({});require(integer(skipFor,"n")==1,"inline Resume Next on For header skips complete loop");
    auto increment=script("Dim i As Long\nDim n As Long\nOn Error GoTo Handler\nFor i = 9223372036854775807 To 9223372036854775807\nn++\nNext i\nGoTo Done\nHandler:\nn = n + Err.Number\nResume Next\nDone:\n");increment.cycle({});require(integer(increment,"n")==7,"For increment overflow resumes after loop");
    for(const std::string block:{"If 1 / 0 = 0 Then\nn = 99\nEndIf\n","While 1 / 0 = 0\nn = 99\nWend\n","Do While 1 / 0 = 0\nn = 99\nLoop\n","Select Case 1 / 0\nCase 1\nn = 99\nEnd Select\n"}){
        auto header=script("Dim n As Long\nOn Error Resume Next\n"+block+"n++\n");header.cycle({});require(integer(header,"n")==1,"Resume Next skips failed structured header");
    }
    auto post=script("Dim n As Long\nOn Error Resume Next\nDo\nn++\nLoop While 1 / 0 = 0\nn++\n");post.cycle({});require(integer(post,"n")==2,"Resume Next on post-test continues after Do");
    auto branch=script("Dim i As Long\nDim n As Long\nDim d As Long\nOn Error GoTo Handler\nFor i = 1 To 2\nSelect Case i\nCase 1, 2\nd = 1 / 0\nAfter: n++\nEnd Select\nNext i\nGoTo Done\nHandler:\nResume After\nDone:\n");branch.cycle({});require(integer(branch,"n")==2&&integer(branch,"i")==3,"Resume label may restore original branch/For context");
    auto propagation=script("Dim n As Long\nDim code As Long\nDim line As Long\nDim doc As Long\nDim source As String\nOn Error GoTo Handler\nOuter(n)\nn = n + 10\nGoTo Done\nHandler:\ncode = Err.Number\nline = Err.Line\ndoc = Err.Document\nsource = Err.Source\nResume Next\nDone:\n","Sub Outer(value As Long)\nvalue++\nInner()\nvalue = 99\nEnd Sub\nSub Inner()\nDim d As Long = 1 / 0\nEnd Sub\n");propagation.cycle({});require(integer(propagation,"n")==11&&integer(propagation,"code")==11&&integer(propagation,"line")==7&&integer(propagation,"doc")==1&&pie::display(propagation.variables().at("source"))=="inner","callee failure propagates with original source; caller resumes after call; ByRef changes retained");
    auto active=script("Dim code As Long\nDim line As Long\nOn Error GoTo Parent\nChild()\nGoTo Done\nParent:\ncode = Err.Number\nline = Err.Line\nResume Next\nDone:\n","Sub Child()\nOn Error GoTo Handler\nDim d As Long = 1 / 0\nExit Sub\nHandler:\nOn Error Resume Next\nDim a(0) As Long\na(2) = 9\nEnd Sub\n");active.cycle({});require(integer(active,"code")==9&&integer(active,"line")==8,"new error in active handler bypasses same handler even after On Error Resume Next");
    auto childInline=script("Dim n As Long\nChild()\nn = Err.Number\n","Sub Child()\nOn Error Resume Next\nDim d As Long = 1 / 0\nEnd Sub\n");childInline.cycle({});require(integer(childInline,"n")==11,"Err remains inspectable across normal routine return");
    auto retryCall=script("Dim calls As Long\nDim divisor As Long\nOn Error GoTo Handler\nDim result As Long = F()\nGoTo Done\nHandler:\ndivisor = 2\nResume\nDone:\n","Function F() As Long\ncalls++\nReturn 10 / divisor\nEnd Function\n");retryCall.cycle({});require(integer(retryCall,"calls")==2&&number(retryCall.variables().at("result"))==5,"caller Resume retries complete failed call with a fresh frame");
    auto readOnly=script("On Error Resume Next\nDebug.Print(1 / 0)\nChange(Err.Number)\nDim n As Long = Err.Number\n","Sub Change(value As Long)\nvalue = 0\nEnd Sub\n");readOnly.cycle({});require(integer(readOnly,"n")==11,"passing Err property ByRef uses temporary, preserving read-only state");
    auto uninitialized=script("On Error Resume Next\nDim n As Long = later\nDim later As Long\nDim code As Long = Err.Number\n");uninitialized.cycle({});require(integer(uninitialized,"code")==91,"uninitialized global has stable recoverable number");
    auto stringLimit=script("Dim text As String = \"ab\"\nDim i As Long\nOn Error Resume Next\nFor i = 1 To 20\ntext = text & text\nNext i\nDim code As Long = Err.Number\n");stringLimit.cycle({});require(integer(stringLimit,"code")==14&&std::get<StringValue>(stringLimit.variables().at("text")).size()==1024*1024,"String byte limit preserves previous Unicode value and has stable number");
    auto independent=script("Dim a As Long = Safe(0)\nDim b As Long = Safe(2)\n","Function Safe(ByVal value As Long) As Long\nOn Error GoTo Handler\nSafe = 10 / value\nExit Function\nHandler:\nSafe = -1\nExit Function\nEnd Function\n");independent.cycle({});require(integer(independent,"a")==-1&&integer(independent,"b")==5,"handlers are independent per invocation and Exit Function works in handler");
    auto clear=script("Dim n As Long\nDim before As Long\nDim after As Long\nOn Error Resume Next\nn = 1 / 0\nbefore = Err.Number\nErr.Clear()\nafter = Err.Number\nDim description As String = Err.Description\nDim line As Long = Err.Line\nOn Error GoTo 0\n");clear.cycle({});require(integer(clear,"before")==11&&integer(clear,"after")==0&&integer(clear,"line")==0&&pie::display(clear.variables().at("description")).empty(),"Err.Clear resets properties");
    auto clearResume=script("Dim n As Long\nOn Error GoTo Handler\nDim d As Long = 1 / 0\nn++\nGoTo Done\nHandler:\nErr.Clear\nResume Next\nDone:\n");clearResume.cycle({});require(integer(clearResume,"n")==1,"Err.Clear does not destroy saved continuation");
    auto cycles=script("Dim count As Long\nDim code As Long\nOn Error Resume Next\nIf count = 0 Then Debug.Print(1 / 0)\ncode = Err.Number\ncount++\n");cycles.cycle({});require(integer(cycles,"code")==11,"first cycle catches error");cycles.cycle({});require(integer(cycles,"code")==0,"Err and handler state start fresh each cycle");
    auto outputs=script("Keyboard.B = False\nOn Error Resume Next\nChild()\nKeyboard.A = True\n","Sub Child()\nKeyboard.B = True\nDebug.Print(1 / 0)\nEnd Sub\n");auto published=outputs.cycle({});require(!truth(published.outputs.at("keyboard.b"))&&truth(published.outputs.at("keyboard.a")),"failed call rolls back its outputs while completed instructions remain");
    auto nestedHandled=script("On Error Resume Next\nOuter()\n","Sub Outer()\nKeyboard.B = True\nOn Error Resume Next\nInner()\nKeyboard.A = True\nEnd Sub\nSub Inner()\nKeyboard.B = False\nDebug.Print(1 / 0)\nEnd Sub\n");auto kept=nestedHandled.cycle({});require(truth(kept.outputs.at("keyboard.b"))&&truth(kept.outputs.at("keyboard.a")),"nested handled error rolls back only failed call's output journal");
    auto array=script("Dim values(0) As Long\nDim n As Long\nOn Error Resume Next\nvalues(1) = 9\nn = Err.Number\n");array.cycle({});require(integer(array,"n")==9&&std::get<int64_t>(array.arraySnapshots().at("values").elements[0])==0,"subscript error number and failed element write atomicity");
    struct Case {std::string setup,fail;int number;};
    for(const auto& test:std::vector<Case>{{"Dim n As Byte = 255\n","n++",6},{"Dim n As Long\n","n = 1 / 0",11},{"Dim n As Long\n","n = Input.Text",13},{"Dim a(0) As Long\n","a(1) = 0",9},{"Dim n As Double\n","n = DeadZone(1, -1)",5}}){
        auto numbered=script(test.setup+"On Error Resume Next\n"+test.fail+"\nDim code As Long = Err.Number\n");numbered.cycle({{"input.text",StringValue("bad")}});require(integer(numbered,"code")==test.number,"error catalogue");
    }
    for(const std::string encoding:{"ANSI","Unicode"}){
        auto text=script("Option String Code "+encoding+"\nOn Error Resume Next\nDebug.Print(1 / 0)\nDim description As String = Err.Description\nDebug.Print(description)\n");auto logged=text.cycle({});require(logged.logs.size()==1&&logged.logs[0].find("zero")!=std::string::npos,"Err strings compatible with selected encoding");
    }
    auto encoding=script("Option String Code ANSI\nOn Error Resume Next\nDim text As String = Input.Text\nDim code As Long = Err.Number\n");encoding.cycle({{"input.text",std::string("😀")}});require(integer(encoding,"code")==1005,"runtime encoding error is recoverable with stable code");
    auto inspect=inlineNext.inspectedVariables();require(std::get<int64_t>(inspect.at("err.number"))==11&&std::get<int64_t>(inspect.at("err.document"))==0,"Err exposed to Watch snapshots");
    error([]{script("GoTo Missing\n");},0,1,"Rotulo");
    error([]{script("A:\nA:\n");},0,2,"duplicado");
    error([]{script("GoTo Other\n","Sub F()\nOther:\nEnd Sub\n");},0,1,"nesta rotina");
    error([]{script("GoTo Inside\nIf True Then\nInside:\nEndIf\n");},0,1,"entrar");
    error([]{script("If True Then\nGoTo Other\nElse\nOther:\nEndIf\n");},0,2,"entrar");
    error([]{script("On Error GoTo Inner\nDo\nInner:\nExit Do\nLoop\n");},0,1,"nivel principal");
    error([]{script("On Error GoTo Missing\n");},0,1,"Rotulo");
    error([]{script("Resume Missing\n");},0,1,"Rotulo");
    error([]{script("Resume\n").cycle({});},0,1,"ativo",20);
    error([]{script("On Error Resume Next\nOn Error GoTo 0\nDebug.Print(1 / 0)\n").cycle({});},0,3,"zero",11);
    error([]{script("On Error GoTo Handler\nDebug.Print(1 / 0)\nGoTo Done\nHandler:\nResume Inside\nIf True Then\nInside:\nEndIf\nDone:\n").cycle({});},0,5,"entrar",5);
    error([]{script("Err.Number = 1\n");},0,1,"leitura");
    error([]{script("Dim Err As Long\n");},0,1,"identificador");
    error([]{script("Dim n As Long = Err.Unknown\n");},0,1,"desconhecido");
    error([]{script("On Error Resume Next\nAgain:\nGoTo Again\n").cycle({});},0,0,"Limite",1001);
    error([]{script("On Error GoTo Handler\nAgain:\nGoTo Again\nHandler:\nResume\n").cycle({});},0,0,"Limite",1001);
    error([]{std::atomic_bool cancel{true};script("On Error Resume Next\n").cycle({},&cancel);},0,1,"interrompida",1002);
    error([]{script("Recur()\n","Sub Recur()\nOn Error Resume Next\nRecur()\nEnd Sub\n").cycle({});},1,3,"32",28);
    error([]{script("Dim i As Long\nOn Error Resume Next\nFor i = 1 To 201\nDebug.Print(i)\nNext i\n").cycle({});},0,4,"mensagens",1003);
    auto corrupted=compile("On Error Resume Next\nDim n As Long\n",resolver);corrupted.code.instructions[1].statement.kind=Statement::If;
    error([&]{Runtime(std::move(corrupted)).cycle({});},0,2,"reduzida",1004);
    auto unhandled=script("On Error GoTo Handler\nKeyboard.B = True\nDebug.Print(1 / 0)\nHandler:\nDebug.Print(1 / 0)\n");CycleResult none;error([&]{none=unhandled.cycle({});},0,5,"zero",11);require(none.outputs.empty(),"unhandled active-handler failure never publishes partial cycle");
    std::cout<<"PASS: "<<checks<<" labels/error checks (GoTo, On Error, Resume, scoped continuations, Err catalogue, output rollback, fatal budgets, diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
