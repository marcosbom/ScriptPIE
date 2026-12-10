#include "Files.h"
#include "BinaryStorage.h"
#include "Date.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pie::detail {
namespace fs=std::filesystem;
namespace {
using NativeString=fs::path::string_type;
using Char=fs::path::value_type;
struct AbsolutePath { fs::path path; bool root; };
bool separator(char value){return value=='/'||value=='\\';}
bool asciiLetter(char value){return (value>='a'&&value<='z')||(value>='A'&&value<='Z');}
bool reserved(std::string_view component){
#ifdef _WIN32
    auto name=lower(std::string(component.substr(0,component.find('.'))));
    while(!name.empty()&&name.back()==' ')name.pop_back();
    if(name=="con"||name=="prn"||name=="aux"||name=="nul"||name=="conin$"||name=="conout$")return true;
    if(name.rfind("com",0)==0||name.rfind("lpt",0)==0){
        auto suffix=name.substr(3);return (suffix.size()==1&&suffix[0]>='1'&&suffix[0]<='9')||suffix==u8"¹"||suffix==u8"²"||suffix==u8"³";
    }
#else
    (void)component;
#endif
    return false;
}
AbsolutePath absolutePath(std::string input,Location at){
    auto invalid=[&](){throw Error(at,"Files requer caminho absoluto valido, sem curingas ou componentes . e ...");};
    if(input.empty()||input.find('\0')!=std::string::npos)invalid();
    size_t start=0,required=0;
#ifdef _WIN32
    if(input.size()>=3&&asciiLetter(input[0])&&input[1]==':'&&separator(input[2]))start=3;
    else if(input.size()>=2&&separator(input[0])&&separator(input[1])){
        if(input.size()<3||separator(input[2]))invalid();
        start=2;required=2;
    }else invalid();
    std::replace(input.begin(),input.end(),'/','\\');
#else
    if(input[0]!='/')invalid();
    start=1;
#endif
    size_t count=0;
    for(size_t begin=start;begin<input.size();){
        auto end=input.find(fs::path::preferred_separator,begin);
        if(end==std::string::npos)end=input.size();
        auto part=std::string_view(input).substr(begin,end-begin);
        if(!part.empty()){
            ++count;
            if(part=="."||part==".."||part.find_first_of("*?")!=std::string_view::npos)invalid();
#ifdef _WIN32
            if(part.back()=='.'||part.back()==' '||part.find_first_of(":<>\"|")!=std::string_view::npos||reserved(part)||
                std::any_of(part.begin(),part.end(),[](unsigned char c){return c<32;}))invalid();
#endif
        }else if(count<required)invalid();
        begin=end+1;
    }
    if(count<required)invalid();
    // Strip trailing separators from non-roots for consistent file/type checks.
    if(count>required)while(input.size()>start&&input.back()==fs::path::preferred_separator)input.pop_back();
    return {fs::u8path(input),count==required};
}
[[noreturn]] void ioError(std::string_view operation,Location at,const std::error_code& code={}){
    auto message=std::string(operation)+": operacao de arquivo falhou";
    if(code)message+=" (codigo "+std::to_string(code.value())+")";
    throw Error(at,message+".",ErrorCode::DeviceIo);
}
fs::file_status status(const fs::path& path,Location at,bool follow){
    std::error_code error;
    auto result=follow?fs::status(path,error):fs::symlink_status(path,error);
    if(error&&error!=std::errc::no_such_file_or_directory&&error!=std::errc::not_a_directory)ioError("Files",at,error);
    return result;
}
bool same(Char a,Char b){
#ifdef _WIN32
    return CompareStringOrdinal(&a,1,&b,1,TRUE)==CSTR_EQUAL;
#else
    return a==b;
#endif
}
bool wildcard(const NativeString& pattern,const NativeString& text){
    size_t p=0,t=0,star=NativeString::npos,resume=0;
    while(t<text.size()){
        if(p<pattern.size()&&(pattern[p]=='?'||(pattern[p]!='*'&&same(pattern[p],text[t])))){++t;++p;}
        else if(p<pattern.size()&&pattern[p]=='*'){star=p++;resume=t;}
        else if(star!=NativeString::npos){p=star+1;t=++resume;}
        else return false;
    }
    while(p<pattern.size()&&pattern[p]=='*')++p;
    return p==pattern.size();
}

constexpr size_t MaxStringBytes=1024*1024;
int64_t byteCount(uintmax_t bytes,Location at){
    if(bytes>uintmax_t(std::numeric_limits<int64_t>::max()))throw Error(at,"Contagem de bytes excede o limite de Long.",ErrorCode::Overflow);
    return int64_t(bytes);
}
DateValue modifiedAt(const fs::path& path,Location at){
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info))
        ioError("Files.FileDateTime",at,{int(GetLastError()),std::system_category()});
    SYSTEMTIME utc{};
    if(!FileTimeToSystemTime(&info.ftLastWriteTime,&utc))
        ioError("Files.FileDateTime",at,{int(GetLastError()),std::system_category()});
    return makeDate(utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,at);
