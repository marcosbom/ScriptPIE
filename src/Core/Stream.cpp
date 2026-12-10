#include "Stream.h"
#include "Files.h"
#include "StringEncoding.h"
#include "Symbols.h"

namespace pie {
namespace {
constexpr size_t MaxTextBytes=1024*1024;
[[noreturn]] void io(const char* action,Location at){throw Error(at,std::string("Stream: falha ao ")+action+".",ErrorCode::DeviceIo);}
}
const StreamProperty* streamProperty(const std::string& name){
    static const StreamProperty properties[]={{"file","string",true},{"mode","string",true},{"encoding","string",true},{"newline","string",true},
        {"isopen","boolean",false},{"eof","boolean",false},{"position","long",false}};
    for(const auto& p:properties)if(name==p.name)return &p;
    return nullptr;
}
const StreamSignature* streamSignature(const std::string& name){
    static const StreamSignature signatures[]={{"readline","string",0,0},{"writeline","boolean",1,1},
        {"readbytes","long",1,2},{"writebytes","long",1,2},{"readtype","boolean",1,1},{"writetype","boolean",1,1},
        {"seek","boolean",1,1},{"flush","boolean",0,0},{"close","boolean",0,0}};
    for(const auto& s:signatures)if(name==s.name)return &s;
    return nullptr;
}
bool streamMember(const std::string& name,const Program& p,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return owner=="stream"||detail::symbolType(p,scope,owner)=="stream";
}
void StreamState::require(bool writing,Location at)const{
    if(!file_.is_open())throw Error(at,"Stream sem arquivo aberto.",ErrorCode::BadHandle);
    if(writing==(activeMode_==Mode::Read))throw Error(at,writing?"Stream aberto apenas para leitura.":"Stream aberto apenas para escrita.",ErrorCode::BadHandle);
}
void StreamState::set(const std::string& member,const Value& value,Location at){
    const auto* source=std::get_if<StringValue>(&value);
    if(!source)throw Error(at,"Propriedade Stream requer String.",ErrorCode::TypeMismatch);
    const auto text=stringToUtf8(*source,code_,at);
    if(member=="mode"){
        auto mode=lower(text);
        if(mode=="read")mode_=Mode::Read;
        else if(mode=="write")mode_=Mode::Write;
        else if(mode=="append")mode_=Mode::Append;
        else throw Error(at,"Stream.Mode deve ser Read, Write ou Append.");
    }else if(member=="encoding"){
        auto encoding=lower(text);
        if(encoding=="utf-8"||encoding=="utf8")encoding_=Encoding::Utf8;
        else if(encoding=="ansi")encoding_=Encoding::Ansi;
        else if(encoding=="utf-16le"||encoding=="utf16le"||encoding=="unicode")encoding_=Encoding::Utf16;
        else throw Error(at,"Stream.Encoding deve ser UTF-8, ANSI ou UTF-16LE.");
    }else if(member=="newline"){
        if(text!="\r\n"&&text!="\n"&&text!="\r")throw Error(at,"Stream.NewLine deve ser vbCrLf, vbLf ou vbCr.");
        newline_=text;
    }else if(member=="file"){
        close(at);
        if(text.empty())return;
        auto path=detail::filesStreamPath(*source,code_,mode_!=Mode::Read,at);
        const auto access=mode_==Mode::Read?std::ios::in:mode_==Mode::Write?(std::ios::out|std::ios::trunc):(std::ios::out|std::ios::app);
        file_.open(path,std::ios::binary|access);
        if(!file_)io("abrir arquivo",at);
        if(mode_==Mode::Append){
            file_.seekp(0,std::ios::end);
            const auto offset=file_.tellp();
            if(offset<0){closeQuietly();io("posicionar no fim do arquivo",at);}
            position_=int64_t(offset);
        }
        path_=*source;activeMode_=mode_;activeEncoding_=encoding_;
    }else throw Error(at,"Propriedade Stream somente leitura.");
}
Value StreamState::get(const std::string& member,Location at){
    if(member=="file")return path_;
    if(member=="mode")return encodeString(mode_==Mode::Read?"Read":mode_==Mode::Write?"Write":"Append",code_,at);
    if(member=="encoding")return encodeString(encoding_==Encoding::Utf8?"UTF-8":encoding_==Encoding::Ansi?"ANSI":"UTF-16LE",code_,at);
    if(member=="newline")return encodeString(newline_,code_,at);
    if(member=="isopen")return file_.is_open();
    if(member=="position")return position_;
    if(member=="eof")return eof(at);
    throw Error(at,"Propriedade Stream desconhecida.");
}
void StreamState::close(Location at){
    bool success=true;
    if(file_.is_open()){
        file_.clear();file_.close();success=!file_.fail();
    }
    file_.clear();path_=StringValue::bytes("",code_);position_=0;bomChecked_=false;
    if(!success)io("fechar arquivo",at);
}
void StreamState::closeQuietly() noexcept {try{close({});}catch(...) {}}
void StreamState::flush(Location at){require(true,at);file_.flush();if(!file_)io("descarregar gravacao",at);}
void StreamState::seek(int64_t pos,Location at){
    if(pos<0)throw Error(at,"Posicao do Stream nao pode ser negativa.",ErrorCode::Subscript);
    if(!file_.is_open())throw Error(at,"Stream sem arquivo aberto.",ErrorCode::BadHandle);
    if(activeMode_==Mode::Append)throw Error(at,"Stream em Append grava sempre no fim do arquivo.");
    file_.clear();
    if(activeMode_==Mode::Read)file_.seekg(std::streamoff(pos),std::ios::beg);
    else file_.seekp(std::streamoff(pos),std::ios::beg);
    if(!file_)io("posicionar arquivo",at);
    position_=pos;bomChecked_=pos!=0;
}
std::string StreamState::read(size_t size,Location at){
    require(false,at);if(!size)return {};
    std::string bytes(size,'\0');file_.read(bytes.data(),std::streamsize(size));
    const auto count=file_.gcount();position_+=count;
    if(file_.bad()||(file_.fail()&&!file_.eof()))io("ler arquivo",at);
    bytes.resize(size_t(count));return bytes;
}
void StreamState::write(std::string_view bytes,Location at){
    require(true,at);if(bytes.empty())return;
    file_.write(bytes.data(),std::streamsize(bytes.size()));if(!file_)io("gravar arquivo",at);
    if(activeMode_==Mode::Append){
        const auto pos=file_.tellp();if(pos<0)io("consultar posicao apos gravacao",at);
        position_=int64_t(pos);
    }else position_+=int64_t(bytes.size());
}
int StreamState::unit(Location at){
    auto a=file_.get();
    if(a==EOF){if(file_.bad()||!file_.eof())io("ler linha",at);return EOF;}
    ++position_;
    if(activeEncoding_!=Encoding::Utf16)return a;
    auto b=file_.get();
    if(b==EOF){if(file_.bad()||!file_.eof())io("ler linha",at);throw Error(at,"Unidade UTF-16LE incompleta.",ErrorCode::Encoding);}
    ++position_;return a|(b<<8);
}
bool StreamState::eof(Location at){
    if(!file_.is_open())return true;
    if(activeMode_!=Mode::Read)return false;
    auto peek=[&]{
        const auto next=file_.peek();
        if(file_.bad()||(next==EOF&&!file_.eof()))io("consultar fim do arquivo",at);
        return next;
    };
    const auto next=peek();
    if(next==EOF)return true;
    if(position_!=0||bomChecked_)return false;
    std::string_view bom;
    if(activeEncoding_==Encoding::Utf8)bom="\xef\xbb\xbf";
    else if(activeEncoding_==Encoding::Utf16)bom="\xff\xfe";
    if(bom.empty()||next!=static_cast<unsigned char>(bom.front()))return false;
    const bool onlyBom=read(bom.size(),at)==bom&&peek()==EOF;
    // Keep the byte cursor intact, so ReadBytes can still read the marker.
    seek(0,at);
    return onlyBom;
}
void StreamState::checkBom(Location at){
    if(bomChecked_||position_!=0||activeEncoding_==Encoding::Ansi)return;
    const bool utf16=activeEncoding_==Encoding::Utf16;const auto marker=read(utf16?2:3,at);
    const auto length=utf16?(marker=="\xff\xfe"?2:0):(marker=="\xef\xbb\xbf"?3:0);
    seek(length,at);bomChecked_=true;
    if(utf16&&marker=="\xfe\xff")throw Error(at,"Arquivo UTF-16BE nao corresponde a UTF-16LE.",ErrorCode::Encoding);
}
std::optional<StringValue> StreamState::line(Location at,const std::function<void()>& checkpoint){
    require(false,at);
    if(activeEncoding_==Encoding::Utf16&&(position_&1))throw Error(at,"Posicao impar em leitura de linha UTF-16LE.",ErrorCode::Encoding);
    checkBom(at);std::string bytes;const bool utf16=activeEncoding_==Encoding::Utf16;
    for(size_t count=0;;++count){
        if((count&4095)==0)checkpoint();
        const auto c=unit(at);
        if(c==EOF){if(bytes.empty())return {};break;}
        if(c=='\n')break;
        if(c=='\r'){
            const auto next=position_;const auto following=unit(at);
            if(following!=EOF&&following!='\n')seek(next,at);
            break;
        }
        bytes.push_back(char(c));if(utf16)bytes.push_back(char(c>>8));
        if(bytes.size()>MaxTextBytes)throw Error(at,"Linha excede 1 MiB.",ErrorCode::StringLimit);
    }
    if(activeEncoding_==Encoding::Utf8)return encodeString(bytes,code_,at);
    const auto fileCode=utf16?StringCode::Unicode:StringCode::Ansi;
    return encodeString(stringToUtf8(StringValue::bytes(bytes,fileCode),fileCode,at),code_,at);
}
void StreamState::writeLine(const StringValue& text,Location at){
    require(true,at);
    const auto utf8=stringToUtf8(text,code_,at)+newline_;
    if(activeEncoding_==Encoding::Utf8)write(utf8,at);
    else{const auto value=encodeString(utf8,activeEncoding_==Encoding::Ansi?StringCode::Ansi:StringCode::Unicode,at);write(std::string_view(value.data(),value.size()),at);}
}
}
