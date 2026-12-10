#include "Core/DialogService.h"
#include "Core/Script.h"
#include "Core/StringEncoding.h"
#include "Core/Temporal.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
bool resolveNone(const std::string&,pie::PropertyInfo&){return false;}

struct MockSession final : public pie::DialogSession {
    pie::DialogRequest request;
    mutable std::mutex mutex;
    std::condition_variable cv;
    bool done=false;
    bool cancelled=false;
    pie::DialogOutcome result;

    explicit MockSession(pie::DialogRequest req):request(std::move(req)){}
    void complete(pie::DialogOutcome out){
        {
            std::lock_guard lock(mutex);
            result=std::move(out);
            done=true;
        }
        cv.notify_all();
    }
    bool finished()const override{
        std::lock_guard lock(mutex);
        return done;
    }
    bool waitFor(std::chrono::milliseconds timeout)override{
        std::unique_lock lock(mutex);
        return cv.wait_for(lock,timeout,[this]{return done;});
    }
    pie::DialogOutcome outcome()const override{
        std::lock_guard lock(mutex);
        return result;
    }
    void cancel()override{
        {
            std::lock_guard lock(mutex);
            cancelled=true;
            done=true;
        }
        cv.notify_all();
    }
};

struct MockDialogService final : public pie::DialogService {
    mutable std::vector<std::shared_ptr<MockSession>> sessions;
    mutable std::vector<pie::DialogOutcome> scriptedOutcomes;
    mutable bool autoCompleteImmediate=true;

    std::shared_ptr<pie::DialogSession> start(const pie::DialogRequest& request,pie::Location)const override{
        auto s=std::make_shared<MockSession>(request);
        sessions.push_back(s);
        if(autoCompleteImmediate&&!scriptedOutcomes.empty()){
            auto out=scriptedOutcomes.front();
            scriptedOutcomes.erase(scriptedOutcomes.begin());
            s->complete(out);
        }
        return s;
    }
};

void testMasksAndValidation(){
    // Date mask & validation
    std::string mask;pie::DialogValidation val=pie::DialogValidation::None;
    pie::dialogParseMaskSpec("DATA;99/99/9999",pie::DialogValidation::None,mask,val);
    require(mask=="99/99/9999"&&val==pie::DialogValidation::Date,"parse DATA;99/99/9999");

    pie::dialogParseMaskSpec("data",pie::DialogValidation::None,mask,val);
    require(mask=="99/99/9999"&&val==pie::DialogValidation::Date,"bare DATA defaults to 99/99/9999");

    pie::dialogParseMaskSpec("NUM;9999",pie::DialogValidation::None,mask,val);
    require(mask=="9999"&&val==pie::DialogValidation::Number,"parse NUM;9999");

    auto d1=pie::dialogApplyMask("03122026","99/99/9999");
    require(d1.formatted=="03/12/2026"&&d1.raw=="03122026"&&d1.complete,"date mask formatting");

    auto dPartial=pie::dialogApplyMask("0312","99/99/9999");
    require(dPartial.formatted=="03/12"&&dPartial.raw=="0312"&&!dPartial.complete,"partial mask incomplete");

    auto cpf=pie::dialogApplyMask("12345678901","999.999.999-99");
    require(cpf.formatted=="123.456.789-01"&&cpf.raw=="12345678901"&&cpf.complete,"CPF mask formatting");

    auto phone=pie::dialogApplyMask("11987654321","(99) 99999-9999");
    require(phone.formatted=="(11) 98765-4321"&&phone.raw=="11987654321"&&phone.complete,"phone mask with leading literal");

    std::string err;
    require(pie::dialogValidateInput("29/02/2024","29022024","99/99/9999",pie::DialogValidation::Date,err),"leap year 29/02/2024 valid");
    require(!pie::dialogValidateInput("29/02/2025","29022025","99/99/9999",pie::DialogValidation::Date,err),"non-leap 29/02/2025 invalid");
    require(!pie::dialogValidateInput("31/04/2026","31042026","99/99/9999",pie::DialogValidation::Date,err),"31/04/2026 invalid");
    require(pie::dialogValidateInput("2026-12-03","20261203","9999-99-99",pie::DialogValidation::Date,err),"ISO YYYY-MM-DD valid");

    require(pie::dialogValidateInput("-42.5","-42.5","",pie::DialogValidation::Number,err),"negative decimal valid");
    require(pie::dialogValidateInput("3,14","3,14","",pie::DialogValidation::Number,err),"comma decimal valid");
    require(!pie::dialogValidateInput("12.3.4","12.3.4","",pie::DialogValidation::Number,err),"double decimal invalid");
    require(!pie::dialogValidateInput("abc","abc","",pie::DialogValidation::Number,err),"alpha number invalid");

    std::vector<std::string> ports{"COM1","COM10","COM2","LPT1"};
    require(pie::dialogFindAutoComplete(ports,"com1")==0,"autocomplete case-insensitive prefix");
    require(pie::dialogFindAutoComplete(ports,"com2")==2,"autocomplete COM2");
    require(pie::dialogFindAutoComplete(ports,"usb")==-1,"autocomplete miss");
    auto filtered=pie::dialogFilterItems(ports,"com");
    require(filtered.size()==3&&filtered[0]==0&&filtered[2]==2,"filter substring matches");
}

