#include "BundledSpxTest.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <iostream>

namespace {
using namespace pie;
void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
struct TemporaryKey {
    const std::string relative="Software\\ScriptPIE-RegistryTest-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
    const std::wstring native=std::wstring(relative.begin(),relative.end());
    ~TemporaryKey(){RegDeleteTreeW(HKEY_CURRENT_USER,native.c_str());}
    std::string quoted()const{return "\"HKCU\\"+relative+"\"";}
};
bool resolver(const std::string&,PropertyInfo&){return false;}
void reject(const std::string& source,ErrorCode code){
    try{Runtime runtime(spx_test::compile(source,resolver));runtime.cycle({});}
    catch(const Error& error){require(error.code==code,error.what());return;}
    throw std::runtime_error("expected error: "+source);
}
}
int main(){try{
    TemporaryKey temporary;const auto path=temporary.quoted();
    const std::string initialization="Public Passos As Long\nPublic Titulo As String\nPublic Ausente As Boolean\nDim Caminho As String = "+path+"\n"
        "Ausente = Not Registry.KeyExists(Caminho)\nPassos = Registry.GetDword(Caminho, \"Passos\", 18)\n"
        "Ausente = Ausente And Not Registry.KeyExists(Caminho) And Not Registry.ValueExists(Caminho, \"Passos\")\n"
        "Passos = Registry.GetOrCreateDword(Caminho, \"Passos\", Passos)\n"
        u8"Titulo = Registry.GetOrCreateString(Caminho, \"Título\", \"Calibração ☃\")\n";
    Runtime startup(spx_test::compile("","",initialization,resolver));startup.cycle({});
    const auto& first=startup.variables();
    require(truth(first.at("ausente"))&&std::get<int64_t>(first.at("passos"))==18&&display(first.at("titulo"))==u8"Calibração ☃","Get is read-only; initialization creates defaults");
    Runtime second(spx_test::compile("Dim Caminho As String = "+path+"\nDim v As Long\nDim s As String\nDim presente As Boolean\nDim apagou As Boolean\nDim apagouDeNovo As Boolean\n"
        "Registry.SetDword(Caminho, \"Passos\", 0)\nRegistry.SetString(Caminho, \"\", \"\")\n"
        "v = Registry.GetOrCreateDword(Caminho, \"PASSOS\", 6)\ns = Registry.GetOrCreateString(Caminho, \"\", \"não gravar\")\n"
        "presente = Registry.ValueExists(Caminho, \"\")\napagou = Registry.DeleteValue(Caminho, \"\")\napagouDeNovo = Registry.DeleteValue(Caminho, \"\")\n",resolver));
    second.cycle({});const auto& values=second.variables();
    require(std::get<int64_t>(values.at("v"))==0&&display(values.at("s")).empty()&&truth(values.at("presente")),"existing zero and empty unnamed value are preserved");
    require(truth(values.at("apagou"))&&!truth(values.at("apagoudenovo")),"delete removes the selected value and reports absence");
    Runtime views(spx_test::compile("Dim Caminho As String = "+path+"\nDim d32 As Long\nDim d64 As Long\nDim tem As Boolean\nDim s As String\n"
        "Registry.SetDword(Caminho, \"Max\", 0xFFFFFFFF, 32)\nRegistry.SetDword(Caminho, \"Max\", 0xFFFFFFFF, 64)\n"
        "d32 = Registry.GetDword(Caminho, \"Max\", , 32)\nd64 = Registry.GetDword(Caminho, \"Max\", , 64)\n"
        u8"s = Registry.GetString(Caminho, \"título\")\ntem = Registry.KeyExists(Caminho, 32) And Registry.KeyExists(Caminho, 64)\n",resolver));
    views.cycle({});const auto& last=views.variables();
    require(std::get<int64_t>(last.at("d32"))==4294967295LL&&std::get<int64_t>(last.at("d64"))==4294967295LL&&truth(last.at("tem")),"32/64 views and unsigned DWORD range");
    require(display(last.at("s"))==u8"Calibração ☃","Unicode from REG_SZ survives independent execution");
    reject("Registry.GetOrCreateString("+path+", \"Max\", \"novo\")\n",ErrorCode::TypeMismatch);
    reject("Registry.SetDword("+path+", \"Passos\", -1)\n",ErrorCode::Overflow);
    reject("Registry.SetDword("+path+", \"Passos\", 4294967296)\n",ErrorCode::Overflow);
    reject("Registry.KeyExists("+path+", 12)\n",ErrorCode::InvalidArgument);
    reject("Registry.KeyExists(\"Software\\SemRaiz\")\n",ErrorCode::InvalidArgument);
    reject("Registry.KeyExists("+path+" & Chr(0) & \"ignored\")\n",ErrorCode::InvalidArgument);
    reject("Registry.SetString("+path+", \"Nul\", Chr(0))\n",ErrorCode::InvalidArgument);
    reject("Registry.SetDword("+path+", \"Passos\", 1.5)\n",ErrorCode::TypeMismatch);
    Runtime sized(spx_test::compile("Dim Content As String = Registry.GetString("+path+
        ", \"Missing\", \"a\" & Chr(0) & \"b\")\n",resolver));
    sized.cycle({});
    require(std::get<StringValue>(sized.variables().at("content")).length()==3,
            "length-aware SPX string return preserves an embedded NUL in a default");
    HKEY key=nullptr;
    require(RegOpenKeyExW(HKEY_CURRENT_USER,temporary.native.c_str(),0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS,"native key verification");
    DWORD size=4,type=0,number=0;
    auto status=RegQueryValueExW(key,L"Max",nullptr,&type,reinterpret_cast<BYTE*>(&number),&size);RegCloseKey(key);
    require(status==ERROR_SUCCESS&&type==REG_DWORD&&number==0xFFFFFFFFu,"native REG_DWORD survived type mismatch");
    std::cout<<"PASS: Windows Registry BASIC API, isolation, defaults, types, Unicode and explicit views\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
