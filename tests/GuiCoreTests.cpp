#include "Core/GuiService.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolveNone(const std::string&,pie::PropertyInfo&){return false;}

struct MockWindow final : public pie::GuiWindowHandle {
    std::shared_ptr<pie::GuiObject> owner;
    int64_t handleId=0;
    bool shown=false,closed=false;
    int syncWindowCount=0,syncGeometryCount=0,presentCount=0,textCount=0;
    uint32_t lastFocusedId=0;
    std::string lastText;

    MockWindow(std::shared_ptr<pie::GuiObject> o,int64_t id):owner(std::move(o)),handleId(id){}
    int64_t hwnd()const override{return closed?0:handleId;}
    void show()override{shown=true;}
    void hide()override{shown=false;}
    void close()override{closed=true;shown=false;}
    void syncWindow()override{++syncWindowCount;}
    void syncGeometry()override{++syncGeometryCount;}
    void addControl(const std::shared_ptr<pie::GuiControlObject>&)override{}
    void removeControl(uint32_t)override{}
    void clearControls()override{}
    void syncControl(const std::shared_ptr<pie::GuiControlObject>&)override{}
    void syncControlGeometry(const std::shared_ptr<pie::GuiControlObject>&)override{}
    void focusControl(uint32_t id)override{lastFocusedId=id;}
    void presentCanvas(const std::shared_ptr<pie::GuiControlObject>&)override{++presentCount;}
    void drawCanvasText(const std::shared_ptr<pie::GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int)override{
        ++textCount;lastText=utf8;
        if(control&&control->canvas)control->canvas->pixel(x,y,color);
    }
};

struct MockGuiService final : public pie::GuiService {
    mutable int64_t nextId=5000;
    mutable std::vector<std::shared_ptr<MockWindow>> windows;
    mutable int textCalls=0;
    mutable std::string lastText;
    mutable int imageCalls=0;
    mutable std::string lastImagePath;
    std::shared_ptr<pie::GuiWindowHandle> createWindow(const std::shared_ptr<pie::GuiObject>& owner,pie::Location)const override{
        auto w=std::make_shared<MockWindow>(owner,++nextId);
        windows.push_back(w);
        return w;
    }
    void drawCanvasText(const std::shared_ptr<pie::GuiObject>&,const std::shared_ptr<pie::GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int)const override{
        ++textCalls;lastText=utf8;
        if(control&&control->canvas)control->canvas->pixel(x,y,color);
    }
    bool drawCanvasImage(const std::shared_ptr<pie::GuiObject>&,const std::shared_ptr<pie::GuiControlObject>& control,int x,int y,const std::string& pathUtf8,int w,int h)const override{
        ++imageCalls;lastImagePath=pathUtf8;
        if(pathUtf8=="missing.png"||!control||!control->canvas)return false;
        // 2x2 synthetic RGBA sprite: semi-transparent red on top-left, opaque green on top-right
        const uint32_t sprite[4]{0x80FF0000u,0xFF00FF00u,0x00000000u,0xFF0000FFu};
        control->canvas->blitArgb(x,y,sprite,2,2,w,h);
        return true;
    }
    bool anchorWindowRect(const std::shared_ptr<pie::GuiObject>& owner,pie::GuiAnchor anchor,int64_t marginX,int64_t marginY,bool fullScreen,int64_t& outX,int64_t& outY)const override{
        if(!owner)return false;
        const int64_t areaW=1000;
        const int64_t areaH=fullScreen?840:800;
        pie::computeGuiAnchorPosition(0,0,areaW,areaH,owner->width,owner->height,anchor,marginX,marginY,outX,outY);
        return true;
    }
};

void expectCompileError(const std::string& code,const char* label){
    bool threw=false;
    try{pie::compile(code,"",resolveNone);}catch(const pie::Error&){threw=true;}
    require(threw,label);
}

