#include "WindowsDialog.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pie {
namespace {
constexpr wchar_t InputDialogClass[]=L"ScriptPIE.DialogInput";
constexpr wchar_t EditSubProp[]=L"ScriptPIE.DlgEditSub";
constexpr int IdPrompt=101;
constexpr int IdInput=102;
constexpr int IdList=103;
constexpr int IdStatus=104;

std::wstring utf8ToWide(const std::string& utf8){
    if(utf8.empty())return {};
    int needed=MultiByteToWideChar(CP_UTF8,0,utf8.data(),int(utf8.size()),nullptr,0);
    if(needed<=0)return {};
    std::wstring out(size_t(needed),L'\0');
    MultiByteToWideChar(CP_UTF8,0,utf8.data(),int(utf8.size()),out.data(),needed);
    return out;
}
std::string wideToUtf8(const std::wstring& wide){
    if(wide.empty())return {};
    int needed=WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr);
    if(needed<=0)return {};
    std::string out(size_t(needed),'\0');
    WideCharToMultiByte(CP_UTF8,0,wide.data(),int(wide.size()),out.data(),needed,nullptr,nullptr);
    return out;
}
std::string windowTextUtf8(HWND hwnd){
    int len=GetWindowTextLengthW(hwnd);
    if(len<=0)return {};
    std::wstring w(size_t(len)+1,L'\0');
    int copied=GetWindowTextW(hwnd,w.data(),int(w.size()));
    w.resize(size_t(std::max(0,copied)));
    return wideToUtf8(w);
}
std::wstring buildFilterString(const std::string& spec){
    std::wstring out;
    std::wstring wide=utf8ToWide(spec.empty()?std::string("Todos (*.*)|*.*"):spec);
    size_t parts=0;
    size_t start=0;
    while(start<=wide.size()){
        auto bar=wide.find(L'|',start);
        auto seg=wide.substr(start,bar==std::wstring::npos?std::wstring::npos:bar-start);
        out+=seg;out.push_back(L'\0');++parts;
        if(bar==std::wstring::npos)break;
        start=bar+1;
    }
    if(parts%2!=0){out+=L"*.*";out.push_back(L'\0');}
    out.push_back(L'\0');
    return out;
}

COLORREF argbToColorRef(uint32_t argb){
    return RGB((argb>>16)&0xFFu,(argb>>8)&0xFFu,argb&0xFFu);
}
uint32_t colorRefToArgb(COLORREF c){
    return 0xFF000000u|(uint32_t(GetRValue(c))<<16)|(uint32_t(GetGValue(c))<<8)|uint32_t(GetBValue(c));
}

int CALLBACK browseCallback(HWND hwnd,UINT msg,LPARAM,LPARAM lpData){
    if(msg==BFFM_INITIALIZED){
        SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
        if(lpData){
            const auto* initial=reinterpret_cast<const std::wstring*>(lpData);
            if(!initial->empty())SendMessageW(hwnd,BFFM_SETSELECTIONW,TRUE,LPARAM(initial->c_str()));
        }
    }
    return 0;
}

struct InputDialogState {
    DialogRequest req;
    DialogOutcome outcome;
    HWND hwnd=nullptr;
    HWND inputHwnd=nullptr;
    HWND listHwnd=nullptr;
    HWND statusHwnd=nullptr;
    HWND okHwnd=nullptr;
    HFONT font=nullptr;
    bool done=false;
    bool suppress=false;
    bool deleting=false;
    bool valid=true;
    std::string prevText;
};

struct EditSubInfo {
    WNDPROC orig=nullptr;
    InputDialogState* state=nullptr;
};

