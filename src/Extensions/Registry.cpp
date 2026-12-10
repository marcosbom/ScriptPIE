#include "NativeSpx.h"
#include <windows.h>
#include <mutex>
#include <optional>
#include <string_view>
#include <type_traits>

namespace {
using pie::spx::Failure;
static_assert(sizeof(wchar_t)==2,"Windows Registry uses UTF-16");
constexpr DWORD MaxTextBytes=1024*1024;
using Pulse=int32_t(*)(void*);
thread_local Pulse pulse=nullptr;
thread_local void* pulseContext=nullptr;
thread_local std::wstring returned;
std::mutex mutations;

void checkpoint(){
    if(pulse)if(auto code=pulse(pulseContext))throw Failure{code,{}};
}
[[noreturn]] void fail(LSTATUS code){
    throw Failure{57,"Falha no Registro (Win32 "+std::to_string(code)+")."};
}
bool missing(LSTATUS code){return code==ERROR_FILE_NOT_FOUND||code==ERROR_PATH_NOT_FOUND;}
std::wstring_view view(const wchar_t* text,int64_t bytes){
    return bytes?std::wstring_view(text,size_t(bytes)/sizeof(wchar_t)):std::wstring_view{};
}
std::wstring checkedText(std::wstring_view text){
    if(text.find(L'\0')!=text.npos)throw Failure{5,"Registro nao aceita NUL em caminhos, nomes ou texto."};
    if(!text.empty()&&!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr))
        throw Failure{1005,"Texto UTF-16 invalido para o Registro."};
    return std::wstring(text);
}
REGSAM flags(int64_t view){
    if(view==0)return 0;
    if(view==32)return KEY_WOW64_32KEY;
    if(view==64)return KEY_WOW64_64KEY;
    throw Failure{5,"Use visao 0 (nativa), 32 ou 64 no Registro."};
}
struct KeyPath {HKEY root;std::wstring subkey;};
KeyPath keyPath(std::wstring_view source){
    const auto path=checkedText(source);
    const auto separator=path.find(L'\\');
    auto root=path.substr(0,separator);
    for(auto& c:root)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
    HKEY key=nullptr;
    if(root==L"hkcu"||root==L"hkey_current_user")key=HKEY_CURRENT_USER;
    else if(root==L"hklm"||root==L"hkey_local_machine")key=HKEY_LOCAL_MACHINE;
    else if(root==L"hkcr"||root==L"hkey_classes_root")key=HKEY_CLASSES_ROOT;
    else if(root==L"hku"||root==L"hkey_users")key=HKEY_USERS;
    else if(root==L"hkcc"||root==L"hkey_current_config")key=HKEY_CURRENT_CONFIG;
    else throw Failure{5,"Use um caminho completo do Registro, como HKCU\\Software\\ScriptPIE."};
    auto subtree=separator==path.npos?std::wstring():path.substr(separator+1);
    if(separator!=path.npos&&(subtree.empty()||subtree.front()==L'\\'||subtree.back()==L'\\'||subtree.find(L"\\\\")!=subtree.npos))
        throw Failure{5,"Caminho do Registro com segmento vazio."};
    return {key,std::move(subtree)};
}
struct Key {
    HKEY handle=nullptr;
    bool owned=false;
    ~Key(){if(owned)RegCloseKey(handle);}
    bool open(const KeyPath& path,REGSAM access,bool create=false){
        const auto status=create&&!path.subkey.empty()?
            RegCreateKeyExW(path.root,path.subkey.c_str(),0,nullptr,REG_OPTION_NON_VOLATILE,access,nullptr,&handle,nullptr):
            RegOpenKeyExW(path.root,path.subkey.c_str(),0,access,&handle);
        if(!create&&missing(status))return false;
        if(status!=ERROR_SUCCESS)fail(status);
        owned=handle!=path.root;
        return true;
    }
};
template<class Data>
constexpr bool isText=std::is_same_v<Data,std::wstring>;
template<class Data>
constexpr DWORD regType=isText<Data>?REG_SZ:REG_DWORD;