void testOverlayAndControls(){
    const std::string startup=
        "Public Overlay As New Gui\n"
        "Public OutName1 As String\n"
        "Public OutNameIdx As String\n"
        "Public OutCap As String\n"
        "Public OutBack As UInteger\n"
        "Public OutAlign As Long\n"
        "Public OutExistsBefore As Boolean\n"
        "Public OutExistsAfter As Boolean\n"
        "Public OutHwnd As Long\n"
        "Dim I As Long\n"
        "With Overlay\n"
        "    .Borderless = True\n"
        "    .TopMost = True\n"
        "    .NoActivate = True\n"
        "    .ClickThrough = True\n"
        "    .BackColor = 0xFF00FF\n"
        "    .TransparentColor = 0xFF00FF\n"
        "    .Position(20, 20, 360, 70)\n"
        "    .Create.Label(\"Nome1\")\n"
        "    For I = 1 To 3\n"
        "        .Create.Label(I)\n"
        "    Next\n"
        "End With\n"
        "With Overlay.Label(\"nome1\")\n"
        "    .Position(0, 0, 360, 70)\n"
        "    .Caption = \"CREDITOS: 00\"\n"
        "    .FontName = \"Arial\"\n"
        "    .FontSize = 28\n"
        "    .Bold = True\n"
        "    .ForeColor = 0x00FF80\n"
        "    .Align = GuiAlign.Center\n"
        "    OutName1 = .Name\n"
        "    OutBack = .BackColor\n"
        "    OutAlign = .Align\n"
        "End With\n"
        "Overlay.Label(2).Caption = \"ItemDois\"\n"
        "OutNameIdx = Overlay.Label(\"LABEL2\").Name\n"
        "OutCap = Overlay.Label(2).Caption\n"
        "OutExistsBefore = Overlay.Exists(\"label2\")\n"
        "Overlay.Remove(\"LABEL2\")\n"
        "OutExistsAfter = Overlay.Exists(\"Label2\")\n"
        "Overlay.Show()\n"
        "OutHwnd = Overlay.Hwnd\n";
    const std::string loop=
        "With Overlay.Create\n"
        "    If Not Overlay.Exists(\"Extra\") Then\n"
        "        With .Label(\"Extra\")\n"
        "            .Caption = \"OK\"\n"
        "        End With\n"
        "    End If\n"
        "End With\n";

    auto service=std::make_shared<MockGuiService>();
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outname1")),pie::StringCode::Unicode,{})=="Nome1","canonical string key Name");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outnameidx")),pie::StringCode::Unicode,{})=="Label2","integer key produces Tipo & I");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outcap")),pie::StringCode::Unicode,{})=="ItemDois","integer and string key alias same control");
    require(std::get<int64_t>(vars.at("outback"))==0,"Label.BackColor defaults to transparent 0");
    require(std::get<int64_t>(vars.at("outalign"))==1,"GuiAlign.Center == 1");
    require(std::get<bool>(vars.at("outexistsbefore"))==true,"Exists before Remove");
    require(std::get<bool>(vars.at("outexistsafter"))==false,"Exists after Remove");
    require(std::get<int64_t>(vars.at("outhwnd"))==5001,"Hwnd assigned on Show");
    require(service->windows.size()==1&&service->windows[0]->shown,"window created and shown");
    require(service->windows[0]->owner->controlByKey.count("extra")==1,"With Overlay.Create created Extra");

    runtime.finishObjects();
    require(service->windows[0]->closed,"finishObjects closes open Gui windows");
}