LRESULT CALLBACK editSubProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
    auto* info=reinterpret_cast<EditSubInfo*>(GetPropW(hwnd,EditSubProp));
    if(!info)return DefWindowProcW(hwnd,msg,wParam,lParam);
    auto orig=info->orig;
    if(msg==WM_KEYDOWN){
        if(wParam==VK_BACK||wParam==VK_DELETE)info->state->deleting=true;
        else if(wParam!=VK_SHIFT&&wParam!=VK_CONTROL&&wParam!=VK_MENU)info->state->deleting=false;
    }else if(msg==WM_CHAR){
        if(wParam==VK_BACK)info->state->deleting=true;
        else if(wParam>=32)info->state->deleting=false;
    }else if(msg==WM_NCDESTROY){
        RemovePropW(hwnd,EditSubProp);
        SetWindowLongPtrW(hwnd,GWLP_WNDPROC,LONG_PTR(orig));
        delete info;
        return CallWindowProcW(orig,hwnd,msg,wParam,lParam);
    }
    return CallWindowProcW(orig,hwnd,msg,wParam,lParam);
}

void attachEditSubclass(HWND editHwnd,InputDialogState* state){
    if(!editHwnd)return;
    auto* info=new EditSubInfo{};
    info->orig=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(editHwnd,GWLP_WNDPROC,LONG_PTR(editSubProc)));
    info->state=state;
    SetPropW(editHwnd,EditSubProp,HANDLE(info));
}

void populateListBox(InputDialogState& st,const std::string& query){
    if(!st.listHwnd)return;
    SendMessageW(st.listHwnd,LB_RESETCONTENT,0,0);
    auto indices=dialogFilterItems(st.req.items,query);
    for(int idx:indices){
        auto w=utf8ToWide(st.req.items[size_t(idx)]);
        LRESULT row=SendMessageW(st.listHwnd,LB_ADDSTRING,0,LPARAM(w.c_str()));
        if(row!=LB_ERR)SendMessageW(st.listHwnd,LB_SETITEMDATA,WPARAM(row),LPARAM(idx));
    }
    if(!indices.empty())SendMessageW(st.listHwnd,LB_SETCURSEL,0,0);
}

void currentInputValues(const InputDialogState& st,std::string& formatted,std::string& raw,int64_t& selectedIdx){
    selectedIdx=-1;
    if(st.req.inputMode==DialogInputMode::List){
        LRESULT sel=SendMessageW(st.listHwnd,LB_GETCURSEL,0,0);
        if(sel!=LB_ERR){
            int origIdx=int(SendMessageW(st.listHwnd,LB_GETITEMDATA,WPARAM(sel),0));
            if(origIdx>=0&&size_t(origIdx)<st.req.items.size()){
                selectedIdx=origIdx;
                formatted=st.req.items[size_t(origIdx)];
                raw=formatted;
                return;
            }
        }
        formatted.clear();raw.clear();return;
    }
    if(st.req.inputMode==DialogInputMode::ComboList){
        LRESULT sel=SendMessageW(st.inputHwnd,CB_GETCURSEL,0,0);
        if(sel!=CB_ERR&&sel>=0&&size_t(sel)<st.req.items.size()){
            selectedIdx=int64_t(sel);
            formatted=st.req.items[size_t(sel)];
            raw=formatted;
            return;
        }
        formatted.clear();raw.clear();return;
    }
    formatted=windowTextUtf8(st.inputHwnd);
    if(!st.req.mask.empty()){
        auto applied=dialogApplyMask(formatted,st.req.mask);
        formatted=applied.formatted;
        raw=applied.raw;
    }else{
        raw=formatted;
    }
    if(st.req.inputMode==DialogInputMode::Combo){
        for(size_t i=0;i<st.req.items.size();++i){
            if(_stricmp(st.req.items[i].c_str(),formatted.c_str())==0){selectedIdx=int64_t(i);break;}
        }
    }
}