void testBlockingPersistentConfigAndArrays(){
    const std::string startup=
        "Public ResMsg As Long\n"
        "Public ResFile As String\n"
        "Public ResColorOk As UInteger\n"
        "Public ResColorCancel As UInteger\n"
        "Public ResCancelAcc As Boolean\n"
        "Public ResInput1 As String\n"
        "Public ResRaw1 As String\n"
        "Public ResInput2 As String\n"
        "Public CountPipe As Long\n"
        "Public CountArr As Long\n"
        "Public CountReset As Long\n"
        "Dim Lista(2) As String\n"
        "Lista(0) = \"A1\"\n"
        "Lista(1) = \"B2\"\n"
        "Lista(2) = \"C3\"\n"
        "ResMsg = Dialog.Message(\"Salvar?\", \"Teste\", DialogButtons.YesNo, DialogIcon.Question)\n"
        "ResFile = Dialog.OpenFile(\"Abrir\", \"INI (*.ini)|*.ini\", \"C:\\Temp\")\n"
        "ResColorOk = Dialog.Color(RGB(10, 20, 30))\n"
        "ResColorCancel = Dialog.Color(RGB(11, 22, 33))\n"
        "ResCancelAcc = Dialog.Accepted\n"
        "With Dialog\n"
        "    .InputMode = DialogInputMode.Combo\n"
        "    .AutoComplete = True\n"
        "    .SetItems(\"COM1|COM2\")\n"
        "    .AddItem(\"COM3\")\n"
        "    CountPipe = .ItemCount\n"
        "    ResInput1 = .Input(\"Data:\", \"Cad\", \"\", \"DATA;99/99/9999\")\n"
        "    ResRaw1 = .RawText\n"
        "    // Config persists (no auto-reset): InputMode and Items remain intact\n"
        "    ResInput2 = .Input(\"Porta:\")\n"
        "    .SetItems(Lista)\n"
        "    CountArr = .ItemCount\n"
        "    .Reset()\n"
        "    CountReset = .ItemCount\n"
        "End With\n";

    auto service=std::make_shared<MockDialogService>();
    service->scriptedOutcomes={
        {true,pie::DialogResult::Yes,"","",-1,0},
        {true,pie::DialogResult::Ok,"C:\\Temp\\jogo.ini","C:\\Temp\\jogo.ini",-1,0},
        {true,pie::DialogResult::Ok,"","",-1,0xFF00FF80u},
        {false,pie::DialogResult::Cancel,"","",-1,0xFF0B1621u},
        {true,pie::DialogResult::Ok,"03/12/2026","03122026",-1,0},
        {true,pie::DialogResult::Ok,"COM2","COM2",1,0}
    };
    auto program=pie::compile("","",startup,resolveNone);
    program.dialogService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    require(std::get<int64_t>(vars.at("resmsg"))==int64_t(pie::DialogResult::Yes),"Message returned Yes");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("resfile")),pie::StringCode::Unicode,{})=="C:\\Temp\\jogo.ini","OpenFile returned path");
    require(uint32_t(std::get<int64_t>(vars.at("rescolorok")))==0xFF00FF80u,"Color returned chosen color");
    require(uint32_t(std::get<int64_t>(vars.at("rescolorcancel")))==0xFF0B1621u&&!std::get<bool>(vars.at("rescancelacc")),"Canceled Color preserves initial color and Accepted=False");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("resinput1")),pie::StringCode::Unicode,{})=="03/12/2026","Input returns masked text");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("resraw1")),pie::StringCode::Unicode,{})=="03122026","RawText returns unmasked chars");
    require(pie::stringToUtf8(std::get<pie::StringValue>(vars.at("resinput2")),pie::StringCode::Unicode,{})=="COM2","Second Input call succeeds");
    require(std::get<int64_t>(vars.at("countpipe"))==3,"SetItems pipe + AddItem = 3");
    require(std::get<int64_t>(vars.at("countarr"))==3,"SetItems String() = 3");
    require(std::get<int64_t>(vars.at("countreset"))==0,"Reset clears items");

    require(service->sessions.size()==6,"6 dialogs opened");
    require(service->sessions[4]->request.validation==pie::DialogValidation::Date&&service->sessions[4]->request.mask=="99/99/9999","DATA;99/99/9999 parsed into request");
    require(service->sessions[5]->request.inputMode==pie::DialogInputMode::Combo&&service->sessions[5]->request.items.size()==3,"InputMode and items persisted without auto-reset");
}

