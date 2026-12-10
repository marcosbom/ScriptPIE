#include "Core/ProjectSource.h"
#include "Core/StringEncoding.h"
#include "Platform.Windows/WindowsNative.h"
#include <algorithm>
#include <iostream>

using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& action,int code){
    bool caught=false;
    try{action();}
    catch(const Error& e){
        caught=true;
        if(int(e.code)!=code)std::cerr<<"Expected "<<code<<" got "<<int(e.code)<<": "<<e.what()<<"\n";
        require(int(e.code)==code,e.what());
    }
    require(caught,"expected pattern error");
}
bool resolver(const std::string& name,PropertyInfo& info){
    if(name=="input.text"||name=="input.pattern"){info.type=PropertyInfo::String;return true;}
    if(name=="input.ignore"){info.type=PropertyInfo::Boolean;return true;}
    return name=="input.dyn"||name=="mode";
}
Program compileRegex(const std::string& main,const std::string& routines={},const std::string& initExtra={}){
    const auto plan=prepareIncludes("#Library \"Regex.spx\"\n"+initExtra);
    const auto decls=loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    auto p=compileSources(main,routines,&plan.initialization,{},resolver,decls);
    p.nativeServices=windowsNativeServices();
    return p;
}
Runtime script(const std::string& main,const std::string& routines={},const std::string& initExtra={}){
    return Runtime(compileRegex(main,routines,initExtra));
}
int64_t integer(const Runtime& r,const char* name){return std::get<int64_t>(r.variables().at(name));}
bool glob(const std::string& text,const std::string& pattern,size_t s=0,size_t p=0){
    if(p==pattern.size())return s==text.size();
    if(pattern[p]=='*')return glob(text,pattern,s,p+1)||(s<text.size()&&glob(text,pattern,s+1,p));
    return s<text.size()&&(pattern[p]=='?'||pattern[p]==text[s])&&glob(text,pattern,s+1,p+1);
}
std::vector<std::string> combinations(const std::string& alphabet,size_t maximum){
    std::vector<std::string> out{""},level{""};
    for(size_t i=0;i<maximum;++i){
        std::vector<std::string> next;
        for(const auto& prefix:level)for(char c:alphabet)next.push_back(prefix+c);
        out.insert(out.end(),next.begin(),next.end());
        level=std::move(next);
    }
    return out;
}
struct Case {const char* text;const char* pattern;bool ignore,expected,invalid;};
const Case corpus[]={
#include "fixtures/VoodooMatchCases.inc"
};
}
int main(){try{
    // Without #Library "Regex.spx", Regex must not exist in Core.
    for(const auto* missing:{"Dim R As New Regex\n","Regex.Text = \"abc\"\n","Dim B As Boolean = Regex.Matches(\"*\")\n"}){
        bool rejected=false;try{compile(missing,resolver);}catch(const Error&){rejected=true;}
        require(rejected,missing);
    }

    for(auto code:{StringCode::Ansi,StringCode::Unicode}){
        const std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";

        // 1) Full Voodoo corpus + invalid pattern tests through Regex.spx + regex.dll
        {
            auto rt=script(R"(Regex.Text = Input.Text
Regex.IgnoreCase = Input.Ignore
On Error Resume Next
Dim Ok As Boolean = Regex.Matches(Input.Pattern)
Dim Code As Long = Err.Number
On Error GoTo 0
)","",option);
            for(const auto& test:corpus){
                rt.cycle({{"input.text",std::string(test.text)},{"input.pattern",std::string(test.pattern)},{"input.ignore",test.ignore}});
                if(test.invalid){
                    require(integer(rt,"code")==5,"invalid Voodoo corpus pattern");
                }else{
                    require(integer(rt,"code")==0,"valid Voodoo corpus pattern");
                    if(truth(rt.variables().at("ok"))!=test.expected)
                        std::cerr<<"Corpus mismatch ["<<test.text<<"] ["<<test.pattern<<"]\n";
                    require(truth(rt.variables().at("ok"))==test.expected,"external Voodoo match corpus");
                }
            }
            for(const auto* bad:{"[]","[z-a]","#{0}","A{0,0}","A{2,1}","A{1,0}","A{4294967296}"}){
                rt.cycle({{"input.text",std::string("A")},{"input.pattern",std::string(bad)},{"input.ignore",false}});
                require(integer(rt,"code")==5,"invalid bounded repetition or class");
            }
            // Exhaustive wildcard/literal oracle
            auto texts=combinations("ab",4),patterns=combinations("ab?*",4);
            for(const auto& pattern:patterns){
                for(const auto& text:texts){
                    rt.cycle({{"input.text",text},{"input.pattern",pattern},{"input.ignore",false}});
                    require(integer(rt,"code")==0&&truth(rt.variables().at("ok"))==glob(text,pattern),
                            "exhaustive wildcard/literal language against independent oracle");
                }
            }
        }

        // 2) Signs, possessive repetitions, desktop uncapped +, search spans, trailing *, anchors, zero-width & state machine
        {
            auto rt=script(R"(Dim R As New Regex
R.Text = "-12"
Dim SignOk As Boolean = R.Matches("#{2,3}")
R.Text = "-1"
Dim SignBad As Boolean = R.Matches("#{2,3}")
R.Text = "12"
Dim PossBad As Boolean = R.Matches("#{1,2}2")
R.Text = String(300, "A")
Dim Uncapped As Boolean = R.Matches("A+")
R.Text = "A-12 B34"
Dim S1 As Boolean = R.Search("#+")
Dim S1Idx As Long = R.Index
Dim S1Len As Long = R.Length
Dim S2 As Boolean = R.Search("#+")
Dim S2Idx As Long = R.Index
Dim S2Len As Long = R.Length
R.Text = "Temp: 25 C - Fim"
Dim TailOk As Boolean = R.Search("##*")
Dim TailIdx As Long = R.Index
Dim TailLen As Long = R.Length
R.Text = "xA Bx"
Dim AnchFail As Boolean = R.Search("^A|B$")
R.Text = "xA B"
Dim AnchOk As Boolean = R.Search("^A|B$")
Dim AnchIdx As Long = R.Index

// Stateful Search / Matches / Reset / transaction / IgnoreCase / zero-width
R.Text = "12 34"
Dim F1 As Boolean = R.Search("#+") And R.Index = 1
Dim FullMid As Boolean = R.Matches("*")
Dim F2 As Boolean = R.Search("#+") And R.Value = "34"
Dim Exhaust As Boolean = Not R.Search("#+") And Not R.Search("#+") And R.Index = 0 And Not R.Success
R.Reset()
Dim AfterReset As Boolean = R.Search("#+") And R.Value = "12"
Dim ChangePat As Boolean = R.Search("3") And R.Index = 4
Dim PrevVal As String = R.Value
Dim PrevIdx As Long = R.Index
Dim PrevOk As Boolean = R.Success
On Error Resume Next
R.Search("[")
Dim BadPatCode As Long = Err.Number
On Error GoTo 0
Dim TxKept As Boolean = R.Value = PrevVal And R.Index = PrevIdx And R.Success = PrevOk

R.Text = "ABC abc"
Dim CaseSens As Boolean = R.Search("abc") And R.Index = 5
R.IgnoreCase = True
Dim CaseFold As Boolean = R.Search("abc") And R.Index = 1
R.IgnoreCase = True
Dim SameFlagNext As Boolean = R.Search("abc") And R.Index = 5

R.Text = "AB"
R.IgnoreCase = False
Dim EndZero As Boolean = R.Search("$") And R.Index = 3 And R.Length = 0 And Not R.Search("$")
R.Reset()
Dim Zeros As Long
While R.Search("|A")
    Zeros++
Wend
R.Text = ""
Dim EmptyDist As Boolean = R.Matches("") And Not R.Search("") And R.Search("*") And Not R.Search("*")
)","",option);
            rt.cycle({});
            for(const auto* k:{"signok","uncapped","s1","s2","tailok","anchok","f1","fullmid","f2","exhaust","afterreset","changepat","txkept","casesens","casefold","sameflagnext","endzero","emptydist"})
                require(truth(rt.variables().at(k)),k);
            require(!truth(rt.variables().at("signbad"))&&!truth(rt.variables().at("possbad"))&&!truth(rt.variables().at("anchfail")),"negative pattern checks");
            require(integer(rt,"s1idx")==2&&integer(rt,"s1len")==3&&integer(rt,"s2idx")==7&&integer(rt,"s2len")==2,"search reports 1-based span including negative sign");
            require(integer(rt,"tailidx")==7&&integer(rt,"taillen")==10,"trailing star includes entire remaining text");
            require(integer(rt,"anchidx")==4,"anchors refer to absolute Text boundaries");
            require(integer(rt,"badpatcode")==5,"invalid pattern raises error 5");
            require(integer(rt,"zeros")==3,"zero-width occurrences at each boundary");
        }

        // 3) BASIC stateful loop, Watch snapshots, multi-cycle persistence, COW snapshot
        auto r=script("Dim Count As Long\nDim Sum As Long\nDim Last As String\nRegex.Text=\"A12 B34 C-5\"\nWhile Regex.Search(\"#+\")\nCount++\nSum=Sum+Regex.Length\nLast=Regex.Value\nWend\nDim Done As Boolean=Not Regex.Success\n","",option);
        r.cycle({});
        require(integer(r,"count")==3&&integer(r,"sum")==6&&display(r.variables().at("last"))=="-5"&&truth(r.variables().at("done")),"BASIC stateful loop and typed result properties");
        require(r.inspectedVariables().count("regex.text")&&r.inspectedVariables().count("regex.success"),"Regex properties published as Watch snapshots");

        auto cycles=script("Dim Found As Boolean\nDim Index As Long\nIf mode=0 Then Regex.Text=\"A1 B2\"\nIf mode=1 Then\nFound=Regex.Search(\"#\")\nIndex=Regex.Index\nEndIf\nIf mode=2 Then Regex.Reset()\n","",option);
        cycles.cycle({{"mode",int64_t(0)}});
        cycles.cycle({{"mode",int64_t(1)}});require(integer(cycles,"index")==2,"first cycle search");
        cycles.cycle({{"mode",int64_t(1)}});require(integer(cycles,"index")==5,"cursor persists across cycles");
        cycles.cycle({{"mode",int64_t(1)}});require(!truth(cycles.variables().at("found")),"exhaustion persists across cycles");
        cycles.cycle({{"mode",int64_t(2)}});
        cycles.cycle({{"mode",int64_t(1)}});require(integer(cycles,"index")==2,"Reset in BASIC");

        auto snapshots=script("Dim S As String=\"AB\"\nRegex.Text=S\nS(1)=\"Q\"\nDim Stored As String=Regex.Text\nDim First As String=Regex.Text(1)\nDim N As Long=Len(Regex.Text)\n","",option);
        snapshots.cycle({});
        require(display(snapshots.variables().at("stored"))=="AB"&&display(snapshots.variables().at("first"))=="A"&&integer(snapshots,"n")==2,"Text assignment snapshots value; String index and Len work on Regex properties");

        auto instances=script("Static A As New Regex\nStatic B As New Regex\nA.Text=\"A12 B34\"\nB.Text=\"x7 y8\"\nRegex.Text=\"default 9\"\nA.Search(\"#+\")\nB.Search(\"#+\")\nRegex.Search(\"#+\")\nDim First As String=A.Value\nDim Other As String=B.Value\nDim DefaultValue As String=Regex.Value\nA.Matches(\"*\")\nA.Search(\"#+\")\nDim Second As String=A.Value\nDim Untouched As String=B.Value\nDim Initial As String=A.Text(1)\n","",option);
        instances.cycle({});
        require(display(instances.variables().at("first"))=="12"&&display(instances.variables().at("other"))=="7"&&display(instances.variables().at("defaultvalue"))=="9"&&display(instances.variables().at("second"))=="34"&&display(instances.variables().at("untouched"))=="7"&&display(instances.variables().at("initial"))=="A","default and As New Regex instances keep independent text, result, Search/Matches cursors");
        require(instances.inspectedVariables().count("a.success")&&instances.inspectedVariables().count("b.ignorecase"),"named Regex Watch snapshots");

        auto namedCycles=script("Dim Found As Boolean\nDim Last As String\nIf mode=0 Then R.Text=\"a1 b2\"\nIf mode=1 Then\nFound=R.Search(\"#\")\nLast=R.Value\nEndIf\nIf mode=2 Then R.Reset()\n","",option+"Public R As New Regex\n");
        namedCycles.cycle({{"mode",int64_t(0)}});
        namedCycles.cycle({{"mode",int64_t(1)}});require(display(namedCycles.variables().at("last"))=="1","named first cycle");
        namedCycles.cycle({{"mode",int64_t(1)}});require(display(namedCycles.variables().at("last"))=="2","named object identity and cursor persist across cycles");
        namedCycles.cycle({{"mode",int64_t(1)}});require(!truth(namedCycles.variables().at("found")),"named exhaustion persists");
        namedCycles.cycle({{"mode",int64_t(2)}});
        namedCycles.cycle({{"mode",int64_t(1)}});require(display(namedCycles.variables().at("last"))=="1","named Reset preserves text");

        auto lifetime=script("Dim A As String=LocalResult()\nDim B As String=LocalResult()\nDim C As String=StaticResult()\nDim D As String=StaticResult()\n",
                             "Function LocalResult() As String\nDim R As New Regex\nR.Text=\"a1 b2\"\nR.Search(\"#\")\nReturn R.Value\nEnd Function\n"
                             "Function StaticResult() As String\nStatic R As New Regex\nIf R.Text=\"\" Then R.Text=\"a1 b2\"\nR.Search(\"#\")\nReturn R.Value\nEnd Function\n",option);
        lifetime.cycle({});
        require(display(lifetime.variables().at("a"))=="1"&&display(lifetime.variables().at("b"))=="1"&&display(lifetime.variables().at("c"))=="1"&&display(lifetime.variables().at("d"))=="2","Regex Dim local and Static lifetime");

        auto references=script("Dim A As New Regex\nA.Text=\"a1 b2\"\nAdvance(A)\nDim First As String=A.Value\nDim Shared As Regex\nSet Shared = A\nShared.Search(\"#\")\nDim Second As String=A.Value\nReplace(A)\nDim NewText As String=A.Text\nDim Equal As Boolean=A Is Regex\n",
                               "Sub Advance(ByVal R As Regex)\nR.Search(\"#\")\nSet R = Regex\nEnd Sub\n"
                               "Sub Replace(ByRef R As Regex)\nSet R = Make()\nEnd Sub\n"
                               "Function Make() As Regex\nDim R As New Regex\nR.Text=\"factory 3\"\nReturn R\nEnd Function\n",option);
        references.cycle({});
        require(display(references.variables().at("first"))=="1"&&display(references.variables().at("second"))=="2"&&display(references.variables().at("newtext"))=="factory 3"&&!truth(references.variables().at("equal")),
                "Regex Set/Is/ByVal share reference, ByVal rebind is local, ByRef rebind and returned object survive");

        auto held=script("A.Text=\"old 12\"\nDim Original As Regex\nSet Original = A\nDim Found As Boolean=A.Search(ChangeOwner())\nDim Last As String=Original.Value\nDim Current As String=A.Text\n",
                         "Function ChangeOwner() As String\nDim B As New Regex\nB.Text=\"new 34\"\nSet A = B\nReturn \"#+\"\nEnd Function\n",
                         option+"Public A As New Regex\n");
        held.cycle({});
        require(truth(held.variables().at("found"))&&display(held.variables().at("last"))=="12"&&display(held.variables().at("current"))=="new 34","Regex receiver retained before argument rebind");

        auto shadow=script("A.Text=\"global 1\"\nDim Result As String=ReadLocal()\nDim GlobalText As String=A.Text\n",
                           "Function ReadLocal() As String\nDim A As New Regex\nA.Text=\"local 2\"\nA.IgnoreCase=True\nA.Matches(\"LOCAL #\")\nReturn A.Value\nEnd Function\n",
                           option+"Public A As New Regex\n");
        shadow.cycle({});
        require(display(shadow.variables().at("result"))=="local 2"&&display(shadow.variables().at("globaltext"))=="global 1","Regex lexical shadowing and independent configuration");

        error([&]{script("Dim A As Regex\nA.Search(\"x\")\n","",option).cycle({});},91);

        auto namedError=script("Dim A As New Regex\nA.Text=\"a1 b2\"\nA.Search(\"#\")\nOn Error Resume Next\nA.Search(\"[\")\nDim Code As Long=Err.Number\nDim Previous As String=A.Value\nA.Search(\"#\")\nDim Following As String=A.Value\n","",option);
        namedError.cycle({});
        require(integer(namedError,"code")==5&&display(namedError.variables().at("previous"))=="1"&&display(namedError.variables().at("following"))=="2","named pattern errors preserve cursor and results");

        auto errors=script("Regex.Text=\"ABC\"\nRegex.Matches(\"*\")\nOn Error Resume Next\nRegex.Search(\"[\")\nDim Code As Long=Err.Number\nDim Preserved As Boolean=Regex.Success\n","",option);
        errors.cycle({});
        require(integer(errors,"code")==5&&truth(errors.variables().at("preserved")),"pattern error participates in On Error without partial state update");
    }

    // Unicode surrogate pair (UTF-16 units)
    auto unicode=script("Regex.Text=\"A😀B\"\nDim Count As Long\nDim Last As Long\nWhile Regex.Search(\"?\")\nCount++\nLast=Regex.Index\nWend\n","","Option String Code Unicode\n");
    unicode.cycle({});
    require(integer(unicode,"count")==4&&integer(unicode,"last")==4,"Unicode uses UTF-16 units consistently with String");

    // Cooperative budget enforcement inside regex.dll backtracking (Error 1001, non-catchable by On Error Resume Next)
    auto fatal=script("On Error Resume Next\nRegex.Text=String(20000,\"a\")\nRegex.Search(\"*aaaaaaaaaaaaaaaaaaaaab\")\n");
    error([&]{fatal.cycle({});},1001);

    // Compile-time type & usage checks
    for(const auto* source:{"Regex.Text=1","Regex.IgnoreCase=1","Dim B As Boolean=Regex.Search(1)","Dim B As Boolean=Regex.Matches(True)"})
        error([&]{compileRegex(source);},13);
    for(const auto* source:{"Regex.Mode=1","Dim X As Long=Regex.Mode","Regex.Index=1","Regex.Length=1","Regex.Value=\"x\"","Regex.Success=True","Regex.Search()","Regex.Matches(,)","Regex.Reset(1)","Dim X As Long=Regex.Reset()","Regex.FastSearch(\"x\")","Regex.Text(1)=\"Q\""})
        error([&]{compileRegex(source);},5);
    for(const auto* source:{"Dim R As New Regex\nR.Text=1","Dim R As New Regex\nR.IgnoreCase=0","Dim R As New Regex\nR.Search(1)","Dim R As New Regex\nDim S As New Split\nSet R = S","Dim R As New Regex\nDim S As New Regex\nDim X As Boolean=R<S"})
        error([&]{compileRegex(source);},13);
    for(const auto* source:{"Dim R As New Regex\nR.Mode=1","Dim R As New Regex\nR.Value=\"x\"","Dim R As New Regex\nR.Index=1","Dim R As New Regex\nR.Unknown()","Set Regex = Regex","Dim R As New Regex = Regex"})
        error([&]{compileRegex(source);},5);
    error([]{compileRegex("Dim A(1) As Regex");},5);
    error([]{compileRegex("","Declare Sub F Lib \"x\" (R As Regex)");},13);
    error([]{compileRegex("Dim R As New Regex\nF(R)","Declare Sub F Lib \"x\" (R As Any)");},13);
    auto dynamic=script("Regex.Text=input.dyn\n");
    error([&]{dynamic.cycle({{"input.dyn",int64_t(1)}});},13);
    auto isolated=script("Dim B As Boolean=Regex.Success\n");
    isolated.cycle({});
    require(!truth(isolated.variables().at("b")),"Regex state is independent in each Runtime");

    std::cout<<"PASS: "<<checks<<" Regex SPX checks (Voodoo corpus, wildcard oracle, state/caches, cursor, ANSI/UTF-16, errors, cooperative Stop and Core isolation)\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