void updateInputValidation(InputDialogState& st){
    std::string formatted,raw;int64_t sel=-1;
    currentInputValues(st,formatted,raw,sel);
    std::string err;
    bool ok=true;
    if(st.req.inputMode==DialogInputMode::ComboList||st.req.inputMode==DialogInputMode::List){
        if(sel<0){ok=false;err="Selecione um item da lista.";}
    }
    if(ok)ok=dialogValidateInput(formatted,raw,st.req.mask,st.req.validation,err);
    st.valid=ok;
    if(st.okHwnd)EnableWindow(st.okHwnd,ok?TRUE:FALSE);
    if(st.statusHwnd){
        auto w=utf8ToWide(err);
        SetWindowTextW(st.statusHwnd,w.c_str());
    }
}

void handleMaskedEditChange(InputDialogState& st){
    if(st.suppress||st.req.mask.empty())return;
    std::string cur=windowTextUtf8(st.inputHwnd);
    // If user backspaced a fixed literal character, also drop the last filled raw character so Backspace flows smoothly.
    if(st.deleting&&cur.size()+1==st.prevText.size()&&st.prevText.compare(0,cur.size(),cur)==0){
        auto prevApplied=dialogApplyMask(st.prevText,st.req.mask);
        auto curApplied=dialogApplyMask(cur,st.req.mask);
        if(curApplied.raw==prevApplied.raw&&!curApplied.raw.empty()){
            curApplied.raw.pop_back();
            cur=curApplied.raw;
        }
    }
    auto applied=dialogApplyMask(cur,st.req.mask);
    st.prevText=applied.formatted;
    if(applied.formatted!=windowTextUtf8(st.inputHwnd)){
        st.suppress=true;
        auto w=utf8ToWide(applied.formatted);
        SetWindowTextW(st.inputHwnd,w.c_str());
        int end=int(w.size());
        if(st.req.inputMode==DialogInputMode::Combo)SendMessageW(st.inputHwnd,CB_SETEDITSEL,0,MAKELPARAM(end,end));
        else SendMessageW(st.inputHwnd,EM_SETSEL,WPARAM(end),LPARAM(end));
        st.suppress=false;
    }
}

void handleComboAutoComplete(InputDialogState& st){
    if(st.suppress||st.deleting||!st.req.autoComplete||!st.req.mask.empty()||st.req.items.empty())return;
    std::string typed=windowTextUtf8(st.inputHwnd);
    if(typed.empty())return;
    int match=dialogFindAutoComplete(st.req.items,typed);
    if(match<0)return;
    const std::string& full=st.req.items[size_t(match)];
    if(full.size()<=typed.size())return;
    st.suppress=true;
    auto wTyped=utf8ToWide(typed);
    auto wFull=utf8ToWide(full);
    SetWindowTextW(st.inputHwnd,wFull.c_str());
    SendMessageW(st.inputHwnd,CB_SETEDITSEL,0,MAKELPARAM(WORD(wTyped.size()),WORD(wFull.size())));
    st.suppress=false;
}

void confirmInputDialog(InputDialogState& st){
    updateInputValidation(st);
    if(!st.valid)return;
    std::string formatted,raw;int64_t sel=-1;
    currentInputValues(st,formatted,raw,sel);
    st.outcome.accepted=true;
    st.outcome.result=DialogResult::Ok;
    st.outcome.text=std::move(formatted);
    st.outcome.rawText=std::move(raw);
    st.outcome.selectedIndex=sel;
    st.done=true;
    DestroyWindow(st.hwnd);
}

void cancelInputDialog(InputDialogState& st){
    st.outcome={};
    st.outcome.accepted=false;
    st.outcome.result=DialogResult::Cancel;
    st.done=true;
    DestroyWindow(st.hwnd);
}

