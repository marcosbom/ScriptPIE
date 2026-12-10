#include "Core/Script.h"
#include "Core/Debug.h"
#include <functional>
#include <iostream>
#include <stdexcept>
using namespace pie;
namespace {
int checks=0;
void require(bool value,const char* name){++checks;if(!value)throw std::runtime_error(name);}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="keyboard.a"||name=="keyboard.b"){info.writable=true;info.type=PropertyInfo::Boolean;return true;}
    return false;
}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
int64_t integer(const Runtime& runtime,const char* name){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int document,int line,const std::string& fragment={},int column=0){
    try{action();throw std::runtime_error("expected control-flow error");}
    catch(const Error& e){
        require(e.where.document==document&&e.where.line==line,"diagnostic document/line");
        if(column)require(e.where.column==column,"diagnostic column after colon");
        if(!fragment.empty())require(std::string(e.what()).find(fragment)!=std::string::npos,"diagnostic description");
    }
}
}
int main(){try{
    const std::string probe="Function Test(ByVal id As Long, ByVal chosen As Long) As Boolean\norder = order * 10 + id\nReturn id = chosen\nEnd Function\n";
    for(int n=0;n<=3;++n){
        auto branch=script("Dim order As Long\nDim result As Long\nConst Chosen = "+std::to_string(n)+"\nIf Test(1, Chosen) Then\nresult = 10\nElseIf Test(2, Chosen) Then\nresult = 20\nElseIf Test(3, Chosen) Then\nresult = 30\nElse\nresult = 40\nEnd If\n",probe);
        branch.cycle({});require(integer(branch,"result")==10*(n?n:4),"ElseIf runs only the first matching branch or Else");
        require(integer(branch,"order")== (n==1?1:n==2?12:123),"ElseIf evaluates conditions once, in order, stopping on first match");
    }
    auto nestedIf=script("Dim n As Long : Dim i As Long\nFor i = 1 To 4\nIf False Then\nElseIf i = 1 Then\nIf True Then : n++ : End If\nElseIf i = 2 Then\nExit For\nElse\nn = 99\nEndIf\nNext i\nIf False Then : ElseIf False Then : n = 88 : End If : n++\nIf False Then : ElseIf True Then : ElseIf 1 / 0 = 0 Then : End If\n");
    nestedIf.cycle({});require(integer(nestedIf,"n")==2&&integer(nestedIf,"i")==2,"nested End If, legacy EndIf, colon forms, no match, empty match, and Exit For");
    auto local=script("Option String Code ANSI\nDim result As Long = Classify(\"ação\")\n", "Function Classify(ByVal text As String) As Long\nIf Len(text) = 0 Then\nReturn -1\nElseIf StrComp(text, \"ação\", vbBinaryCompare) = 0 Then\nReturn 7\nElse\nReturn 0\nEnd If\nEnd Function\n");
    local.cycle({});require(integer(local,"result")==7,"ElseIf expressions in routines resolve BASIC constants and ANSI literals");
    auto recovered=script("Dim n As Long\nOn Error Resume Next\nIf False Then\nn = 1\nElseIf 1 / 0 = 0 Then\nn = 2\nElse\nn = 99\nEnd If\nn++\nDim code As Long = Err.Number\n");
    recovered.cycle({});require(integer(recovered,"n")==1&&integer(recovered,"code")==11,"an ElseIf condition error resumes after the whole block");
    auto skip=script("Dim n As Long\nIf True Then\nGoTo Done\nElseIf True Then\nn = 99\nEnd If\nDone:\nn++\n");
    skip.cycle({});require(integer(skip,"n")==1,"GoTo may leave the conditional");
    error([]{script("If True Then\nGoTo Other\nElseIf True Then\nOther:\nEnd If\n");},0,2,"outro ramo");
    error([]{script("If False Then\nElseIf Missing() Then\nEnd If\n");},0,2,"desconhecida");
    error([]{script("If False Then\nElseIf \"x\" Then\nEnd If\n").cycle({});},0,2,"Boolean");
    auto truthyCond=script("Dim n As Long = 3\nDim z As Long = 0\nDim hit As Long\nIf n Then hit = hit + 1\nIf z Then hit = hit + 100\nIf False Then\nElseIf -2.5 Then\nhit = hit + 10\nEnd If\nWhile n\nn--\nhit++\nWend\nDo : hit++ : Loop Until 1\nDim b As Boolean = (Boolean)5\nDim c As Boolean = (Boolean)0\nIf b Then hit = hit + 1000\nIf c Then hit = hit + 10000\n");
    truthyCond.cycle({});require(integer(truthyCond,"hit")==1015,"numeric conditions evaluate <> 0 and explicit (Boolean) cast works");
    error([]{script("Dim b As Boolean = 1\n").cycle({});},0,1,"Boolean");
    error([]{script("Dim b As Boolean\nb = 1\n").cycle({});},0,2,"Boolean");
    error([]{script("Dim b As Boolean\nb = 0.0\n").cycle({});},0,2,"Boolean");
    error([]{script("Keyboard.B = 1\n").cycle({});},0,1,"Boolean");
    error([]{script("Const Flag As Boolean = 1\n");},0,1,"Boolean");
    error([]{script("If True Then\nElseIf False\nEnd If\n");},0,2,"then");
    error([]{script("If True Then\nElse\nElseIf False Then\nEnd If\n");},0,3,"ultimo");
    error([]{script("If False Then\nElse\nElse\nEnd If\n");},0,3,"ultimo");
    error([]{script("ElseIf True Then\n");},0,1,"If em bloco");
    error([]{script("Dim n As Long : If False Then n = 1 : ElseIf True Then : n = 2\n");},0,1,"If em bloco");
    error([]{script("Dim n As Long\nIf False Then\nElseIf True Then n = 1\nEnd If\n");},0,3,"fim de linha");
    error([]{script("F()\n","Sub F()\nIf True Then\nEnd Sub\n");},1,3,"End If ou EndIf");
    error([]{script("End If\n");},0,1,"estrutura");
    auto debugIf=compile("Dim n As Long\nIf False Then\n    n = 1\n  ElseIf True Then\n    n = 2\nElseIf True Then\n    n = 3\nEnd If\nn++\n",resolver);
    bool breakpoint=false;for(auto at:debugLocations(debugIf))if(at.line==4&&at.column==3)breakpoint=true;
    require(breakpoint,"ElseIf admits a breakpoint at the header column");
    Runtime stepIf(std::move(debugIf));std::vector<int> visited;
    stepIf.setDebugHook([&](Runtime&,const DebugPoint& point){visited.push_back(point.at.line);});stepIf.cycle({});
    require(visited==std::vector<int>{2,4,5,9}&&integer(stepIf,"n")==3,"step visits evaluated ElseIf header, never skipped branches or End If");
    std::string chain="Dim n As Long\nIf False Then\n";for(int i=0;i<100;++i)chain+="ElseIf False Then\n";
    auto longIf=script(chain+"Else\nn = 1\nEnd If\n");longIf.cycle({});require(integer(longIf,"n")==1,"an ElseIf chain does not consume block nesting depth");
    for(int n=-2;n<=12;++n){
        auto choose=script("Dim n As Long = "+std::to_string(n)+"\nDim result As Long\nSelect Case n\nCase -2, 0, 2\nresult = 1\nCase 3 To 5\nresult = 2\nCase Is >= 10\nresult = 3\nCase Else\nresult = 4\nEnd Select\n");
        choose.cycle({});int expected=(n==-2||n==0||n==2)?1:n>=3&&n<=5?2:n>=10?3:4;
        require(integer(choose,"result")==expected,"Select alternatives, lists, inclusive ranges, comparisons, Else");
    }
    for(const std::string op:{"=","==","<>","<",">","<=",">="}){
        for(int n=0;n<=2;++n){
            auto compare=script("Dim result As Long\nSelect Case "+std::to_string(n)+"\nCase Is "+op+" 1\nresult = 1\nCase Else\nresult = 2\nEnd Select\n");compare.cycle({});
            bool matches=op=="="||op=="=="?n==1:op=="<>"?n!=1:op=="<"?n<1:op==">"?n>1:op=="<="?n<=1:n>=1;
            require(integer(compare,"result")== (matches?1:2),"Case Is comparison operator");
        }
    }
    auto once=script("Dim calls As Long\nDim result As Long\nSelect Case Selector()\nCase 1 To 3\nresult = 7\nCase 2, 1 / 0\nresult = 99\nCase Else\nresult = 100\nEnd Select\n","Function Selector() As Long\ncalls++\nReturn 2\nEnd Function\n");
    once.cycle({});require(integer(once,"calls")==1&&integer(once,"result")==7,"selector evaluated once, first overlapping branch only, later expressions skipped");
    auto list=script("Dim calls As Long\nDim result As Long\nSelect Case 2\nCase Mark(1), Mark(2), Mark(3)\nresult = 5\nCase Mark(4)\nresult = 99\nEnd Select\n","Function Mark(ByVal n As Long) As Long\ncalls = calls * 10 + n\nReturn n\nEnd Function\n");
    list.cycle({});require(integer(list,"calls")==12&&integer(list,"result")==5,"Case expressions evaluated left-to-right until first match");
    auto rangeOrder=script("Dim order As Long\nSelect Case 3\nCase Mark(1) To Mark(5)\norder = order * 10 + 9\nEnd Select\n","Function Mark(ByVal n As Long) As Long\norder = order * 10 + n\nReturn n\nEnd Function\n");
    rangeOrder.cycle({});require(integer(rangeOrder,"order")==159,"range bounds evaluated in source order");
    auto noMatch=script("Dim result As Long = 6\nSelect Case 8\nCase 1\nresult = 99\nEnd Select\nSelect Case 4\nEnd Select\n");noMatch.cycle({});require(integer(noMatch,"result")==6,"no matching Case and empty Select");
    auto emptyCase=script("Dim result As Long\nSelect Case 1\nCase 1\nCase 2\nresult = 99\nEnd Select\n");emptyCase.cycle({});require(integer(emptyCase,"result")==0,"empty Case body does not fall through");
    auto decimals=script("Dim result As Long\nSelect Case 2.5\nCase 2 To 3\nresult = 1\nEnd Select\n");decimals.cycle({});require(integer(decimals,"result")==1,"mixed numeric Case range");
    auto booleans=script("Dim result As Long\nSelect Case True\nCase False\nresult = 99\nCase True\nresult = 1\nEnd Select\n");booleans.cycle({});require(integer(booleans,"result")==1,"Boolean selector");
    for(const std::string code:{"Unicode","ANSI"}){
        auto strings=script("Option String Code "+code+"\nDim text As String = \"ação€\"\nDim result As Long\nSelect Case text\nCase \"não\", \"ação€\"\nresult = Choose(text)\nCase Else\nresult = 99\nEnd Select\n","Function Choose(ByVal value As String) As Long\nSelect Case value\nCase \"ação€\"\nReturn 7\nCase Else\nReturn 99\nEnd Select\nEnd Function\n");strings.cycle({});require(integer(strings,"result")==7,"Case literals encoded and validated in both source tabs");
    }
    auto nested=script("Dim result As Long\nSelect Case 1\nCase 1\nIf True Then\nSelect Case 2\nCase 2\nresult = 3\nEnd Select\nEndIf\nCase Else\nresult = 99\nEnd Select\n");nested.cycle({});require(integer(nested,"result")==3,"Select nested in If and Select");
    for(const std::string literal:{"else","is",":"}){
        auto quoted=script("Dim result As String\nCopy \""+literal+"\"\nSelect Case result\nCase \""+literal+"\"\nresult = \"matched\"\nCase Else\nresult = \"failed\"\nEnd Select\n","Sub Copy(ByVal value As String)\nresult = value\nEnd Sub\n");
        quoted.cycle({});require(pie::display(quoted.variables().at("result"))=="matched","quoted keyword/separator is data in call arguments and Case values");
    }
    for(const std::string source:{
        "Do While n < 3\nn++\nLoop\n",
        "Do Until n >= 3\nn++\nLoop\n",
        "Do\nn++\nLoop While n < 3\n",
        "Do\nn++\nLoop Until n >= 3\n",
        "Do\nn++\nIf n = 3 Then Exit Do\nLoop\n"}){
        auto loop=script("Dim n As Long\n"+source);loop.cycle({});require(integer(loop,"n")==3,"Do loop variant");
    }
    auto zero=script("Dim n As Long\nDo Until True : n++ : Loop\nDo While False : n++ : Loop\n");zero.cycle({});require(integer(zero,"n")==0,"pre-test Do skips body");
    auto one=script("Dim n As Long\nDo : n++ : Loop Until True\nDo : n++ : Loop While False\n");one.cycle({});require(integer(one,"n")==2,"post-test Do executes body once before testing");
    auto bodyBeforeTest=script("Dim n As Long\nDo\nDim ready As Boolean = True\nn++\nLoop Until ready\n");bodyBeforeTest.cycle({});require(integer(bodyBeforeTest,"n")==1,"post-test may read variable initialized in body");
    auto noTailTest=script("Dim n As Long\nDo\nn++\nExit Do\nLoop While 1 / 0 = 0\n");noTailTest.cycle({});require(integer(noTailTest,"n")==1,"Exit Do skips post-test evaluation");
    auto exitFor=script("Dim i As Long\nDim count As Long\nFor i = 1 To 10\ncount++\nIf i = 3 Then Exit For\nNext i\ncount = count + 10\n");exitFor.cycle({});require(integer(exitFor,"i")==3&&integer(exitFor,"count")==13,"Exit For skips increment and continues after loop");
    auto negative=script("Dim i As Long\nFor i = 4 To -4 Step -2\nIf i = 0 Then Exit For\nNext i\n");negative.cycle({});require(integer(negative,"i")==0,"Exit For with negative STEP");
    auto crossedFor=script("Dim i As Long\nDim count As Long\nFor i = 1 To 9\nDo\nWhile True\nSelect Case i\nCase 2\nExit For\nCase Else\nExit Do\nEnd Select\nWend\nLoop\ncount++\nNext i\ncount = count + 10\n");crossedFor.cycle({});require(integer(crossedFor,"i")==2&&integer(crossedFor,"count")==11,"Exit For crosses Select, While and Do to nearest For");
    auto crossedDo=script("Dim i As Long\nDim count As Long\nDo\nFor i = 1 To 9\nWhile True\nSelect Case i\nCase 2\nExit Do\nCase Else\ncount++\nExit For\nEnd Select\nWend\nNext i\nFor i = 2 To 9\nExit Do\nNext i\nLoop\ncount = count + 10\n");crossedDo.cycle({});require(integer(crossedDo,"i")==2&&integer(crossedDo,"count")==11,"Exit Do crosses For and continues after target Do");
    auto nearestDo=script("Dim count As Long\nDo\ncount++\nDo\ncount = count + 10\nExit Do\nLoop\nIf count >= 22 Then Exit Do\nLoop\n");nearestDo.cycle({});require(integer(nearestDo,"count")==22,"Exit Do consumed by nearest nested Do");
    auto nearestFor=script("Dim i As Long\nDim j As Long\nDim count As Long\nFor i = 1 To 3\nFor j = 1 To 10\ncount++\nExit For\nNext j\nNext i\n");nearestFor.cycle({});require(integer(nearestFor,"i")==4&&integer(nearestFor,"j")==1&&integer(nearestFor,"count")==3,"Exit For consumed by nearest nested For");
    auto returns=script("Dim a As Long = Direct()\nDim b As Long = Named()\nDim n As Long\nTouch(n)\n","Function Direct() As Long\nDo\nSelect Case 1\nCase 1\nReturn 7\nEnd Select\nLoop\nEnd Function\nFunction Named() As Long\nDo\nSelect Case True\nCase True\nNamed = 8\nExit Function\nEnd Select\nLoop\nEnd Function\nSub Touch(n As Long)\nDo\nSelect Case 1\nCase 1\nn = 9\nExit Sub\nEnd Select\nLoop\nEnd Sub\n");returns.cycle({});require(integer(returns,"a")==7&&integer(returns,"b")==8&&integer(returns,"n")==9,"Return and Exit Function/Sub propagate through Select and Do");
    auto persistent=script("Dim n As Long\nDo : n++ : Exit Do : Loop\n");persistent.cycle({});persistent.cycle({});require(integer(persistent,"n")==2,"new loop preserves global state across cycles");
    auto staticState=script("Dim n As Long\nn = Counter()\n","Function Counter() As Long\nSelect Case True\nCase True\nStatic count As Long\nDo : count++ : Exit Do : Loop\nReturn count\nEnd Select\nEnd Function\n");staticState.cycle({});staticState.cycle({});require(integer(staticState,"n")==2,"Static declarations inside Case persist");
    auto separators=script(": Dim n As Long : Dim s As String = \":Loop\" : n++ // : ignored\n/* : Case */ n++ : Debug.Print(s) :\nDim c As Long = ':' : Select Case n : Case 2 : n = n + c : Case Else : n = 99 : End Select\n");auto messages=separators.cycle({});require(integer(separators,"n")==60&&messages.logs.at(0)==":Loop","colon statements preserve literal/comment contents");
    auto inlineIf=script("Dim n As Long : Dim m As Long\nIf False Then n++ : m++ Else n = 3 : m = 4\nIf True Then n++ : m++ Else n = 99 : m = 99\n");inlineIf.cycle({});require(integer(inlineIf,"n")==4&&integer(inlineIf,"m")==5,"inline If guards all colon-separated statements in its branch");
    auto shortIf=script("Dim n As Long\nDo : If n = 2 Then Exit Do : Loop Until True\nIf True Then : n = 1 : Else : n = 99 : EndIf\n");shortIf.cycle({});require(integer(shortIf,"n")==1,"inline If before loop terminator and colon-separated block If");
    auto calls=script("Dim n As Long : Change n : Call Change(n) : Change(n)\n","Sub Change(n As Long): n++ : Return : n = 99 : End Sub\n");calls.cycle({});require(integer(calls,"n")==3,"colon terminates all call forms and bare Return");
    auto outputs=script("Select Case Keyboard.A\nCase True\nKeyboard.B = True\nEnd Select\n");require(truth(outputs.cycle({{"keyboard.a",true}}).outputs.at("keyboard.b")),"Select writes cycle outputs");require(outputs.cycle({{"keyboard.a",false}}).outputs.empty(),"unmatched Case releases unassigned output on following cycle");
    auto failed=script("Select Case 1\nCase 1\nKeyboard.B = True\nDo\nDebug.Print(1 / 0)\nLoop\nEnd Select\n");CycleResult partial;error([&]{partial=failed.cycle({});},0,5,"zero");require(partial.outputs.empty(),"new blocks never publish failed cycle's partial outputs");
    error([]{script("Do : Loop\n").cycle({});},0,1,"Limite");
    error([]{script("Dim i As Long\nFor i = 1 To 3\nDo : Loop While True\nNext i\n").cycle({});},0,3,"Limite");
    error([]{std::atomic_bool cancelled{true};script("Do : Loop\n").cycle({},&cancelled);},0,1,"interrompida");
    error([]{script("Do : Loop Until \"x\"\n").cycle({});},0,1,"Boolean");
    error([]{script("Select Case 1\nCase \"one\"\nEnd Select\n").cycle({});},0,2,"numerico");
    error([]{script("Exit Do\n");},0,1,"Do");
    error([]{script("Exit For\n");},0,1,"For");
    error([]{script("While True\nExit Do\nWend\n");},0,2,"Do");
    error([]{script("Do\nExit For\nLoop\n");},0,2,"For");
    error([]{script("Do : Breaker() : Exit Do : Loop\n","Sub Breaker()\nExit Do\nEnd Sub\n");},1,2,"mesma rotina");
    error([]{script("Dim i As Long : For i = 1 To 3 : Breaker() : Next i\n","Sub Breaker()\nExit For\nEnd Sub\n");},1,2,"mesma rotina");
    error([]{script("Select Case 1\nCase Else\nCase 1\nEnd Select\n");},0,3,"ultimo");
    error([]{script("Select Case 1\nCase Else\nCase Else\nEnd Select\n");},0,3,"ultimo");
    error([]{script("Select Case 1\nCase Is + 1\nEnd Select\n");},0,2,"comparacao");
    error([]{script("Select Case 1\nCase 1,\nEnd Select\n");},0,2,"expressao");
    error([]{script("Select Case 1\nCase 1 To\nEnd Select\n");},0,2,"expressao");
    error([]{script("Select Case 1\nDim n As Long\nEnd Select\n");},0,2,"end");
    error([]{script("Select Case 1\nCase 1\nEnd Sub\n");},0,3,"select");
    error([]{script("Do While True\nLoop Until False\n");},0,2,"nunca nos dois");
    error([]{script("Loop\n");},0,1,"estrutura");
    error([]{script("Case 1\n");},0,1,"estrutura");
    error([]{script("Dim do As Long\n");},0,1,"identificador");
    error([]{script("Do\n");},0,2,"loop");
    error([]{script("Select Case 1\nCase 1\n");},0,3,"end");
    error([]{script("Select Case 1\nCase Missing()\nEnd Select\n");},0,2,"desconhecida");
    error([]{script("Select Case 1\nCase 1\nUnknown = 1\nEnd Select\n");},0,3,"desconhecido");
    error([]{script("Option String Code ANSI\nSelect Case \"x\"\nCase \"😀\"\nEnd Select\n");},0,3);
    std::string columnSource="Dim n As Long : n = 1 / 0\n";
    error([&]{script(columnSource).cycle({});},0,1,"zero",int(columnSource.find('/')+1));
    std::string badExit="Dim n As Long : Exit For\n";
    error([&]{script(badExit);},0,1,"For",int(badExit.find("Exit")+1));
    error([]{script("F()\n","Sub F()\nDo : Debug.Print(1 / 0) : Loop\nEnd Sub\n").cycle({});},1,2,"zero",20);
    std::string deep="Dim n As Long\n";for(int i=0;i<55;++i)deep+="Do\n";for(int i=0;i<55;++i)deep+="Loop\n";
    error([&]{script(deep);},0,51,"profundos");
    auto metadata=compile("Select Case True\nCase Keyboard.A\nKeyboard.B = True\nEnd Select\n",resolver);
    require(metadata.inputs.count("keyboard.a")==1&&metadata.outputTypes.count("keyboard.b")==1,"validation tracks inputs and outputs in Case expressions/bodies");
    std::cout<<"PASS: "<<checks<<" control-flow checks (Select, Do variants, typed exits, colon, nested routines, encodings, budgets, diagnostics)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