template<class Data>
std::optional<Data> read(HKEY key,const wchar_t* name){
    const auto badType=[]{
        throw Failure{13,isText<Data>?"Valor do Registro nao e REG_SZ.":"Valor do Registro nao e REG_DWORD."};
    };
    for(int attempt=0;attempt<4;++attempt){
        checkpoint();
        DWORD type=0,size=0;
        auto status=RegQueryValueExW(key,name,nullptr,&type,nullptr,&size);
        if(missing(status))return {};
        if(status!=ERROR_SUCCESS)fail(status);
        if(type!=regType<Data>||(!isText<Data>&&size!=sizeof(DWORD)))badType();
        Data data{};
        DWORD actual=size;
        BYTE* buffer;
        if constexpr(isText<Data>){
            if(size>MaxTextBytes+sizeof(wchar_t))throw Failure{14,"String do Registro excede 1 MiB de dados."};
            data.resize((size+1)/sizeof(wchar_t)+1);
            buffer=reinterpret_cast<BYTE*>(data.data());
        }else buffer=reinterpret_cast<BYTE*>(&data);
        status=RegQueryValueExW(key,name,nullptr,&type,buffer,&actual);
        if(status==ERROR_MORE_DATA)continue;
        if(missing(status))return {};
        if(status!=ERROR_SUCCESS)fail(status);
        if(type!=regType<Data>||(!isText<Data>&&actual!=sizeof(DWORD)))badType();
        if constexpr(isText<Data>){
            if(actual%sizeof(wchar_t))throw Failure{1005,"REG_SZ com unidade UTF-16 incompleta."};
            data.resize(actual/sizeof(wchar_t));
            if(!data.empty()&&data.back()==L'\0')data.pop_back();
            if(data.size()>MaxTextBytes/sizeof(wchar_t))throw Failure{14,"String do Registro excede 1 MiB de dados."};
        }
        return data;
    }
    fail(ERROR_MORE_DATA);
}
enum class Access { Get, Create, Set };
template<class Data,class MakeData>
Data access(Access mode,std::wstring_view key,std::wstring_view name,int64_t view,const MakeData& makeData){
    const auto mask=flags(view);
    const auto path=keyPath(key);
    const auto value=checkedText(name);
    const auto valueName=value.empty()?nullptr:value.c_str();
    checkpoint();
    std::unique_lock lock(mutations,std::defer_lock);
    if(mode!=Access::Get)lock.lock();
    checkpoint();
    if(mode!=Access::Set){
        Key handle;
        if(handle.open(path,KEY_QUERY_VALUE|mask))if(auto old=read<Data>(handle.handle,valueName))return std::move(*old);
    }
    auto data=makeData();
    if(mode==Access::Get)return data;
    if constexpr(isText<Data>)data=checkedText(data);
    checkpoint();
    Key handle;
    handle.open(path,KEY_SET_VALUE|(mode==Access::Create?KEY_QUERY_VALUE:0)|mask,true);
    if(mode==Access::Create)if(auto old=read<Data>(handle.handle,valueName))return std::move(*old);
    const BYTE* bytes;
    DWORD length;
    if constexpr(isText<Data>){
        bytes=reinterpret_cast<const BYTE*>(data.c_str());
        length=DWORD((data.size()+1)*sizeof(wchar_t));
    }else{
        bytes=reinterpret_cast<const BYTE*>(&data);
        length=sizeof(data);
    }
    const auto status=RegSetValueExW(handle.handle,valueName,0,regType<Data>,bytes,length);
    if(status!=ERROR_SUCCESS)fail(status);
    return data;
}
DWORD dword(int64_t value){
    if(value<0||uint64_t(value)>UINT32_MAX)throw Failure{6,"DWORD requer inteiro de 0 a 4294967295."};
    return DWORD(value);
}
bool valueExists(std::wstring_view key,std::wstring_view name,int64_t view,bool remove){
    const auto mask=flags(view);
    const auto path=keyPath(key);
    const auto value=checkedText(name);
    const auto valueName=value.empty()?nullptr:value.c_str();
    checkpoint();
    std::unique_lock lock(mutations,std::defer_lock);
    if(remove)lock.lock();
    checkpoint();
    Key handle;
    if(!handle.open(path,(remove?KEY_SET_VALUE:KEY_QUERY_VALUE)|mask))return false;
    const auto status=remove?RegDeleteValueW(handle.handle,valueName):RegQueryValueExW(handle.handle,valueName,nullptr,nullptr,nullptr,nullptr);
    if(missing(status))return false;
    if(status!=ERROR_SUCCESS)fail(status);
    return true;
}
}