LRESULT CALLBACK inputDialogProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam){
    if(msg==WM_NCCREATE){
        auto* cs=reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* st=reinterpret_cast<InputDialogState*>(cs->lpCreateParams);
        if(st)st->hwnd=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(st));
        return DefWindowProcW(hwnd,msg,wParam,lParam);
    }
    auto* st=reinterpret_cast<InputDialogState*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!st)return DefWindowProcW(hwnd,msg,wParam,lParam);

    switch(msg){
    case WM_CTLCOLORSTATIC:{
        if(HWND(lParam)==st->statusHwnd){
            HDC hdc=HDC(wParam);
            SetTextColor(hdc,RGB(190,30,30));
            SetBkMode(hdc,TRANSPARENT);
            return LRESULT(GetSysColorBrush(COLOR_BTNFACE));
        }
        break;
    }
    case WM_COMMAND:{
        WORD id=LOWORD(wParam);
        WORD code=HIWORD(wParam);
        if(id==IDOK){confirmInputDialog(*st);return 0;}
        if(id==IDCANCEL){cancelInputDialog(*st);return 0;}
        if(id==IdInput&&!st->suppress){
            if(st->req.inputMode==DialogInputMode::List&&code==EN_CHANGE){
                populateListBox(*st,windowTextUtf8(st->inputHwnd));
                updateInputValidation(*st);
            }else if((st->req.inputMode==DialogInputMode::Text||st->req.inputMode==DialogInputMode::Password)&&code==EN_CHANGE){
                handleMaskedEditChange(*st);
                updateInputValidation(*st);
            }else if(st->req.inputMode==DialogInputMode::Combo){
                if(code==CBN_EDITCHANGE){
                    handleMaskedEditChange(*st);
                    handleComboAutoComplete(*st);
                    updateInputValidation(*st);
                }else if(code==CBN_SELCHANGE){
                    LRESULT sel=SendMessageW(st->inputHwnd,CB_GETCURSEL,0,0);
                    if(sel!=CB_ERR&&size_t(sel)<st->req.items.size()){
                        st->suppress=true;
                        auto w=utf8ToWide(st->req.items[size_t(sel)]);
                        SetWindowTextW(st->inputHwnd,w.c_str());
                        st->suppress=false;
                    }
                    updateInputValidation(*st);
                }
            }else if(st->req.inputMode==DialogInputMode::ComboList&&code==CBN_SELCHANGE){
                updateInputValidation(*st);
            }
        }
        if(id==IdList){
            if(code==LBN_SELCHANGE)updateInputValidation(*st);
            else if(code==LBN_DBLCLK)confirmInputDialog(*st);
        }
        return 0;
    }
    case WM_CLOSE:
        cancelInputDialog(*st);
        return 0;
    case WM_DESTROY:
        st->done=true;
        PostQuitMessage(0);
        return 0;
    default:break;
    }
    return DefWindowProcW(hwnd,msg,wParam,lParam);
}

