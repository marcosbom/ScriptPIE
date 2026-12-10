#include "WindowsProcesses.h"
#include "Core/Date.h"
#include <windows.h>
#include <psapi.h>
#include <sddl.h>
#include <tlhelp32.h>
#include <winternl.h>
#include <cstring>
#include <limits>

namespace pie {
namespace {
struct Handle {
    HANDLE value=nullptr;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    explicit operator bool()const{return value&&value!=INVALID_HANDLE_VALUE;}
};
struct LocalString {
    wchar_t* value=nullptr;
    ~LocalString(){if(value)LocalFree(value);}
};
[[noreturn]] void failed(const char* what,Location at,DWORD error=GetLastError()){
    throw Error(at,std::string("Processes: ")+what+" (Win32 "+std::to_string(error)+").",ErrorCode::DeviceIo);
}
[[noreturn]] void missing(Location at){throw Error(at,"PID nao encontrado.",ErrorCode::BadHandle);}
StringValue text(std::wstring_view wide){
    static_assert(sizeof(wchar_t)==2,"Windows UTF-16 expected");
    if(wide.empty())return StringValue::bytes("",StringCode::Unicode);
    return StringValue::bytes(std::string(reinterpret_cast<const char*>(wide.data()),wide.size()*sizeof(wchar_t)),StringCode::Unicode);
}
HANDLE queryHandle(DWORD pid,Location at){
    auto result=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!result&&GetLastError()!=ERROR_INVALID_PARAMETER)failed("abrir consulta do processo",at);
    return result;
}
struct Rows {std::optional<PROCESSENTRY32W> target,parent;};
Rows snapshot(DWORD pid,bool withParent,Location at){
    Handle handle{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0)};
    if(!handle)failed("criar snapshot de processos",at);
    PROCESSENTRY32W row{};row.dwSize=sizeof(row);
    Rows result;
    if(!Process32FirstW(handle.value,&row)){
        if(GetLastError()==ERROR_NO_MORE_FILES)return result;
        failed("ler snapshot de processos",at);
    }
    do{if(row.th32ProcessID==pid){result.target=row;break;}}while(Process32NextW(handle.value,&row));
    if(!result.target){if(GetLastError()!=ERROR_NO_MORE_FILES)failed("ler snapshot de processos",at);return result;}
    if(withParent&&result.target->th32ParentProcessID){
        // Restart on the same snapshot: a parent need not appear after its child.
        row.dwSize=sizeof(row);
        if(!Process32FirstW(handle.value,&row))failed("reiniciar leitura do snapshot",at);
        do{if(row.th32ProcessID==result.target->th32ParentProcessID){result.parent=row;break;}}while(Process32NextW(handle.value,&row));
        if(!result.parent&&GetLastError()!=ERROR_NO_MORE_FILES)failed("ler processo pai",at);
    }
    return result;
}
struct Times {FILETIME created{},exited{},kernel{},user{};};
Times times(HANDLE process,Location at){
    Times result;
    if(!GetProcessTimes(process,&result.created,&result.exited,&result.kernel,&result.user))failed("consultar tempos do processo",at);
    return result;
}
uint64_t ticks(FILETIME value){return (uint64_t(value.dwHighDateTime)<<32)|value.dwLowDateTime;}
StringValue imagePath(HANDLE process,Location at){
    std::wstring name(32768,L'\0');DWORD size=DWORD(name.size());
    if(!QueryFullProcessImageNameW(process,0,name.data(),&size))failed("consultar caminho da imagem",at);
    return text(std::wstring_view(name.data(),size));
}
StringValue account(HANDLE process,Location at){
    Handle token;
    if(!OpenProcessToken(process,TOKEN_QUERY,&token.value))failed("consultar token do processo",at);
    DWORD size=0;
    if(GetTokenInformation(token.value,TokenUser,nullptr,0,&size)||GetLastError()!=ERROR_INSUFFICIENT_BUFFER||size<sizeof(TOKEN_USER))
        failed("medir token de usuario",at);
    std::vector<uint64_t> data((size+sizeof(uint64_t)-1)/sizeof(uint64_t));
    if(!GetTokenInformation(token.value,TokenUser,data.data(),size,&size))failed("ler token de usuario",at);
    const auto sid=reinterpret_cast<const TOKEN_USER*>(data.data())->User.Sid;
    DWORD userSize=0,domainSize=0;SID_NAME_USE use{};
    LookupAccountSidW(nullptr,sid,nullptr,&userSize,nullptr,&domainSize,&use);
    auto result=GetLastError();
    if(result==ERROR_INSUFFICIENT_BUFFER&&userSize){
        std::wstring user(userSize,L'\0'),domain(domainSize,L'\0');
        if(LookupAccountSidW(nullptr,sid,user.data(),&userSize,domain.data(),&domainSize,&use)){
            user.resize(userSize);domain.resize(domainSize);
            return text(domain.empty()?user:domain+L"\\"+user);
        }
        result=GetLastError();
    }
    if(result!=ERROR_NONE_MAPPED)failed("resolver conta do processo",at,result);
    LocalString sidText;
    if(!ConvertSidToStringSidW(sid,&sidText.value))failed("formatar SID do processo",at);
    return text(sidText.value);
}
StringValue commandLine(HANDLE process,Location at){
    // Ask Windows for the command-line information class; no address-space reads.
    using Query=NTSTATUS(NTAPI*)(HANDLE,PROCESSINFOCLASS,PVOID,ULONG,PULONG);
    static const auto query=[] {
        const auto address=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationProcess");
        Query call=nullptr;static_assert(sizeof(call)==sizeof(address));std::memcpy(&call,&address,sizeof(call));return call;
    }();
    if(!query)failed("consulta da linha de comando indisponivel",at,ERROR_NOT_SUPPORTED);
    struct Buffer {UNICODE_STRING result{};wchar_t chars[MaxCommandUnits+2]{};};
    auto data=std::make_unique<Buffer>();ULONG returned=0;
    constexpr auto commandLineInformation=static_cast<PROCESSINFOCLASS>(60);
    const auto status=query(process,commandLineInformation,data.get(),ULONG(sizeof(Buffer)),&returned);
    if(status<0)throw Error(at,"Processes: consultar linha de comando (NTSTATUS "+std::to_string(uint32_t(status))+").",ErrorCode::DeviceIo);
    const auto size=data->result.Length;
    if(!size)return text({});
    const auto base=reinterpret_cast<uintptr_t>(data->chars),address=reinterpret_cast<uintptr_t>(data->result.Buffer);
    if(size%sizeof(wchar_t)||address%alignof(wchar_t)||size>sizeof(data->chars)||address<base||address-base>sizeof(data->chars)-size)
        failed("linha de comando invalida",at,ERROR_INVALID_DATA);
    return text(std::wstring_view(data->result.Buffer,size/sizeof(wchar_t)));
}
uint64_t memory(HANDLE process,ProcessMemoryKind kind,Location at){
    if(kind==ProcessMemoryKind::Working||kind==ProcessMemoryKind::Commit){
        PROCESS_MEMORY_COUNTERS_EX counters{};counters.cb=sizeof(counters);
        if(!GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),sizeof(counters)))
            failed("consultar memoria",at);
        return kind==ProcessMemoryKind::Working?counters.WorkingSetSize:counters.PrivateUsage;
    }
    // The portable MinGW SDK predates PROCESS_MEMORY_COUNTERS_EX2.
    struct MemoryCountersEx2 {PROCESS_MEMORY_COUNTERS_EX base;SIZE_T privateWorkingSet;ULONG64 sharedCommit;};
    constexpr auto unavailable=std::numeric_limits<SIZE_T>::max();
    MemoryCountersEx2 counters{};counters.base.cb=sizeof(counters);counters.privateWorkingSet=unavailable;
    if(!GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),sizeof(counters)))
        failed("consultar memoria residente privada",at);
    if(counters.privateWorkingSet==unavailable||counters.privateWorkingSet>counters.base.WorkingSetSize)
        failed("contador de memoria residente privada indisponivel",at,ERROR_NOT_SUPPORTED);
    return kind==ProcessMemoryKind::Private?counters.privateWorkingSet:counters.base.WorkingSetSize-counters.privateWorkingSet;
}
}
Value windowsProcessQuery(uint32_t pid,ProcessField field,ProcessMemoryKind kind,Location at){
    switch(field){
    case ProcessField::Exists:case ProcessField::Name:case ProcessField::ParentPid:case ProcessField::Threads:{
        const auto row=snapshot(pid,false,at).target;
        if(field==ProcessField::Exists)return bool(row);
        if(!row)missing(at);
        if(field==ProcessField::Name)return text(row->szExeFile);
        return int64_t(field==ProcessField::ParentPid?row->th32ParentProcessID:row->cntThreads);
    }
    default:break;
    }
    Handle process{queryHandle(pid,at)};
    if(!process)missing(at);
    switch(field){
    case ProcessField::Path:return imagePath(process.value,at);
    case ProcessField::ParentName:case ProcessField::ParentPath:{
        const auto rows=snapshot(pid,true,at);
        if(!rows.target)missing(at);
        if(!rows.parent||rows.parent->th32ProcessID==pid)return text({});
        Handle parent{queryHandle(rows.parent->th32ProcessID,at)};
        if(!parent||ticks(times(parent.value,at).created)>ticks(times(process.value,at).created))return text({});
        return field==ProcessField::ParentPath?imagePath(parent.value,at):text(rows.parent->szExeFile);
    }
    case ProcessField::User:return account(process.value,at);
    case ProcessField::CommandLine:return commandLine(process.value,at);
    case ProcessField::Memory:return memory(process.value,kind,at);
    case ProcessField::CpuTimeMs:{const auto t=times(process.value,at);return (double(ticks(t.kernel))+double(ticks(t.user)))/10000.0;}
    case ProcessField::CreatedAt:{
        const auto t=times(process.value,at);SYSTEMTIME utc{};
        if(!FileTimeToSystemTime(&t.created,&utc))failed("converter horario de criacao",at);
        return makeDate(utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,at);
    }
    case ProcessField::SessionId:{
        DWORD session=0;
        if(!ProcessIdToSessionId(pid,&session))failed("consultar sessao do processo",at);
        return int64_t(session);
    }
    default:throw Error(at,"Consulta de processo desconhecida.",ErrorCode::Internal);
    }
}
}