void testAsyncSnapshotsAndCancellation(){
    const std::string startup=
        "Public Started1 As Boolean\n"
        "Public StartedDup As Boolean\n"
        "Public Run1 As Boolean\n"
        "Public Done1 As Boolean\n"
        "Public Done2A As Boolean\n"
        "Public Done2B As Boolean\n"
        "Public Done3 As Boolean\n"
        "Public ValColor As UInteger\n"
        "Public Passo As Long\n"
        "Started1 = Dialog.StartColor(RGB(1, 2, 3))\n"
        "StartedDup = Dialog.StartColor(RGB(4, 5, 6))\n";
    const std::string loop=
        "Passo += 1\n"
        "If Passo = 1 Then\n"
        "    Run1 = Dialog.Running\n"
        "    Done1 = Dialog.Done\n"
        "ElseIf Passo = 2 Then\n"
        "    Done2A = Dialog.Done\n"
        "    Done2B = Dialog.Done\n"
        "    ValColor = Dialog.ColorValue\n"
        "ElseIf Passo = 3 Then\n"
        "    Done3 = Dialog.Done\n"
        "End If\n";

    auto service=std::make_shared<MockDialogService>();
    service->autoCompleteImmediate=false;
    auto program=pie::compile(loop,"",startup,resolveNone);
    program.dialogService=service;
    pie::Runtime runtime(std::move(program));
    runtime.initialize(pie::InputFrame{});

    runtime.cycleFrame(pie::InputFrame{});
    // Complete async dialog before Cycle 2
    service->sessions[0]->complete({true,pie::DialogResult::Ok,"","",-1,0xFF123456u});
    runtime.cycleFrame(pie::InputFrame{});
    runtime.cycleFrame(pie::InputFrame{});

    auto vars=runtime.inspectedVariables(false);
    require(std::get<bool>(vars.at("started1"))==true,"StartColor succeeded");
    require(std::get<bool>(vars.at("starteddup"))==false,"Duplicate StartColor returns False while running");
    require(std::get<bool>(vars.at("run1"))==true&&std::get<bool>(vars.at("done1"))==false,"Cycle 1 running, not done");
    require(std::get<bool>(vars.at("done2a"))&&std::get<bool>(vars.at("done2b")),"Done stable across entire Cycle 2");
    require(uint32_t(std::get<int64_t>(vars.at("valcolor")))==0xFF123456u,"ColorValue captured on Done");
    require(std::get<bool>(vars.at("done3"))==false,"Done cleared on Cycle 3");

    // Blocking dialog canceled cooperatively via Stop flag
    {
        auto cancelSvc=std::make_shared<MockDialogService>();
        cancelSvc->autoCompleteImmediate=false;
        auto p=pie::compile("Dim R As Long\nR = Dialog.Message(\"Espere\")\n","",resolveNone);
        p.dialogService=cancelSvc;
        pie::Runtime rt(std::move(p));
        std::atomic_bool stopFlag{false};
        std::thread stopper([&]{std::this_thread::sleep_for(std::chrono::milliseconds(40));stopFlag.store(true);});
        bool cancelled=false;
        try{rt.cycleFrame(pie::InputFrame{},&stopFlag);}
        catch(const pie::Error& e){cancelled=e.code==pie::ErrorCode::Cancelled;}
        stopper.join();
        require(cancelled,"blocking Dialog exits cleanly on Stop");
        require(cancelSvc->sessions.size()==1&&cancelSvc->sessions[0]->cancelled,"blocking session cancelled on Stop");
    }

    // Compile-time rejections (read-only + worker)
    {
        bool threw=false;
        try{pie::compile("Dialog.Done = True\n","",resolveNone);}catch(const pie::Error&){threw=true;}
        require(threw,"Dialog.Done is read-only");
    }
    {
        bool threw=false;
        try{
            pie::compile("Dim T As New Thread\nT.Execute = AddressOf Job\nT.Start()\n",
                         "Function Job(ByVal X As Long) As Long\n    Dialog.Message(\"Oi\")\n    Return 0\nEnd Function\n",resolveNone);
        }catch(const pie::Error&){threw=true;}
        require(threw,"Dialog rejected inside Thread worker");
    }
}
}

int main(){
    try{
        testMasksAndValidation();
        testBlockingPersistentConfigAndArrays();
        testAsyncSnapshotsAndCancellation();
        std::cout<<"PASS: "<<checks<<" Dialog core checks (masks, Date/Number validation, Combo/List, blocking, async snapshots, Stop cancel)\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";
        return 1;
    }
}
