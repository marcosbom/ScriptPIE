#include "Clipboard.h"
#include "Files.h"
#include "StringEncoding.h"
#include "ValueOps.h"

namespace pie {
const ClipboardSignature* clipboardSignature(std::string_view name){
    static const ClipboardSignature format{"boolean","l"},set{"boolean","s"},get{"string",""},clear{"boolean",""};
    if(name=="clipboard.getformat")return &format;
    if(name=="clipboard.settext"||name=="clipboard.savepicture")return &set;
    if(name=="clipboard.gettext")return &get;
    if(name=="clipboard.clear")return &clear;
    return nullptr;
}
std::optional<int64_t> clipboardConstant(std::string_view name){
    static constexpr std::pair<std::string_view,int64_t> formats[]{
        {"vbcftext",1},{"vbcfbitmap",2},{"vbcfmetafile",3},{"vbcfdib",8},{"vbcfpalette",9},
        {"vbcfemetafile",14},{"vbcffiles",15},{"vbcflink",-16640},{"vbcfrtf",-16639},
        {"vbcfunicodetext",13},{"vbcfdibv5",17}};
    for(const auto& [key,value]:formats)if(key==name)return value;
    return {};
}
Value Runtime::clipboardCall(const std::string& name,const std::vector<Expression>& args,Location at){
    if(worker_||!program_.clipboardService)throw Error(at,"Servico Clipboard indisponivel.",ErrorCode::Uninitialized);
    const auto& clipboard=*program_.clipboardService;
    const auto code=program_.stringCode;
    auto arg=args.empty()?Value(int64_t(0)):evaluate(args[0]);
    if(name=="clipboard.getformat"){
        if(!std::holds_alternative<int64_t>(arg)&&!std::holds_alternative<uint64_t>(arg))
            throw Error(at,"Formato Clipboard requer inteiro.",ErrorCode::TypeMismatch);
        auto id=std::get<int64_t>(detail::convert(std::move(arg),"long",at));
        if((id<1||id>65535)&&id!=-16640&&id!=-16639)throw Error(at,"ID de formato Clipboard invalido.");
        return streamIo([&]{return clipboard.getFormat(id,at);},at);
    }
    if(name=="clipboard.gettext"){
        auto bytes=streamIo([&]{return clipboard.getText(at);},at);
        if(bytes.size()%2)throw Error(at,"Texto Clipboard UTF-16 incompleto.",ErrorCode::Encoding);
        return encodeString(stringToUtf8(StringValue::bytes(bytes,StringCode::Unicode),StringCode::Unicode,at),code,at);
    }
    if(name=="clipboard.clear"){streamIo([&]{clipboard.clear(at);},at);return true;}
    auto text=std::get_if<StringValue>(&arg);
    if(!text)throw Error(at,"Clipboard requer argumento String.",ErrorCode::TypeMismatch);
    const auto utf8=stringToUtf8(*text,code,at);
    if(utf8.find('\0')!=std::string::npos)throw Error(at,"Clipboard nao aceita NUL neste argumento.");
    if(name=="clipboard.settext"){
        auto unicode=encodeString(utf8,StringCode::Unicode,at);
        streamIo([&]{clipboard.setText(std::string_view(unicode.data(),unicode.size()),at);},at);return true;
    }
    const auto path=streamIo([&]{return detail::filesStreamPath(arg,code,true,at);},at);
    const auto extension=lower(path.extension().u8string());
    if(extension!=".bmp"&&extension!=".png")throw Error(at,"Clipboard.SavePicture requer extensao .bmp ou .png.");
    auto bytes=streamIo([&]{return clipboard.picture(std::string_view(extension).substr(1),at);},at);
    if(!bytes)return false;
    streamIo([&]{detail::filesWriteRaw(arg,code,*bytes,true,at);},at);return true;
}
}
