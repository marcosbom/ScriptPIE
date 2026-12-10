#include "Core/GuiService.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include "Platform.Windows/WindowsGui.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <QImage>
#include <QString>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolveNone(const std::string&,pie::PropertyInfo&){return false;}

void testOverlayWin32StylesAndCanvas(){
    const std::string startup=
        "Public Overlay As New Gui\n"
        "Public WinHwnd As Long\n"
        "With Overlay\n"
        "    .Borderless = True\n"
        "    .TopMost = True\n"
        "    .NoActivate = True\n"
        "    .ClickThrough = True\n"
        "    .BackColor = 0xFF00FF\n"
        "    .TransparentColor = 0xFF00FF\n"
        "    .Opacity = 220\n"
        "    .Position(40, 40, 320, 120)\n"
        "    With .Create.Label(\"Hud\")\n"
        "        .Position(10, 10, 300, 36)\n"
        "        .Caption = \"CREDITOS: 05\"\n"
        "        .FontName = \"Arial\"\n"
        "        .FontSize = 18\n"
        "        .Bold = True\n"
        "        .ForeColor = 0x00FF80\n"
        "    End With\n"
        "    With .Create.Canvas(\"Mira\")\n"
        "        .Position(10, 50, 120, 60)\n"
        "        .Clear(0xFF00FF)\n"
        "        .Circle(60, 30, 14, RGB(0, 255, 128), False)\n"
        "        .Line(42, 30, 78, 30, RGB(0, 255, 128), 2)\n"
        "        .Line(60, 12, 60, 48, RGB(0, 255, 128), 2)\n"
        "        .Text(4, 4, \"P1\", RGB(255, 255, 255), 10)\n"
        "        .Present()\n"
        "    End With\n"
        "    .Show()\n"
        "    WinHwnd = .Hwnd\n"
        "End With\n";

    auto service=pie::windowsGuiService();
    auto program=pie::compile("","",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    HWND hwnd=HWND(intptr_t(std::get<int64_t>(vars.at("winhwnd"))));
    require(hwnd!=nullptr&&IsWindow(hwnd)!=FALSE,"real Win32 overlay HWND created");

    LONG_PTR style=GetWindowLongPtrW(hwnd,GWL_STYLE);
    LONG_PTR exStyle=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
    require((style&WS_POPUP)!=0&&!(style&WS_CAPTION),"Borderless uses WS_POPUP without WS_CAPTION");
    require((exStyle&WS_EX_TOPMOST)!=0,"TopMost sets WS_EX_TOPMOST");
    require((exStyle&WS_EX_NOACTIVATE)!=0,"NoActivate sets WS_EX_NOACTIVATE");
    require((exStyle&WS_EX_LAYERED)!=0&&(exStyle&WS_EX_TRANSPARENT)!=0,"ClickThrough sets WS_EX_LAYERED | WS_EX_TRANSPARENT");

    COLORREF key=0;BYTE alpha=0;DWORD flags=0;
    require(GetLayeredWindowAttributes(hwnd,&key,&alpha,&flags)!=FALSE,"GetLayeredWindowAttributes succeeds");
    require((flags&(LWA_COLORKEY|LWA_ALPHA))==(LWA_COLORKEY|LWA_ALPHA),"Both LWA_COLORKEY and LWA_ALPHA active");
    require(key==RGB(255,0,255),"TransparentColor key matches RGB(255,0,255)");
    require(alpha==220,"Opacity matches 220");

    // Verify both child controls exist
    HWND labelHwnd=GetDlgItem(hwnd,1001);
    HWND canvasHwnd=GetDlgItem(hwnd,1002);
    require(labelHwnd!=nullptr&&IsWindow(labelHwnd)!=FALSE,"Label child HWND created");
    require(canvasHwnd!=nullptr&&IsWindow(canvasHwnd)!=FALSE,"Canvas child HWND created");

    runtime.finishObjects();
    require(IsWindow(hwnd)==FALSE,"finishObjects destroys Win32 HWND cleanly");
}

void testInteractiveControlsAndEvents(){
    const std::string startup=
        "Public Form As New Gui\n"
        "Public FormHwnd As Long\n"
        "Public Click1 As Boolean\n"
        "Public Click2 As Boolean\n"
        "Public Closed1 As Boolean\n"
        "Public Closed2 As Boolean\n"
        "Public Passo As Long\n"
        "With Form\n"
        "    .Title = \"Teste Gui\"\n"
        "    .NoActivate = True\n"
        "    .Position(80, 80, 300, 220)\n"
        "    With .Create.Button(\"Ok\")\n"
        "        .Position(10, 10, 100, 30)\n"
        "        .Caption = \"Disparar\"\n"
        "    End With\n"
        "    With .Create.TextBox(\"Edit\")\n"
        "        .Position(10, 50, 160, 24)\n"
        "        .Text = \"Inicial\"\n"
        "    End With\n"
        "    With .Create.CheckBox(\"Chk\")\n"
        "        .Position(10, 84, 140, 24)\n"
        "        .Caption = \"Ativo\"\n"
        "        .Checked = True\n"
        "    End With\n"
        "    With .Create.Slider(\"Sld\")\n"
        "        .Position(10, 118, 180, 30)\n"
        "        .Min = 0\n"
        "        .Max = 100\n"
        "        .Value = 42\n"
        "    End With\n"
        "    With .Create.Progress(\"Prg\")\n"
        "        .Position(10, 158, 180, 22)\n"
        "        .Value = 60\n"
        "    End With\n"
        "    .Show()\n"
        "    FormHwnd = .Hwnd\n"
        "End With\n";
    const std::string loop=
        "Passo += 1\n"
        "If Passo = 1 Then\n"
        "    Click1 = Form.Button(\"Ok\").Clicked\n"
        "ElseIf Passo = 2 Then\n"
        "    Click2 = Form.Button(\"Ok\").Clicked\n"
        "ElseIf Passo = 3 Then\n"
        "    Closed1 = Form.Closed\n"
        "ElseIf Passo = 4 Then\n"
        "    Closed2 = Form.Closed\n"
        "End If\n";

    auto service=pie::windowsGuiService();
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    HWND hwnd=HWND(intptr_t(std::get<int64_t>(vars.at("formhwnd"))));
    require(hwnd!=nullptr&&IsWindow(hwnd)!=FALSE,"interactive form HWND created");
    HWND btnHwnd=GetDlgItem(hwnd,1001);
    require(btnHwnd!=nullptr&&IsWindow(btnHwnd)!=FALSE,"Button child HWND created");
    require(GetDlgItem(hwnd,1002)!=nullptr,"TextBox child HWND created");
    require(GetDlgItem(hwnd,1003)!=nullptr,"CheckBox child HWND created");
    require(GetDlgItem(hwnd,1004)!=nullptr,"Slider child HWND created");
    require(GetDlgItem(hwnd,1005)!=nullptr,"Progress child HWND created");

    // Simulate a real Win32 button click via WM_COMMAND (BN_CLICKED)
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(1001,BN_CLICKED),LPARAM(btnHwnd));
    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});

    // Simulate user closing the window with WM_CLOSE
    SendMessageW(hwnd,WM_CLOSE,0,0);
    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});

    vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("click1"))==true,"Button.Clicked latched in cycle 1");
    require(std::get<bool>(vars.at("click2"))==false,"Button.Clicked reset in cycle 2");
    require(std::get<bool>(vars.at("closed1"))==true,"Form.Closed latched in cycle 3");
    require(std::get<bool>(vars.at("closed2"))==false,"Form.Closed reset in cycle 4");
    require(IsWindowVisible(hwnd)==FALSE,"WM_CLOSE hides window instead of destroying it");

    runtime.finishObjects();
    require(IsWindow(hwnd)==FALSE,"finishObjects destroys interactive form HWND");
}