DialogOutcome runInputDialog(const DialogRequest& req,const std::atomic<bool>& cancelFlag){
    HINSTANCE hInst=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc=inputDialogProc;
    wc.hInstance=hInst;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=HBRUSH(COLOR_BTNFACE+1);
    wc.lpszClassName=InputDialogClass;
    RegisterClassW(&wc);

    InputDialogState st;
    st.req=req;
    st.font=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                        DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");

    const bool isList=req.inputMode==DialogInputMode::List;
    const int clientW=420;
    const int clientH=isList?300:168;
    const DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;
    const DWORD exStyle=WS_EX_TOPMOST|WS_EX_DLGMODALFRAME;
    RECT wr{0,0,clientW,clientH};
    AdjustWindowRectEx(&wr,style,FALSE,exStyle);
    int winW=wr.right-wr.left;
    int winH=wr.bottom-wr.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int posX=work.left+std::max(0,int((work.right-work.left)-winW)/2);
    int posY=work.top+std::max(0,int((work.bottom-work.top)-winH)/2);

    auto titleW=utf8ToWide(req.title.empty()?std::string("Entrada"):req.title);
    HWND hwnd=CreateWindowExW(exStyle,InputDialogClass,titleW.c_str(),style,
                              posX,posY,winW,winH,nullptr,nullptr,hInst,&st);
    if(!hwnd){
        if(st.font)DeleteObject(st.font);
        return {};
    }

    auto setFont=[&](HWND h){if(h&&st.font)SendMessageW(h,WM_SETFONT,WPARAM(st.font),TRUE);};

    auto promptW=utf8ToWide(req.prompt);
    HWND lblPrompt=CreateWindowExW(0,L"STATIC",promptW.c_str(),WS_CHILD|WS_VISIBLE|SS_LEFT,
                                   14,12,clientW-28,36,hwnd,HMENU(UINT_PTR(IdPrompt)),hInst,nullptr);
    setFont(lblPrompt);

    int statusY=90;
    int btnY=clientH-42;
    if(isList){
        int listY=54;
        if(req.autoComplete){
            auto initW=utf8ToWide(req.text);
            st.inputHwnd=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",initW.c_str(),
                                         WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                                         14,54,clientW-28,24,hwnd,HMENU(UINT_PTR(IdInput)),hInst,nullptr);
            setFont(st.inputHwnd);
            listY=84;
        }
        st.listHwnd=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",
                                    WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY,
                                    14,listY,clientW-28,btnY-listY-26,hwnd,HMENU(UINT_PTR(IdList)),hInst,nullptr);
        setFont(st.listHwnd);
        populateListBox(st,req.autoComplete?req.text:std::string{});
        if(!req.text.empty()){
            for(size_t i=0;i<req.items.size();++i){
                if(_stricmp(req.items[i].c_str(),req.text.c_str())==0){
                    LRESULT cnt=SendMessageW(st.listHwnd,LB_GETCOUNT,0,0);
                    for(LRESULT r=0;r<cnt;++r){
                        if(int(SendMessageW(st.listHwnd,LB_GETITEMDATA,WPARAM(r),0))==int(i)){
                            SendMessageW(st.listHwnd,LB_SETCURSEL,WPARAM(r),0);break;
                        }
                    }
                    break;
                }
            }
        }
        statusY=btnY-22;
    }else if(req.inputMode==DialogInputMode::Combo||req.inputMode==DialogInputMode::ComboList){
        DWORD cbStyle=WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|
            (req.inputMode==DialogInputMode::ComboList?CBS_DROPDOWNLIST:(CBS_DROPDOWN|CBS_AUTOHSCROLL));
        st.inputHwnd=CreateWindowExW(0,L"COMBOBOX",L"",cbStyle,
                                     14,54,clientW-28,220,hwnd,HMENU(UINT_PTR(IdInput)),hInst,nullptr);
        setFont(st.inputHwnd);
        int defaultIdx=-1;
        for(size_t i=0;i<req.items.size();++i){
            auto w=utf8ToWide(req.items[i]);
            SendMessageW(st.inputHwnd,CB_ADDSTRING,0,LPARAM(w.c_str()));
            if(!req.text.empty()&&_stricmp(req.items[i].c_str(),req.text.c_str())==0)defaultIdx=int(i);
        }
        if(req.inputMode==DialogInputMode::ComboList){
            if(defaultIdx>=0)SendMessageW(st.inputHwnd,CB_SETCURSEL,WPARAM(defaultIdx),0);
            else if(!req.items.empty())SendMessageW(st.inputHwnd,CB_SETCURSEL,0,0);
        }else{
            std::string initialText=req.mask.empty()?req.text:dialogApplyMask(req.text,req.mask).formatted;
            st.prevText=initialText;
            auto w=utf8ToWide(initialText);
            SetWindowTextW(st.inputHwnd,w.c_str());
            COMBOBOXINFO cbi{};
            cbi.cbSize=sizeof(cbi);
            if(GetComboBoxInfo(st.inputHwnd,&cbi)&&cbi.hwndItem)attachEditSubclass(cbi.hwndItem,&st);
        }
    }else{
        DWORD edStyle=WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL|
            (req.inputMode==DialogInputMode::Password?ES_PASSWORD:0u);
        std::string initialText=req.mask.empty()?req.text:dialogApplyMask(req.text,req.mask).formatted;
        st.prevText=initialText;
        auto w=utf8ToWide(initialText);
        st.inputHwnd=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",w.c_str(),edStyle,
                                     14,54,clientW-28,26,hwnd,HMENU(UINT_PTR(IdInput)),hInst,nullptr);
        setFont(st.inputHwnd);
        attachEditSubclass(st.inputHwnd,&st);
    }

    st.statusHwnd=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_LEFT,
                                  14,statusY,clientW-28,20,hwnd,HMENU(UINT_PTR(IdStatus)),hInst,nullptr);
    setFont(st.statusHwnd);

    st.okHwnd=CreateWindowExW(0,L"BUTTON",L"OK",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,
                              clientW-190,btnY,84,28,hwnd,HMENU(UINT_PTR(IDOK)),hInst,nullptr);
    HWND cancelHwnd=CreateWindowExW(0,L"BUTTON",L"Cancelar",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
                                    clientW-98,btnY,84,28,hwnd,HMENU(UINT_PTR(IDCANCEL)),hInst,nullptr);
    setFont(st.okHwnd);
    setFont(cancelHwnd);

    updateInputValidation(st);
    ShowWindow(hwnd,SW_SHOW);
    SetForegroundWindow(hwnd);
    if(st.inputHwnd){
        SetFocus(st.inputHwnd);
        if(req.inputMode==DialogInputMode::Text||req.inputMode==DialogInputMode::Password)
            SendMessageW(st.inputHwnd,EM_SETSEL,0,-1);
    }else if(st.listHwnd){
        SetFocus(st.listHwnd);
    }

    MSG msg{};
    while(!st.done&&GetMessageW(&msg,nullptr,0,0)>0){
        if(cancelFlag.load()){cancelInputDialog(st);break;}
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN){
            confirmInputDialog(st);
            continue;
        }
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){
            cancelInputDialog(st);
            continue;
        }
        if(!IsDialogMessageW(hwnd,&msg)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if(IsWindow(hwnd))DestroyWindow(hwnd);
    if(st.font)DeleteObject(st.font);
    return st.outcome;
}

