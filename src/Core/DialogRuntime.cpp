#include "Script.h"
#include "DialogService.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>

namespace pie {
namespace {
constexpr size_t MaxDialogItems=4096;

int64_t dlgInt(const Value& v,Location at){
    return std::get<int64_t>(detail::convert(v,"long",at));
}
uint32_t dlgColor(const Value& v,Location at){
    uint32_t c=uint32_t(std::get<int64_t>(detail::convert(v,"uinteger",at)));
    if((c&0xFF000000u)==0&&c!=0)c|=0xFF000000u;
    return c;
}
std::string dlgUtf8(const Value& v,StringCode code,Location at){
    auto s=std::get_if<StringValue>(&v);
    if(!s)throw Error(at,"Dialog requer String.",ErrorCode::TypeMismatch);
    return stringToUtf8(*s,code,at);
}
std::vector<std::string> splitPipeItems(const std::string& text){
    std::vector<std::string> out;
    if(text.empty())return out;
    size_t start=0;
    for(;;){
        auto bar=text.find('|',start);
        if(out.size()>=MaxDialogItems)break;
        out.push_back(text.substr(start,bar==std::string::npos?std::string::npos:bar-start));
        if(bar==std::string::npos)break;
        start=bar+1;
    }
    return out;
}
}

DialogState& Runtime::dialogState(){
    if(!dialog_)dialog_=std::make_unique<DialogState>();
    return *dialog_;
}

void Runtime::snapshotDialog(){
    if(!dialog_)return;
    dialog_->cycleDone=false;
    if(dialog_->session&&dialog_->session->finished()){
        auto outcome=dialog_->session->outcome();
        dialog_->session.reset();
        dialog_->applyOutcome(outcome);
        dialog_->cycleDone=true;
    }
}

void Runtime::closeDialog() noexcept{
    if(!dialog_)return;
    if(dialog_->session){
        try{dialog_->session->cancel();}catch(...){}
        dialog_->session.reset();
    }
    dialog_->running=false;
}

Value Runtime::dialogGet(const std::string& name,Location at){
    if(worker_)throw Error(at,"Dialog indisponivel em worker.",ErrorCode::Uninitialized);
    auto& state=dialogState();
    if(name=="dialog.running"){
        return state.session?!state.session->finished():false;
    }
    if(name=="dialog.done")return state.cycleDone;
    if(name=="dialog.accepted")return state.accepted;
    if(name=="dialog.result")return int64_t(state.result);
    if(name=="dialog.text")return encodeString(state.text,program_.stringCode,at);
    if(name=="dialog.rawtext")return encodeString(state.rawText,program_.stringCode,at);
    if(name=="dialog.selectedindex")return state.selectedIndex;
    if(name=="dialog.colorvalue")return int64_t(state.colorValue);
    if(name=="dialog.itemcount")return int64_t(state.items.size());
    if(name=="dialog.inputmode")return int64_t(state.inputMode);
    if(name=="dialog.validation")return int64_t(state.validation);
    if(name=="dialog.autocomplete")return state.autoComplete;
    if(name=="dialog.mask")return encodeString(state.mask,program_.stringCode,at);
    throw Error(at,"Propriedade Dialog desconhecida: "+name);
}

void Runtime::dialogSet(const std::string& name,const Value& value,Location at){
    if(worker_)throw Error(at,"Dialog indisponivel em worker.",ErrorCode::Uninitialized);
    auto& state=dialogState();
    if(name=="dialog.inputmode"){
        int64_t v=dlgInt(value,at);
        if(v<0||v>int64_t(DialogInputMode::List))throw Error(at,"DialogInputMode invalido.");
        state.inputMode=DialogInputMode(v);return;
    }
    if(name=="dialog.validation"){
        int64_t v=dlgInt(value,at);
        if(v<0||v>int64_t(DialogValidation::Number))throw Error(at,"DialogValidation invalido.");
        state.validation=DialogValidation(v);return;
    }
    if(name=="dialog.autocomplete"){
        state.autoComplete=detail::strictBool(value,at);return;
    }
    if(name=="dialog.mask"){
        state.mask=dlgUtf8(value,program_.stringCode,at);return;
    }
    throw Error(at,"Propriedade Dialog somente leitura ou desconhecida: "+name);
}

Value Runtime::dialogCall(const std::string& name,const std::vector<Expression>& arguments,Location at){
    if(worker_)throw Error(at,"Dialog indisponivel em worker.",ErrorCode::Uninitialized);
    auto& state=dialogState();

    if(name=="dialog.reset"){state.resetConfig();return int64_t(0);}
    if(name=="dialog.clearitems"){state.items.clear();return int64_t(0);}
    if(name=="dialog.additem"){
        if(state.items.size()>=MaxDialogItems)throw Error(at,"Limite de 4096 itens em Dialog excedido.",ErrorCode::ResourceLimit);
        state.items.push_back(dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
        return int64_t(0);
    }
    if(name=="dialog.setitems"){
        state.items.clear();
        auto arg=arguments[0];
        while(arg&&arg->kind==Expr::Group)arg=arg->args[0];
        const bool isArray=arg&&(arg->kind==Expr::ArrayCall||!detail::wholeArray(arg,program_,frames_.empty()?nullptr:frames_.back()->routine).empty());
        if(isArray){
            auto slot=arraySlot(arg,arg->at);
            if(slot->type!="string")throw Error(arg->at,"Dialog.SetItems requer String ou array String().",ErrorCode::TypeMismatch);
            if(slot->buffer){
                auto storage=borrowArray(slot,at);
                if(storage->size()>MaxDialogItems)throw Error(at,"Limite de 4096 itens em Dialog excedido.",ErrorCode::ResourceLimit);
                state.items.reserve(storage->size());
                for(size_t i=0;i<storage->size();++i){
                    tick(at);
                    state.items.push_back(dlgUtf8(storage->get(i,at),program_.stringCode,arg->at));
                }
            }
        }else{
            state.items=splitPipeItems(dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
        }
        return int64_t(0);
    }
    if(name=="dialog.cancel"){
        if(state.session){
            state.session->cancel();
            state.session.reset();
        }
        state.running=false;
        return int64_t(0);
    }

    if(!program_.dialogService)throw Error(at,"Servico Dialog indisponivel neste ambiente.",ErrorCode::Uninitialized);
    if(finishingObjects_)throw Error(at,"Nao e possivel abrir Dialog durante o encerramento.");

    const bool async=name.rfind("dialog.start",0)==0;
    const std::string action=async?name.substr(12):name.substr(7);

    // If a previous async dialog already finished before this call, harvest its outcome first.
    if(state.session&&state.session->finished()){
        state.applyOutcome(state.session->outcome());
        state.session.reset();
    }
    if(state.session){
        if(async)return false;
        throw Error(at,"Ja existe um Dialog aberto. Aguarde concluir ou use Dialog.Cancel().",ErrorCode::BadHandle);
    }

    DialogRequest req;
    if(action=="message"){
        req.kind=DialogKind::Message;
        req.text=dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at);
        req.title=arguments.size()>=2&&arguments[1]?dlgUtf8(evaluate(arguments[1]),program_.stringCode,arguments[1]->at):std::string("ScriptPIE");
        int64_t btns=arguments.size()>=3&&arguments[2]?dlgInt(evaluate(arguments[2]),arguments[2]->at):int64_t(DialogButtons::Ok);
        int64_t ico=arguments.size()>=4&&arguments[3]?dlgInt(evaluate(arguments[3]),arguments[3]->at):int64_t(DialogIcon::None);
        if(btns<0||btns>int64_t(DialogButtons::RetryCancel))throw Error(at,"DialogButtons invalido.");
        if(ico<0||ico>int64_t(DialogIcon::Error))throw Error(at,"DialogIcon invalido.");
        req.buttons=DialogButtons(btns);
        req.icon=DialogIcon(ico);
    }else if(action=="openfile"||action=="savefile"){
        req.kind=action=="openfile"?DialogKind::OpenFile:DialogKind::SaveFile;
        req.title=arguments.size()>=1&&arguments[0]?dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at):std::string(action=="openfile"?"Abrir arquivo":"Salvar arquivo");
        req.filter=arguments.size()>=2&&arguments[1]?dlgUtf8(evaluate(arguments[1]),program_.stringCode,arguments[1]->at):std::string("Todos (*.*)|*.*");
        req.initialPath=arguments.size()>=3&&arguments[2]?dlgUtf8(evaluate(arguments[2]),program_.stringCode,arguments[2]->at):std::string{};
    }else if(action=="selectfolder"){
        req.kind=DialogKind::SelectFolder;
        req.title=arguments.size()>=1&&arguments[0]?dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at):std::string("Selecionar pasta");
        req.initialPath=arguments.size()>=2&&arguments[1]?dlgUtf8(evaluate(arguments[1]),program_.stringCode,arguments[1]->at):std::string{};
    }else if(action=="color"){
        req.kind=DialogKind::Color;
        req.initialColor=arguments.size()>=1&&arguments[0]?dlgColor(evaluate(arguments[0]),arguments[0]->at):0xFFFFFFFFu;
    }else if(action=="input"){
        req.kind=DialogKind::Input;
        req.prompt=dlgUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at);
        req.title=arguments.size()>=2&&arguments[1]?dlgUtf8(evaluate(arguments[1]),program_.stringCode,arguments[1]->at):std::string("Entrada");
        req.text=arguments.size()>=3&&arguments[2]?dlgUtf8(evaluate(arguments[2]),program_.stringCode,arguments[2]->at):std::string{};
        std::string maskArg=arguments.size()>=4&&arguments[3]?dlgUtf8(evaluate(arguments[3]),program_.stringCode,arguments[3]->at):state.mask;
        dialogParseMaskSpec(maskArg,state.validation,req.mask,req.validation);
        req.inputMode=state.inputMode;
        req.autoComplete=state.autoComplete;
        req.items=state.items;
    }else{
        throw Error(at,"Metodo Dialog desconhecido: "+name);
    }

    auto session=streamIo([&]{return program_.dialogService->start(req,at);},at);
    if(!session)throw Error(at,"Falha ao abrir Dialog.",ErrorCode::Internal);

    if(async){
        state.session=std::move(session);
        state.running=true;
        state.cycleDone=false;
        return true;
    }

    // Blocking cooperative mode: exclude wait time from cycle deadline & cancel immediately on Stop (F12).
    state.session=session;
    state.running=true;
    state.cycleDone=false;
    const auto begin=std::chrono::steady_clock::now();
    try{
        while(!session->waitFor(std::chrono::milliseconds(15))){
            if(cancelled_&&cancelled_->load()){
                session->cancel();
                state.session.reset();
                state.running=false;
                deadline_+=std::chrono::steady_clock::now()-begin;
                throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);
            }
        }
        deadline_+=std::chrono::steady_clock::now()-begin;
    }catch(...){
        deadline_+=std::chrono::steady_clock::now()-begin;
        throw;
    }

    auto outcome=session->outcome();
    state.session.reset();
    state.applyOutcome(outcome);
    if(req.kind==DialogKind::Message)return int64_t(outcome.result);
    if(req.kind==DialogKind::Color)return int64_t(outcome.accepted?outcome.colorValue:req.initialColor);
    return encodeString(outcome.accepted?outcome.text:std::string{},program_.stringCode,at);
}
}