#else
    std::error_code error;
    const auto stamp=fs::last_write_time(path,error);
    if(error)ioError("Files.FileDateTime",at,error);
    const auto unixTime=std::chrono::system_clock::now().time_since_epoch()+(stamp-fs::file_time_type::clock::now());
    return dateFromLinear(25569.0+std::chrono::duration<double,std::ratio<86400>>(unixTime).count(),at);
#endif
}
std::string readPayloadBytes(const fs::path& path,size_t maximum,std::string_view operation,ErrorCode limit,Location at){
    std::error_code error;
    const auto size=fs::file_size(path,error);
    if(error)ioError(operation,at,error);
    if(size>maximum)throw Error(at,std::string(operation)+" excede o limite de "+std::to_string(maximum)+" bytes.",limit);
    std::ifstream file(path,std::ios::binary);
    if(!file)ioError(operation,at);
    // Probe one further byte to detect growth during the read.
    std::string bytes(size_t(size)+1,'\0');
    file.read(bytes.data(),std::streamsize(bytes.size()));
    if(file.bad()||!file.eof()||file.gcount()!=std::streamsize(size))ioError(operation,at);
    bytes.resize(size_t(size));
    return bytes;
}
StringValue readPayload(const fs::path& path,StringCode code,Location at){
    auto bytes=readPayloadBytes(path,MaxStringBytes,"Files.ReadString",ErrorCode::StringLimit,at);
    if(code==StringCode::Unicode&&bytes.size()%2)
        throw Error(at,"Files.ReadString em Unicode requer quantidade par de bytes.",ErrorCode::Encoding);
    return StringValue::bytes(bytes,code);
}
void writePayload(const fs::path& path,std::string_view payload,bool overwrite,std::string_view operation,Location at){
#ifdef _WIN32
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,overwrite?CREATE_ALWAYS:CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)ioError(operation,at,{int(GetLastError()),std::system_category()});
    DWORD written=0;
    const bool ok=payload.empty()||WriteFile(file,payload.data(),DWORD(payload.size()),&written,nullptr);
    const auto error=ok?ERROR_SUCCESS:GetLastError();
    const bool closed=CloseHandle(file)!=0;
    if(!ok||written!=payload.size()||!closed)
        ioError(operation,at,{int(!closed&&ok?GetLastError():error),std::system_category()});
#else
    auto file=std::fopen(path.c_str(),overwrite?"wb":"wbx");
    if(!file)ioError(operation,at,{errno,std::generic_category()});
    const bool written=payload.empty()||std::fwrite(payload.data(),1,payload.size(),file)==payload.size();
    const bool closed=std::fclose(file)==0;
    if(!written||!closed)ioError(operation,at,{errno,std::generic_category()});
#endif
}
AbsolutePath fromValue(const Value& value,StringCode code,Location at){
    auto text=std::get_if<StringValue>(&value);
    if(!text)throw Error(at,"Caminho Files requer String.",ErrorCode::TypeMismatch);
    return absolutePath(stringToUtf8(*text,code,at),at);
}
}