std::mutex customColorsMutex;
COLORREF customColors[16]{
    RGB(255,255,255),RGB(0,0,0),RGB(255,0,255),RGB(0,255,128),
    RGB(255,64,64),RGB(64,160,255),RGB(255,220,64),RGB(160,100,255),
    RGB(30,30,30),RGB(50,56,68),RGB(16,20,28),RGB(220,220,220),
    RGB(0,180,90),RGB(220,120,20),RGB(200,40,120),RGB(40,200,200)
};

DialogOutcome executeWin32Dialog(const DialogRequest& req,const std::atomic<bool>& cancelFlag){
    DialogOutcome out;
    if(cancelFlag.load()){out.result=DialogResult::Cancel;return out;}

    switch(req.kind){
    case DialogKind::Message:{
        UINT flags=MB_TOPMOST|MB_SETFOREGROUND;
        switch(req.buttons){
        case DialogButtons::Ok:flags|=MB_OK;break;
        case DialogButtons::OkCancel:flags|=MB_OKCANCEL;break;
        case DialogButtons::YesNo:flags|=MB_YESNO;break;
        case DialogButtons::YesNoCancel:flags|=MB_YESNOCANCEL;break;
        case DialogButtons::RetryCancel:flags|=MB_RETRYCANCEL;break;
        }
        switch(req.icon){
        case DialogIcon::None:break;
        case DialogIcon::Info:flags|=MB_ICONINFORMATION;break;
        case DialogIcon::Question:flags|=MB_ICONQUESTION;break;
        case DialogIcon::Warning:flags|=MB_ICONWARNING;break;
        case DialogIcon::Error:flags|=MB_ICONERROR;break;
        }
        auto textW=utf8ToWide(req.text);
        auto titleW=utf8ToWide(req.title.empty()?std::string("ScriptPIE"):req.title);
        int ret=MessageBoxW(nullptr,textW.c_str(),titleW.c_str(),flags);
        if(cancelFlag.load()){out.accepted=false;out.result=DialogResult::Cancel;return out;}
        switch(ret){
        case IDOK:out.result=DialogResult::Ok;out.accepted=true;break;
        case IDYES:out.result=DialogResult::Yes;out.accepted=true;break;
        case IDRETRY:out.result=DialogResult::Retry;out.accepted=true;break;
        case IDNO:out.result=DialogResult::No;out.accepted=false;break;
        default:out.result=DialogResult::Cancel;out.accepted=false;break;
        }
        return out;
    }
    case DialogKind::OpenFile:
    case DialogKind::SaveFile:{
        wchar_t fileBuf[4096]{};
        auto titleW=utf8ToWide(req.title);
        auto filterW=buildFilterString(req.filter);
        auto initW=utf8ToWide(req.initialPath);
        std::wstring initDir;
        if(!initW.empty()){
            DWORD attr=GetFileAttributesW(initW.c_str());
            if(attr!=INVALID_FILE_ATTRIBUTES&&(attr&FILE_ATTRIBUTE_DIRECTORY)){
                initDir=initW;
            }else if(req.kind==DialogKind::SaveFile){
                size_t copyLen=std::min(initW.size(),size_t(4095));
                std::memcpy(fileBuf,initW.data(),copyLen*sizeof(wchar_t));
                fileBuf[copyLen]=L'\0';
            }else{
                initDir=initW;
            }
        }
        OPENFILENAMEW ofn{};
        ofn.lStructSize=sizeof(ofn);
        ofn.lpstrFilter=filterW.c_str();
        ofn.nFilterIndex=1;
        ofn.lpstrFile=fileBuf;
        ofn.nMaxFile=4096;
        ofn.lpstrInitialDir=initDir.empty()?nullptr:initDir.c_str();
        ofn.lpstrTitle=titleW.empty()?nullptr:titleW.c_str();
        ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|
            (req.kind==DialogKind::OpenFile?(OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST):OFN_OVERWRITEPROMPT);
        BOOL ok=req.kind==DialogKind::OpenFile?GetOpenFileNameW(&ofn):GetSaveFileNameW(&ofn);
        if(ok&&!cancelFlag.load()){
            out.accepted=true;
            out.result=DialogResult::Ok;
            out.text=wideToUtf8(std::wstring(fileBuf));
            out.rawText=out.text;
        }else{
            out.accepted=false;
            out.result=DialogResult::Cancel;
        }
        return out;
    }
    case DialogKind::SelectFolder:{
        auto titleW=utf8ToWide(req.title);
        auto initW=utf8ToWide(req.initialPath);
        BROWSEINFOW bi{};
        bi.lpszTitle=titleW.c_str();
        bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_EDITBOX;
        bi.lpfn=browseCallback;
        bi.lParam=LPARAM(&initW);
        PIDLIST_ABSOLUTE pidl=SHBrowseForFolderW(&bi);
        if(pidl){
            wchar_t pathBuf[MAX_PATH]{};
            if(SHGetPathFromIDListW(pidl,pathBuf)&&!cancelFlag.load()){
                out.accepted=true;
                out.result=DialogResult::Ok;
                out.text=wideToUtf8(std::wstring(pathBuf));
                out.rawText=out.text;
            }else{
                out.result=DialogResult::Cancel;
            }
            CoTaskMemFree(pidl);
        }else{
            out.result=DialogResult::Cancel;
        }
        return out;
    }
    case DialogKind::Color:{
        COLORREF localCust[16]{};
        {
            std::lock_guard lock(customColorsMutex);
            std::memcpy(localCust,customColors,sizeof(localCust));
        }
        CHOOSECOLORW cc{};
        cc.lStructSize=sizeof(cc);
        cc.rgbResult=argbToColorRef(req.initialColor);
        cc.lpCustColors=localCust;
        cc.Flags=CC_FULLOPEN|CC_RGBINIT;
        if(ChooseColorW(&cc)&&!cancelFlag.load()){
            {
                std::lock_guard lock(customColorsMutex);
                std::memcpy(customColors,localCust,sizeof(localCust));
            }
            out.accepted=true;
            out.result=DialogResult::Ok;
            out.colorValue=colorRefToArgb(cc.rgbResult);
        }else{
            out.accepted=false;
            out.result=DialogResult::Cancel;
            out.colorValue=req.initialColor;
        }
        return out;
    }
    case DialogKind::Input:
        return runInputDialog(req,cancelFlag);
    }
    return out;
}

