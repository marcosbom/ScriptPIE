#include "Controls.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <limits>

namespace pie {
const ControlsSignature* controlsSignature(std::string_view name){
    static constexpr ControlsSignature list{"long()","l"},find{"long","ll"},id{"long","l"},
        text{"string","l"},set{"boolean","ls"},click{"boolean","l"};
    if(name=="controls.list")return &list;
    if(name=="controls.findbyid")return &find;
    if(name=="controls.id")return &id;
    if(name=="controls.classname"||name=="controls.gettext")return &text;
    if(name=="controls.settext")return &set;
    if(name=="controls.click")return &click;
    return nullptr;
}
Value Runtime::controlsCall(const std::string& name,const std::vector<Expression>& args,Location at,ArraySlotPtr* arrayResult){
    if(worker_||!program_.controlService)throw Error(at,"Servico Controls indisponivel.",ErrorCode::Uninitialized);
    const auto& service=*program_.controlService;
    const auto integer=[&](size_t i){
        auto value=evaluate(args.at(i));
        if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
            throw Error(args[i]->at,"Controls requer argumento inteiro.",ErrorCode::TypeMismatch);
        return std::get<int64_t>(detail::convert(std::move(value),"long",args[i]->at));
    };
    const auto hwnd=integer(0);
    if(!hwnd)throw Error(args[0]->at,"Handle de Controls invalido.",ErrorCode::BadHandle);
    if(name=="controls.list"){
        if(!arrayResult)throw Error(at,"Use o array retornado por Controls.List.",ErrorCode::TypeMismatch);
        const auto found=streamIo([&]{return service.list(hwnd,at);},at);
        if(found.size()>MaxArrayElements)throw Error(at,"Lista de controles excede o limite de arrays.",ErrorCode::ResourceLimit);
        VariableInfo definition;definition.type="long";definition.dynamic=true;definition.at=at;
        auto slot=makeArraySlot(definition);
        if(!found.empty()){
            definition.upper=int64_t(found.size()-1);slot->buffer=makeArray(definition);
            for(size_t i=0;i<found.size();++i){tick(at);slot->buffer->set(i,found[i],at);}
        }
        *arrayResult=std::move(slot);return int64_t(0);
    }
    if(name=="controls.findbyid"){
        const auto id=integer(1);
        if(id<std::numeric_limits<int32_t>::min()||id>std::numeric_limits<int32_t>::max())
            throw Error(args[1]->at,"ID de controle fora da faixa Win32.");
        return streamIo([&]{return service.findById(hwnd,int32_t(id),at);},at);
    }
    if(name=="controls.id")return int64_t(service.id(hwnd,at));
    if(name=="controls.classname"||name=="controls.gettext"){
        const auto bytes=streamIo([&]{return name=="controls.classname"?service.className(hwnd,at):service.getText(hwnd,at);},at);
        return encodeString(stringToUtf8(StringValue::bytes(bytes,StringCode::Unicode),StringCode::Unicode,at),program_.stringCode,at);
    }
    if(name=="controls.settext"){
        auto value=evaluate(args[1]);const auto* text=std::get_if<StringValue>(&value);
        if(!text)throw Error(args[1]->at,"Controls.SetText requer String.",ErrorCode::TypeMismatch);
        const auto utf8=stringToUtf8(*text,program_.stringCode,at);
        if(utf8.find('\0')!=utf8.npos)throw Error(args[1]->at,"Texto de Controls.SetText contem NUL.");
        const auto bytes=encodeString(utf8,StringCode::Unicode,at);
        if(bytes.str().size()/2>MaxControlTextUnits)throw Error(args[1]->at,"Texto de Controls excede 32767 unidades UTF-16.",ErrorCode::StringLimit);
        return streamIo([&]{return service.setText(hwnd,bytes.str(),at);},at);
    }
    if(name=="controls.click")return streamIo([&]{return service.click(hwnd,at);},at);
    throw Error(at,"Metodo Controls desconhecido: "+name,ErrorCode::Internal);
}
}