std::string filesReadRaw(const Value& source,StringCode code,Location at){
    const auto file=fromValue(source,code,at);
    if(!fs::is_regular_file(status(file.path,at,false)))ioError("Files: leitura binaria",at);
    return readPayloadBytes(file.path,MaxBinaryBytes,"Files: leitura binaria",ErrorCode::ResourceLimit,at);
}
void filesWriteRaw(const Value& target,StringCode code,std::string_view bytes,bool overwrite,Location at){
    const auto file=fromValue(target,code,at);
    const auto kind=status(file.path,at,false);
    if(file.root||(fs::exists(kind)&&!fs::is_regular_file(kind)))ioError("Files: escrita binaria",at);
    if(bytes.size()>MaxBinaryBytes)throw Error(at,"Buffer binario excede 16 MiB.",ErrorCode::ResourceLimit);
    writePayload(file.path,bytes,overwrite,"Files: escrita binaria",at);
}
fs::path filesStreamPath(const Value& source,StringCode code,bool create,Location at){
    const auto file=fromValue(source,code,at);
    const auto kind=status(file.path,at,false);
    if(file.root||(!fs::is_regular_file(kind)&&!(create&&!fs::exists(kind))))ioError("Stream: arquivo invalido",at);
    return file.path;
}
bool filesProperty(std::string_view name){return name=="files.apppath"||name=="files.localpath";}
bool filesBinaryMethod(std::string_view name){
    return name=="files.writetype"||name=="files.readtype"||name=="files.writearray"||name=="files.readarray";
}
const FilesSignature* filesSignature(std::string_view name){
    static const FilesSignature dir{"string()","ss",1},drives{"string()","",0},copy{"boolean","ssb",2},
        mkdir{"boolean","sb",1},single{"boolean","s",1},number{"long","s",1},date{"date","s",1},string{"string","s",1};
    static const FilesSignature writeType{"boolean","stb",2},readType{"boolean","sT",2},
        writeArray{"boolean","sab",2},readArray{"boolean","sA",2};
    static const FilesSignature readText{"string","ss",1},writeText{"boolean","sssb",2};
    if(name=="files.readtext")return &readText;
    if(name=="files.writetext")return &writeText;
    if(name=="files.writetype")return &writeType;
    if(name=="files.readtype")return &readType;
    if(name=="files.writearray")return &writeArray;
    if(name=="files.readarray")return &readArray;
    if(name=="files.dir")return &dir;
    if(name=="files.drives")return &drives;
    if(name=="files.copy"||name=="files.move"||name=="files.writestring")return &copy;
    if(name=="files.size"||name=="files.freespace")return &number;
    if(name=="files.filedatetime")return &date;
    if(name=="files.name"||name=="files.extension"||name=="files.parent"||name=="files.readstring")return &string;
    if(name=="files.mkdir")return &mkdir;
    if(name=="files.delete"||name=="files.rmdir"||name=="files.fileexists"||name=="files.direxists")return &single;
    return nullptr;
}
FilesResult filesOperation(std::string_view name,const std::vector<std::optional<Value>>& arguments,
                           StringCode code,Location at,const std::function<void()>& checkpoint){
    auto string=[&](size_t i)->const StringValue&{auto value=std::get_if<StringValue>(&*arguments.at(i));
        if(!value)throw Error(at,"Files requer argumento String.",ErrorCode::TypeMismatch);
        return *value;};
    auto text=[&](size_t i){return stringToUtf8(string(i),code,at);};
    auto flag=[&](size_t i){return i<arguments.size()&&arguments[i]&&strictBool(*arguments[i],at);};
    checkpoint();
    try{
        if(name=="files.drives"){
            std::vector<std::string> roots;
#ifdef _WIN32
            const auto mask=GetLogicalDrives();if(!mask)ioError(name,at,{int(GetLastError()),std::system_category()});
            for(unsigned i=0;i<26;++i)if(mask&(1UL<<i))roots.push_back(std::string(1,char('A'+i))+":\\");
#else
            roots.emplace_back("/");
#endif
            return roots;
        }
        auto first=absolutePath(text(0),at);std::error_code error;
        if(name=="files.name"||name=="files.extension"||name=="files.parent"){
            if(first.root)return Value(StringValue::bytes("",code));
            const auto part=name=="files.name"?first.path.filename():name=="files.extension"?first.path.extension():first.path.parent_path();
            return Value(encodeString(part.u8string(),code,at));
        }
        if(name=="files.freespace"){
            if(!fs::is_directory(status(first.path,at,true)))ioError(name,at);
#ifdef _WIN32
            ULARGE_INTEGER available{};
            if(!GetDiskFreeSpaceExW(first.path.c_str(),&available,nullptr,nullptr))ioError(name,at,{int(GetLastError()),std::system_category()});
            return Value(byteCount(available.QuadPart,at));
#else
            const auto space=fs::space(first.path,error);
            if(error)ioError(name,at,error);
            return Value(byteCount(space.available,at));
#endif
        }
        if(name=="files.size"||name=="files.filedatetime"||name=="files.readstring"){
            if(!fs::is_regular_file(status(first.path,at,false)))ioError(name,at);
            if(name=="files.filedatetime")return Value(modifiedAt(first.path,at));
            if(name=="files.readstring")return Value(readPayload(first.path,code,at));
            const auto size=fs::file_size(first.path,error);
            if(error)ioError(name,at,error);
            return Value(byteCount(size,at));
        }
        if(name=="files.readtext"||name=="files.writetext"){
            const bool writing=name=="files.writetext";
            const size_t option=writing?2:1;
            const auto encoding=option<arguments.size()&&arguments[option]?lower(text(option)):std::string("utf-8");
            const bool utf8=encoding=="utf-8"||encoding=="utf8", ansi=encoding=="ansi";
            if(!utf8&&!ansi&&encoding!="utf-16le"&&encoding!="utf16le"&&encoding!="unicode")
                throw Error(at,"Codificacao deve ser UTF-8, ANSI ou UTF-16LE.");
            const auto fileCode=ansi?StringCode::Ansi:StringCode::Unicode;
            const auto kind=status(first.path,at,false);
            if(first.root||(!fs::is_regular_file(kind)&&(!writing||fs::exists(kind))))ioError(name,at);
            if(!writing){
                auto bytes=readPayloadBytes(first.path,MaxStringBytes,name,ErrorCode::StringLimit,at);
                std::string decoded;
                if(utf8){
                    if(bytes.compare(0,3,"\xef\xbb\xbf")==0)bytes.erase(0,3);
                    validateUtf8(bytes,at,checkpoint);decoded=std::move(bytes);
                }else{
                    if(fileCode==StringCode::Unicode){
                        if(bytes.size()%2||bytes.compare(0,2,"\xfe\xff")==0)throw Error(at,"Arquivo nao corresponde a UTF-16LE.",ErrorCode::Encoding);
                        if(bytes.compare(0,2,"\xff\xfe")==0)bytes.erase(0,2);
                    }
                    decoded=stringToUtf8(StringValue::bytes(bytes,fileCode),fileCode,at);
                }
                checkpoint();return Value(encodeString(decoded,code,at));
            }
            auto decoded=text(1);validateUtf8(decoded,at,checkpoint);
            auto bytes=utf8?std::move(decoded):encodeString(decoded,fileCode,at).str();
            if(bytes.size()>MaxStringBytes)throw Error(at,"Files.WriteText excede 1 MiB de dados.",ErrorCode::StringLimit);
            checkpoint();writePayload(first.path,bytes,flag(3),name,at);
            return Value(true);
        }
        if(name=="files.writestring"){
            const auto kind=status(first.path,at,false);
            if(first.root||(fs::exists(kind)&&!fs::is_regular_file(kind)))ioError(name,at);
            auto payload=string(1);
            if(payload.transport())payload=encodeString(payload.str(),code,at);
            if(payload.size()>MaxStringBytes)throw Error(at,"Files.WriteString excede 1 MiB de dados.",ErrorCode::StringLimit);
            const auto overwrite=flag(2);
            checkpoint();writePayload(first.path,{static_cast<const StringValue&>(payload).data(),payload.size()},overwrite,"Files.WriteString",at);
            return Value(true);
        }
        if(name=="files.fileexists"||name=="files.direxists"){
            const auto kind=status(first.path,at,true);
            return name=="files.fileexists"?fs::is_regular_file(kind):fs::is_directory(kind);
        }
        if(name=="files.dir"){
            std::string filter=arguments.size()>1&&arguments[1]?text(1):"*";
            if(filter.empty()||filter.size()>1024||filter.find('\0')!=std::string::npos||filter.find_first_of("\\/:<>\"|")!=std::string::npos)
                throw Error(at,"Files.Dir requer um filtro de nome, como *.ini.");
            if(filter=="*.*")filter="*";
            const auto pattern=fs::u8path(filter).native();
            std::vector<std::string> names;
            fs::directory_iterator it(first.path,error),end;
            for(;!error&&it!=end;it.increment(error)){
                checkpoint();const auto entry=it->path().filename();
                if(wildcard(pattern,entry.native())){
                    if(names.size()==MaxArrayElements)throw Error(at,"Files.Dir excedeu o limite de elementos do array.",ErrorCode::ResourceLimit);
                    names.push_back(entry.u8string());
                }
            }
            if(error)ioError(name,at,error);
            std::sort(names.begin(),names.end());return names;
        }
        if(name=="files.copy"||name=="files.move"){
            auto destination=absolutePath(text(1),at);
            if(!fs::is_regular_file(status(first.path,at,false))||destination.root)ioError(name,at);
            auto kind=status(destination.path,at,false);
            if(fs::exists(kind)){
                if(!fs::is_regular_file(kind)||fs::equivalent(first.path,destination.path,error)||error)ioError(name,at,error);
            }
            const auto overwrite=flag(2);
            checkpoint();
            if(name=="files.move"){
#ifdef _WIN32
                if(!MoveFileExW(first.path.c_str(),destination.path.c_str(),overwrite?MOVEFILE_REPLACE_EXISTING:0))
                    ioError(name,at,{int(GetLastError()),std::system_category()});
#else
                if(overwrite)fs::rename(first.path,destination.path,error);
                else{
                    fs::create_hard_link(first.path,destination.path,error);
                    if(!error){
                        fs::remove(first.path,error);
                        if(error){std::error_code ignored;fs::remove(destination.path,ignored);}
                    }
                }
                if(error)ioError(name,at,error);
#endif
                return Value(true);
            }
#ifdef _WIN32
            if(!CopyFileW(first.path.c_str(),destination.path.c_str(),overwrite?FALSE:TRUE))
                ioError(name,at,{int(GetLastError()),std::system_category()});
#else
            if(!fs::copy_file(first.path,destination.path,overwrite?fs::copy_options::overwrite_existing:fs::copy_options::none,error))ioError(name,at,error);
#endif
            return true;
        }
        if(name=="files.mkdir"){
            if(!fs::is_directory(status(first.path,at,false))){
                bool made=flag(1)?fs::create_directories(first.path,error):fs::create_directory(first.path,error);
                if(error||(!made&&!fs::is_directory(status(first.path,at,false))))ioError(name,at,error);
            }
            return true;
        }
        if(name=="files.delete"||name=="files.rmdir"){
            const bool directory=name=="files.rmdir";
            const auto kind=status(first.path,at,false);
            if(first.root||!(directory?fs::is_directory(kind):fs::is_regular_file(kind)))ioError(name,at);
#ifdef _WIN32
            const auto attr=GetFileAttributesW(first.path.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES)ioError(name,at,{int(GetLastError()),std::system_category()});
            if(attr&FILE_ATTRIBUTE_REPARSE_POINT)ioError(name,at);
            const auto removed=directory?RemoveDirectoryW(first.path.c_str()):DeleteFileW(first.path.c_str());
            if(!removed)ioError(name,at,{int(GetLastError()),std::system_category()});
#else
            if(!fs::remove(first.path,error))ioError(name,at,error);
#endif
            return true;
        }
    }catch(const fs::filesystem_error& error){ioError(name,at,error.code());}
    throw Error(at,"Operacao Files desconhecida.",ErrorCode::Internal);
}
}