BOOL CALLBACK closeThreadWindowProc(HWND hwnd,LPARAM){
    if(IsWindow(hwnd)){
        PostMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDCANCEL,BN_CLICKED),0);
        PostMessageW(hwnd,WM_CLOSE,0,0);
        // Handle MB_YESNO message boxes where WM_CLOSE is disabled by Win32.
        wchar_t cls[32]{};
        if(GetClassNameW(hwnd,cls,32)>0&&wcscmp(cls,L"#32770")==0){
            if(GetDlgItem(hwnd,IDNO))PostMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDNO,BN_CLICKED),0);
            else if(GetDlgItem(hwnd,IDOK))PostMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDOK,BN_CLICKED),0);
        }
    }
    return TRUE;
}

class WindowsDialogSession final : public DialogSession {
public:
    explicit WindowsDialogSession(DialogRequest req){
        thread_=std::thread([this,req=std::move(req)]()mutable{
            threadId_.store(GetCurrentThreadId());
            HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            DialogOutcome res;
            try{res=executeWin32Dialog(req,cancelRequested_);}
            catch(...){res={};res.result=DialogResult::Cancel;}
            if(SUCCEEDED(hr))CoUninitialize();
            {
                std::lock_guard lock(mutex_);
                outcome_=std::move(res);
                done_=true;
            }
            cv_.notify_all();
        });
    }
    ~WindowsDialogSession()override{
        cancel();
    }
    bool finished()const override{
        std::lock_guard lock(mutex_);
        return done_;
    }
    bool waitFor(std::chrono::milliseconds timeout)override{
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock,timeout,[this]{return done_;});
    }
    DialogOutcome outcome()const override{
        std::lock_guard lock(mutex_);
        return outcome_;
    }
    void cancel()override{
        cancelRequested_.store(true);
        for(int attempt=0;attempt<100;++attempt){
            {
                std::lock_guard lock(mutex_);
                if(done_)break;
            }
            DWORD tid=threadId_.load();
            if(tid!=0)EnumThreadWindows(tid,closeThreadWindowProc,0);
            std::unique_lock lock(mutex_);
            if(cv_.wait_for(lock,std::chrono::milliseconds(20),[this]{return done_;}))break;
        }
        if(thread_.joinable()){
            if(std::this_thread::get_id()==thread_.get_id())thread_.detach();
            else thread_.join();
        }
    }
private:
    std::atomic<DWORD> threadId_{0};
    std::atomic<bool> cancelRequested_{false};
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool done_=false;
    DialogOutcome outcome_;
    std::thread thread_;
};

class WindowsDialogService final : public DialogService {
public:
    std::shared_ptr<DialogSession> start(const DialogRequest& request,Location at)const override{
        try{
            return std::make_shared<WindowsDialogSession>(request);
        }catch(const std::exception& e){
            throw Error(at,e.what(),ErrorCode::Internal);
        }
    }
};
}

std::shared_ptr<const DialogService> windowsDialogService(){
    return std::make_shared<WindowsDialogService>();
}
}