void testEventSnapshotsAndCanvas(){
    const std::string startup=
        "Public Painel As New Gui\n"
        "Public C1Click1 As Boolean\n"
        "Public C1Click2 As Boolean\n"
        "Public C2Click As Boolean\n"
        "Public C1Change As Boolean\n"
        "Public C2Change As Boolean\n"
        "Public C1Text As String\n"
        "Public C1Val As Long\n"
        "Public C1Closed As Boolean\n"
        "Public C2Closed As Boolean\n"
        "Public Passo As Long\n"
        "With Painel\n"
        "    .Position(10, 10, 240, 180)\n"
        "    .Create.Button(\"Ok\")\n"
        "    .Create.TextBox(\"Nome\")\n"
        "    .Create.CheckBox(\"Ativo\")\n"
        "    .Create.Slider(\"Ganho\")\n"
        "    .Create.Progress(\"Carga\")\n"
        "    With .Create.Canvas(\"Grafico\")\n"
        "        .Position(0, 0, 40, 30)\n"
        "        .Clear(RGB(10, 20, 30))\n"
        "        .Pixel(5, 5, RGB(255, 0, 0))\n"
        "        .Line(0, 10, 10, 10, RGB(0, 255, 0), 1)\n"
        "        .Rect(20, 2, 6, 4, RGB(0, 0, 255), True)\n"
        "        .Circle(30, 15, 3, RGB(255, 255, 0), True)\n"
        "        .Text(2, 2, \"HI\", RGB(255, 255, 255), 10)\n"
        "        .Present()\n"
        "    End With\n"
        "    .Show()\n"
        "End With\n"
        "Painel.Canvas(\"Grafico\").Scroll(-2, 0, RGB(1, 2, 3))\n"
        "Painel.Canvas(\"Grafico\").Present()\n";
    const std::string loop=
        "Passo += 1\n"
        "If Passo = 1 Then\n"
        "    C1Click1 = Painel.Button(\"Ok\").Clicked\n"
        "    C1Click2 = Painel.Button(\"Ok\").Clicked\n"
        "    C1Change = Painel.TextBox(\"Nome\").Changed And Painel.Slider(\"Ganho\").Changed\n"
        "    C1Text = Painel.TextBox(\"Nome\").Text\n"
        "    C1Val = Painel.Slider(\"Ganho\").Value\n"
        "    C1Closed = Painel.Closed\n"
        "ElseIf Passo = 2 Then\n"
        "    C2Click = Painel.Button(\"Ok\").Clicked\n"
        "    C2Change = Painel.TextBox(\"Nome\").Changed Or Painel.Slider(\"Ganho\").Changed\n"
        "    C2Closed = Painel.Closed\n"
        "End If\n";

    auto service=std::make_shared<MockGuiService>();
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    require(service->windows.size()==1,"Painel window created");
    auto owner=service->windows[0]->owner;
    auto canvasCtrl=owner->controlByKey.at("grafico");
    require(canvasCtrl&&canvasCtrl->canvas,"Canvas created");
    {
        std::lock_guard lock(canvasCtrl->canvas->frontMutex);
        const auto& front=canvasCtrl->canvas->front;
        require(canvasCtrl->canvas->frontWidth==40&&canvasCtrl->canvas->frontHeight==30,"Canvas front dimensions");
        // After Scroll(-2, 0, RGB(1,2,3)), pixel (5,5) moved to (3,5), and right strip (39,5) filled with RGB(1,2,3)
        require(front[size_t(5)*40+3]==0xFFFF0000u,"Canvas pixel scrolled -2 in X");
        require(front[size_t(5)*40+39]==0xFF010203u,"Canvas scroll fill color on right edge");
        require(front[size_t(2)*40+20]==0xFF0000FFu,"Canvas filled rect scrolled to x=18..23");
    }
    require(canvasCtrl->canvas->generation==3,"Canvas.Present incremented generation twice after init");
    require(service->windows[0]->presentCount==1,"Canvas.Present notified visible window handle");
    require(service->textCalls==1&&service->lastText=="HI","Canvas.Text worked before Show");

    // Inject UI events before Cycle 1
    {
        std::lock_guard lock(owner->eventMutex);
        owner->controlByKey.at("ok")->pendingClicked=true;
        auto tb=owner->controlByKey.at("nome");
        tb->liveText="Player1";tb->hasLiveText=true;tb->pendingChanged=true;
        auto sl=owner->controlByKey.at("ganho");
        sl->liveValue=75;sl->hasLiveValue=true;sl->pendingChanged=true;
        owner->pendingClosed=true;
    }

    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("c1click1"))&&std::get<bool>(vars.at("c1click2")),"Clicked stable across reads within same cycle");
    require(std::get<bool>(vars.at("c2click"))==false,"Clicked cleared on next cycle");
    require(std::get<bool>(vars.at("c1change"))==true,"Changed active in cycle 1");
    require(std::get<bool>(vars.at("c2change"))==false,"Changed cleared in cycle 2");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("c1text")),pie::StringCode::Unicode,{})=="Player1","Live TextBox text applied at cycle snapshot");
    require(std::get<int64_t>(vars.at("c1val"))==75,"Live Slider value applied at cycle snapshot");
    require(std::get<bool>(vars.at("c1closed"))==true&&std::get<bool>(vars.at("c2closed"))==false,"Closed snapshot lasts 1 cycle");
    runtime.finishObjects();
}