PIE_SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {return pie::spx::lastError(message);}
PIE_SPX_EXPORT void spx_set_pulse(Pulse callback,void* context) noexcept {pulse=callback;pulseContext=context;}

PIE_SPX_EXPORT const wchar_t* registry_get_string(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,
                                               const wchar_t* value,int64_t valueSize,int64_t mode,int64_t* length) noexcept {
    return pie::spx::call<const wchar_t*>([&]{
        returned=access<std::wstring>(Access::Get,view(key,keySize),view(name,nameSize),mode,[&]{return std::wstring(view(value,valueSize));});
        *length=int64_t(returned.size()*sizeof(wchar_t));
        return returned.c_str();
    });
}
PIE_SPX_EXPORT const wchar_t* registry_create_string(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,
                                                  const wchar_t* value,int64_t valueSize,int64_t mode,int64_t* length) noexcept {
    return pie::spx::call<const wchar_t*>([&]{
        returned=access<std::wstring>(Access::Create,view(key,keySize),view(name,nameSize),mode,[&]{return std::wstring(view(value,valueSize));});
        *length=int64_t(returned.size()*sizeof(wchar_t));
        return returned.c_str();
    });
}
PIE_SPX_EXPORT uint8_t registry_set_string(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,
                                         const wchar_t* value,int64_t valueSize,int64_t mode) noexcept {
    return pie::spx::call<uint8_t>([&]{
        access<std::wstring>(Access::Set,view(key,keySize),view(name,nameSize),mode,[&]{return std::wstring(view(value,valueSize));});
        return true;
    });
}
PIE_SPX_EXPORT int64_t registry_get_dword(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,int64_t value,int64_t mode) noexcept {
    return pie::spx::call<int64_t>([&]{return access<DWORD>(Access::Get,view(key,keySize),view(name,nameSize),mode,[&]{return dword(value);});});
}
PIE_SPX_EXPORT int64_t registry_create_dword(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,int64_t value,int64_t mode) noexcept {
    return pie::spx::call<int64_t>([&]{return access<DWORD>(Access::Create,view(key,keySize),view(name,nameSize),mode,[&]{return dword(value);});});
}
PIE_SPX_EXPORT uint8_t registry_set_dword(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,int64_t value,int64_t mode) noexcept {
    return pie::spx::call<uint8_t>([&]{
        access<DWORD>(Access::Set,view(key,keySize),view(name,nameSize),mode,[&]{return dword(value);});
        return true;
    });
}
PIE_SPX_EXPORT uint8_t registry_key_exists(const wchar_t* key,int64_t keySize,int64_t mode) noexcept {
    return pie::spx::call<uint8_t>([&]{
        const auto mask=flags(mode);
        const auto path=keyPath(view(key,keySize));
        checkpoint();
        Key handle;
        return handle.open(path,KEY_QUERY_VALUE|mask);
    });
}
PIE_SPX_EXPORT uint8_t registry_value_exists(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,int64_t mode) noexcept {
    return pie::spx::call<uint8_t>([&]{return valueExists(view(key,keySize),view(name,nameSize),mode,false);});
}
PIE_SPX_EXPORT uint8_t registry_delete_value(const wchar_t* key,int64_t keySize,const wchar_t* name,int64_t nameSize,int64_t mode) noexcept {
    return pie::spx::call<uint8_t>([&]{return valueExists(view(key,keySize),view(name,nameSize),mode,true);});
}
