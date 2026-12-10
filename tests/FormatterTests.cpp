#include "IDE/BasicFormatter.h"
#include "IDE/CodeEditor.h"
#include <QApplication>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <iostream>
#include <stdexcept>

int checks=0;
void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
void equal(const QString& actual,const QString& expected,const char* name){
    ++checks;if(actual!=expected){std::cerr<<"Expected: ["<<expected.toStdString()<<"]\nActual:   ["<<actual.toStdString()<<"]\n";throw std::runtime_error(name);}
}
QString formatted(const QString& source){return basic::applyEdits(source,basic::formatDocument({source},0));}
QString indented(const QString& source){return basic::applyEdits(source,basic::indentDocument(source));}
void key(QWidget* target,int code,Qt::KeyboardModifiers modifiers=Qt::NoModifier,const QString& text={}){
    QKeyEvent press(QEvent::KeyPress,code,modifiers,text),release(QEvent::KeyRelease,code,modifiers,text);
    QCoreApplication::sendEvent(target,&press);QCoreApplication::sendEvent(target,&release);QCoreApplication::processEvents();
}
class TestEditor:public CodeEditor {
public:
    using CodeEditor::CodeEditor;
    void pasteText(const QString& text){QMimeData data;data.setText(text);insertFromMimeData(&data);}
};
int main(int argc,char** argv){
    QApplication app(argc,argv);app.setStyle("Fusion");
    try{
        equal(formatted("campo=controls.findbyid(janela,101)\ncontrols.settext(campo,\"ok\")"),"campo = Controls.FindById(janela, 101)\nControls.SetText(campo, \"ok\")","Controls canonical names");
        equal(formatted("ok=worker.receive(msg,100)\nworker.reply(msg)"),"ok = Worker.Receive(msg, 100)\nWorker.Reply(msg)","Worker canonical names");
        equal(formatted("dim App as new process\napp.launchaccess=processaccess.memoryread or processaccess.memorywrite\nok=app.memory.writeinteger(addr,1)\nkill=processes.kill(pid,7)"),"Dim App As New Process\nApp.LaunchAccess = ProcessAccess.MemoryRead Or ProcessAccess.MemoryWrite\nok = App.Memory.WriteInteger(addr, 1)\nkill = Processes.Kill(pid, 7)","Process.Memory and Processes.Kill canonical names");
        equal(formatted("dim P2 as new xinput\np2.attach(2)\nif xinput.connected and xinput.subtype=xinputsubtype.gamepad then\nxinput.leftmotor=xinput.lefttrigger\np2.setvibration(0.5,p2.righttrigger)\nend if"),"Dim P2 As New XInput\nP2.Attach(2)\nIf XInput.Connected And XInput.SubType = XInputSubType.Gamepad Then\nXInput.LeftMotor = XInput.LeftTrigger\nP2.SetVibration(0.5, P2.RightTrigger)\nEnd If","XInput canonical names");
        equal(formatted("windows.setborderless(h,true)\nwindows.settopmost(h,false)\nwindows.setstate(h,windowstate.restore)\nwindows.getmonitorrect(x,y,l,a,h)"),"Windows.SetBorderless(h, True)\nWindows.SetTopMost(h, False)\nWindows.SetState(h, WindowState.Restore)\nWindows.GetMonitorRect(x, y, l, a, h)","Windows manipulation and WindowState canonical names");
        equal(formatted("cor=rgb(255,0,128)\nwith split\n.text=\"a,b\"\nx=.length+-1\nend with"),"cor = RGB(255, 0, 128)\nWith Split\n.Text = \"a,b\"\nx = .Length + -1\nEnd With","RGB and With formatting");
        equal(indented("Dim App As New Process\nWith App\nWith .Memory\nV = .ReadInteger(0)\nEnd With\nEnd With"),"Dim App As New Process\nWith App\n    With .Memory\n        V = .ReadInteger(0)\n    End With\nEnd With","With and nested With indentation");
        {
            const QString filterStub="// @spx-library: Filter.spx\nEnum FilterMode\n    Smooth = 1\n    RateLimit = 5\n    Derivative = 7\nEnd Enum\n// @spx-default\nClass Filter\nPublic:\n    Property Get Mode() As Long\n    End Property\n    Property Get Value() As Double\n    End Property\n    Function Update(ByVal V As Double) As Double\n    End Function\nEnd Class\n";
            const QString regexStub="// @spx-library: Regex.spx\n// @spx-default\nClass Regex\nPublic:\n    Property Get Text() As String\n    End Property\n    Property Get IgnoreCase() As Boolean\n    End Property\n    Property Get Value() As String\n    End Property\n    Function Search(ByVal P As String) As Boolean\n    End Function\n    Function Matches(ByVal P As String) As Boolean\n    End Function\n    Sub Reset()\n    End Sub\nEnd Class\n";
            const QString loop="eixo.update(1)";
            const QString initialization="public Eixo as new filter\neixo.mode=filtermode.ratelimit";
            const QStringList documents{loop,{},initialization,filterStub,regexStub};
            equal(basic::applyEdits(initialization,basic::formatDocument(documents,2)),"Public Eixo As New Filter\nEixo.Mode = FilterMode.RateLimit","dynamic SPX Filter configuration formatting");
            equal(basic::applyEdits(loop,basic::formatDocument(documents,0)),"Eixo.Update(1)","dynamic SPX Filter public instance formatting in Loop");
            const QString withFilter="with filter\n.mode=filtermode.smooth\nx=.update(1)+-.value\nend with";
            equal(basic::applyEdits(withFilter,basic::formatDocument({withFilter,{},{},filterStub},0)),"With Filter\n.Mode = FilterMode.Smooth\nx = .Update(1) + -.Value\nEnd With","dynamic SPX With Filter formatting");
            const QString filterDt="dim f as new filter\nf.mode=filtermode.derivative:x=f.update(v,system.deltatimer)";
            equal(basic::applyEdits(filterDt,basic::formatDocument({filterDt,{},{},filterStub},0)),"Dim f As New Filter\nf.Mode = FilterMode.Derivative: x = f.Update(v, System.DeltaTimer)","dynamic SPX Filter instance formatting");
            const QString regex1="dim Busca as new regex:busca.ignorecase=true:x=busca.search(\"#\")";
            equal(basic::applyEdits(regex1,basic::formatDocument({regex1,{},{},regexStub},0)),"Dim Busca As New Regex: Busca.IgnoreCase = True: x = Busca.Search(\"#\")","dynamic SPX Regex instance formatting");
            const QString regex2="regex.text=\"A12\":regex.ignorecase=true\nwhile regex.search(\"#+\"):debug.print(regex.value):wend\nregex.reset():x=regex.matches(\"*\")";
            equal(basic::applyEdits(regex2,basic::formatDocument({regex2,{},{},regexStub},0)),"Regex.Text = \"A12\": Regex.IgnoreCase = True\nWhile Regex.Search(\"#+\"): Debug.Print(Regex.Value): Wend\nRegex.Reset(): x = Regex.Matches(\"*\")","dynamic SPX Regex default formatting");
            // Without .spx stub, extracted library identifiers are treated as ordinary user tokens (not forced)
            equal(formatted("x=filter.update(1)"),"x = filter.update(1)","extracted Filter not hardcoded in formatter");
        }
        const QString conditional="if false then\nx=1\n  elseif (-1<x) then\nif true then\nx=2\nend if\nelse\nx=3\nendif";
        auto spaced=formatted(conditional);
        equal(basic::applyEdits(spaced,basic::indentDocument(spaced)),"If False Then\n    x = 1\nElseIf (-1 < x) Then\n    If True Then\n        x = 2\n    End If\nElse\n    x = 3\nEndIf","ElseIf aligns with If; nested End If and legacy EndIf preserve their spellings");

        struct Case{QString raw,expected;};
        const QVector<Case> cases{
            {"valor+=-1:buffer(obterindice())<<=2","valor += -1: buffer(obterindice()) <<= 2"},
            {"flags or =4:flags and=7:flags xor=1","flags Or= 4: flags And= 7: flags Xor= 1"},
            {"resto mod=3:texto&=\"a\"","resto Mod= 3: texto &= \"a\""},
            {"hid.open ( caminho, , 64 )","HID.Open(caminho,, 64)"},
            {"n=hid.read(rx(),2):m=hid.write(tx())","n = HID.Read(rx(), 2): m = HID.Write(tx())"},
            {"dim Texto as string:dim I as long:x=texto ( I )","Dim Texto As String: Dim I As Long: x = Texto(I)"},
            {"dim valores() as double:redim preserve valores(0 to 199):for each Valor as double in valores:debug.print(valor):next valor","Dim valores() As Double: ReDim Preserve valores(0 To 199): For Each Valor As Double In valores: Debug.Print(Valor): Next Valor"},
            {"dim Data as date:data=datetime(\"12/12/2012\",vbdayfirst)+(date)0","Dim Data As Date: Data = DateTime(\"12/12/2012\", vbDayFirst) + (Date)0"},
            {"dim Valor as double:valor=val(\"R$ 5,66\")+(double)\"-123.45\"","Dim Valor As Double: Valor = Val(\"R$ 5,66\") + (Double)\"-123.45\""},
            {"dim Texto as string=\"abc\":texto(2)=\"X\"","Dim Texto As String = \"abc\": Texto(2) = \"X\""},
            {"dim Campos as new split:campos.delimiter=\";\":x=campos.token(1)","Dim Campos As New Split: Campos.Delimiter = \";\": x = Campos.Token(1)"},
            {"while split.next():debug.print(split.value):wend","While Split.Next(): Debug.Print(Split.Value): Wend"},
            {"n=hid.getfeature(rx(),2):m=hid.setfeature(tx())","n = HID.GetFeature(rx(), 2): m = HID.SetFeature(tx())"},
            {"n=hid.inputreportlength+hid.outputreportlength+hid.featurereportlength","n = HID.InputReportLength + HID.OutputReportLength + HID.FeatureReportLength"},
            {"dim disp as new hid:disp.queuereports=32:n=disp.available+disp.pending:ok=disp.connected:e=disp.error:disp.close()","Dim disp As New HID: disp.QueueReports = 32: n = disp.Available + disp.Pending: ok = disp.Connected: e = disp.Error: disp.Close()"},

            {"x=0x0","x = 0x00"},
            {"x=0x1","x = 0x01"},
            {"x=0Xaf","x = 0xAF"},
            {"x=0x123","x = 0x0123"},
            {"x=0x0001","x = 0x0001"},
            {"x=0x00001","x = 0x00000001"},
            {"x=0x12345","x = 0x00012345"},
            {"x=0x1234567","x = 0x01234567"},
            {"x=0x12345678","x = 0x12345678"},
            {"x=0x123456789","x = 0x0000000123456789"},
            {"x=0x123456789abcdef","x = 0x0123456789ABCDEF"},
            {"x=0x0000000000000001","x = 0x0000000000000001"},
            {"x=0xdeadbeef","x = 0xDEADBEEF"},
            {"x=0b1","x = 0b00000001"},
            {"x=0b00000001","x = 0b00000001"},
            {"x=0b000000001","x = 0b0000000000000001"},
            {"x=0B101","x = 0b00000101"},
            {"x=0x","x = 0x"},
            {"x=0X","x = 0X"},
            {"x=0b","x = 0b"},
            {"x=0b2","x = 0b2"},
            {"x=0xGG","x = 0xGG"},
            {"x=0xFF_FF","x = 0xFF_FF"},
            {"x=0x00000000000000000","x = 0x00000000000000000"},
            {"x=010","x = 010"},
            {"x=-0x1+0x1e-3","x = -0x01 + 0x1E - 3"},
            {"caminhos=hid.devices(0x2341,0x8037):v=hid.vid(c):u=hid.usagepage(c)","caminhos = HID.Devices(0x2341, 0x8037): v = HID.VID(c): u = HID.UsagePage(c)"},
            {"s=\"0x1 0b1\" // 0x1 0b1","s = \"0x1 0b1\" // 0x1 0b1"},
            {"/* 0x1 0b1 */x=0x1","/* 0x1 0b1 */ x = 0x01"},
            {"x=0b1111111","x = 0b01111111"},
            {"x=0b11111111","x = 0b11111111"},
            {"x=0b111111111","x = 0b0000000111111111"},
            {"x=0b111111111111111","x = 0b0111111111111111"},
            {"x=0b1111111111111111","x = 0b1111111111111111"},
            {"x=0b11111111111111111","x = 0b00000000000000011111111111111111"},
            {"x=0b1111111111111111111111111111111","x = 0b01111111111111111111111111111111"},
            {"x=0b11111111111111111111111111111111","x = 0b11111111111111111111111111111111"},
            {"x=0b111111111111111111111111111111111","x = 0b0000000000000000000000000000000111111111111111111111111111111111"},
            {"x=0b111111111111111111111111111111111111111111111111111111111111111","x = 0b0111111111111111111111111111111111111111111111111111111111111111"},
            {"x=0b1111111111111111111111111111111111111111111111111111111111111111","x = 0b1111111111111111111111111111111111111111111111111111111111111111"},

            {"dim    MeuValor    as   double  ","Dim MeuValor As Double"},
            {"\t  dim   MeuValor as long","      Dim MeuValor As Long"},
            {"     x    =    1+2-3","     x = 1 + 2 - 3"},
            {"x=abs ( max ( a ,b ) )","x = Abs(Max(a, b))"},
            {"if(foo<>- 1)then bar=+ 2","If (foo <> -1) Then bar = +2"},
            {"x=((a+b)*(c-d))","x = ((a + b) * (c - d))"},
            {"x=1e-3+.5","x = 1e-3 + .5"},
            {"x=1- -2","x = 1 - -2"},
            {"x = -Abs ( y )","x = -Abs(y)"},
            {"dim   t( 0   to  15 ) as long","Dim t(0 To 15) As Long"},
            {"Keyboard . space=joystick . button12","Keyboard.Space = Joystick.Button12"},
            {"joystick.attachbyid(1,2):virtualjoy.attach(1)","Joystick.AttachById(1, 2): VirtualJoy.Attach(1)"},
            {"mouse.leftbutton=keyboard.a","Mouse.LeftButton = Keyboard.A"},
            {"system.fps=120","System.FPS = 120"},
            {"heapsort ( a ( ) , 0 , 3 )","HeapSort(a(), 0, 3)"},
            {"shellsort(a(),-2,5)","ShellSort(a(), -2, 5)"},
            {"debug . print ( \"a  ,  b++\" )","Debug.Print(\"a  ,  b++\")"},
            {"debug.print(\"If  \"\"UP\"\" , x++\")","Debug.Print(\"If  \"\"UP\"\" , x++\")"},
            {"x='a'+'A'","x = 'a' + 'A'"},
            {"x='é'+'😀'","x = 'é' + '😀'"},
            {"x='\\n'","x = '\\n'"},
            {"count ++","count++"},
            {"count -- // Keep  CASE,   ++","count-- // Keep  CASE,   ++"},
            {"INC\tCount","Inc Count"},
            {"DEC   Count","Dec Count"},
            {"   // if   foo++ , \"X\"","   // if   foo++ , \"X\""},
            {"\t// Keep\t this  comment","    // Keep\t this  comment"},
            {"x=1/* KEEP  Case ++  */+2","x = 1 /* KEEP  Case ++  */ + 2"},
            {"/* if  X=1,\n\tWHILE  z ++\n*/ dim   userName as long\nUSERNAME=1","/* if  X=1,\n\tWHILE  z ++\n*/ Dim userName As Long\nuserName = 1"},
            {"dim X as long\n/* unclosed\n\tx=1+2  ,  Foo++","Dim X As Long\n/* unclosed\n\tx=1+2  ,  Foo++"},
            {"dim n as string=\"keep  ++ , unfinished","Dim n As String = \"keep  ++ , unfinished"},
            {"// Dim fake AS Long\nFAKE=2","// Dim fake AS Long\nFAKE = 2"},
            {"dim myCounter as long\nMYCOUNTER=1\nMyCounter ++","Dim myCounter As Long\nmyCounter = 1\nmyCounter++"},
            {"const MSG=\"UP  ,  down\"\ndebug.print(msg)","Const MSG = \"UP  ,  down\"\nDebug.Print(MSG)"},
            {"if    x   =","If x ="},
            {"  \t ","       "},
            {"Foo ( x ) . bar","Foo(x).bar"},
            {"if(x<=1)then x++","If (x <= 1) Then x++"},
            {"x = - ( 1 + 2 )","x = -(1 + 2)"},
            {"call    minhaSub ( a , b )","Call minhaSub(a, b)"},
            {"exit   function","Exit Function"},
            {"function Soma ( byref Destino as long , optional byval Numero as double=1 )as double","Function Soma(ByRef Destino As Long, Optional ByVal Numero As Double = 1) As Double"},
            {"x=1<<3>>1","x = 1 << 3 >> 1"},
            {"x=y<<- 1","x = y << -1"},
            {"debug.print(\"<<  KEEP  >>\")","Debug.Print(\"<<  KEEP  >>\")"},
            {"option   string  code  ansi","Option String Code ANSI"},
            {"option string code unicode","Option String Code Unicode"},
            {"option string code ansi","Option String Code ANSI"},
            {"dim code as long\nCODE=1","Dim code As Long\ncode = 1"},
            {"dim Texto as string\nx=len(texto)+lenb(TEXTO)","Dim Texto As String\nx = Len(Texto) + LenB(Texto)"},
            {"select case x:case is>=- 2:x++:case 3 to 5,9:x--:case else:x=0:end select","Select Case x: Case Is >= -2: x++: Case 3 To 5, 9: x--: Case Else: x = 0: End Select"},
            {"do until n>=3:n++:loop","Do Until n >= 3: n++: Loop"},
            {"do:n++:loop while n<3","Do: n++: Loop While n < 3"},
            {"do while true:exit do:loop","Do While True: Exit Do: Loop"},
            {"for i=1 to 10:exit for:next i","For i = 1 To 10: Exit For: Next i"},
            {"dim First as long:dim Second as long:SECOND=FIRST","Dim First As Long: Dim Second As Long: Second = First"},
            {"dim First as long:if true then dim Second as long:SECOND=FIRST","Dim First As Long: If True Then Dim Second As Long: Second = First"},
            {"debug.print(\":  case is\"):x=':' // : Keep  CASE","Debug.Print(\":  case is\"): x = ':' // : Keep  CASE"},
            {"option string code unicode:dim utf as long:x=utf - 8","Option String Code Unicode: Dim utf As Long: x = utf - 8"},
            {"option string code ansi:option string code unicode","Option String Code ANSI: Option String Code Unicode"},
            {"if false then x++:y++ else x--:y--","If False Then x++: y++ Else x--: y--"},
            {"const Ultimo as byte=15\ndim Valores(0 to ULTIMO)as long\nVALORES(ultimo)=1","Const Ultimo As Byte = 15\nDim Valores(0 To Ultimo) As Long\nValores(Ultimo) = 1"},
            {"x=lbound ( a )+ubound ( a () )","x = LBound(a) + UBound(a())"},
            {"x=a.lowerbound+a.upperbound+a.length","x = a.LowerBound + a.UpperBound + a.Length"},
            {"a ( i ) ++:inc a( j ):dec a( k )","a(i)++: Inc a(j): Dec a(k)"},
            {"x=len(nomes ( 0 ))+lenb(nomes(0))","x = Len(nomes(0)) + LenB(nomes(0))"},
            {"sub Somar ( byref Valores ( ) as long ):VALORES(0)++:end sub","Sub Somar(ByRef Valores() As Long): Valores(0)++: End Sub"},
            {"function Copia(byval Itens()as string)as long:return len(ITENS(0)):end function","Function Copia(ByVal Itens() As String) As Long: Return Len(Itens(0)): End Function"},
            {"const Escala=2\nfunction F()as long:const Local=ESCALA+1:return LOCAL:end function","Const Escala = 2\nFunction F() As Long: Const Local = Escala + 1: Return Local: End Function"},
            {"goto restart\nRestart : n++","GoTo Restart\nRestart: n++"},
            {"on error goto handler\nHandler:\nresume next","On Error GoTo Handler\nHandler:\nResume Next"},
            {"on error resume next:err . clear ( ):on error goto 0","On Error Resume Next: Err.Clear(): On Error GoTo 0"},
            {"resume finish\nFinish:","Resume Finish\nFinish:"},
            {"x=err.number+err.line+err.column+err.document\ndebug.print(err.description+err.source)","x = Err.Number + Err.Line + Err.Column + Err.Document\nDebug.Print(Err.Description + Err.Source)"},
            {"dim Retry as long\nretry:\nRETRY=1\ngoto RETRY","Dim Retry As Long\nretry:\nRetry = 1\nGoTo retry"},
            {"debug.print(\"goto KEEP: resume next\") // Handler: goto","Debug.Print(\"goto KEEP: resume next\") // Handler: goto"},
            {"x=1 and 2 or 3 xor 4","x = 1 And 2 Or 3 Xor 4"},
            {"x=-9 mod - 2","x = -9 Mod -2"},
            {"x=( double )n/(DOUBLE)d","x = (Double)n / (Double)d"},
            {"x=(long) - 3.9","x = (Long)-3.9"},
            {"x=( integer )(double)n","x = (Integer)(Double)n"},
            {"x=(string)42&\" bytes\"","x = (String)42 & \" bytes\""},
            {"x=not a=0 and true","x = Not a = 0 And True"},
            {"x=(byte)(1<<2)","x = (Byte)(1 << 2)"},
            {"x=(long)- - 1","x = (Long)- -1"},
            {"x=(double)/*KEEP*/n","x = (Double) /*KEEP*/ n"},
            {"x=left ( trim ( t ) ,2 )&right(t,1)","x = Left(Trim(t), 2) & Right(t, 1)"},
            {"x=mid ( t,2, )","x = Mid(t, 2,)"},
            {"x=instr ( 1,t,\"a\",vbtextcompare )","x = InStr(1, t, \"a\", vbTextCompare)"},
            {"x=instrrev(t,\"a\",,vbbinarycompare)","x = InStrRev(t, \"a\",, vbBinaryCompare)"},
            {"x=replace(t,\"a\",\"b\",,,vbusecompareoption)","x = Replace(t, \"a\", \"b\",,, vbUseCompareOption)"},
            {"x=ucase(lcase(t))&chr(13)&vbcrlf&vbtab","x = UCase(LCase(t)) & Chr(13) & vbCrLf & vbTab"},
            {"x=len(t)+lenb(t)+asc(t):t=space(3)&string(2,\"-\")&strreverse(t)","x = Len(t) + LenB(t) + Asc(t): t = Space(3) & String(2, \"-\") & StrReverse(t)"},
            {"if pressed ( keyboard.a )then n++","If Pressed(Keyboard.A) Then n++"},
            {"x=released(mouse.leftbutton)","x = Released(Mouse.LeftButton)"},
            {"n=presscount(joystick.button1)+releasecount(keyboard.a)","n = PressCount(Joystick.Button1) + ReleaseCount(Keyboard.A)"},
            {"x=helddown(keyboard.a,.5):t=heldtime(keyboard.a)","x = HeldDown(Keyboard.A, .5): t = HeldTime(Keyboard.A)"},
            {"if every ( .25 )then n++","If Every(.25) Then n++"},
            {"t=system.elapsed+system.interval:n=system.cycle","t = System.Elapsed + System.Interval: n = System.Cycle"},
            {"x=pi+half_pi+two_pi+deg_to_rad+rad_to_deg+euler","x = PI + HALF_PI + TWO_PI + DEG_TO_RAD + RAD_TO_DEG + EULER"},
            {"x=sin (radians(30))+cos(pi)+tan(half_pi)","x = Sin(Radians(30)) + Cos(PI) + Tan(HALF_PI)"},
            {"x=degrees(atan2(y,x))+asin(a)+acos(b)+atan(c)","x = Degrees(Atan2(y, x)) + Asin(a) + Acos(b) + Atan(c)"},
            {"x=sqrt(sq(a)+pow(b,2))+hypot(a,b)","x = Sqrt(Sq(a) + Pow(b, 2)) + Hypot(a, b)"},
            {"x=exp(log(a))+log10(b)+floor(c)+ceil(c)+round(-2.5)+trunc(c)","x = Exp(Log(a)) + Log10(b) + Floor(c) + Ceil(c) + Round(-2.5) + Trunc(c)"},
            {"x=map(raw,0,1023,-1,1,):y=map(raw,0,1023,-1,1,false)","x = Map(raw, 0, 1023, -1, 1,): y = Map(raw, 0, 1023, -1, 1, False)"},
            {"x=lerp(a,b,t)+wrap(n,0,360)+wrapangle(pi)+angledelta(a,b)","x = Lerp(a, b, t) + Wrap(n, 0, 360) + WrapAngle(PI) + AngleDelta(a, b)"},
            {"dim mAp as double\nMAP=1","Dim mAp As Double\nmAp = 1"},
            {"debug.print(\"sin pi map\") // cos  RAD_TO_DEG","Debug.Print(\"sin pi map\") // cos  RAD_TO_DEG"},
            {"system.fps=100:dt=system.deltatimer","System.FPS = 100: dt = System.DeltaTimer"},
            {"x=smooth(v,.2)","x = smooth(v, .2)"},
            {"dim sMooth as double\nSMOOTH=1 // smooth","Dim sMooth As Double\nsMooth = 1 // smooth"},
            {"dim s as short:s=(short) - 3.9","Dim s As Short: s = (Short)-3.9"},
            {"type Packet\nTag as byte\nCode as short\nCount as integer\nend type\ndim p as packet\np.tag=1:p.code=-2","Type Packet\nTag As Byte\nCode As Short\nCount As Integer\nEnd Type\nDim p As Packet\np.Tag = 1: p.Code = -2"},
            {"n=sizeof(packet):x=offsetof(packet,\"Code\")","n = SizeOf(packet): x = OffsetOf(packet, \"Code\")"},
            {"writebytes(p,wire,true):readbytes(wire,p,true)","WriteBytes(p, wire, True): ReadBytes(wire, p, True)"},
            {"n=a.bytelength","n = a.ByteLength"},
            {"declare function Nome lib \"DLL.dll\" alias \"ExportCase\" (byref Texto as string)as string","Declare Function Nome Lib \"DLL.dll\" Alias \"ExportCase\" (ByRef Texto As String) As String"},
            {"declare unicode function Nome lib \"x.dll\"(texto as string)as string","Declare Unicode Function Nome Lib \"x.dll\" (texto As String) As String"},
            {"private declare ansi sub Foo lib \"X.dll\"(p as any)","Private Declare Ansi Sub Foo Lib \"X.dll\" (p As Any)"},
            {"x=err.lastdllerror","x = Err.LastDllError"},
            {"s=ansiptrtostring(p)&unicodeptrtostring(q)","s = AnsiPtrToString(p) & UnicodePtrToString(q)"},
            {"declare function CamelCase lib \"x.dll\"()as long\ndim n as long\nn=camelcase()","Declare Function CamelCase Lib \"x.dll\" () As Long\nDim n As Long\nn = CamelCase()"},
            {"dim com as new serial\ncom.port=\"COM8\"\ncom.baud=115200\ncom.flowcontrol=\"RTSCTS\"\ncom.open()\ncom.readtext()\ncom.close()","Dim com As New Serial\ncom.Port = \"COM8\"\ncom.Baud = 115200\ncom.FlowControl = \"RTSCTS\"\ncom.Open()\ncom.ReadText()\ncom.Close()"},
            {"serial.portdescription(\"COM8\")","Serial.PortDescription(\"COM8\")"},
            {"keyboard.block(\"a,b\")\nkeyboard.unblock(\"a\")\nkeyboard.blockall()\nkeyboard.unblockall()\nb=keyboard.isblocked(\"b\")\ns=keyboard.blockedkeys","Keyboard.Block(\"a,b\")\nKeyboard.Unblock(\"a\")\nKeyboard.BlockAll()\nKeyboard.UnblockAll()\nb = Keyboard.IsBlocked(\"b\")\ns = Keyboard.BlockedKeys"},
            {"v=system.version","v = System.Version"},
            {"bluetooth.refresh()\nb=bluetooth.pairwiimote(\"auto\",20)\ns=bluetooth.lastmessage","Bluetooth.Refresh()\nb = Bluetooth.PairWiimote(\"auto\", 20)\ns = Bluetooth.LastMessage"}
        };
        for(const auto& item:cases){auto result=formatted(item.raw);equal(result,item.expected,"formatting rule");equal(formatted(result),result,"idempotent formatting");}
        QString main="dim GlobalCount as long\nGLOBALCOUNT=media(1)\n";
        QString functions="function Media(Sample as double)as double\nstatic Sum as double\nsUM=SUM+SAMPLE\nreturn globalcount+sum\nend function\nfunction Other(sample as double)as double\nreturn SAMPLE\nend function\n";
        equal(basic::applyEdits(main,basic::formatDocument({main,functions},0)),"Dim GlobalCount As Long\nGlobalCount = Media(1)\n","cross-tab global/function declaration case");
        equal(basic::applyEdits(functions,basic::formatDocument({main,functions},1)),"Function Media(Sample As Double) As Double\nStatic Sum As Double\nSum = Sum + Sample\nReturn GlobalCount + Sum\nEnd Function\nFunction Other(sample As Double) As Double\nReturn sample\nEnd Function\n","function parameter/local scopes");
        QString compact="function First(Sample as long)as long:dim Count as long:COUNT=SAMPLE:return count:end function:function Second(sample as long)as long:dim count as long:COUNT=SAMPLE:return COUNT:end function\n";
        equal(formatted(compact),"Function First(Sample As Long) As Long: Dim Count As Long: Count = Sample: Return Count: End Function: Function Second(sample As Long) As Long: Dim count As Long: count = sample: Return count: End Function\n","colon separates routine scopes and local declarations on one physical line");
        QString labelMain="goto retry\nRetry:\n",labelFunctions="sub F()\ngoto retry\nretry:\nend sub\nsub G()\ngoto retry\nRETRY:\nend sub\n";
        equal(basic::applyEdits(labelMain,basic::formatDocument({labelMain,labelFunctions},0)),"GoTo Retry\nRetry:\n","main labels have independent declaration case");
        equal(basic::applyEdits(labelFunctions,basic::formatDocument({labelMain,labelFunctions},1)),"Sub F()\nGoTo retry\nretry:\nEnd Sub\nSub G()\nGoTo RETRY\nRETRY:\nEnd Sub\n","label case is scoped per routine");
        auto expression="dim CaseName as long\nCASENAME=1\nCASENAME++";
        equal(basic::applyEdits(expression,basic::formatLine({expression},0,1)),"dim CaseName as long\nCaseName = 1\nCASENAME++","format only departed line");
        require(basic::mapPosition(5,{{5,0," "}})==6,"cursor maps inserted whitespace");
        require(basic::mapPosition(12,{{0,4,"Dim"},{6,2," "}})==10,"cursor maps multiple changes before position");

        auto indented=[&](QString source){source=formatted(source);return basic::applyEdits(source,basic::indentDocument(source));};
        equal(indented("function F()as long\ndim n as long\nif true then\nselect case n\ncase 1\nn++\ncase else\ndo\nexit do\nloop\nend select\nelse\nn--\nendif\nreturn n\nend function"),"Function F() As Long\n    Dim n As Long\n    If True Then\n        Select Case n\n            Case 1\n                n++\n            Case Else\n                Do\n                    Exit Do\n                Loop\n        End Select\n    Else\n        n--\n    EndIf\n    Return n\nEnd Function","structural indentation for routines, If, Select/Case and loops");
        equal(indented("dim n as long\nif true then n++\nn++\nfor n=1 to 2:n++:next n\nn++"),"Dim n As Long\nIf True Then n++\nn++\nFor n = 1 To 2: n++: Next n\nn++","inline If and complete colon blocks do not leak indentation");
        QString nativeLines="declare function Foo lib \"x.dll\" _\nalias \"Foo\" (byval x as long)as long\ndim n as long";
        equal(indented(nativeLines),"Declare Function Foo Lib \"x.dll\" _\n    Alias \"Foo\" (ByVal x As Long) As Long\nDim n As Long","Declare continuation indentation does not open routine body");
        QString navMain="Dim Value As Long\nDim Items(1) As Packet\nValue = F(Value)\nItems(0).Pos.X = 3\n";
        QString navFunctions="Type Point\nX As Short\nEnd Type\nType Packet\nPos As Point\nEnd Type\nFunction F(ByVal Value As Long) As Long\nDim Local As Long\nReturn VALUE + local\nEnd Function\nDeclare Function Native Lib \"x.dll\" () As Long\n";
        auto target=basic::findDeclaration({navMain,navFunctions},0,navMain.indexOf("F(Value)"));require(target.document==1&&target.line==7&&target.kind=="routine","Shift+F2 index resolves routine across tabs");
        target=basic::findDeclaration({navMain,navFunctions},1,navFunctions.indexOf("VALUE +"));require(target.document==1&&target.line==7&&target.kind=="variable","navigation resolves local parameter shadowing global");
        target=basic::findDeclaration({navMain,navFunctions},0,navMain.indexOf(".X")+1);require(target.document==1&&target.line==2&&target.owner=="point","navigation resolves nested Type field through array element");
        target=basic::findDeclaration({navMain,navFunctions},1,navFunctions.indexOf("+ local")+3);require(target.document==1&&target.line==8,"navigation resolves local declaration");
        require(basic::routineDeclarations({navMain,navFunctions}).size()==2,"routine list includes Function and Declare only");
        equal(indented(indented(nativeLines)),indented(nativeLines),"indentation is idempotent");

        QWidget host;auto layout=new QVBoxLayout(&host);auto editor=new TestEditor;auto other=new QLineEdit;layout->addWidget(editor);layout->addWidget(other);host.resize(640,360);host.show();editor->setFocus();app.processEvents();
        auto load=[&](const QString& source){editor->setReadOnly(false);editor->setPlainText(source);editor->setFocus();auto cursor=editor->textCursor();cursor.movePosition(QTextCursor::EndOfBlock);editor->setTextCursor(cursor);app.processEvents();};
        load("\t  dim  Counter as long");key(editor,Qt::Key_Return,Qt::NoModifier,"\r");
        equal(editor->toPlainText(),"      Dim Counter As Long\n      ","Enter formats old line and preserves indentation");
        require(editor->textCursor().blockNumber()==1&&editor->textCursor().positionInBlock()==6,"Enter cursor stays on new line");
        load("dim  ArrowCase as long\n");key(editor,Qt::Key_Down);
        equal(editor->document()->firstBlock().text(),"Dim ArrowCase As Long","arrow navigation formats departed line");
        require(editor->textCursor().blockNumber()==1,"arrow cursor remains on destination line");
        load("dim   ClickCase as integer\n");
        QTextCursor destination(editor->document()->findBlockByNumber(1));QPoint point=editor->cursorRect(destination).center();
        QMouseEvent click(QEvent::MouseButtonPress,QPointF(point),QPointF(editor->viewport()->mapToGlobal(point)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,QPointF(point),QPointF(editor->viewport()->mapToGlobal(point)),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(editor->viewport(),&click);QCoreApplication::sendEvent(editor->viewport(),&release);app.processEvents();
        equal(editor->document()->firstBlock().text(),"Dim ClickCase As Integer","mouse navigation formats departed line");
        load("dim   FocusCase as long");other->setFocus();app.processEvents();
        equal(editor->toPlainText(),"Dim FocusCase As Long","focus departure formats current line");
        load("dim  UndoCase as long");editor->formatCurrentLine();key(editor,Qt::Key_Z,Qt::ControlModifier);
        equal(editor->toPlainText(),"dim  UndoCase as long","undo automatic formatting");
        key(editor,Qt::Key_Y,Qt::ControlModifier);equal(editor->toPlainText(),"Dim UndoCase As Long","redo formatting");
        load("dim  MyCase as long\nMYCASE=1\n");key(editor,Qt::Key_F,Qt::ControlModifier|Qt::ShiftModifier);
        equal(editor->toPlainText(),"Dim MyCase As Long\nMyCase = 1\n","Ctrl+Shift+F formats document");
        load("");key(editor,Qt::Key_Tab);equal(editor->toPlainText(),"    ","Tab inserts four spaces");
        key(editor,Qt::Key_Backtab,Qt::ShiftModifier);equal(editor->toPlainText(),"","Shift+Tab removes indentation");
        load("Dim One As Long\nDim Two As Long");auto selection=editor->textCursor();selection.select(QTextCursor::Document);editor->setTextCursor(selection);key(editor,Qt::Key_Tab);
        equal(editor->toPlainText(),"    Dim One As Long\n    Dim Two As Long","Tab indents selected lines");
        key(editor,Qt::Key_Backtab,Qt::ShiftModifier);equal(editor->toPlainText(),"Dim One As Long\nDim Two As Long","Shift+Tab unindents selection");
        load("");editor->pasteText("dim   Pasted as long\nPASTED=1\nPASTED++");
        equal(editor->toPlainText(),"Dim Pasted As Long\nPasted = 1\nPASTED++","paste formats completed lines only");
        key(editor,Qt::Key_Return,Qt::NoModifier,"\r");equal(editor->toPlainText(),"Dim Pasted As Long\nPasted = 1\nPasted++\n","leaving pasted last line formats symbol case");
        load("if true then\ndim x as long\nx++\nendif");editor->toggleBreakpoint(3);key(editor,Qt::Key_T,Qt::ControlModifier);equal(editor->toPlainText(),"If True Then\n    Dim x As Long\n    x++\nEndIf","Ctrl+T canonicalizes and indents");require(editor->breakpoints()==QList<int>{3},"Ctrl+T preserves breakpoint block markers");key(editor,Qt::Key_Z,Qt::ControlModifier);equal(editor->toPlainText(),"if true then\ndim x as long\nx++\nendif","Ctrl+T is one undo operation");
        load("Dim x As Long\nx++\n");editor->toggleBreakpoint(1);require(editor->breakpoints().isEmpty(),"declaration lines do not receive default breakpoints");editor->toggleBreakpoint(2);require(editor->breakpoints()==QList<int>{2},"executable line receives breakpoint");auto before=editor->textCursor();before.setPosition(0);before.insertText("// inserted\n");require(editor->breakpoints()==QList<int>{3},"breakpoint follows block after earlier lines inserted");
        load("// alpha ALPHA\n// alpha\n");auto beginning=editor->textCursor();beginning.setPosition(0);editor->setTextCursor(beginning);require(editor->findText("ALPHA",true)&&editor->textCursor().selectedText()=="ALPHA","search supports case sensitivity");require(editor->findText("alpha")&&editor->textCursor().blockNumber()==1,"next search advances");require(editor->findText("alpha")&&editor->textCursor().blockNumber()==0,"next search wraps");require(!editor->findText("missing"),"not-found search reports failure");
        load("Debug.Print(\"ação😀\"): x++");editor->setReadOnly(true);int column=editor->toPlainText().toUtf8().indexOf("x++")+1;editor->showExecution(1,column);require(editor->textCursor().positionInBlock()==editor->toPlainText().indexOf("x++")&&editor->executionLine()==1,"execution caret maps UTF-8 Core columns to UTF-16 editor positions");editor->clearExecution();require(editor->executionLine()==-1,"execution highlight clears independently");
        load("x=0x1");key(editor,Qt::Key_Return,Qt::NoModifier,"\r");equal(editor->toPlainText(),"x = 0x01\n","Enter pads hex on the departed line");
        load("b=0b1");key(editor,Qt::Key_Return,Qt::NoModifier,"\r");equal(editor->toPlainText(),"b = 0b00000001\n","Enter pads binary to one byte");
        load("Dim value As Long=0Xabc");editor->formatCurrentLine();equal(editor->toPlainText(),"Dim value As Long = 0x0ABC","literal case and zero padding");require(editor->textCursor().positionInBlock()==editor->toPlainText().size(),"caret stays at end after literal padding");
        load("x=0xabc");auto literalCaret=editor->textCursor();literalCaret.setPosition(5);editor->setTextCursor(literalCaret);editor->formatCurrentLine();require(editor->textCursor().positionInBlock()==editor->toPlainText().indexOf('B'),"caret inside hex follows the original digit");
        load("if true then\nx=0x1\nb=0b1\nendif");key(editor,Qt::Key_T,Qt::ControlModifier);equal(editor->toPlainText(),"If True Then\n    x = 0x01\n    b = 0b00000001\nEndIf","Ctrl T groups numeric literals");key(editor,Qt::Key_Z,Qt::ControlModifier);equal(editor->toPlainText(),"if true then\nx=0x1\nb=0b1\nendif","literal grouping is part of one formatting Undo");
        load("");editor->pasteText("x=0x1\nb=0b1\nlast=0x1");equal(editor->toPlainText(),"x = 0x01\nb = 0b00000001\nlast=0x1","paste pads complete lines without changing unfinished last line");
        load("x=0xDEAD\nb=0b1");auto literalFormats=editor->document()->firstBlock().layout()->formats();bool numericHex=false;for(const auto& range:literalFormats)if(range.start<=2&&range.start+range.length>=8&&range.format.foreground().color()==QColor("#f2d66d"))numericHex=true;require(numericHex,"whole hexadecimal token highlighted as numeric");
        load("dim  Locked as long");editor->setReadOnly(true);editor->formatCurrentLine();key(editor,Qt::Key_Tab);key(editor,Qt::Key_Return,Qt::NoModifier,"\r");key(editor,Qt::Key_Slash,Qt::ControlModifier);editor->insertSnippet("changed");
        equal(editor->toPlainText(),"dim  Locked as long","read-only script cannot be changed by formatting/indentation");
        editor->setReadOnly(false);load("wiimote.rumble=wiimote.nunchuk.c and wiimote.motionplus.yawslow\nwiimote.setirsensitivity(7)\nwiimote.forcerestart()");key(editor,Qt::Key_T,Qt::ControlModifier);
        equal(editor->toPlainText(),"Wiimote.Rumble = Wiimote.Nunchuk.C And Wiimote.MotionPlus.YawSlow\nWiimote.SetIRSensitivity(7)\nWiimote.ForceRestart()","Wiimote multi-level canonical formatting");
        load("dim overlay as new gui\nwith overlay\n.borderless=true\n.topmost=true\n.create.label(\"Hud\")\nend with\nwith overlay.label(\"Hud\")\n.caption=\"Oi\"\n.align=guialign.center\nend with\noverlay.canvas(\"G\").present()");
        key(editor,Qt::Key_T,Qt::ControlModifier);
        equal(editor->toPlainText(),"Dim overlay As New Gui\nWith overlay\n    .Borderless = True\n    .TopMost = True\n    .Create.Label(\"Hud\")\nEnd With\nWith overlay.Label(\"Hud\")\n    .Caption = \"Oi\"\n    .Align = GuiAlign.Center\nEnd With\noverlay.Canvas(\"G\").Present()","Gui canonical formatting including With, Gui.Create, GuiAlign, and postfix Canvas");
        load("dim f as new gui\nf.center()\nf.anchor(guianchor.bottomright,16,24)\nf.create.frame(\"B\")\nf.create.combobox(\"C\")\nf.combobox(\"C\").setitems(\"A|B\")\nf.combobox(\"C\").tooltip=\"Dica\"\nf.create.radio(\"R\")\nf.radio(\"R\").group=\"G1\"\nf.create.textbox(\"T\")\nf.textbox(\"T\").password=true\nf.textbox(\"T\").appendline(\"Oi\")\nf.canvas(\"G\").drawimage(1,2,\"a.png\")");
        key(editor,Qt::Key_T,Qt::ControlModifier);
        equal(editor->toPlainText(),"Dim f As New Gui\nf.Center()\nf.Anchor(GuiAnchor.BottomRight, 16, 24)\nf.Create.Frame(\"B\")\nf.Create.ComboBox(\"C\")\nf.ComboBox(\"C\").SetItems(\"A|B\")\nf.ComboBox(\"C\").Tooltip = \"Dica\"\nf.Create.Radio(\"R\")\nf.Radio(\"R\").Group = \"G1\"\nf.Create.TextBox(\"T\")\nf.TextBox(\"T\").Password = True\nf.TextBox(\"T\").AppendLine(\"Oi\")\nf.Canvas(\"G\").DrawImage(1, 2, \"a.png\")","Gui v2 canonical formatting");
        load("with dialog\n.inputmode=dialoginputmode.combo\n.validation=dialogvalidation.date\n.setitems(\"A|B\")\n.additem(\"C\")\nend with\ndialog.message(\"Oi\",\"T\",dialogbuttons.yesno,dialogicon.question)");
        key(editor,Qt::Key_T,Qt::ControlModifier);
        equal(editor->toPlainText(),"With Dialog\n    .InputMode = DialogInputMode.Combo\n    .Validation = DialogValidation.Date\n    .SetItems(\"A|B\")\n    .AddItem(\"C\")\nEnd With\nDialog.Message(\"Oi\", \"T\", DialogButtons.YesNo, DialogIcon.Question)","Dialog canonical formatting including With and constants");
        host.close();
        std::cout<<"PASS: "<<checks<<" formatter/editor checks (tokens, declarations, scopes, Enter/arrows/mouse/focus, undo/redo, tabs, paste, read-only)\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}
}
