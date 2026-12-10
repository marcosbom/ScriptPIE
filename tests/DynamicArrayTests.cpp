#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <random>
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& f,int code){bool caught=false;try{f();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected dynamic-array error");}
bool resolver(const std::string& n,PropertyInfo&){return n.rfind("input.",0)==0;}
Runtime script(const std::string& s,const std::string& f={}){return Runtime(compile(s,f,resolver));}
int64_t integer(const Runtime& r,const char* n){return std::get<int64_t>(r.variables().at(n));}
}
int main(){try{
 auto user=script("Dim valores() As Double\nReDim valores(0 To 99)\nvalores(0)=10.5\nReDim Preserve valores(0 To 199)\nFor Each valor As Double In valores\nDebug.Print(valor)\nNext\n");auto logs=user.cycle({}).logs;require(logs.size()==200&&logs.front()=="10.5"&&logs.back()=="0","exact user example, preserve 100->200 and typed For Each output");require(user.arraySnapshots().at("valores").elements.size()==200,"200 inclusive-bound elements");
 auto unallocated=script("Dim A() As Long\nDim Count As Long\nFor Each X As Long In A\nCount++\nNext\nDim Length As Long=A.Length\nDim Bytes As Long=SizeOf(A)\nOn Error Resume Next\nLBound(A)\nDim LowerError As Long=Err.Number\nA(0)=1\nDim IndexError As Long=Err.Number\n");unallocated.cycle({});require(integer(unallocated,"count")==0&&integer(unallocated,"length")==0&&integer(unallocated,"bytes")==0&&integer(unallocated,"lowererror")==9&&integer(unallocated,"indexerror")==9,"unallocated descriptor: empty enumeration/length, unavailable bounds and elements");
 require(unallocated.arraySnapshots().at("a").upper<unallocated.arraySnapshots().at("a").lower,"empty Watch descriptor");
 auto random=script("Dim A() As Long\nIf input.preserve Then\nReDim Preserve A(input.low To input.high)\nElse\nReDim A(input.low To input.high)\nEndIf\nDim Sum As Long\nSum=0\nFor Each Item As Long In A\nSum=Sum+Item\nNext Item\n");std::mt19937 rng(20261116);std::vector<int64_t> expected;int64_t low=0;
 for(int step=0;step<600;++step){bool preserve=step&&rng()%4!=0;size_t count=1+rng()%64;if(!preserve)low=int64_t(rng()%21)-10;if(preserve)expected.resize(count,0);else expected.assign(count,0);
    random.cycle({{"input.preserve",preserve},{"input.low",low},{"input.high",low+int64_t(count)-1}});const auto actual=random.arraySnapshots().at("a");int64_t sum=0;
    require(actual.lower==low&&actual.upper==low+int64_t(count)-1&&actual.elements.size()==count,"runtime bounds agree with independent vector oracle");for(size_t i=0;i<count;++i){require(std::get<int64_t>(actual.elements[i])==expected[i],"preserved prefix and zero-initialized growth/reset match vector oracle");sum+=expected[i];}require(integer(random,"sum")==sum,"For Each iteration agrees with independent sum oracle");
    for(auto& n:expected)n=int64_t(rng()%101)-50;
    random.withNativeBuffer("a",[&](void* data,size_t n,size_t stride,const std::string& type){require(n==count&&stride==8&&type=="long","dynamic storage remains contiguous native Long");std::memcpy(data,expected.data(),n*stride);});
 }
 for(auto mode:{StringCode::Ansi,StringCode::Unicode}){
    std::string option=mode==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto aliases=script(option+"Dim A() As Double\nGrow(A)\nDim Original As Double=A(0)\nDim Copied As Long=Copy(A)\nDim Length As Long=A.Length\nForward(A)\nDim FinalLength As Long=A.Length\n", "Sub Grow(ByRef A() As Double)\nReDim A(0 To 1)\nA(0)=10.5\nEnd Sub\nFunction Copy(ByVal A() As Double) As Long\nReDim Preserve A(0 To 4)\nA(0)=99\nReturn A.Length\nEnd Function\nSub Forward(ByRef X() As Double)\nGrowAgain(X)\nEnd Sub\nSub GrowAgain(ByRef X() As Double)\nReDim Preserve X(0 To 3)\nEnd Sub\n");aliases.cycle({});require(number(aliases.variables().at("original"))==10.5&&integer(aliases,"copied")==5&&integer(aliases,"length")==2&&integer(aliases,"finallength")==4&&number(aliases.arraySnapshots().at("a").elements[0])==10.5,"ByRef descriptor resize affects caller; ByVal descriptor/data are independent; forwarding preserves identity");
    auto scopes=script(option+"Dim A As Long=LocalSize()\nDim B As Long=LocalSize()\nDim C As Long=StaticSize()\nDim D As Long=StaticSize()\n", "Function LocalSize() As Long\nDim X() As Long\nIf X.Length=0 Then ReDim X(1 To 2)\nReturn X.Length\nEnd Function\nFunction StaticSize() As Long\nStatic X() As Long\nIf X.Length=0 Then\nReDim X(1 To 1)\nElse\nReDim Preserve X(1 To UBound(X)+1)\nEndIf\nReturn X.Length\nEnd Function\n");scopes.cycle({});require(integer(scopes,"a")==2&&integer(scopes,"b")==2&&integer(scopes,"c")==1&&integer(scopes,"d")==2,"dynamic Dim local vs Static lifetime");
    auto strings=script(option+"Dim A() As String\nReDim A(-2 To 0)\nA(-2)=\"AB\" & Chr(0) & \"CD\"\nReDim Preserve A(-2 To 3)\nDim Saved As String=A(-2)\nDim Count As Long\nFor Each Text As String In A\nCount++\nText=\"modified copy\"\nNext\nReDim Preserve A(-2 To -1)\nDim Length As Long=A.Length\n");strings.cycle({});require(integer(strings,"count")==6&&integer(strings,"length")==2&&std::get<StringValue>(strings.variables().at("saved")).length()==5&&std::get<StringValue>(strings.arraySnapshots().at("a").elements[0]).length()==5,"String/COW/NUL preservation, shrink and by-value iteration");
    for(const auto& type:std::vector<std::pair<std::string,std::string>>{{"Byte","1"},{"Short","2"},{"Integer","3"},{"Long","4"},{"Float","0.5"},{"Double","10.5"},{"Boolean","True"},{"Currency","(Currency)\"0.10\""},{"Date","(Date)1"}}){
        auto typed=script(option+"Dim A() As "+type.first+"\nReDim A(-1 To 0)\nA(-1)="+type.second+"\nReDim Preserve A(-1 To 1)\nDim N As Long\nFor Each V As "+type.first+" In A\nN++\nNext V\n");typed.cycle({});require(integer(typed,"n")==3&&typed.arraySnapshots().at("a").elements.size()==3,"all existing scalar element types support dynamic arrays/Preserve/typed enumeration");
    }
    auto record=script(option+"Type Packet\nValues(0 To 1) As Integer\nEnd Type\nDim A() As Packet\nReDim A(0)\nA(0).Values(0)=7\nA(0).Values(1)=9\nDim Calls As Long\nDim Sum As Long\nDim Locked As Long\nFor Each V As Integer In A(Index()).Values\nSum=Sum+V\nOn Error Resume Next\nReDim A(1)\nLocked=Err.Number\nNext V\nReDim Preserve A(1)\n", "Function Index() As Long\nCalls++\nReturn 0\nEnd Function\n");record.cycle({});require(integer(record,"calls")==1&&integer(record,"sum")==16&&integer(record,"locked")==10&&record.arraySnapshots().at("a").elements.size()==2,"nested Type field collection evaluates owner once and pins dynamic root until iteration ends");
    auto copiedRecord=script(option+"Type Point\nX As Integer\nEnd Type\nDim A() As Point\nReDim A(0)\nA(0).X=7\nFor Each P As Point In A\nP.X=99\nNext\nDim Original As Integer=A(0).X\n");copiedRecord.cycle({});require(integer(copiedRecord,"original")==7,"For Each Type copies the record value");
    auto locks=script(option+"Dim A() As Long\nReDim A(0 To 2)\nDim Code As Long\nFor Each V As Long In A\nOn Error Resume Next\nReDim Preserve A(0 To 4)\nCode=Err.Number\nNext\nReDim Preserve A(0 To 4)\n");locks.cycle({});require(integer(locks,"code")==10&&locks.arraySnapshots().at("a").elements.size()==5,"active For Each blocks resize, Next releases the lease");
    auto element=script(option+"Dim A() As Long\nReDim A(0)\nOn Error Resume Next\nChange(A(0))\nDim Code As Long=Err.Number\nReDim Preserve A(1)\n", "Sub Change(ByRef V As Long)\nReDim A(1)\nEnd Sub\n");element.cycle({});require(integer(element,"code")==10&&element.arraySnapshots().at("a").elements.size()==2,"ByRef element pins storage only for the call lifetime");
    auto exits=script(option+"Dim A() As Long\nReDim A(0 To 2)\nDim Count As Long\nFor Each V As Long In A\nCount++\nExit For\nNext\nReDim Preserve A(3)\nDim Early As Long=First(A)\nReDim Preserve A(4)\nFor Each W As Long In A\nGoTo Done\nNext\nDone:\nReDim Preserve A(5)\n", "Function First(A() As Long) As Long\nFor Each X As Long In A\nReturn X\nNext\nEnd Function\n");exits.cycle({});require(integer(exits,"count")==1&&exits.arraySnapshots().at("a").elements.size()==6,"Exit For, GoTo and Return release enumeration leases");
    auto handled=script(option+"Dim A() As Long\nReDim A(0 To 1)\nA(0)=1\nA(1)=2\nDim Count As Long\nDim X As Long\nOn Error GoTo Handler\nFor Each V As Long In A\nX=1/0\nCount++\nNext\nGoTo EndMain\nHandler:\nResume Next\nEndMain:\nReDim Preserve A(2)\n");handled.cycle({});require(integer(handled,"count")==2&&handled.arraySnapshots().at("a").elements.size()==3,"On Error/Resume restores enumeration state and eventually unlocks");
 }
 auto bounds=script("Dim A() As Long\nIf input.mode=0 Then\nReDim A(-2 To 2)\nA(-2)=42\nEndIf\nIf input.mode=1 Then ReDim Preserve A(-1 To 5)\nIf input.mode=2 Then ReDim A(5 To 1)\nIf input.mode=3 Then ReDim A(input.low To 2)\n");bounds.cycle({{"input.mode",int64_t(0)}});error([&]{bounds.cycle({{"input.mode",int64_t(1)}});},9);error([&]{bounds.cycle({{"input.mode",int64_t(2)}});},9);error([&]{bounds.cycle({{"input.mode",int64_t(3)},{"input.low",1.0}});},13);require(bounds.arraySnapshots().at("a").lower==-2&&std::get<int64_t>(bounds.arraySnapshots().at("a").elements[0])==42,"invalid resize never mutates old bounds/elements");
 auto native=compile("Dim A() As Byte\nReDim A(0 To 7)\nF(A(),Size())\n", "Declare Sub F Lib \"probe\" (ByRef A() As Byte,ByVal N As Long)\nFunction Size() As Long\nReDim A(0 To 20)\nReturn 21\nEnd Function\n",resolver);bool invoked=false;native.nativeServices.call=[&](const Routine&,std::vector<NativeArgument>&,StringCode,Location,NativeOutcome&)->Value{invoked=true;return int64_t(0);};Runtime nr(std::move(native));error([&]{nr.cycle({});},10);require(!invoked&&nr.arraySnapshots().at("a").elements.size()==8,"native array argument lease protects pointer during later argument evaluation");
 auto budget=script("Dim A() As Long\nIf input.mode=0 Then ReDim A(0)\nIf input.mode=1 Then\nFor Each V As Long In A\nWhile True\nWend\nNext\nEndIf\nIf input.mode=2 Then ReDim A(0 To 1)\n");budget.cycle({{"input.mode",int64_t(0)}});error([&]{budget.cycle({{"input.mode",int64_t(1)}});},1001);budget.cycle({{"input.mode",int64_t(2)}});require(budget.arraySnapshots().at("a").elements.size()==2,"fatal budget unwind releases iterator state");
 for(const auto& s:{"Dim A(1) As Long\nReDim A(2)","Dim A() As Long\nReDim A()","Dim A() As Long\nFor Each X As Long In A\nNext Y","Dim A() As New Split"})error([&]{compile(s,resolver);},5);
 for(const auto& s:{"Dim A() As Long\nReDim A(1.5)","Dim A() As Long\nFor Each X As Double In A\nNext","Dim X As Long\nFor Each X In 1\nNext"})error([&]{compile(s,resolver);},13);
 auto limit=script("Dim A() As Byte\nReDim A(0 To 16384)\n");error([&]{limit.cycle({});},9);
 auto fixed=script("Dim A(1) As Long\nResize(A)\n", "Sub Resize(A() As Long)\nReDim A(2)\nEnd Sub\n");error([&]{fixed.cycle({});},9);
 auto capacity=script("Dim A() As Byte\nDim B() As Byte\nDim C() As Byte\nDim D() As Byte\nDim E() As Byte\nIf input.mode=0 Then ReDim A(16383)\nIf input.mode=1 Then ReDim B(16383)\nIf input.mode=2 Then ReDim C(16383)\nIf input.mode=3 Then ReDim D(16383)\nIf input.mode=4 Then ReDim Preserve A(16383)\nIf input.mode=5 Then ReDim E(0)\n");
 for(int64_t mode=0;mode<5;++mode)capacity.cycle({{"input.mode",mode}});
 error([&]{capacity.cycle({{"input.mode",int64_t(5)}});},1003);require(capacity.arraySnapshots().at("a").elements.size()==16384&&capacity.arraySnapshots().at("e").elements.empty(),"atomic replacement credits released storage, final live-element cap remains enforced");
 const std::string routines=
    "Const Last = 99\n"
    "Function Grow(ByVal N As Long) As Long()\nReDim Grow(-1 To N)\nGrow(-1)=7\nGrow(N)=(Grow)(-1)+1\nEnd Function\n"
    "Function FixedResult() As Long(1 To Last)\nFixedResult(1)=4\nFixedResult(99)=FixedResult(1)+1\nExit Function\nEnd Function\n"
    "Function Forward(ByVal N As Long) As Long()\nIf N>0 Then Return Call Forward(N-1)\nReturn Grow(N)\nEnd Function\n"
    "Function CopySaved() As Long()\nStatic Items(0) As Long\nItems(0)++\nReturn Items\nEnd Function\n"
    "Function EmptyResult() As Long()\nReturn\nEnd Function\n"
    "Function ByValue(ByVal Items() As Long) As Long\nReturn Items(LBound(Items))\nEnd Function\n";
 auto returns=script("Dim A() As Long\nDim B(1 To 99) As Long\nDim C() As Long\nDim D() As Long\nA=Grow(2)\nB=FixedResult()\nC=CopySaved()\nD=CopySaved()\nC(0)=31\nDim NextStatic As Long=ByValue(CopySaved())\nDim Total As Long\nFor Each Item As Long In Forward(3)\nTotal=Total+Item\nNext\nDim High As Long=UBound(Grow(2))\nDim Count As Long=Grow(2).Length\nDim EmptyCount As Long\nA=EmptyResult()\nEmptyCount=A.Length\n",routines);
 returns.cycle({});auto returned=returns.arraySnapshots();
 require(integer(returns,"high")==2&&integer(returns,"count")==4&&integer(returns,"total")==15,"dynamic bounds, result indexing, recursive Call, For Each and metadata");
 require(returned.at("b").lower==1&&returned.at("b").upper==99&&std::get<int64_t>(returned.at("b").elements.back())==5,"fixed result is allocated and has unambiguous index when arity differs");
 require(std::get<int64_t>(returned.at("c").elements.front())==31&&std::get<int64_t>(returned.at("d").elements.front())==2&&integer(returns,"nextstatic")==3,"returned values do not alias static sources or each other and may be passed ByVal");
 require(integer(returns,"emptycount")==0&&returned.at("a").elements.empty(),"returning undimensioned dynamic result clears a dynamic destination");
 auto typedRecursion=script("Dim A() As Long\nA=Walk(Grow(2))\n",routines+"Function Walk(ByVal Values() As Long) As Long()\nIf UBound(Values)>0 Then Return Walk(Grow(0))\nReturn Values\nEnd Function\n");
 typedRecursion.cycle({});require(typedRecursion.arraySnapshots().at("a").upper==0,"array argument is a call, never an integer index");
 auto namedResult=script("Dim A() As Long\nA=Build()\n", "Function Build() As Long()\nDim Local(-2 To 1) As Long\nLocal(-2)=6\nBuild=Local\nEnd Function\n");namedResult.cycle({});require(namedResult.arraySnapshots().at("a").lower==-2,"assignment to function name returns the whole array");
 auto checkedBounds=script("Dim A(1 To 2) As Long\nA(1)=44\nOn Error Resume Next\nA=Grow(2)\nDim Code As Long=Err.Number\n",routines);checkedBounds.cycle({});
 require(integer(checkedBounds,"code")==9&&std::get<int64_t>(checkedBounds.arraySnapshots().at("a").elements.front())==44,"runtime bounds mismatch is atomic for fixed destination");
 auto checkedReturn=script("Dim A() As Long\nOn Error Resume Next\nA=Build()\nDim Code As Long=Err.Number\n", "Function Build() As Long(1 To 2)\nDim Local() As Long\nReDim Local(0 To 1)\nReturn Local\nEnd Function\n");checkedReturn.cycle({});require(integer(checkedReturn,"code")==9,"fixed signature checks dynamic Return bounds");
 auto lockedReturn=script("Dim A(1 To 99) As Long\nDim Code As Long\nFor Each V As Long In A\nOn Error Resume Next\nA=FixedResult()\nCode=Err.Number\nExit For\nNext\nA=FixedResult()\n",routines);lockedReturn.cycle({});require(integer(lockedReturn,"code")==10,"whole assignment cannot invalidate a borrowed buffer");
 bool ambiguous=false;
 try{compile("", "Function Func(N As Long) As Long(1 To 99)\nDim X As Long\nX = Func(0)\nEnd Function\n",resolver);}
 catch(const Error& e){ambiguous=true;require(e.where.document==1&&e.where.line==3&&e.where.column==5&&std::string(e.what()).find("ambiguo")!=std::string::npos,"ambiguous RHS is rejected precisely at compilation");}
 require(ambiguous,"ambiguous read was accepted");
 error([&]{compile("Dim A() As Integer\nA=Grow(0)\n",routines,resolver);},13);
 error([&]{compile("Dim X As Long\nX=Grow(0)\n",routines,resolver);},13);
 error([&]{compile("Dim A(0 To 98) As Long\nA=FixedResult()\n",routines,resolver);},9);
 error([&]{compile("", "Function Bad(N As Long) As Long(1 To N)\nEnd Function\n",resolver);},5);
 error([&]{compile("", "Function Bad() As Long(1 To 3)\nReDim Bad(1 To 3)\nEnd Function\n",resolver);},5);
 error([&]{compile("", "Function Bad() As Long()\nReturn 100\nEnd Function\n",resolver);},13);
 error([&]{compile("Change(Grow(2))\n",routines+"Sub Change(ByRef V() As Long)\nEnd Sub\n",resolver);},13);
 std::cout<<"PASS: "<<checks<<" dynamic-array/For Each checks (runtime bounds, Preserve, typed copies, descriptor aliases, locks, flow/errors and typed array returns)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
