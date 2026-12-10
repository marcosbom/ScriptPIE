#include "WindowsService.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <array>
#include <limits>

namespace pie {
std::optional<int64_t> windowStateConstant(std::string_view name){
    if(name=="windowstate.hide")return int64_t(WindowState::Hide);
    if(name=="windowstate.show")return int64_t(WindowState::Show);
    if(name=="windowstate.minimize")return int64_t(WindowState::Minimize);
    if(name=="windowstate.maximize")return int64_t(WindowState::Maximize);
    if(name=="windowstate.restore")return int64_t(WindowState::Restore);
    return {};
}
const WindowsSignature* windowsSignature(std::string_view name){
    static constexpr WindowsSignature active{"long","",0},list{"long()","l",0},
        find{"long","sl",1},findAll{"long()","sl",1},title{"string","l",0},pid{"long","l",0},
        boolean{"boolean","l",1},rect{"boolean","rrrrl",4},move{"boolean","lllll",5},
        flag{"boolean","lb",2},styleGet{"uinteger","l",1},twoInt{"boolean","ll",2};
    if(name=="windows.active")return &active;
    if(name=="windows.list")return &list;
    if(name=="windows.find")return &find;
    if(name=="windows.findall")return &findAll;
    if(name=="windows.title")return &title;
    if(name=="windows.processid")return &pid;
    if(name=="windows.exists"||name=="windows.activate")return &boolean;
    if(name=="windows.getrect"||name=="windows.getclientrect"||name=="windows.getmonitorrect")return &rect;
    if(name=="windows.move")return &move;
    if(name=="windows.setborderless"||name=="windows.settopmost")return &flag;
    if(name=="windows.getstyle"||name=="windows.getexstyle")return &styleGet;
    if(name=="windows.setstyle"||name=="windows.setexstyle"||name=="windows.setstate"||name=="windows.setopacity")return &twoInt;
    return nullptr;
}
Value Runtime::windowsCall(const std::string& name,const std::vector<Expression>& args,Location at,ArraySlotPtr* arrayResult){
    if(worker_||!program_.windowService)throw Error(at,"Servico Windows indisponivel.",ErrorCode::Uninitialized);
    const auto& service=*program_.windowService;
    const auto integer=[&](size_t index){
        auto value=evaluate(args.at(index));
        if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
            throw Error(args[index]->at,"Windows requer argumento inteiro.",ErrorCode::TypeMismatch);
        return std::get<int64_t>(detail::convert(std::move(value),"long",args[index]->at));
    };
    const auto provided=[&](size_t index){return index<args.size()&&bool(args[index]);};
    const auto handle=[&](size_t index){
        if(!provided(index))return service.active();
        auto hwnd=integer(index);
        if(!hwnd||!service.exists(hwnd))throw Error(args[index]->at,"Handle de janela invalido.",ErrorCode::BadHandle);
        return hwnd;
    };
    if(name=="windows.active")return service.active();
    if(name=="windows.exists"){
        auto hwnd=integer(0);return hwnd&&service.exists(hwnd);
    }
    if(name=="windows.find"||name=="windows.findall"||name=="windows.list"){
        const bool list=name=="windows.list",first=name=="windows.find";
        std::string query;
        if(!list){
            auto value=evaluate(args[0]);
            const auto* text=std::get_if<StringValue>(&value);
            if(!text)throw Error(args[0]->at,"Trecho Windows requer String.",ErrorCode::TypeMismatch);
            query=encodeString(stringToUtf8(*text,program_.stringCode,at),StringCode::Unicode,at).str();
        }
        const auto pidIndex=list?0u:1u;
        const auto pid=provided(pidIndex)?integer(pidIndex):0;
        if(pid<0||uint64_t(pid)>std::numeric_limits<uint32_t>::max())throw Error(at,"PID fora da faixa do Windows.");
        auto matches=streamIo([&]{return service.find(query,uint32_t(pid),first,at);},at);
        if(first)return matches.empty()?int64_t(0):matches.front();
        if(!arrayResult)throw Error(at,"Use o array retornado pela funcao Windows.",ErrorCode::TypeMismatch);
        if(matches.size()>MaxArrayElements)throw Error(at,"Lista de janelas excede o limite de arrays.",ErrorCode::ResourceLimit);
        VariableInfo definition;definition.type="long";definition.dynamic=true;definition.at=at;
        auto slot=makeArraySlot(definition);
        if(!matches.empty()){
            definition.upper=int64_t(matches.size()-1);slot->buffer=makeArray(definition);
            for(size_t i=0;i<matches.size();++i){tick(at);slot->buffer->set(i,matches[i],at);}
        }
        *arrayResult=std::move(slot);return int64_t(0);
    }
    if(name=="windows.title"){
        const auto hwnd=handle(0);
        if(!hwnd)return StringValue::bytes("",program_.stringCode);
        const auto text=streamIo([&]{return service.title(hwnd,at);},at);
        return encodeString(stringToUtf8(StringValue::bytes(text,StringCode::Unicode),StringCode::Unicode,at),program_.stringCode,at);
    }
    if(name=="windows.processid"){
        const auto hwnd=handle(0);return int64_t(hwnd?service.processId(hwnd,at):0);
    }
    if(name=="windows.getrect"||name=="windows.getclientrect"||name=="windows.getmonitorrect"){
        std::array<Reference,4> outputs;
        for(size_t i=0;i<outputs.size();++i){
            outputs[i]=reference(args[i]);
            if(!outputs[i].exists()||outputs[i].type!="long")throw Error(args[i]->at,"GetRect requer um Long gravavel.",ErrorCode::TypeMismatch);
        }
        const auto hwnd=handle(4);
        if(!hwnd&&name!="windows.getmonitorrect")return false;
        const auto rect=streamIo([&]{
            if(name=="windows.getclientrect")return service.clientRect(hwnd,at);
            if(name=="windows.getmonitorrect")return service.monitorRect(hwnd,at);
            return service.rect(hwnd,at);
        },at);
        const int64_t values[]{rect.x,rect.y,rect.width,rect.height};
        for(size_t i=0;i<outputs.size();++i)outputs[i].set(values[i],at);
        return true;
    }
    if(name=="windows.activate"){
        const auto hwnd=handle(0);return streamIo([&]{return service.activate(hwnd,at);},at);
    }
    if(name=="windows.move"){
        const auto hwnd=handle(0);
        const auto coordinate=[&](size_t i){
            const auto value=integer(i);
            if(value<std::numeric_limits<int32_t>::min()||value>std::numeric_limits<int32_t>::max()||(i>=3&&value<=0))
                throw Error(args[i]->at,"Coordenada ou dimensao fora da faixa do Windows.");
            return int32_t(value);
        };
        const WindowRect rect{coordinate(1),coordinate(2),coordinate(3),coordinate(4)};
        return streamIo([&]{return service.move(hwnd,rect,at);},at);
    }
    if(name=="windows.setborderless"||name=="windows.settopmost"){
        const auto hwnd=handle(0);
        const bool enabled=detail::strictBool(evaluate(args[1]),args[1]->at);
        return streamIo([&]{
            return name=="windows.setborderless"?service.setBorderless(hwnd,enabled,at):service.setTopMost(hwnd,enabled,at);
        },at);
    }
    if(name=="windows.getstyle"||name=="windows.getexstyle"){
        const auto hwnd=handle(0);
        const bool extended=name=="windows.getexstyle";
        return int64_t(streamIo([&]{return service.style(hwnd,extended,at);},at));
    }
    if(name=="windows.setstyle"||name=="windows.setexstyle"){
        const auto hwnd=handle(0);
        const auto styleVal=std::get<int64_t>(detail::convert(evaluate(args[1]),"uinteger",args[1]->at));
        const bool extended=name=="windows.setexstyle";
        return streamIo([&]{return service.setStyle(hwnd,extended,uint32_t(styleVal),at);},at);
    }
    if(name=="windows.setstate"){
        const auto hwnd=handle(0);
        const auto stateVal=integer(1);
        if(stateVal<int64_t(WindowState::Hide)||stateVal>int64_t(WindowState::Restore))throw Error(args[1]->at,"Estado WindowState invalido.");
        return streamIo([&]{return service.setState(hwnd,WindowState(stateVal),at);},at);
    }
    if(name=="windows.setopacity"){
        const auto hwnd=handle(0);
        const auto alpha=std::get<int64_t>(detail::convert(evaluate(args[1]),"byte",args[1]->at));
        return streamIo([&]{return service.setOpacity(hwnd,uint8_t(alpha),at);},at);
    }
    throw Error(at,"Metodo Windows desconhecido: "+name,ErrorCode::Internal);
}
}