void testGuiV2Win32ControlsCanvasMouseAndPng(){
    namespace fs=std::filesystem;
    const auto pngPath=fs::temp_directory_path()/"scriptpie_gui_test_sprite.png";
    {
        QImage img(4,4,QImage::Format_ARGB32);
        img.fill(qRgba(0,0,0,0));
        img.setPixel(0,0,qRgba(255,0,0,255));
        img.setPixel(1,0,qRgba(0,255,0,128));
        img.setPixel(2,2,qRgba(0,0,255,255));
        require(img.save(QString::fromStdWString(pngPath.wstring()),"PNG"),"save test PNG sprite");
    }
    std::string escapedPath=pngPath.generic_u8string();

    const std::string startup=
        "Public Form As New Gui\n"
        "Public FormHwnd As Long\n"
        "Public ImgOk As Boolean\n"
        "Public ImgMissing As Boolean\n"
        "Public CmbChanged As Boolean\n"
        "Public CmbSel As String\n"
        "Public LstChanged As Boolean\n"
        "Public LstSel As String\n"
        "Public Rad1 As Boolean\n"
        "Public Rad2 As Boolean\n"
        "Public Rad2Changed As Boolean\n"
        "Public MouseX1 As Long\n"
        "Public MouseY1 As Long\n"
        "Public MouseClick1 As Boolean\n"
        "Public MouseRClick1 As Boolean\n"
        "Public MouseClick2 As Boolean\n"
        "Public Passo As Long\n"
        "With Form\n"
        "    .Title = \"GuiV2\"\n"
        "    .NoActivate = True\n"
        "    .Size(360, 280)\n"
        "    .Anchor(GuiAnchor.TopRight, 24)\n"
        "    .Anchor(GuiAnchor.BottomLeft, 12, 16, True)\n"
        "    .Center()\n"
        "    With .Create.Frame(\"Grp\")\n"
        "        .Position(8, 8, 160, 100)\n"
        "        .Caption = \"Opcoes\"\n"
        "    End With\n"
        "    With .Create.ComboBox(\"Cmb\")\n"
        "        .Position(16, 30, 140, 26)\n"
        "        .SetItems(\"Alfa|Beta|Gama\")\n"
        "        .Tooltip = \"Selecione\"\n"
        "    End With\n"
        "    With .Create.ListBox(\"Lst\")\n"
        "        .Position(16, 62, 140, 60)\n"
        "        .AddItem(\"X\")\n"
        "        .AddItem(\"Y\")\n"
        "    End With\n"
        "    With .Create.Radio(\"R1\")\n"
        "        .Position(180, 16, 120, 24)\n"
        "        .Caption = \"Um\"\n"
        "        .Checked = True\n"
        "    End With\n"
        "    With .Create.Radio(\"R2\")\n"
        "        .Position(180, 44, 120, 24)\n"
        "        .Caption = \"Dois\"\n"
        "    End With\n"
        "    With .Create.TextBox(\"Pass\")\n"
        "        .Position(180, 74, 140, 24)\n"
        "        .Password = True\n"
        "    End With\n"
        "    With .Create.TextBox(\"Log\")\n"
        "        .Position(180, 104, 140, 60)\n"
        "        .MultiLine = True\n"
        "        .AppendLine(\"Linha 1\")\n"
        "        .AppendLine(\"Linha 2\")\n"
        "    End With\n"
        "    With .Create.Canvas(\"Tela\")\n"
        "        .Position(16, 140, 120, 80)\n"
        "        .Clear(RGB(0, 0, 0))\n"
        "        ImgOk = .DrawImage(10, 10, \""+escapedPath+"\")\n"
        "        ImgMissing = .DrawImage(0, 0, \"C:/nao_existe_scriptpie_12345.png\")\n"
        "        .Present()\n"
        "    End With\n"
        "    .Show()\n"
        "    .TextBox(\"Pass\").Focus()\n"
        "    FormHwnd = .Hwnd\n"
        "End With\n";
    const std::string loop=
        "Passo += 1\n"
        "If Passo = 1 Then\n"
        "    CmbChanged = Form.ComboBox(\"Cmb\").Changed\n"
        "    CmbSel = Form.ComboBox(\"Cmb\").SelectedText\n"
        "    LstChanged = Form.ListBox(\"Lst\").Changed\n"
        "    LstSel = Form.ListBox(\"Lst\").SelectedText\n"
        "    Rad1 = Form.Radio(\"R1\").Checked\n"
        "    Rad2 = Form.Radio(\"R2\").Checked\n"
        "    Rad2Changed = Form.Radio(\"R2\").Changed\n"
        "    MouseX1 = Form.Canvas(\"Tela\").MouseX\n"
        "    MouseY1 = Form.Canvas(\"Tela\").MouseY\n"
        "    MouseClick1 = Form.Canvas(\"Tela\").MouseClicked\n"
        "    MouseRClick1 = Form.Canvas(\"Tela\").MouseRightClicked\n"
        "ElseIf Passo = 2 Then\n"
        "    MouseClick2 = Form.Canvas(\"Tela\").MouseClicked\n"
        "End If\n";

    auto service=pie::windowsGuiService();
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.guiService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    HWND hwnd=HWND(intptr_t(std::get<int64_t>(vars.at("formhwnd"))));
    require(hwnd!=nullptr&&IsWindow(hwnd)!=FALSE,"GuiV2 form HWND created");
    HWND frameHwnd=GetDlgItem(hwnd,1001);
    HWND cmbHwnd=GetDlgItem(hwnd,1002);
    HWND lstHwnd=GetDlgItem(hwnd,1003);
    HWND r1Hwnd=GetDlgItem(hwnd,1004);
    HWND r2Hwnd=GetDlgItem(hwnd,1005);
    HWND passHwnd=GetDlgItem(hwnd,1006);
    HWND canvasHwnd=GetDlgItem(hwnd,1008);
    require(frameHwnd&&cmbHwnd&&lstHwnd&&r1Hwnd&&r2Hwnd&&passHwnd&&canvasHwnd,"All GuiV2 child HWNDs created");
    require(SendMessageW(cmbHwnd,CB_GETCOUNT,0,0)==3,"Win32 ComboBox populated with 3 items");
    require(SendMessageW(lstHwnd,LB_GETCOUNT,0,0)==2,"Win32 ListBox populated with 2 items");
    require(SendMessageW(passHwnd,EM_GETPASSWORDCHAR,0,0)!=0,"Win32 TextBox password char active");

    // Drive real Win32 ComboBox, ListBox, Radio and Canvas mouse events
    SendMessageW(cmbHwnd,CB_SETCURSEL,1,0);
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(1002,CBN_SELCHANGE),LPARAM(cmbHwnd));
    SendMessageW(lstHwnd,LB_SETCURSEL,1,0);
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(1003,LBN_SELCHANGE),LPARAM(lstHwnd));
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(1005,BN_CLICKED),LPARAM(r2Hwnd));
    SendMessageW(canvasHwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(25,18));
    SendMessageW(canvasHwnd,WM_LBUTTONUP,0,MAKELPARAM(25,18));
    SendMessageW(canvasHwnd,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(25,18));
    SendMessageW(canvasHwnd,WM_RBUTTONUP,0,MAKELPARAM(25,18));

    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});
    vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("imgok"))&&!std::get<bool>(vars.at("imgmissing")),"Real PNG DrawImage succeeded and missing returned False");
    require(std::get<bool>(vars.at("cmbchanged"))&&pie::stringToUtf8(std::get<pie::StringValue>(vars.at("cmbsel")),pie::StringCode::Unicode,{})=="Beta","Win32 ComboBox CBN_SELCHANGE snapshot");
    require(std::get<bool>(vars.at("lstchanged"))&&pie::stringToUtf8(std::get<pie::StringValue>(vars.at("lstsel")),pie::StringCode::Unicode,{})=="Y","Win32 ListBox LBN_SELCHANGE snapshot");
    require(!std::get<bool>(vars.at("rad1"))&&std::get<bool>(vars.at("rad2"))&&std::get<bool>(vars.at("rad2changed")),"Win32 Radio BN_CLICKED mutual exclusion");
    require(std::get<int64_t>(vars.at("mousex1"))==25&&std::get<int64_t>(vars.at("mousey1"))==18,"Win32 Canvas mouse coordinates");
    require(std::get<bool>(vars.at("mouseclick1"))&&std::get<bool>(vars.at("mouserclick1"))&&!std::get<bool>(vars.at("mouseclick2")),"Win32 Canvas left/right click 1-cycle snapshot");

    runtime.finishObjects();
    std::error_code ec;fs::remove(pngPath,ec);
}
}

int main(){
    try{
        testOverlayWin32StylesAndCanvas();
        testInteractiveControlsAndEvents();
        testGuiV2Win32ControlsCanvasMouseAndPng();
        std::cout<<"PASS: "<<checks<<" Win32 Gui checks (overlay styles, layered color-key/alpha, Canvas, controls, WM_COMMAND/WM_CLOSE, cleanup)\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";
        return 1;
    }
}