void testGuiV2ControlsMouseAndErgonomics(){
    const std::string startup=
        "Public Form As New Gui\n"
        "Public OutX As Long\n"
        "Public OutY As Long\n"
        "Public OutTLX As Long\n"
        "Public OutTLY As Long\n"
        "Public OutTRX As Long\n"
        "Public OutTRY As Long\n"
        "Public OutBRX As Long\n"
        "Public OutBRY As Long\n"
        "Public OutFSX As Long\n"
        "Public OutFSY As Long\n"
        "Public OutFrameBack As UInteger\n"
        "Public OutFrameCap As String\n"
        "Public OutCmbCount As Long\n"
        "Public OutCmbText As String\n"
        "Public OutCmbItem1 As String\n"
        "Public OutCmbRemoved As Boolean\n"
        "Public OutLstCount As Long\n"
        "Public OutLstText As String\n"
        "Public OutR1 As Boolean\n"
        "Public OutR2 As Boolean\n"
        "Public OutR3 As Boolean\n"
        "Public OutTip As String\n"
        "Public OutFocused As Boolean\n"
        "Public OutLogText As String\n"
        "Public OutPass As Boolean\n"
        "Public OutImgOk As Boolean\n"
        "Public OutImgFail As Boolean\n"
        "Public C1MouseX As Long\n"
        "Public C1MouseY As Long\n"
        "Public C1Over As Boolean\n"
        "Public C1Down As Boolean\n"
        "Public C1Click As Boolean\n"
        "Public C1RClick As Boolean\n"
        "Public C1Hover As Boolean\n"
        "Public C2Click As Boolean\n"
        "Public C2RClick As Boolean\n"
        "Public C1CmbChanged As Boolean\n"
        "Public C1CmbSel As String\n"
        "Public Passo As Long\n"
        "Dim Arr(0 To 2) As String\n"
        "Arr(0) = \"Um\"\n"
        "Arr(1) = \"Dois\"\n"
        "Arr(2) = \"Tres\"\n"
        "With Form\n"
        "    .Size(400, 300)\n"
        "    .Anchor(GuiAnchor.TopLeft, 15)\n"
        "    OutTLX = .X\n"
        "    OutTLY = .Y\n"
        "    .Anchor(GuiAnchor.TopRight, 20)\n"
        "    OutTRX = .X\n"
        "    OutTRY = .Y\n"
        "    .Anchor(GuiAnchor.BottomRight, 10, 30)\n"
        "    OutBRX = .X\n"
        "    OutBRY = .Y\n"
        "    .Anchor(GuiAnchor.BottomCenter, 0, 10, True)\n"
        "    OutFSX = .X\n"
        "    OutFSY = .Y\n"
        "    .Center()\n"
        "    OutX = .X\n"
        "    OutY = .Y\n"
        "    With .Create.Frame(\"Box\")\n"
        "        .Position(8, 8, 200, 120)\n"
        "        .Caption = \"Config\"\n"
        "        OutFrameBack = .BackColor\n"
        "        OutFrameCap = .Caption\n"
        "    End With\n"
        "    With .Create.ComboBox(\"Modo\")\n"
        "        .SetItems(\"A|B|C\")\n"
        "        .AddItem(\"D\")\n"
        "        OutCmbRemoved = .RemoveItem(1)\n"
        "        .SelectedIndex = 2\n"
        "        OutCmbCount = .Count\n"
        "        OutCmbItem1 = .Item(1)\n"
        "        OutCmbText = .SelectedText\n"
        "        .Tooltip = \"Escolha o modo\"\n"
        "        OutTip = .Tooltip\n"
        "    End With\n"
        "    With .Create.ListBox(\"Lista\")\n"
        "        .SetItems(Arr)\n"
        "        .SelectedIndex = 1\n"
        "        OutLstCount = .Count\n"
        "        OutLstText = .SelectedText\n"
        "    End With\n"
        "    With .Create.Radio(\"R1\")\n"
        "        .Caption = \"Opcao 1\"\n"
        "        .Checked = True\n"
        "    End With\n"
        "    With .Create.Radio(\"R2\")\n"
        "        .Caption = \"Opcao 2\"\n"
        "        .Checked = True\n"
        "    End With\n"
        "    With .Create.Radio(\"R3\")\n"
        "        .Group = \"Outro\"\n"
        "        .Checked = True\n"
        "    End With\n"
        "    OutR1 = .Radio(\"R1\").Checked\n"
        "    OutR2 = .Radio(\"R2\").Checked\n"
        "    OutR3 = .Radio(\"R3\").Checked\n"
        "    With .Create.TextBox(\"Log\")\n"
        "        .MultiLine = True\n"
        "        .ReadOnly = True\n"
        "        .AppendLine(\"L1\")\n"
        "        .AppendLine(\"L2\")\n"
        "        OutLogText = .Text\n"
        "        .Focus()\n"
        "        OutFocused = .Focused\n"
        "    End With\n"
        "    With .Create.TextBox(\"Senha\")\n"
        "        .Password = True\n"
        "        OutPass = .Password\n"
        "    End With\n"
        "    With .Create.Canvas(\"Tela\")\n"
        "        .Position(0, 0, 20, 20)\n"
        "        .Clear(RGB(0, 0, 0))\n"
        "        OutImgOk = .DrawImage(2, 2, \"mira.png\", 4, 4)\n"
        "        OutImgFail = .DrawImage(0, 0, \"missing.png\")\n"
        "        .Present()\n"
        "    End With\n"
        "    .Show()\n"
        "End With\n";
    const std::string loop=
        "Passo += 1\n"
        "If Passo = 1 Then\n"
        "    C1MouseX = Form.Canvas(\"Tela\").MouseX\n"
        "    C1MouseY = Form.Canvas(\"Tela\").MouseY\n"
        "    C1Over = Form.Canvas(\"Tela\").MouseOver\n"
        "    C1Down = Form.Canvas(\"Tela\").MouseDown\n"
        "    C1Click = Form.Canvas(\"Tela\").MouseClicked\n"
        "    C1RClick = Form.Canvas(\"Tela\").MouseRightClicked\n"
        "    C1Hover = Form.Canvas(\"Tela\").Hover\n"
        "    C1CmbChanged = Form.ComboBox(\"Modo\").Changed\n"
        "    C1CmbSel = Form.ComboBox(\"Modo\").SelectedText\n"
        "ElseIf Passo = 2 Then\n"
        "    C2Click = Form.Canvas(\"Tela\").MouseClicked\n"
        "    C2RClick = Form.Canvas(\"Tela\").MouseRightClicked\n"
        "End If\n";

    auto service=std::make_shared<MockGuiService>();
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    auto owner=service->windows[0]->owner;
    auto tela=owner->controlByKey.at("tela");
    {
        std::lock_guard lock(tela->canvas->frontMutex);
        // Scaled 2x2 -> 4x4 at (2,2): top-left (2,2) blended 0x80FF0000 over black => ~0xFF800000; top-right (4,2) => 0xFF00FF00
        require((tela->canvas->front[size_t(2)*20+2]&0x00FF0000u)>=0x007F0000u,"DrawImage alpha blended red pixel");
        require(tela->canvas->front[size_t(2)*20+4]==0xFF00FF00u,"DrawImage scaled opaque green pixel");
        require(tela->canvas->front[size_t(4)*20+2]==0xFF000000u,"DrawImage alpha 0 pixel preserves background");
    }
    {
        std::lock_guard lock(owner->eventMutex);
        tela->liveMouseX=11;tela->liveMouseY=7;tela->liveMouseOver=true;tela->liveHover=true;
        tela->liveMouseDown=true;tela->pendingMouseClicked=true;tela->pendingMouseRightClicked=true;
        auto cmb=owner->controlByKey.at("modo");
        cmb->liveSelectedIndex=0;cmb->hasLiveSelectedIndex=true;cmb->pendingChanged=true;
    }
    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});
    auto vars=runtime.inspectedVariables(false);
    require(std::get<int64_t>(vars.at("outx"))==300&&std::get<int64_t>(vars.at("outy"))==250,"Gui.Center computes centered X/Y");
    require(std::get<int64_t>(vars.at("outtlx"))==15&&std::get<int64_t>(vars.at("outtly"))==15,"Gui.Anchor TopLeft uniform margin");
    require(std::get<int64_t>(vars.at("outtrx"))==580&&std::get<int64_t>(vars.at("outtry"))==20,"Gui.Anchor TopRight uniform margin");
    require(std::get<int64_t>(vars.at("outbrx"))==590&&std::get<int64_t>(vars.at("outbry"))==470,"Gui.Anchor BottomRight distinct X/Y margins");
    require(std::get<int64_t>(vars.at("outfsx"))==300&&std::get<int64_t>(vars.at("outfsy"))==530,"Gui.Anchor BottomCenter with FullScreen=True");
    require(std::get<int64_t>(vars.at("outframeback"))==0&&pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outframecap")),pie::StringCode::Unicode,{})=="Config","Frame visual defaults");
    require(std::get<bool>(vars.at("outcmbremoved"))&&std::get<int64_t>(vars.at("outcmbcount"))==3,"ComboBox SetItems/AddItem/RemoveItem");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outcmbitem1")),pie::StringCode::Unicode,{})=="C","ComboBox.Item(1)");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outcmbtext")),pie::StringCode::Unicode,{})=="D","ComboBox.SelectedText");
    require(std::get<int64_t>(vars.at("outlstcount"))==3&&pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outlsttext")),pie::StringCode::Unicode,{})=="Dois","ListBox SetItems(String())");
    require(!std::get<bool>(vars.at("outr1"))&&std::get<bool>(vars.at("outr2"))&&std::get<bool>(vars.at("outr3")),"Radio mutual exclusion per Group");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outtip")),pie::StringCode::Unicode,{})=="Escolha o modo","Tooltip round-trip");
    require(std::get<bool>(vars.at("outfocused")),"Focus updates Focused");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("outlogtext")),pie::StringCode::Unicode,{})=="L1\r\nL2","TextBox.AppendLine joins lines");
    require(std::get<bool>(vars.at("outpass")),"TextBox.Password property");
    require(std::get<bool>(vars.at("outimgok"))&&!std::get<bool>(vars.at("outimgfail")),"Canvas.DrawImage return values");
    require(std::get<int64_t>(vars.at("c1mousex"))==11&&std::get<int64_t>(vars.at("c1mousey"))==7,"Canvas MouseX/MouseY snapshot");
    require(std::get<bool>(vars.at("c1over"))&&std::get<bool>(vars.at("c1down"))&&std::get<bool>(vars.at("c1click"))&&std::get<bool>(vars.at("c1rclick"))&&std::get<bool>(vars.at("c1hover")),"Canvas mouse & hover flags in cycle 1");
    require(!std::get<bool>(vars.at("c2click"))&&!std::get<bool>(vars.at("c2rclick")),"Canvas click pulses reset in cycle 2");
    require(std::get<bool>(vars.at("c1cmbchanged"))&&pie::stringToUtf8(std::get<pie::StringValue>(vars.at("c1cmbsel")),pie::StringCode::Unicode,{})=="A","ComboBox live selection snapshot");
    runtime.finishObjects();
}

