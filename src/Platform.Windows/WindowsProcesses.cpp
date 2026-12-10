#include "WindowsProcesses.h"
#include <windows.h>
#include <tlhelp32.h>
#include <cstring>
#include <limits>

namespace pie {
Value windowsProcessQuery(uint32_t,ProcessField,ProcessMemoryKind,Location);
namespace {
[[noreturn]] void failure(const char* action,Location at){
    throw Error(at,std::string("Process/Processes: ")+action+" (Win32 "+std::to_string(GetLastError())+").",ErrorCode::DeviceIo);
}
struct AffinityMasks {DWORD_PTR process=0,system=0;};
AffinityMasks readAffinity(HANDLE handle,Location at){
    if(GetActiveProcessorGroupCount()!=1){
        SetLastError(ERROR_NOT_SUPPORTED);failure("afinidade requer um unico grupo de processadores",at);
    }
    AffinityMasks masks;
    if(!GetProcessAffinityMask(handle,&masks.process,&masks.system))failure("consultar afinidade",at);
    if(!masks.process||!masks.system){
        SetLastError(ERROR_NOT_SUPPORTED);failure("mascara de afinidade indisponivel",at);
    }
    return masks;
}
void writeAffinity(HANDLE handle,uint64_t mask,Location at){
    const auto system=uint64_t(readAffinity(handle,at).system);
    if(!mask||(mask&~system))throw Error(at,"Mascara de afinidade fora das CPUs ativas do sistema.");
    if(!SetProcessAffinityMask(handle,DWORD_PTR(mask)))failure("alterar afinidade",at);
}
std::wstring wide(std::string_view bytes,Location at){
    static_assert(sizeof(wchar_t)==2,"Windows UTF-16 expected");
    if(bytes.size()%2)throw Error(at,"Processes recebeu UTF-16 incompleto.",ErrorCode::Encoding);
    std::wstring text(bytes.size()/sizeof(wchar_t),L'\0');
    if(!bytes.empty())std::memcpy(text.data(),bytes.data(),bytes.size());
    if(text.find(L'\0')!=text.npos)throw Error(at,"Argumento Processes contem NUL.");
    return text;
}
void appendArgument(std::wstring& command,std::wstring_view argument,Location at){
    const auto append=[&](wchar_t ch,size_t count=1){
        if(count>MaxCommandUnits-command.size())throw Error(at,"Linha de comando de Processes excede o limite do Windows.");
        command.append(count,ch);
    };
    if(!command.empty())append(L' ');
    append(L'"');
    // Match the Windows CRT parsing rules for quoted arguments, including empty
    // strings and runs of backslashes before quotes or the closing delimiter.
    size_t backslashes=0;
    for(auto ch:argument){
        if(ch==L'\\'){++backslashes;continue;}
        if(ch==L'"')append(L'\\',backslashes*2+1);
        else append(L'\\',backslashes);
        append(ch);backslashes=0;
    }
    append(L'\\',backslashes*2);append(L'"');
}
bool contains(std::wstring_view name,std::wstring_view query){
    if(query.empty())return true;
    if(query.size()>name.size())return false;
    for(size_t i=0;i<=name.size()-query.size();++i)
        if(CompareStringOrdinal(name.data()+i,int(query.size()),query.data(),int(query.size()),TRUE)==CSTR_EQUAL)return true;
    return false;
}
struct Snapshot {
    HANDLE handle;
    ~Snapshot(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
struct ScopedHandle {
    HANDLE value;
    ~ScopedHandle(){if(value)CloseHandle(value);}
};
DWORD openRights(ProcessAccess access,bool includeTerminate){
    DWORD rights=SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION;
    if(hasProcessAccess(access,ProcessAccess::Control)){
        rights|=PROCESS_SET_INFORMATION;
        if(includeTerminate)rights|=PROCESS_TERMINATE;
    }
    if(hasProcessAccess(access,ProcessAccess::MemoryRead))rights|=PROCESS_VM_READ|PROCESS_QUERY_INFORMATION;
    if(hasProcessAccess(access,ProcessAccess::MemoryWrite))rights|=PROCESS_VM_WRITE|PROCESS_VM_OPERATION;
    return rights;
}
class WindowsProcessHandle final:public ProcessHandle {
public:
    DWORD pid=0;
    HANDLE process=nullptr;
    ProcessAccess access=ProcessAccess::Observe;
    mutable uint32_t cachedPtrSize=0;
    ~WindowsProcessHandle()override{if(process)CloseHandle(process);}
    uint32_t id()const override{return pid;}
    std::optional<uint32_t> exitCode(Location at)const override{
        const auto state=WaitForSingleObject(process,0);
        if(state==WAIT_TIMEOUT)return {};
        if(state!=WAIT_OBJECT_0)failure("consultar estado",at);
        DWORD result=0;if(!GetExitCodeProcess(process,&result))failure("ler codigo de saida",at);
        return result;
    }
    bool kill(Location at)const override{
        if(exitCode(at))return false;
        if(!hasProcessAccess(access,ProcessAccess::Control)){SetLastError(ERROR_ACCESS_DENIED);failure("terminar requer ProcessAccess.Control",at);}
        if(TerminateProcess(process,1))return true;
        if(GetLastError()==ERROR_ACCESS_DENIED&&WaitForSingleObject(process,0)==WAIT_OBJECT_0)return false;
        failure("solicitar termino",at);
    }
    uint32_t pointerSize(Location at)const override{
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        if(cachedPtrSize)return cachedPtrSize;
        using QueryMachine=BOOL (WINAPI*)(HANDLE,USHORT*,USHORT*);
        const auto query=[] {
            const auto proc=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"IsWow64Process2");
            QueryMachine fn=nullptr;
            static_assert(sizeof(fn)==sizeof(proc));
            std::memcpy(&fn,&proc,sizeof(fn));
            return fn;
        }();
        if(query){
            USHORT machine=0,native=0;
            if(!query(process,&machine,&native))failure("consultar arquitetura do processo",at);
            switch(machine?machine:native){
            case IMAGE_FILE_MACHINE_I386:case IMAGE_FILE_MACHINE_ARMNT:return cachedPtrSize=4;
            case IMAGE_FILE_MACHINE_AMD64:case IMAGE_FILE_MACHINE_ARM64:return cachedPtrSize=8;
            }
        }else{
            SYSTEM_INFO system{};GetNativeSystemInfo(&system);
            if(system.wProcessorArchitecture==PROCESSOR_ARCHITECTURE_AMD64){
                BOOL wow=FALSE;
                if(!IsWow64Process(process,&wow))failure("consultar arquitetura do processo",at);
                return cachedPtrSize=wow?4:8;
            }
        }
        SetLastError(ERROR_NOT_SUPPORTED);failure("arquitetura do processo nao suportada",at);
    }
    uint64_t affinity(Location at)const override{
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        return readAffinity(process,at).process;
    }
    void setAffinity(uint64_t mask,Location at)const override{
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        if(!hasProcessAccess(access,ProcessAccess::Control)){SetLastError(ERROR_ACCESS_DENIED);failure("alterar afinidade requer ProcessAccess.Control",at);}
        writeAffinity(process,mask,at);
    }
    ProcessModule moduleInfo(std::string_view nameUtf16,Location at)const override{
        if(!hasProcessAccess(access,ProcessAccess::MemoryRead)){SetLastError(ERROR_ACCESS_DENIED);failure("consultar modulos requer ProcessAccess.MemoryRead",at);}
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        const auto needle=wide(nameUtf16,at);
        HANDLE raw=INVALID_HANDLE_VALUE;
        for(int attempt=0;attempt<16;++attempt){
            raw=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
            if(raw!=INVALID_HANDLE_VALUE)break;
            if(GetLastError()!=ERROR_BAD_LENGTH)break;
            Sleep(1);
        }
        if(raw==INVALID_HANDLE_VALUE)failure("listar modulos do processo",at);
        Snapshot snapshot{raw};
        MODULEENTRY32W row{};row.dwSize=sizeof(row);
        if(!Module32FirstW(snapshot.handle,&row)){
            if(GetLastError()==ERROR_NO_MORE_FILES)return {};
            failure("ler modulos do processo",at);
        }
        if(needle.empty())return {uint64_t(uintptr_t(row.modBaseAddr)),uint64_t(row.modBaseSize)};
        do{
            if(CompareStringOrdinal(row.szModule,-1,needle.c_str(),-1,TRUE)==CSTR_EQUAL)
                return {uint64_t(uintptr_t(row.modBaseAddr)),uint64_t(row.modBaseSize)};
        }while(Module32NextW(snapshot.handle,&row));
        if(GetLastError()!=ERROR_NO_MORE_FILES)failure("ler modulos do processo",at);
        return {};
    }
    bool readMemory(uint64_t address,uint8_t* destination,size_t size,Location at)const override{
        if(!hasProcessAccess(access,ProcessAccess::MemoryRead)){SetLastError(ERROR_ACCESS_DENIED);failure("ler memoria requer ProcessAccess.MemoryRead",at);}
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        if(!size)return true;
        SIZE_T read=0;
        return ReadProcessMemory(process,reinterpret_cast<LPCVOID>(uintptr_t(address)),destination,size,&read)&&read==size;
    }
    bool writeMemory(uint64_t address,const uint8_t* source,size_t size,Location at)const override{
        if(!hasProcessAccess(access,ProcessAccess::MemoryWrite)){SetLastError(ERROR_ACCESS_DENIED);failure("gravar memoria requer ProcessAccess.MemoryWrite",at);}
        if(exitCode(at))throw Error(at,"O processo vinculado ja terminou.",ErrorCode::BadHandle);
        if(!size)return true;
        SIZE_T written=0;
        return WriteProcessMemory(process,reinterpret_cast<LPVOID>(uintptr_t(address)),source,size,&written)&&written==size;
    }
    bool isReadable(uint64_t address,size_t size,Location at)const override{
        if(!hasProcessAccess(access,ProcessAccess::MemoryRead)){SetLastError(ERROR_ACCESS_DENIED);failure("verificar memoria requer ProcessAccess.MemoryRead",at);}
        const auto ptrSize=pointerSize(at);
        if(!address||!size)return false;
        const uint64_t maxAddr=ptrSize==4?0xFFFFFFFFULL:std::numeric_limits<uint64_t>::max();
        if(address>maxAddr||uint64_t(size-1)>maxAddr-address)return false;
        uint64_t cur=address,remaining=size;
        while(remaining>0){
            MEMORY_BASIC_INFORMATION mbi{};
            if(VirtualQueryEx(process,reinterpret_cast<LPCVOID>(uintptr_t(cur)),&mbi,sizeof(mbi))!=sizeof(mbi))return false;
            if(mbi.State!=MEM_COMMIT)return false;
            const DWORD prot=mbi.Protect;
            if((prot&(PAGE_GUARD|PAGE_NOACCESS))!=0)return false;
            const DWORD base=prot&0xFF;
            if(base!=PAGE_READONLY&&base!=PAGE_READWRITE&&base!=PAGE_WRITECOPY&&
               base!=PAGE_EXECUTE_READ&&base!=PAGE_EXECUTE_READWRITE&&base!=PAGE_EXECUTE_WRITECOPY)return false;
            const uint64_t regionBase=uint64_t(uintptr_t(mbi.BaseAddress)),regionSize=uint64_t(mbi.RegionSize);
            if(cur<regionBase||!regionSize)return false;
            const uint64_t offset=cur-regionBase;
            if(offset>=regionSize)return false;
            const uint64_t avail=regionSize-offset;
            if(avail>=remaining)return true;
            cur+=avail;remaining-=avail;
        }
        return true;
    }
};
class WindowsProcesses final:public ProcessService {
public:
    uint32_t currentId()const override{return GetCurrentProcessId();}
    uint64_t systemAffinity(Location at)const override{return readAffinity(GetCurrentProcess(),at).system;}
    uint64_t currentAffinity(Location at)const override{return readAffinity(GetCurrentProcess(),at).process;}
    void setCurrentAffinity(uint64_t mask,Location at)const override{writeAffinity(GetCurrentProcess(),mask,at);}
    std::shared_ptr<ProcessHandle> start(const ProcessLaunch& request,Location at)const override{
        const auto executable=wide(request.executable,at),directory=wide(request.directory,at);
        std::wstring command;
        appendArgument(command,executable,at);
        for(const auto& argument:request.arguments)appendArgument(command,wide(argument,at),at);
        auto result=std::make_shared<WindowsProcessHandle>();
        STARTUPINFOW startup{};startup.cb=sizeof(startup);
        PROCESS_INFORMATION started{};
        if(!CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED,nullptr,directory.c_str(),&startup,&started))
            failure("iniciar executavel",at);
        result->pid=started.dwProcessId;result->process=started.hProcess;
        result->access=request.access;
        const ScopedHandle thread{started.hThread};
        ScopedHandle restricted{nullptr};
        const auto self=GetCurrentProcess();
        const auto abandon=[&](const char* action){
            const auto error=GetLastError();
            TerminateProcess(started.hProcess,1);
            SetLastError(error);
            failure(action,at);
        };
        if(!DuplicateHandle(self,started.hProcess,self,&restricted.value,openRights(request.access,true),FALSE,0))
            abandon("limitar acesso do processo iniciado");
        if(ResumeThread(thread.value)==DWORD(-1))
            abandon("retomar processo iniciado");
        CloseHandle(result->process);
        result->process=restricted.value;
        restricted.value=nullptr;
        return result;
    }
    std::shared_ptr<ProcessHandle> open(uint32_t pid,ProcessAccess access,Location at)const override{
        auto result=std::make_shared<WindowsProcessHandle>();
        const DWORD rights=openRights(access,false);
        result->access=access;
        result->process=OpenProcess(rights,FALSE,pid);
        if(!result->process){
            if(GetLastError()==ERROR_INVALID_PARAMETER)return {};
            failure("acompanhar processo",at);
        }
        result->pid=pid;return result;
    }
    bool kill(uint32_t pid,uint32_t code,Location at)const override{
        ScopedHandle target{OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,pid)};
        if(!target.value){
            if(GetLastError()==ERROR_INVALID_PARAMETER)return false;
            failure("solicitar termino do processo",at);
        }
        if(WaitForSingleObject(target.value,0)==WAIT_OBJECT_0)return false;
        if(TerminateProcess(target.value,code))return true;
        if(GetLastError()==ERROR_ACCESS_DENIED&&WaitForSingleObject(target.value,0)==WAIT_OBJECT_0)return false;
        failure("solicitar termino do processo",at);
    }
    std::vector<uint32_t> find(std::string_view query,bool first,Location at)const override{
        const auto needle=wide(query,at);
        Snapshot snapshot{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0)};
        if(snapshot.handle==INVALID_HANDLE_VALUE)failure("listar processos",at);
        PROCESSENTRY32W row{};row.dwSize=sizeof(row);
        std::vector<uint32_t> pids;
        if(!Process32FirstW(snapshot.handle,&row)){
            if(GetLastError()==ERROR_NO_MORE_FILES)return pids;
            failure("ler snapshot de processos",at);
        }
        do{
            if(!row.th32ProcessID||!contains(row.szExeFile,needle))continue;
            if(pids.size()==MaxArrayElements)throw Error(at,"Lista de processos excede o limite de arrays.",ErrorCode::ResourceLimit);
            pids.push_back(row.th32ProcessID);
            if(first)return pids;
        }while(Process32NextW(snapshot.handle,&row));
        if(GetLastError()!=ERROR_NO_MORE_FILES)failure("ler snapshot de processos",at);
        return pids;
    }
    Value query(uint32_t pid,ProcessField field,ProcessMemoryKind kind,Location at)const override{
        return windowsProcessQuery(pid,field,kind,at);
    }
};
}
std::shared_ptr<const ProcessService> windowsProcessService(){static const auto service=std::make_shared<WindowsProcesses>();return service;}
}
