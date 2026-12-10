#include "Core/DialogService.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include "Platform.Windows/WindowsDialog.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolveNone(const std::string&,pie::PropertyInfo&){return false;}

HWND waitForWindow(const wchar_t* className,const wchar_t* title,int timeoutMs=3000){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeoutMs);
    while(std::chrono::steady_clock::now()<deadline){
        if(HWND h=FindWindowW(className,title))return h;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    return nullptr;
}

void testMaskedDateInputBox(){
    const std::string startup=
        "Public Started As Boolean\n"
        "Public GotDone As Boolean\n"
        "Public GotAcc As Boolean\n"
        "Public GotText As String\n"
        "Public GotRaw As String\n"
        "Started = Dialog.StartInput(\"Informe a data:\", \"ScriptPIE_TestDateDlg\", \"\", \"DATA;99/99/9999\")\n";
    const std::string loop=
        "If Dialog.Done Then\n"
        "    GotDone = True\n"
        "    GotAcc = Dialog.Accepted\n"
        "    GotText = Dialog.Text\n"
        "    GotRaw = Dialog.RawText\n"
        "End If\n";

    auto program=pie::compile(loop,"",startup,resolveNone);
    program.dialogService=pie::windowsDialogService();
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    HWND dlg=waitForWindow(L"ScriptPIE.DialogInput",L"ScriptPIE_TestDateDlg");
    require(dlg!=nullptr&&IsWindow(dlg)!=FALSE,"real Win32 InputBox HWND created");
    HWND edit=GetDlgItem(dlg,102);
    HWND okBtn=GetDlgItem(dlg,IDOK);
    require(edit!=nullptr&&okBtn!=nullptr,"InputBox EDIT and OK controls exist");
    require(IsWindowEnabled(okBtn)==FALSE,"OK disabled when masked date is empty");

    // Set invalid date 31/02/2026 -> OK must remain disabled
    SetWindowTextW(edit,L"31022026");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    require(IsWindowEnabled(okBtn)==FALSE,"OK stays disabled on invalid date 31/02/2026");

    // Set valid leap date 29022024 -> formatted to 29/02/2024 and OK enabled
    SetWindowTextW(edit,L"29022024");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    wchar_t buf[64]{};
    GetWindowTextW(edit,buf,64);
    require(std::wstring(buf)==L"29/02/2024","InputBox live-formatted 29022024 -> 29/02/2024");
    require(IsWindowEnabled(okBtn)!=FALSE,"OK enabled on valid date 29/02/2024");

    PostMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDOK,BN_CLICKED),LPARAM(okBtn));
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(std::chrono::steady_clock::now()<deadline){
        runtime.cycleFrame(pie::InputFrame{});
        auto vars=runtime.inspectedVariables(false);
        if(std::get<bool>(vars.at("gotdone")))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }

    auto vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("gotdone"))&&std::get<bool>(vars.at("gotacc")),"Date InputBox accepted");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("gottext")),pie::StringCode::Unicode,{})=="29/02/2024","Dialog.Text has formatted date");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("gotraw")),pie::StringCode::Unicode,{})=="29022024","Dialog.RawText has raw digits");
    runtime.finishObjects();
}

void testListInputBoxAndCancel(){
    const std::string startup=
        "Public GotDone As Boolean\n"
        "Public GotText As String\n"
        "Public GotIdx As Long\n"
        "With Dialog\n"
        "    .InputMode = DialogInputMode.List\n"
        "    .SetItems(\"COM1|COM2|COM3\")\n"
        "    .StartInput(\"Porta:\", \"ScriptPIE_TestListDlg\")\n"
        "End With\n";
    const std::string loop=
        "If Dialog.Done Then\n"
        "    GotDone = True\n"
        "    GotText = Dialog.Text\n"
        "    GotIdx = Dialog.SelectedIndex\n"
        "End If\n";

    auto program=pie::compile(loop,"",startup,resolveNone);
    program.dialogService=pie::windowsDialogService();
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    HWND dlg=waitForWindow(L"ScriptPIE.DialogInput",L"ScriptPIE_TestListDlg");
    require(dlg!=nullptr,"List InputBox HWND created");
    HWND list=GetDlgItem(dlg,103);
    require(list!=nullptr,"LISTBOX child created");
    SendMessageW(list,LB_SETCURSEL,1,0);
    PostMessageW(dlg,WM_COMMAND,MAKEWPARAM(103,LBN_DBLCLK),LPARAM(list));

    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(std::chrono::steady_clock::now()<deadline){
        runtime.cycleFrame(pie::InputFrame{});
        auto vars=runtime.inspectedVariables(false);
        if(std::get<bool>(vars.at("gotdone")))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }

    auto vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("gotdone")),"List InputBox completed via double-click");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("gottext")),pie::StringCode::Unicode,{})=="COM2","List InputBox returned COM2");
    require(std::get<int64_t>(vars.at("gotidx"))==1,"List InputBox SelectedIndex == 1");
    runtime.finishObjects();

    // Test Dialog.Cancel() closing a real MessageBoxW cleanly without hanging
    {
        auto p=pie::compile("Dialog.StartMessage(\"Teste cancelamento\", \"ScriptPIE_CancelMsg\", DialogButtons.YesNo)\n","",resolveNone);
        p.dialogService=pie::windowsDialogService();
        pie::Runtime rt(std::move(p));
        rt.cycleFrame(pie::InputFrame{});
        HWND msg=waitForWindow(L"#32770",L"ScriptPIE_CancelMsg");
        require(msg!=nullptr,"real Win32 MessageBoxW appeared");
        rt.finishObjects();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        require(IsWindow(msg)==FALSE,"finishObjects cancels and closes MessageBoxW cleanly");
    }
}
}

int main(){
    try{
        testMaskedDateInputBox();
        testListInputBoxAndCancel();
        std::cout<<"PASS: "<<checks<<" Win32 Dialog checks (masked Date InputBox, live OK gating, List double-click, MessageBox cancel)\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";
        return 1;
    }
}
