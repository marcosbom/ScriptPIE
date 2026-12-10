#include <QPointer>
#include "IDE/LanguageAssist.h"
#include "IDE/EditorAssistance.h"
#include "IDE/CodeEditor.h"
#include <QApplication>
#include <QListWidget>
#include <QVBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QHelpEvent>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>
int checks=0;
void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
void wait(int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();}
void key(CodeEditor* editor,int code,QString text={},Qt::KeyboardModifiers modifiers=Qt::NoModifier){QKeyEvent press(QEvent::KeyPress,code,modifiers,text),release(QEvent::KeyRelease,code,modifiers,text);QCoreApplication::sendEvent(editor,&press);QCoreApplication::sendEvent(editor,&release);QCoreApplication::processEvents();}
basic::Completion complete(QString text,QString routines={}){return basic::completions({text,routines},0,text.size());}
int main(int argc,char** argv){
    QApplication app(argc,argv);app.setStyle("Fusion");
    try{
        require(complete("Public Controle As New Vir").items.contains("VirtualJoy"),"VirtualJoy type completion");
        require(complete("VirtualJoy.").items.contains("Attach")&&complete("VirtualJoy.").items.contains("Detach")&&complete("VirtualJoy.").items.contains("Attached")&&!complete("VirtualJoy.").items.contains("Acquire"),"VirtualJoy unified Attach/Detach/Attached completion");
        require(complete("Public Pad As New Joy").items.contains("Joystick"),"Joystick type completion");
        require(complete("Joystick.").items.contains("Attach")&&complete("Joystick.").items.contains("AttachById")&&complete("Joystick.").items.contains("AttachByPath")&&complete("Joystick.").items.contains("Count"),"Joystick default object completion");
        require(complete("Dim Pad As New Joystick\nPad.").items.contains("Detach")&&complete("Dim Pad As New Joystick\nPad.FFB.").items.contains("ForceX"),"Joystick instance and FFB completion");
        require(complete("Dim Pad As New Joystick\nPad.FFB.Effect(1).").items.contains("StartSolo"),"Joystick FFB effect completion");
        require(complete("Public XPad As New XIn").items.contains("XInput"),"XInput type completion");
        require(complete("XInput.").items.contains("LeftStickX")&&complete("XInput.").items.contains("LeftMotor")&&complete("XInput.").items.contains("Attach")&&complete("XInput.").items.contains("Guide"),"XInput default object completion");
        require(complete("Dim XPad As New XInput\nXPad.").items.contains("SetVibration")&&complete("Dim XPad As New XInput\nXPad.").items.contains("LeftShoulder"),"XInput instance completion");
        require(complete("XInputSubType.").items.contains("Gamepad")&&complete("XInputBatteryType.").items.contains("Alkaline")&&complete("XInputBatteryLevel.").items.contains("Medium"),"XInput enum completion");
        require(complete("Public PsPad As New DualSh").items.contains("DualShock"),"DualShock type completion");
        require(complete("DualShock.").items.contains("Cross")&&complete("DualShock.").items.contains("SetLed")&&complete("DualShock.").items.contains("Attach")&&complete("DualShock.").items.contains("NeedsDriver"),"DualShock default object completion");
        require(complete("Dim PsPad As New DualShock\nPsPad.").items.contains("SetVibration")&&complete("Dim PsPad As New DualShock\nPsPad.").items.contains("Touch1X"),"DualShock instance completion");
        require(complete("DualShockModel.").items.contains("DualShock3")&&complete("DualShockModel.").items.contains("DualShock4")&&complete("DualShockModel.").items.contains("DualSense"),"DualShock enum completion");
        require(complete("Joystick1.").items.isEmpty(),"Legacy Joystick1 absent from completion");
        require(complete("Dim Controle As New VirtualJoy\nControle.").items.contains("HasPov"),"VirtualJoy instance completion");
        require(complete("Dim Controle As New VirtualJoy\nControle.FFB.").items.contains("ForceValid"),"VirtualJoy FFB completion");
        require(complete("Dim Controle As New VirtualJoy\nControle.FFB.Effect(3).").items.contains("Condition"),"VirtualJoy effect completion");
        require(complete("VirtualJoy.FFB.Effect(3).Condition(FfbAxis.Y).").items.contains("DeadBand"),"VirtualJoy condition completion");
        const QString vjHelp="VirtualJoy.FFB.Effect(3).HasParameter(\"Magnitude\")";
        require(basic::helpAt({vjHelp,{}},0,vjHelp.indexOf("HasParameter")+2).signature.contains("HasParameter"),"VirtualJoy effect contextual help");

        require(basic::helpAt({"ElseIf True Then",{}},0,2).signature=="ElseIf condicao Then","ElseIf contextual help");
        {
            const QString methods="Public Sub Ordenar()\n    #DefSub Troca(ByRef A As Long)\n        Dim Temp As Long = A\n    #EndDef\n    Troca(Valor)\nEnd Sub\nSub Outra()\n    Troca(Valor)\nEnd Sub\n";
            const QStringList sources{{},methods};
            const auto call=methods.indexOf("Troca(Valor)");
            auto helper=basic::findDeclaration(sources,1,call+1);
            require(helper.kind=="localDefinition"&&helper.line==2,"navigation finds a definition only in its containing routine");
            require(basic::findDeclaration(sources,1,methods.lastIndexOf("Troca(Valor)")+1).position<0,"local helper cannot be found in another routine");
            require(basic::routineDeclarations(sources).size()==2,"local macro is not in the routine list");
            require(basic::helpAt(sources,1,call+1).signature=="#DefSub Troca(ByRef A As Long)","local helper has contextual signature");
        }
        {
            const QString routines="// Fatorial(n) — recursão.\n// Exemplo < 10.\nPrivate Function Fatorial(ByVal n As Integer) As Long\nReturn n\nEnd Function\n\n"
                "// Não é da próxima rotina.\n\nPublic Sub Principal()\nDim n As Long = Fatorial(5)\nEnd Sub\n";
            const QString external="/*\n * Classe documentada.\n * Segunda linha.\n */\nClass Cliente\nPublic:\n// Procedimento documentado.\nSub Rodar()\nEnd Sub\nEnd Class\n"
                "// Rotina pública de SPI.\nPublic Sub Entrada()\nEnd Sub\n";
            const QString loop="Fatorial(4)\nPrincipal()\nDim C As New Cliente\nC.Rodar()\nEntrada()\n";
            const QStringList sources{loop,routines,{},external};
            const auto helper=basic::helpAt(sources,1,routines.lastIndexOf("Fatorial(")+1);
            require(helper.signature.startsWith("Private Function Fatorial")&&helper.notes=="Fatorial(n) — recursão.\nExemplo < 10."&&helper.html().contains("&lt; 10"),"adjacent line comments follow a private function call and escape HTML");
            require(!basic::helpAt(sources,0,1).valid(),"private routine does not leak navigation/help to the Loop");
            require(basic::helpAt(sources,0,loop.indexOf("Principal")).notes.isEmpty(),"a blank line breaks comment association");
            const auto cls=basic::helpAt(sources,0,loop.indexOf("Cliente"));
            require(cls.signature=="Class Cliente"&&cls.notes=="Classe documentada.\nSegunda linha.","standalone block comment documents class at use site");
            require(basic::helpAt(sources,0,loop.indexOf("Rodar")).notes=="Procedimento documentado.","method comments appear at the call");
            require(basic::helpAt(sources,0,loop.indexOf("Entrada")).notes=="Rotina pública de SPI.","public SPI procedure comments appear across documents");
        }
        {
            const QString module="Module Estado\nDim Interno As Long\nPublic Total As Long\nFunction Ler() As Long\nReturn Interno\nEnd Function\nEnd Module\n";
            const QString local="// Ajuda da classe privada.\nPrivate Class Auxiliar\nEnd Class\nFunction F() As Long\nDim A As New Auxiliar\nReturn 1\nEnd Function\n";
            const QString loop="Dim A As New \nEstado.Total\nEstado.Interno\n";
            const QStringList sources{loop,local,{},module};
            require(!basic::completions(sources,0,loop.indexOf('\n')).items.contains("Auxiliar"),"private class is not suggested outside its source");
            const auto cls=basic::helpAt(sources,1,local.lastIndexOf("Auxiliar"));
            require(cls.signature=="Private Class Auxiliar"&&cls.notes=="Ajuda da classe privada.","private class has help within its source");
            require(basic::findDeclaration(sources,0,loop.indexOf("Total")).shared,"public module variable resolves on qualifier");
            require(basic::findDeclaration(sources,0,loop.indexOf("Interno")).position<0,"private module variable does not resolve outside module");
            require(basic::findDeclaration(sources,3,module.lastIndexOf("Interno")).moduleVariable,"Dim is a module variable when used in a member");
        }
        {
            const QString include="Module Dados\nPublic Valor As Long\nEnd Module\nPublic Fator As Long\n";
            const QString own="Public Fator As Long\nFunction Ler() As Long\nReturn Fator + Dados.Valor + Externo\nEnd Function\n";
            const QString loop="Dados.Valor";
            const QStringList sources{loop,{},"Public Externo As Long\n",include,own};
            require(basic::findDeclaration(sources,0,loop.indexOf("Valor")).document==3,"main source still resolves exported include variable");
            require(basic::findDeclaration(sources,4,own.lastIndexOf("Fator")).document==4,"SPI resolves its own homonymous variable");
            require(basic::findDeclaration(sources,4,own.indexOf("Valor")).position<0&&basic::findDeclaration(sources,4,own.indexOf("Externo")).position<0,"SPI navigation does not resolve external variables");
        }
        require(basic::helpAt({"End If",{}},0,1).signature.startsWith("End If /"),"End If contextual help");
        require(complete("Dim C As New Dictionary(Of String, Long)\nC.").items.contains("AddNew"),"dictionary member completion");
        require(complete("Dim L As New List(Of Long)\nL.").items.contains("RemoveAt"),"list member completion");
        require(complete("Dim C As New Dictionary(Of Long, Produto)\nC(42).", "Type Produto\nEstoque As Long\nEnd Type\n").items==QStringList{"Estoque"},"dictionary record field completion");
        require(complete("Stream.").items.contains("ReadLine")&&complete("Stream.").items.contains("NewLine")&&!complete("Stream.").items.contains("TryReadLine")&&complete("Dim Entrada As New Stream\nEntrada.").items.contains("File"),"global and independent Stream completion");
        require(complete("Json.").items.contains("GetLong")&&complete("Dim Dados As New Json\nDados.").items.contains("Stringify"),"global and independent Json completion");
        require(complete("Json.").items.contains("CountAt")&&complete("Dim Dados As New Json\nDados.SetJson").items==QStringList{"SetJsonAt"},"Json navigation completion for both object forms");
        require(complete("Files.").items.contains("ReadText")&&complete("Files.").items.contains("WriteText"),"text file completion");
        require(complete("Serial.").items.contains("Open")&&complete("Serial.").items.contains("ReadText")&&complete("Serial.").items.contains("Ports")&&complete("Dim Com As New Serial\nCom.").items.contains("FlowControl"),"global and independent Serial completion");
        require(complete("Dim Com As New Serial\nCom.Dtr = ").items==QStringList({"False","True"}),"named Serial Dtr assignment type");
        const QString serialSource="Dim Com As New Serial\nCom.ReadText";
        require(basic::helpAt({serialSource,{}},0,serialSource.indexOf("ReadText")).signature=="Com.ReadText(Optional maxBytes As Long = -1) As String","Serial contextual signature on an instance");
        require(complete("HID.").items.contains("Open")&&complete("HID.").items.contains("GetFeature")&&complete("HID.").items.contains("Devices")&&complete("Dim Disp As New HID\nDisp.").items.contains("QueueReports"),"global and independent HID completion");
        const QString hidSource="Dim Disp As New HID\nDisp.GetFeature";
        require(basic::helpAt({hidSource,{}},0,hidSource.indexOf("GetFeature")).signature=="Disp.GetFeature(ByRef destino() As Byte, Optional offset As Long = 0) As Long","HID contextual signature on an instance");
        const QString jsonSource="Dim Dados As New Json\nDados.GetDouble";
        require(basic::helpAt({jsonSource,{}},0,jsonSource.indexOf("GetDouble")).signature=="Dados.GetDouble(Chave As String) As Double","Json contextual signature on an instance");
        const QString streamSource="Dim Entrada As New Stream\nEntrada.ReadLine";
        require(basic::helpAt({streamSource,{}},0,streamSource.indexOf("ReadLine")).signature=="Entrada.ReadLine() As String","Stream contextual signature on an instance");
        require(complete("Keyboard.").items.contains("Space"),"keyboard dot");require(complete("keyboard.sP").items==QStringList{"Space"},"case insensitive prefix");
        const auto mouseItems=complete("Mouse.").items;
        require(mouseItems.contains("LeftButton")&&mouseItems.contains("X")&&mouseItems.contains("DeltaX")&&mouseItems.contains("CursorPosX")&&mouseItems.contains("WheelUp")&&mouseItems.contains("WheelDown")&&!mouseItems.contains("AbsX"),"mouse members");
        auto splitItems=complete("Split.").items;require(splitItems.contains("Text")&&splitItems.contains("Delimiter")&&splitItems.contains("Compare")&&splitItems.contains("Next")&&splitItems.contains("Token"),"default Split members");
        require(complete("Dim Campos As New ").items==QStringList({"Dictionary","DualShock","Gui","HID","Joystick","Json","List","Process","Serial","Sound","Split","Stream","Thread","Timer","UDP","VirtualJoy","Wiimote","XInput"}),"As New object types without extracted SPX libraries");
        require(complete("Audio.").items.contains("Volume")&&complete("Audio.").items.contains("Beep")&&complete("Audio.").items.contains("AppVolume"),"Audio member completion");
        require(complete("Dim Fx As New Sound\nFx.").items.contains("LoadPCM")&&complete("Dim Fx As New Sound\nFx.").items.contains("Speed"),"Sound instance member completion");
        require(complete("AudioWave.").items==QStringList({"Saw","Sine","Square","Triangle"}),"AudioWave enum completion");
        // Without #Library ".spx", extracted libraries must NOT be suggested or documented
        require(complete("Filter.").items.isEmpty()&&complete("FilterMode.").items.isEmpty()&&complete("Mahony.").items.isEmpty()&&complete("Madgwick.").items.isEmpty()&&complete("Regex.").items.isEmpty()&&complete("Http.").items.isEmpty()&&complete("Profile.").items.isEmpty(),"extracted SPX libraries absent without manifest");
        require(!basic::helpAt({"Filter.Update",{}},0,8).valid()&&!basic::helpAt({"Regex.Search",{}},0,8).valid()&&!basic::helpAt({"Http.Send",{}},0,6).valid()&&!basic::helpAt({"Profile.Save",{}},0,9).valid(),"no hardcoded help for extracted SPX libraries");
        require(complete("Thread.").items.contains("Start"),"default Thread completion");
        const auto lateConstructors=complete("Dim Com As Serial\nSet Com = New ").items;
        require(lateConstructors==QStringList({"Serial"}),qPrintable("late constructor matches integrated type: "+lateConstructors.join(", ")));
        require(complete("Dim Com As Serial\nSet Com = ").items.contains("Serial")&&complete("Dim Com As Serial\nSet Com = ").items.contains("Nothing"),"Set suggests the default and Nothing");
        // Dynamic .spx virtual stubs (identical to what MainWindow::sources() injects from active #Library manifests)
        const QString filterSpxStub="// @spx-library: Filter.spx\nEnum FilterMode\n    Delta = 0\n    Smooth = 1\n    SmoothAngle = 2\n    MovingAverage = 3\n    Median = 4\n    RateLimit = 5\n    RejectSpike = 6\n    Derivative = 7\n    Integrate = 8\nEnd Enum\n// Filtro digital stateful.\n// @spx-default\nClass Filter\nPublic:\n    Property Get Mode() As Long\n    End Property\n    Property Let Mode(ByVal V As Long)\n    End Property\n    Property Get LastInput() As Double\n    End Property\n    // Atualiza o filtro com a nova amostra.\n    Function Update(ByVal Valor As Double, Optional ByVal DeltaMs As Double = -1e308) As Double\n    End Function\n    Sub Reset()\n    End Sub\nEnd Class\n";
        const QString fusionSpxStub="// @spx-library: Madgwick.spx\n// @spx-default\nClass Madgwick\nPublic:\n    Property Get Beta() As Double\n    End Property\n    Property Get Yaw() As Double\n    End Property\n    Sub Update(ByVal Gx As Double, ByVal Gy As Double, ByVal Gz As Double, ByVal Ax As Double, ByVal Ay As Double, ByVal Az As Double, ByVal P7 As Double, Optional ByVal P8 As Double = -1e308, Optional ByVal P9 As Double = -1e308, Optional ByVal P10 As Double = -1e308)\n    End Sub\nEnd Class\n// @spx-default\nClass Mahony\nPublic:\n    Property Get Kp() As Double\n    End Property\n    Property Get Ki() As Double\n    End Property\nEnd Class\n";
        const QString regexSpxStub="// @spx-library: Regex.spx\n// @spx-default\nClass Regex\nPublic:\n    Property Get Text() As String\n    End Property\n    Property Let Text(ByVal V As String)\n    End Property\n    Property Get IgnoreCase() As Boolean\n    End Property\n    Property Let IgnoreCase(ByVal V As Boolean)\n    End Property\n    // Busca a proxima ocorrencia.\n    Function Search(ByVal Padrao As String) As Boolean\n    End Function\n    Function Matches(ByVal Padrao As String) As Boolean\n    End Function\n    Sub Reset()\n    End Sub\nEnd Class\n";
        const QString httpSpxStub="// @spx-library: Http.spx\n// @spx-default\nClass Http\nPublic:\n    Property Get TimeoutMs() As Long\n    End Property\n    Property Let TimeoutMs(ByVal V As Long)\n    End Property\n    Property Get Busy() As Boolean\n    End Property\n    Property Get Done() As Boolean\n    End Property\n    Function Send(ByVal Metodo As String, ByVal Url As String, Optional ByVal Corpo As String = \"\") As Boolean\n    End Function\n    // Le um cabecalho da ultima resposta.\n    Function GetResponseHeader(ByVal Nome As String) As String\n    End Function\nEnd Class\n";
        const QString profileSpxStub="// @spx-library: Profile.spx\n// @spx-default\nClass Profile\nPublic:\n    Property Get File() As String\n    End Property\n    Property Let File(ByVal Valor As String)\n    End Property\n    Property Get AutoSave() As Boolean\n    End Property\n    Property Let AutoSave(ByVal Valor As Boolean)\n    End Property\n    // Le o Long existente ou grava e retorna Padrao.\n    Function GetOrCreateLong(ByVal Secao As String, ByVal Chave As String, ByVal Padrao As Long) As Long\n    End Function\n    Function Sections() As String()\n    End Function\n    Function DeleteSection(ByVal Secao As String) As Boolean\n    End Function\nEnd Class\n";
        const QString extraSpxStub="// @spx-library: Extra.spx\nModule MathExt\n    Function Triplo(ByVal N As Long) As Long\n    End Function\nEnd Module\n// @spx-singleton\nClass MotorUnico\nPublic:\n    Sub Ligar()\n    End Sub\nEnd Class\n";
        auto withSpx=[&](QString text,QString routines={}){return basic::completions({text,routines,{},filterSpxStub,fusionSpxStub,regexSpxStub,httpSpxStub,profileSpxStub,extraSpxStub},0,text.size());};
        require(withSpx("Dim Campos As New ").items.contains("Filter")&&withSpx("Dim Campos As New ").items.contains("Regex")&&withSpx("Dim Campos As New ").items.contains("Http")&&withSpx("Dim Campos As New ").items.contains("Profile")&&!withSpx("Dim Campos As New ").items.contains("MotorUnico"),"dynamic SPX Default classes offered in As New while Singleton is excluded");
        require(!withSpx("Dim M As ").items.contains("MotorUnico"),"SPX Singleton excluded from Dim As type completion");
        require(withSpx("Dim Eixo As New Filter\nEixo.").items.contains("LastInput"),"dynamic SPX Filter instance members");
        require(withSpx("Http.").items.contains("Send")&&withSpx("Dim Consulta As New Http\nConsulta.").items.contains("Done"),"dynamic SPX Http global and instance completion");
        require(withSpx("Profile.").items.contains("File")&&withSpx("Profile.").items.contains("Sections")&&withSpx("Dim Cfg As New Profile\nCfg.").items.contains("DeleteSection"),"dynamic SPX Profile global and instance completion");
        require(withSpx("Dim Cfg As New Profile\nCfg.AutoSave = ").items==QStringList({"False","True"}),"dynamic SPX Profile AutoSave assignment type");
        const QString profileSource="Dim Cfg As New Profile\nCfg.GetOrCreateLong";
        auto profileHelp=basic::helpAt({profileSource,{},{},profileSpxStub},0,profileSource.indexOf("GetOrCreateLong"));
        require(profileHelp.signature.startsWith("Function GetOrCreateLong(ByVal Secao As String, ByVal Chave As String, ByVal Padrao As Long) As Long")&&profileHelp.description.contains("Profile.spx"),"dynamic SPX Profile contextual help");
        const QString httpSource="Dim Consulta As New Http\nConsulta.GetResponseHeader";
        auto httpHelp=basic::helpAt({httpSource,{},{},httpSpxStub},0,httpSource.indexOf("GetResponseHeader"));
        require(httpHelp.signature.startsWith("Function GetResponseHeader(ByVal Nome As String) As String")&&httpHelp.description.contains("Http.spx"),"dynamic SPX Http contextual help");
        require(withSpx("FilterMode.Sm").items==QStringList({"Smooth","SmoothAngle"}),"dynamic SPX FilterMode enum completion");
        require(withSpx("Filter.").items.contains("Update")&&withSpx("MathExt.").items.contains("Triplo")&&withSpx("MotorUnico.").items.contains("Ligar"),"dynamic SPX Default, Module and Singleton completions");
        require(withSpx("Dim Eixo As Filter\nEixo.Mode = ").items.contains("FilterMode.Median"),"dynamic SPX Filter.Mode enum completion");
        require(withSpx("Dim Eixo As Filter\nSet Eixo = ").items.contains("Filter"),"dynamic SPX Default offered after Set =");
        const QString filterSource="Dim Eixo As New Filter\nEixo.Update(1)";
        const auto dynFilterHelp=basic::helpAt({filterSource,{},{},filterSpxStub},0,filterSource.indexOf("Update"));
        require(dynFilterHelp.signature.startsWith("Function Update(ByVal Valor As Double")&&dynFilterHelp.description.contains("Filter.spx")&&dynFilterHelp.notes.contains("Atualiza o filtro"),"dynamic SPX contextual help shows signature, doc comment and library name");
        require(complete("Timer.").items.contains("Execute")&&complete("Dim T As New Timer\nT.").items.contains("Elapsed"),"Timer member completion");
        require(complete("Dim T As New Timer\nT.LastR").items==QStringList{"LastReturn"}&&complete("Dim n As Long\nn = vbTimer").items==QStringList{"vbTimerCancel"},"Timer result and cancel constant completion");
        require(complete("Dim T As New Timer\nT.Execute = ").items==QStringList({"AddressOf","Nothing"}),"Timer callback assignment completion");
        require(complete("Dim W As New Thread\nW.P").items==QStringList({"Pause","Poll","Post"}),"Thread contextual members");
        require(complete("Dim W As New Thread\nW.Execute = ").items==QStringList({"AddressOf","Nothing"}),"Thread callback assignment completion");
        require(complete("Function Tarefa(ByVal X As Long) As Long\nWorker.").items==QStringList({"Cancelled","Receive","Reply"}),"current Worker members");
        const QString workerSource="Worker.Receive(Mensagem, 100)";
        require(basic::helpAt({workerSource,{}},0,workerSource.indexOf("Receive")).signature.contains("ByRef Texto As String"),"Worker Receive contextual help");
        require(complete("CreateTh").items.isEmpty()&&complete("ThreadRece").items.isEmpty(),"legacy Thread functions not suggested");
        require(complete("UDP.").items.contains("Receive")&&complete("Dim U As New UDP\nU.Target").items==QStringList({"TargetAddress","TargetPort"}),"UDP canonical name and named instance members");
        require(complete("Dim U As New UDP\nU.Listener = ").items==QStringList({"False","True"}),"UDP listener is Boolean");
        require(complete("Clipboard.").items==QStringList({"Clear","GetFormat","GetText","SavePicture","SetText"}),"Clipboard member completion");
        require(complete("Dim id As Long\nid = vbCFR").items==QStringList{"vbCFRTF"},"VB6 clipboard format completion");
        require(complete("Windows.Fi").items==QStringList({"Find","FindAll"}),"Windows search completion");
        require(complete("WindowState.").items==QStringList({"Hide","Maximize","Minimize","Restore","Show"}),"WindowState constants completion");
        const auto winMembers=complete("Windows.").items;
        require(winMembers.contains("SetBorderless")&&winMembers.contains("SetTopMost")&&winMembers.contains("GetClientRect")&&winMembers.contains("GetMonitorRect")&&winMembers.contains("SetState")&&winMembers.contains("SetOpacity")&&winMembers.contains("GetStyle")&&winMembers.contains("SetExStyle"),"Windows extended manipulation members");
        const QString windowsSource="Windows.Title()";
        require(basic::helpAt({windowsSource,{}},0,windowsSource.indexOf("Title")).signature=="Windows.Title(Optional Hwnd As Long) As String","Windows active title help");
        require(basic::helpAt({"Cor = RGB(255, 0, 128)",{}},0,6).title=="RGB","RGB contextual help");
        require(basic::helpAt({"With Split\nEnd With",{}},0,1).title=="With","With contextual help");
        const auto withFilterMembers=withSpx("With Filter\n    .").items;
        require(withFilterMembers.contains("Mode")&&withFilterMembers.contains("Update")&&withFilterMembers.contains("Reset"),"With dynamic SPX Filter leading dot completion");
        const auto withFilterValue=withSpx("With Filter\n    .Mode = ").items;
        require(withFilterValue.contains("FilterMode.Smooth"),"With dynamic SPX Filter value completion after =");
        const auto withMemoryMembers=complete("Dim App As New Process\nWith App\n    With .Memory\n        .").items;
        require(withMemoryMembers.contains("ReadInteger")&&withMemoryMembers.contains("WriteInteger"),"Nested With Process.Memory leading dot completion");
        const auto withChainedMemory=complete("Dim App As New Process\nWith App\n    .Memory.").items;
        require(withChainedMemory.contains("ReadString")&&withChainedMemory.contains("IsReadable"),"Chained leading dot completion inside With");
        const QString withHelpSource="With Split\n    .Text = \"a\"\nEnd With";
        require(basic::helpAt({withHelpSource,{}},0,withHelpSource.indexOf("Text")).title=="Split.Text","With leading dot contextual help");
        require(complete("Processes.").items==QStringList({"CommandLine","CpuTimeMs","CreatedAt","Exists","Find","Kill","List","Memory","Name","ParentName","ParentPath","ParentPid","Path","SessionId","SystemAffinity","Threads","User"}),"Processes inventory members");
        require(complete("ProcessAccess.").items==QStringList({"Control","MemoryRead","MemoryWrite","Observe"}),"process access modes");
        require(complete("System.").items.contains("Affinity")&&complete("System.").items.contains("ProcessId"),"current-process properties");
        require(complete("MemoryKind.").items==QStringList({"Commit","Private","Shared","Working"}),"Processes memory kinds");
        const QString memorySource="Processes.Memory(31)";
        require(basic::helpAt({memorySource,{}},0,memorySource.indexOf("Memory")).signature.contains("MemoryKind.Working"),"Processes memory default in help");
        require(complete("Dim App As New Process\nApp.").items.contains("Open")&&complete("Process.").items.contains("Running"),"Process instance and default members");
        require(withSpx("Dim B As New Mad").items==QStringList{"Madgwick"}&&withSpx("Mahony.K").items==QStringList({"Ki","Kp"}),"dynamic SPX orientation types and Mahony gains in completion");
        const auto fusion=withSpx("Dim B As New Madgwick\nB.").items;
        require(fusion.contains("Beta")&&fusion.contains("Update")&&fusion.contains("Yaw")&&!fusion.contains("Kp"),"dynamic SPX named Madgwick completion");
        const QString fusionSource="Dim B As New Madgwick\nB.Update(0, 0, 0, 0, 0, 1, 10)";
        auto fusionHelp=basic::helpAt({fusionSource,{},{},fusionSpxStub},0,fusionSource.indexOf("Update"));
        require(fusionHelp.signature.contains("Sub Update(")&&fusionHelp.description.contains("Madgwick.spx"),"dynamic SPX orientation help");
        const auto processRoot=complete("Dim App As New Process\nApp.").items;
        require(processRoot.contains("LaunchAccess")&&processRoot.contains("Memory")&&!processRoot.contains("Debug")&&!processRoot.contains("PointerSize"),"Process tree keeps branch leaves out of root completion");
        const auto memoryMembers=complete("Process.Memory.").items;
        require(memoryMembers.contains("PointerSize")&&memoryMembers.contains("ModuleBase")&&memoryMembers.contains("ModuleSize")&&
                memoryMembers.contains("ResolvePointer")&&memoryMembers.contains("IsReadable")&&memoryMembers.contains("ReadString")&&
                memoryMembers.contains("ReadInteger")&&memoryMembers.contains("WriteInteger")&&memoryMembers.contains("ReadFloat")&&memoryMembers.contains("WriteFloat")&&
                memoryMembers.contains("ReadArray")&&memoryMembers.contains("WriteArray")&&memoryMembers.contains("ReadType")&&memoryMembers.contains("WriteType")&&
                !memoryMembers.contains("WriteString")&&
                complete("Dim App As New Process\nApp . Memory . Po").items==QStringList{"PointerSize"},"Process memory has separate completion");
        require(complete("Dim App As New Process\nApp.LaunchAccess = ").items==QStringList({"ProcessAccess.Control","ProcessAccess.MemoryRead","ProcessAccess.MemoryWrite","ProcessAccess.Observe"}),"LaunchAccess proposes access modes");
        const QString processMemorySource="Dim App As New Process\nApp.Memory.PointerSize";
        require(basic::helpAt({processMemorySource,{}},0,processMemorySource.indexOf("PointerSize")).signature=="App.Memory.PointerSize As Long","Process branch contextual help uses named receiver");
        const QString rootObject="Class Container\nPublic:\n    App As Process\nEnd Class\n";
        const QString nestedProcess="Raiz.App.Memory.";
        require(basic::completions({nestedProcess,{},"Public Raiz As New Container\n",rootObject},0,nestedProcess.size()).items.contains("ReadInteger"),"Process branch follows a typed class member");
        const QString processSource="Dim App As New Process\nApp.Start(Args())";
        require(basic::helpAt({processSource,{}},0,processSource.indexOf("Start")).signature=="App.Start(Optional Argumentos() As String) As Long","Process instance Start contextual help");
        require(complete("Controls.").items==QStringList({"ClassName","Click","FindById","GetText","Id","List","SetText"}),"Controls member completion");
        const QString controlsSource="Controls.FindById(Janela, 101)";
        require(basic::helpAt({controlsSource,{}},0,controlsSource.indexOf("FindById")).signature.contains("Janela As Long, Id As Long"),"Controls contextual help");
        const QString timerSource="Dim T As New Timer\nT.Execute";
        require(basic::helpAt({timerSource,{}},0,timerSource.indexOf("Execute")).signature=="T.Execute = AddressOf Rotina","Timer context help on named instance");
        {
            const QString branch="Class Ramo\nPrivate:\n    interno As Folha\nPublic:\n    Property Get FolhaAtual() As Folha\n        Return interno\n    End Property\n    Property Set FolhaAtual(ByVal item As Folha)\n        Set interno = item\n    End Property\nEnd Class\n";
            const QString tree="Class Arvore\nPrivate:\n    Secreto As Ramo\nPublic:\n    No As Ramo\n    Sub Initialize()\n    End Sub\nEnd Class\n";
            QString leaf="Class Folha\nPrivate:\n    Oculto As Long\nPublic:\n    Sub Escrever()\n        This.\n    End Sub\nEnd Class\n";
            const auto startup=QString("Public Raiz As New Arvore\n");
            const auto loop=QString("Raiz.No.FolhaAtual.es");
            require(basic::completions({loop,{},startup,branch,tree,leaf},0,loop.size()).items==QStringList{"Escrever"},"chained property resolves to the leaf class across files");
            auto checkChain=[&](QString text){return basic::completions({text,{},startup,branch,tree,leaf},0,text.size()).items;};
            require(checkChain("Raiz.")==QStringList{"No"},"private fields and lifecycle methods omitted");
            require(checkChain("Raiz.No.")==QStringList{"FolhaAtual"},"Get/Set displayed once and private field hidden");
            require(checkChain("Raiz.Secreto.FolhaAtual.").isEmpty(),"private intermediate receiver cannot expose a public descendant");
            require(checkChain("Dim copia As Folha\ncopia.")==QStringList{"Escrever"},"unbound typed reference completion");
            require(checkChain("Dim copia As New Fol")==QStringList{"Folha"},"class type offered after As New");
            require(basic::completions({loop,{},startup,branch,tree,leaf},5,leaf.indexOf("This.")+5).items.contains("Oculto"),"This exposes private member within declaring class");
            require(checkChain("Set Raiz.No.FolhaAtual = ").contains("Nothing"),"Set proposes Nothing");
        }
        require(complete("Dim Campos As New Split\nCampos.").items.contains("Token"),"declared Split instance members");
        require(complete("Dim Campos As New Split\nCampos.Compare = ").items.contains("vbBinaryCompare"),"named Split comparison assignment type");
        auto namedSplitHelp=basic::helpAt({"Dim Campos As New Split\nCampos.Token",{}},0,32);require(namedSplitHelp.signature=="Campos.Token(indice As Long) As String","named Split method help");
        require(withSpx("Dim Busca As New Regex\nBusca.").items.contains("Search"),"dynamic SPX named Regex completion");
        require(withSpx("Dim Busca As Regex\nBusca.IgnoreCase = ").items==QStringList({"False","True"}),"dynamic SPX named Regex assignment type");
        require(withSpx("Dim Busca As ").items.contains("Regex"),"dynamic SPX Regex reference type");
        require(!withSpx("Declare Sub F Lib \"x\" (p As ").items.contains("Regex"),"Regex excluded from native ABI");
        QString namedRegex="Dim Busca As New Regex\nBusca . Search";auto namedRegexHelp=basic::helpAt({namedRegex,{},{},regexSpxStub},0,namedRegex.indexOf("Search")+1);require(namedRegexHelp.signature.startsWith("Function Search(ByVal Padrao As String) As Boolean")&&namedRegexHelp.description.contains("Regex.spx"),"dynamic SPX named Regex method help with whitespace");
        QString scopedRegex="Sub F(ByVal Busca As Regex)\nBusca.\nEnd Sub\n";require(basic::completions({"Dim Busca As New Split\n",scopedRegex,{},regexSpxStub},1,scopedRegex.indexOf("Busca.\n")+6).items.contains("Search"),"dynamic SPX Regex parameter shadows Split global");
        require(complete("Declare Function F Lib \"x\" () As ").items.contains("Date"),"Date native double ABI type");
        require(complete("Function F(ByVal X As ").items.contains("Any"),"BASIC Any parameter completion");
        for(const QString& result:{QString("Long()"),QString("Long(1 To Last)")}){
            const QString signature="Function Build(ByVal N As Long) As "+result;
            auto topic=basic::helpAt({"Dim A() As Long\nA = Build(3)","Const Last As Long = 99\n"+signature+"\nEnd Function\n"},0,21);
            require(topic.signature==signature&&topic.description.contains("Call Nome(...)"),"hover shows array return signature and explicit recursive call");
        }
        require(basic::helpAt({"Format",{}},0,2).signature=="Format(valor As Any, mascara As String) As String","Format help");
        require(complete("Dim C As ").items.contains("Currency"),"Currency type completion");
        require(basic::helpAt({"Currency",{}},0,2).description.contains("10000"),"Currency fixed scale help");
        require(basic::helpAt({"ReDim",{}},0,2).signature.contains("Preserve"),"ReDim help");
        require(basic::helpAt({"Each",{}},0,1).signature.contains("For Each"),"For Each help");
        auto loopDecl=basic::declarationList({"Dim A() As Double\nFor Each Valor As Double In A\nDebug.Print(Valor)\nNext\n",{}});bool eachDeclared=false;for(const auto& d:loopDecl)if(d.name=="Valor"&&d.type=="double")eachDeclared=true;require(eachDeclared,"inline For Each declaration/type navigation");
        auto dateHelp=basic::helpAt({"DateTime",{}},0,2);require(dateHelp.signature=="DateTime(texto As String, ordem As Long) As Date"&&dateHelp.description.contains("31/02"),"DateTime explicit order and validation help");
        require(basic::helpAt({"vbYearFirst",{}},0,3).description.contains("ano/mes/dia"),"date order constant help");
        auto valHelp=basic::helpAt({"Val",{}},0,1);require(valHelp.signature=="Val(texto As String) As Double"&&valHelp.description.contains("primeiro numero"),"Val documented extraction and Double result");
        auto castHelp=basic::helpAt({"(Double)Texto",{}},0,2);require(castHelp.description.contains("numero decimal completo"),"numeric cast String help");
        auto regexItems=withSpx("Regex.").items;require(regexItems.contains("Text")&&regexItems.contains("IgnoreCase")&&regexItems.contains("Matches")&&regexItems.contains("Search")&&regexItems.contains("Reset")&&!regexItems.contains("Mode"),"dynamic SPX Regex object members without Mode");
        require(withSpx("Regex.Text = ").items.contains("vbNullChar")&&withSpx("Regex.IgnoreCase = ").items==QStringList({"False","True"}),"dynamic SPX Regex property assignment types");
        auto regexHelp=basic::helpAt({"Regex.Search",{},{},regexSpxStub},0,8);require(regexHelp.signature.startsWith("Function Search(ByVal Padrao As String) As Boolean")&&!regexHelp.description.isEmpty(),"dynamic SPX Regex method signature/help");
        require(!basic::helpAt({"Regex.Mode",{},{},regexSpxStub},0,8).valid(),"no Regex Mode help");
        require(complete("System.").items.contains("DeltaTimer"),"system members");require(complete("Err.").items.contains("LastDllError"),"error members");require(complete("Debug.").items==QStringList{"Print"},"debug print name only");require(complete("Joystick.Button12").items.contains("Button128"),"Joystick numbered button members");
        require(complete("Dim x As ").items.contains("Short")&&complete("Dim x As ").items.contains("Date")&&!complete("Dim x As ").items.contains("Any"),"only implemented value types");
        require(complete("Dim x As P","Type Packet\nTag As Byte\nEnd Type\n").items==QStringList({"Packet","Process"}),"user Type completion");
        require(complete("Declare Sub F Lib \"x\" (p As ").items.contains("Any"),"native Any context");require(complete("Declare Sub F Lib \"x\" _\n    (p As ").items.contains("Any"),"native continuation types");
        require(complete("Dim flag As Boolean\nflag = ").items==QStringList({"False","True"}),"boolean assignment values");require(complete("Keyboard.A = ").items==QStringList({"False","True"}),"boolean output predefined values");
        require(complete("Dim x As Double\nx = ").items.contains("PI")&&!complete("Dim x As Double\nx = ").items.contains("True"),"numeric predefined values");
        require(complete("Dim s As String\ns = ").items.contains("vbCrLf")&&!complete("Dim s As String\ns = ").items.contains("True"),"string predefined values");
        require(complete("Const FLAG As Boolean = True\nDim v As Boolean\nv = ").items.contains("FLAG"),"user constants");
        require(!complete("Declare Sub F Lib \"x\" (ByVal p As ").items.contains("Any"),"Any not offered ByVal");
        require(!complete("Declare Function F Lib \"x\" () As ").items.contains("Any"),"Any not offered as native return");
        require(complete("Dim x As\n").items.isEmpty()&&complete("Dim b As Boolean\nb =\n").items.isEmpty(),"triggers do not cross line boundaries");
        require(complete("Dim s As String\ns = \"finished\" ").items.isEmpty(),"completed literal is not an empty assignment");
        require(complete("Dim s As String\ns.").items.isEmpty(),"String has no dot members");
        require(complete("Dim s(2) As String\ns(0).").items.isEmpty(),"String array element has no dot members");
        require(!basic::helpAt({"Dim s As String\ns.Length",{}},0,20).valid(),"removed String property has no help");
        require(complete("Dim a(3) As Integer\na.").items==QStringList({"Length","LowerBound","UpperBound"}),"array properties");
        QString types="Type Point\nX As Double\nY As Double\nEnd Type\nType Packet\nPosition As Point\nItems(1) As Point\nEnd Type\n";
        require(complete("Dim p As Packet\np.",types).items==QStringList({"Items","Position"}),"record members");
        require(complete("Dim p As Packet\np.Position.",types).items==QStringList({"X","Y"}),"nested record members");
        require(complete("Dim a(2) As Packet\na(1).Position.",types).items==QStringList({"X","Y"}),"record array element members");
        QString local="Sub F(ByVal p As Point)\np.\nEnd Sub\n";auto pos=local.indexOf("p.\n")+2;
        require(basic::completions({"Dim p As Packet\n",types+local},1,types.size()+pos).items==QStringList({"X","Y"}),"local parameter shadows global");
        require(complete("// Keyboard.").items.isEmpty()&&complete("/*\nKeyboard.").items.isEmpty(),"comments opaque");require(complete("Dim s As String = \"Keyboard.").items.isEmpty(),"strings opaque");require(complete("s = \"a\"\"As ").items.isEmpty(),"doubled quotes opaque");
        require(complete("Sm").items.isEmpty()&&complete("foo(").items.isEmpty(),"no ordinary-word or parenthesis trigger");
        auto replacement=basic::completions({"Keyboard.Spxce",{}},0,11);require(replacement.items.contains("Space")&&replacement.start==9&&replacement.length==5,"replace entire partial token");
        QString routine="// Dobra o argumento.\nFunction Dobro(ByVal n As Long, Optional fator As Long = 2) As Long\nReturn n * fator\nEnd Function\nDeclare Unicode Function N Lib \"x.dll\" _\nAlias \"NameW\" (ByRef texto As String, ByVal n As Integer) As Integer\n";
        auto help=basic::helpAt({"Dim x As Long = Dobro(3)\n",routine},0,16);require(help.title=="Dobro"&&help.signature.contains("Optional fator As Long = 2")&&help.description.contains("Dobra o argumento"),"user signature comments and optional");
        help=basic::helpAt({"N()",routine},0,0);require(help.signature.contains("Alias \"NameW\"")&&help.signature.contains("ByRef texto As String")&&!help.signature.contains('_'),"continued Declare signature");
        help=basic::helpAt({"Dim p As Packet\np.Position.X = 1",types},0,27);require(help.title=="X"&&help.declaration.owner=="point","field contextual help");
        for(const auto& name:QStringList{"Thread","Thread.Start","Map","InStr","Declare","If","Integer","System.FPS","Err.LastDllError","HID","HID.Open","HID.Close","HID.Read","HID.Write","HID.GetFeature","HID.SetFeature","HID.Devices","HID.Name","HID.Manufacturer","HID.SerialNumber","HID.VID","HID.PID","HID.UsagePage","HID.Usage","HID.Path","HID.Access","HID.QueueReports","HID.IsOpen","HID.Connected","HID.Error","HID.Available","HID.Pending","HID.InputReportLength","HID.OutputReportLength","HID.FeatureReportLength","Serial","Serial.Open","Serial.Close","Serial.Read","Serial.Write","Serial.ReadText","Serial.Ports","Serial.PortDescription","Serial.PortId","Serial.Port","Serial.Baud","Serial.DataBits","Serial.Parity","Serial.StopBits","Serial.FlowControl","Serial.Dtr","Serial.Rts","Serial.IsOpen","Serial.Connected","Serial.Error","Serial.Available","Serial.Pending"}){
            help=basic::helpAt({name,{}},0,name.size()-1);require(help.valid()&&!help.signature.isEmpty()&&!help.description.isEmpty(),qPrintable("builtin/keyword documentation: "+name));
        }
        auto characterHelp=basic::helpAt({"Dim Texto As String\nTexto(1)",{}},0,23);require(characterHelp.signature.contains("Texto(indice As Long) As String")&&characterHelp.description.contains("base 1"),"String index help describes one-unit access");
        require(characterHelp.description.contains("Escrita")&&characterHelp.description.contains("exatamente uma unidade"),"String indexed write help");
        require(complete("Dim Texto As String\nTexto(1) = ").items.contains("vbNullChar"),"String indexed write assignment completion");
        require(!basic::helpAt({"// Smooth",{}},0,5).valid()&&!basic::helpAt({"\"Smooth\"",{}},0,3).valid(),"no help inside comments or literals");
        help=basic::helpAt({"Dim s As String",{}},0,12);require(help.signature=="String"&&help.description.contains("ANSI")&&help.description.contains("Unicode")&&help.description.contains("DWORD"),"String storage type context rather than repeat function");
        help=basic::helpAt({"Dim nomes(1) As String * 10",{}},0,19);
        require(help.signature=="String * N"&&help.description.contains("terminador protegido"),"fixed String declaration help describes its layout");
        const QString enumSource="Enum Modo\n    Manual\n    Automatico = 10\nEnd Enum\n";
        require(complete(enumSource+"Dim n As Byte\nn = Modo.").items.contains("Automatico"),"Enum qualifier completes its members");
        require(complete(enumSource+"Dim n As Integer\nn = ").items.contains("Modo.Manual"),"numeric assignment completes qualified Enum members");
        const auto enumUse=enumSource+"Dim n As Long = Modo.Automatico\n";
        const int enumPosition=int(enumUse.lastIndexOf("Automatico"))+2;
        help=basic::helpAt({enumUse,{}},0,enumPosition);
        require(help.signature=="Modo.Automatico As Long"&&help.declaration.line==3,"Enum help and navigation resolve to member declaration");
        const QString moduleEnum="Module Opcoes\nEnum Modo\n    Manual\nEnd Enum\nEnd Module\n";
        require(complete(moduleEnum+"Dim n As Long\nn = Opcoes.Modo.").items.contains("Manual"),"module-qualified Enum completion");
        require(complete("Const MASK = 0xFF\nDim n As Long\nn = ").items.contains("MASK"),"hex constant inferred as Long for assignment completion");
        require(complete("Const BITS = 0b1\nDim n As Long\nn = ").items.contains("BITS"),"binary constant inferred as Long for assignment completion");
        auto hexHelp=basic::helpAt({"0xFF",{}},0,2);require(hexHelp.signature=="0xFF As Long"&&hexHelp.description.contains("255"),"hex literal contextual help");
        auto binaryHelp=basic::helpAt({"0b1",{}},0,2);require(binaryHelp.signature=="0b00000001 As Long"&&binaryHelp.description.contains("1"),"binary literal grouping in help");
        require(basic::helpAt({"0xFFFFFFFFFFFFFFFF",{}},0,3).description.contains("-1"),"64-bit mask signed value in static help");
        require(!basic::helpAt({"\"0xFF\"",{}},0,3).valid()&&!basic::helpAt({"// 0b1",{}},0,4).valid(),"numeric-looking strings/comments remain opaque to help");
        QString unicode="// ação 😀\nKeyboard.Space";auto ref=basic::referenceAt(unicode,unicode.indexOf("Space"));require(ref.expression=="Keyboard.Space"&&ref.start==unicode.indexOf("Space"),"UTF16 reference offsets");
        QWidget window;auto layout=new QVBoxLayout(&window);auto editor=new CodeEditor;layout->addWidget(editor);window.resize(700,400);
        QString functions;auto sources=[&]{return QStringList{editor->toPlainText(),functions};};editor->setFormattingContext(sources,0);
        QString clicked;int hovers=0;
        new EditorAssistance(editor,0,sources,[&](const basic::HelpTopic& topic,bool detailed){if(!detailed)++hovers;return detailed?topic.html():topic.signature.toHtmlEscaped();},[&](const basic::HelpTopic& topic){clicked=topic.title;});
        window.show();window.raise();window.activateWindow();editor->setFocus();wait(30);
        auto popup=editor->findChild<QListWidget*>("completionList");
        auto set=[&](QString text){editor->setPlainText(text);editor->moveCursor(QTextCursor::End);editor->setFocus();QCoreApplication::processEvents();};
        auto select=[&](QString name){int row=-1;for(int i=0;i<popup->count();++i)if(popup->item(i)->text()==name){row=i;break;}require(row>=0,"completion item exists");for(int i=0;i<=row;++i)key(editor,Qt::Key_Down);require(popup->currentItem()&&popup->currentItem()->text()==name,"arrows select without changing text");};
        for(int accept:{Qt::Key_Tab,Qt::Key_Space,Qt::Key_Return}){
            set("Keyboard");key(editor,Qt::Key_Period,".");require(popup->isVisible()&&popup->currentRow()==-1,"popup shown without accidental default acceptance");
            select("Space");key(editor,accept,accept==Qt::Key_Space?" ":accept==Qt::Key_Return?"\r":"\t");
            require(editor->toPlainText()==QString("Keyboard.Space")+(accept==Qt::Key_Space?" ":accept==Qt::Key_Return?"\n":""),"Enter newline Space space Tab name only");
            require(!popup->isVisible(),"completion dismissed after commit");editor->undo();require(editor->toPlainText()=="Keyboard.","completion plus delimiter is one Undo");
        }
        set("Debug");key(editor,Qt::Key_Period,".");select("Print");key(editor,Qt::Key_Tab,"\t");require(editor->toPlainText()=="Debug.Print","never insert parentheses");
        set("Dim b As");key(editor,Qt::Key_Space," ");require(popup->isVisible(),"As whitespace trigger");select("Boolean");key(editor,Qt::Key_Tab,"\t");require(editor->toPlainText()=="Dim b As Boolean","type keyboard acceptance");
        set("Dim b As Boolean\nb ");key(editor,Qt::Key_Equal,"=");require(popup->isVisible(),"assignment trigger");key(editor,Qt::Key_Space," ");require(editor->toPlainText().endsWith("b = "),"unselected list preserves normal separator");select("True");key(editor,Qt::Key_Tab,"\t");require(editor->toPlainText().endsWith("b = True"),"boolean keyboard acceptance");
        set("Keyboard");key(editor,Qt::Key_Period,".");key(editor,Qt::Key_Escape);require(!popup->isVisible()&&editor->toPlainText()=="Keyboard.","Escape dismisses without insertion");
        set("// Keyboard");key(editor,Qt::Key_Period,".");require(!popup->isVisible(),"editor suppresses comment completion");
        set("Keyboard");editor->setReadOnly(true);key(editor,Qt::Key_Period,".");require(!popup->isVisible()&&editor->toPlainText()=="Keyboard","read-only editor");editor->setReadOnly(false);
        set("Dim S As New Split\nS.Token(1)");auto cursor=editor->textCursor();cursor.setPosition(editor->toPlainText().indexOf("Token")+2);editor->setTextCursor(cursor);QPoint point=editor->cursorRect().center();
        auto move=[&](QPoint p){QMouseEvent mouse(QEvent::MouseMove,QPointF(p),QPointF(editor->viewport()->mapToGlobal(p)),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QCoreApplication::sendEvent(editor->viewport(),&mouse);};
        move(point);QHelpEvent immediate(QEvent::ToolTip,point,editor->viewport()->mapToGlobal(point));QCoreApplication::sendEvent(editor->viewport(),&immediate);wait(650);require(hovers==0,"no immediate native tooltip");move(point+QPoint(1,0));wait(650);require(hovers==0,"movement resets one-second timer");wait(450);require(hovers==1,"stationary one-second tooltip");
        QMouseEvent click(QEvent::MouseButtonPress,QPointF(point),QPointF(editor->viewport()->mapToGlobal(point)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(editor->viewport(),&click);require(clicked=="S.Token","click drives contextual help");
        for(int lifetime=0;lifetime<8;++lifetime){
        auto transient=new CodeEditor;transient->resize(420,180);transient->show();
        auto source=[transient]{return QStringList{transient->toPlainText(),QString()};};
        QPointer<QObject> observer=new EditorAssistance(transient,0,source,[](const basic::HelpTopic& topic,bool){return topic.html();},[](const basic::HelpTopic&){});
        transient->setFormattingContext(source,0);transient->setFocus();transient->insertSnippet("If ${1:True} Then\n    ${2:// body}\nEndIf\n");
        transient->setPlainText("Split");transient->moveCursor(QTextCursor::End);key(transient,Qt::Key_Period,".");
        delete transient;QCoreApplication::processEvents();require(observer.isNull(),"visible editor teardown cancels queued assistance/snippet work before viewport destruction");
    }
    {
        auto wii=basic::completions({"Wiimote."},0,8);require(wii.items.contains("A")&&wii.items.contains("AccelX")&&wii.items.contains("Dot1X")&&wii.items.contains("Nunchuk")&&wii.items.contains("MotionPlus")&&wii.items.contains("SetIRSensitivity")&&wii.items.contains("ForceRestart")&&wii.items.contains("ReadEEPROM")&&wii.items.contains("WriteRegister"),"Wiimote member completion");
        auto nun=basic::completions({"Wiimote.Nunchuk."},0,16);require(nun.items.contains("JoyX")&&nun.items.contains("JoyY")&&nun.items.contains("AccelX")&&nun.items.contains("C")&&nun.items.contains("Z"),"Wiimote.Nunchuk sub-object completion");
        auto mp=basic::completions({"Wiimote.MotionPlus."},0,19);require(mp.items.contains("Yaw")&&mp.items.contains("Roll")&&mp.items.contains("Pitch")&&mp.items.contains("YawSlow")&&mp.items.contains("RollSlow")&&mp.items.contains("PitchSlow"),"Wiimote.MotionPlus sub-object completion");
        auto rumble=basic::completions({"Wiimote.Rumble = "},0,17);require(rumble.items.contains("True")&&rumble.items.contains("False"),"Wiimote.Rumble boolean assignment completion");
        auto nunHelp=basic::helpAt({"Wiimote.Nunchuk.JoyX"},0,19);require(nunHelp.title=="Wiimote.Nunchuk.JoyX"&&nunHelp.signature.contains("As Long"),"Wiimote.Nunchuk.JoyX contextual help");
        auto eeHelp=basic::helpAt({"Wiimote.ReadEEPROM"},0,12);require(eeHelp.title=="Wiimote.ReadEEPROM"&&eeHelp.signature.contains("As Long"),"Wiimote.ReadEEPROM contextual help");
        auto instance=basic::completions({"Dim Remote As New Wiimote\nRemote."},0,33);
        require(instance.items.contains("Attach")&&instance.items.contains("Attached"),"Wiimote instance completion");
        auto instanceChild=basic::completions({"Dim Remote As New Wiimote\nRemote.Nunchuk."},0,41);
        require(instanceChild.items.contains("JoyX"),"Wiimote instance Nunchuk completion");
        auto instanceHelp=basic::helpAt({"Dim Remote As New Wiimote\nRemote.MotionPlus.Yaw"},0,46);
        require(instanceHelp.title=="Remote.MotionPlus.Yaw","Wiimote instance MotionPlus help");
        const QString guiInit="Public Overlay As New Gui\n";
        const QString guiDoc="With Overlay\n    .\nEnd With\nWith Overlay.Create\n    .\nEnd With\nWith Overlay.Label(\"Hud\")\n    .\n    .Align = \nEnd With\nOverlay.Canvas(\"G\").\n";
        auto guiNew=basic::completions({"Dim O As New "},0,13);require(guiNew.items.contains("Gui"),"As New suggests Gui");
        auto guiMembers=basic::completions({guiDoc,"",guiInit},0,guiDoc.indexOf("    .\n")+5);
        require(guiMembers.items.contains("Borderless")&&guiMembers.items.contains("Center")&&guiMembers.items.contains("Anchor")&&guiMembers.items.contains("Create")&&guiMembers.items.contains("ComboBox")&&guiMembers.items.contains("Frame")&&guiMembers.items.contains("ListBox")&&guiMembers.items.contains("Radio"),"With Overlay member completion");
        auto guiAnchorMembers=basic::completions({"GuiAnchor."},0,10);
        require(guiAnchorMembers.items.contains("TopLeft")&&guiAnchorMembers.items.contains("Center")&&guiAnchorMembers.items.contains("BottomRight")&&guiAnchorMembers.items.size()==9,"GuiAnchor 9-quadrant completion");
        auto guiCreate=basic::completions({guiDoc,"",guiInit},0,guiDoc.indexOf("With Overlay.Create\n    .")+25);
        require(guiCreate.items.contains("Label")&&guiCreate.items.contains("Frame")&&guiCreate.items.contains("ComboBox")&&guiCreate.items.contains("ListBox")&&guiCreate.items.contains("Radio")&&!guiCreate.items.contains("Borderless"),"With Overlay.Create factory completion");
        auto guiLbl=basic::completions({guiDoc,"",guiInit},0,guiDoc.indexOf("With Overlay.Label(\"Hud\")\n    .")+31);
        require(guiLbl.items.contains("Caption")&&guiLbl.items.contains("Align")&&guiLbl.items.contains("Tooltip")&&guiLbl.items.contains("Focus")&&guiLbl.items.contains("Focused")&&guiLbl.items.contains("Hover"),"With Overlay.Label member completion");
        auto guiAlignVal=basic::completions({guiDoc,"",guiInit},0,guiDoc.indexOf(".Align = ")+9);
        require(guiAlignVal.items.contains("GuiAlign.Left")&&guiAlignVal.items.contains("GuiAlign.Center")&&guiAlignVal.items.contains("GuiAlign.Right"),"Label.Align value completion suggests GuiAlign.*");
        auto guiCanvas=basic::completions({guiDoc,"",guiInit},0,guiDoc.indexOf("Overlay.Canvas(\"G\").")+20);
        require(guiCanvas.items.contains("Line")&&guiCanvas.items.contains("DrawImage")&&guiCanvas.items.contains("MouseX")&&guiCanvas.items.contains("MouseClicked")&&guiCanvas.items.contains("MouseRightClicked")&&guiCanvas.items.contains("Present"),"Postfix Overlay.Canvas() member completion");
        auto guiCmb=basic::completions({"Overlay.ComboBox(\"C\").","",guiInit},0,22);
        require(guiCmb.items.contains("AddItem")&&guiCmb.items.contains("SetItems")&&guiCmb.items.contains("SelectedIndex")&&guiCmb.items.contains("SelectedText")&&guiCmb.items.contains("Changed"),"Postfix Overlay.ComboBox() member completion");
        auto guiTxt=basic::completions({"Overlay.TextBox(\"T\").","",guiInit},0,21);
        require(guiTxt.items.contains("Password")&&guiTxt.items.contains("AppendLine")&&guiTxt.items.contains("ReadOnly")&&guiTxt.items.contains("MultiLine"),"Postfix Overlay.TextBox() member completion");
        auto guiHelp=basic::helpAt({"Overlay.Canvas(\"G\").Present()\n","",guiInit},0,22);
        require(guiHelp.title.contains("Present")&&guiHelp.description.contains("flicker"),"Contextual help for Overlay.Canvas().Present");
        auto dlgMembers=basic::completions({"Dialog."},0,7);
        require(dlgMembers.items.contains("Message")&&dlgMembers.items.contains("OpenFile")&&dlgMembers.items.contains("Input")&&dlgMembers.items.contains("StartInput")&&dlgMembers.items.contains("SetItems")&&dlgMembers.items.contains("AddItem")&&dlgMembers.items.contains("RawText"),"Dialog member completion");
        auto dlgMode=basic::completions({"Dialog.InputMode = "},0,19);
        require(dlgMode.items.contains("DialogInputMode.Combo")&&dlgMode.items.contains("DialogInputMode.List"),"Dialog.InputMode suggests DialogInputMode.*");
        auto dlgVal=basic::completions({"Dialog.Validation = "},0,20);
        require(dlgVal.items.contains("DialogValidation.Date")&&dlgVal.items.contains("DialogValidation.Number"),"Dialog.Validation suggests DialogValidation.*");
        auto dlgHelp=basic::helpAt({"Dialog.Input"},0,9);require(dlgHelp.title=="Dialog.Input"&&dlgHelp.description.contains("InputBox"),"Contextual help for Dialog.Input");
        basic::DirectiveContext dirCtx;
        dirCtx.includes={{"Hud.spi","[Projeto]","C:\\Proj\\Hud.spi"},{"Utils.spi","[Projeto/Include]","C:\\Proj\\Include\\Utils.spi"},{"Base.spi","[Global]","C:\\App\\Include\\Base.spi"}};
        dirCtx.libraries={{"Custom.spx","[Projeto]","C:\\Proj\\Custom.spx"},{"Filter.spx","[Global]","C:\\App\\Library\\Filter.spx"}};
        auto incComp=basic::completions({"","","#Include \""},2,10,dirCtx);
        require(incComp.items==QStringList({"Base.spi","Hud.spi","Utils.spi"})&&incComp.displayItems.contains("Hud.spi  [Projeto]")&&incComp.displayItems.contains("Utils.spi  [Projeto/Include]")&&incComp.displayItems.contains("Base.spi  [Global]"),"#Include directive completion in Initialization with origins");
        auto incFiltered=basic::completions({"","","#Include \"Hu\""},2,12,dirCtx);
        require(incFiltered.items==QStringList({"Hud.spi"})&&incFiltered.start==10&&incFiltered.length==2,"#Include partial prefix completion preserves closing quote");
        auto libComp=basic::completions({"","","#Library \"F"},2,11,dirCtx);
        require(libComp.items==QStringList({"Filter.spx"})&&libComp.displayItems==QStringList({"Filter.spx  [Global]"}),"#Library directive completion in Initialization");
        auto incNotInLoop=basic::completions({"#Include \"","",""},0,10,dirCtx);
        require(incNotInLoop.items.isEmpty(),"#Include completion only activates in Initialization tab");
        auto incHelp=basic::helpAt({"","","#Include \"Hud.spi\""},2,13,dirCtx);
        require(incHelp.title=="#Include Hud.spi"&&incHelp.signature.contains("[Projeto]")&&incHelp.signature.contains("Hud.spi"),"#Include contextual help shows resolved origin and path");
        basic::DirectiveContext unsavedCtx;unsavedCtx.unsavedProject=true;
        auto missingHelp=basic::helpAt({"","","#Include \"Falta.spi\""},2,13,unsavedCtx);
        require(missingHelp.signature.contains("não encontrado")&&missingHelp.description.contains("não salvo"),"missing #Include help mentions unsaved project");
        auto kbComp=basic::completions({"Keyboard.B"},0,10);
        require(kbComp.items.contains("Block")&&kbComp.items.contains("BlockAll")&&kbComp.items.contains("BlockedKeys"),"Keyboard completion includes Block, BlockAll and BlockedKeys");
        auto kbHelp=basic::helpAt({"Keyboard.Block(\"A\")"},0,11);
        require(kbHelp.title=="Keyboard.Block"&&kbHelp.description.contains("F12"),"Contextual help for Keyboard.Block mentions F12 safety");
        auto sysVerComp=basic::completions({"System.V"},0,8);
        require(sysVerComp.items.contains("Version"),"System completion includes Version");
        auto sysVerHelp=basic::helpAt({"System.Version"},0,10);
        require(sysVerHelp.title=="System.Version"&&sysVerHelp.signature.contains("String"),"Contextual help for System.Version shows String");
        auto btComp=basic::completions({"Bluetooth.P"},0,11);
        require(btComp.items.contains("PairWiimote")&&btComp.items.contains("Pair"),"Bluetooth completion includes PairWiimote and Pair");
        auto btHelp=basic::helpAt({"Bluetooth.PairWiimote(\"Auto\")"},0,13);
        require(btHelp.title=="Bluetooth.PairWiimote"&&btHelp.description.contains("SYNC"),"Contextual help for Bluetooth.PairWiimote mentions SYNC");
    }
    std::cout<<"PASS: "<<checks<<" IDE assistance checks (triggers, scope/Type/arrays, predefined values, keyboard/Undo, no parentheses, hover delay and click help)\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<"\n";return 1;}
}