void testErrorsAndRestrictions(){
    // Duplicate key error 5
    {
        auto program=pie::compile("Gui.Create.Label(\"A\")\nGui.Create.Label(\"a\")\n","",resolveNone);
        pie::Runtime runtime(std::move(program));
        bool caught=false;
        try{runtime.cycleFrame(pie::InputFrame{});}
        catch(const pie::Error& e){caught=e.code==pie::ErrorCode::InvalidArgument;}
        require(caught,"duplicate control key raises InvalidArgument (5)");
    }
    // Wrong control type lookup error 13
    {
        auto program=pie::compile("Gui.Create.Label(\"A\")\nDim T As String\nT = Gui.Button(\"A\").Caption\n","",resolveNone);
        pie::Runtime runtime(std::move(program));
        bool caught=false;
        try{runtime.cycleFrame(pie::InputFrame{});}
        catch(const pie::Error& e){caught=e.code==pie::ErrorCode::TypeMismatch;}
        require(caught,"wrong control type lookup raises TypeMismatch (13)");
    }
    // Compile-time rejections
    expectCompileError("Dim L As New GuiLabel\n","New GuiLabel rejected");
    expectCompileError("Gui.Hwnd = 123\n","Gui.Hwnd is read-only");
    expectCompileError("Gui.Closed = True\n","Gui.Closed is read-only");
    expectCompileError("Gui.Create.Label(\"A\")\nGui.Label(\"A\").Name = \"B\"\n","Control.Name is read-only");
    expectCompileError("Gui.Create.Button(\"Ok\")\nGui.Button(\"Ok\").Clicked = True\n","Button.Clicked is read-only");
    expectCompileError("Dim V As Long\nV = Gui.Show()\n","void Gui.Show cannot be used as value");
    expectCompileError("Gui.Create.Canvas(\"C\")\nGui.Canvas(\"C\").MouseX = 1\n","Canvas.MouseX is read-only");
    expectCompileError("Gui.Create.ComboBox(\"C\")\nGui.ComboBox(\"C\").Count = 2\n","ComboBox.Count is read-only");
    expectCompileError("Gui.Create.Button(\"B\")\nGui.Button(\"B\").Focused = True\n","Control.Focused is read-only");
    // Worker rejection
    {
        bool threw=false;
        try{
            pie::compile("Dim T As New Thread\nT.Execute = AddressOf Job\nT.Start()\n",
                         "Function Job(ByVal X As Long) As Long\n    Gui.Show()\n    Return 0\nEnd Function\n",resolveNone);
        }catch(const pie::Error&){threw=true;}
        require(threw,"Gui rejected inside Thread worker");
    }
}
}

int main(){
    try{
        testOverlayAndControls();
        testEventSnapshotsAndCanvas();
        testGuiV2ControlsMouseAndErgonomics();
        testErrorsAndRestrictions();
        std::cout<<"PASS: "<<checks<<" Gui core checks (controls, keys, With, Canvas, snapshots, errors, cleanup)\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";
        return 1;
    }
}
