#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
struct ProcessSignature {std::string_view result,args;size_t required;};
const ProcessSignature* processesSignature(std::string_view name);
const ProcessSignature* processMethod(std::string_view member);
const char* processProperty(std::string_view member);
bool processPropertyWritable(std::string_view member);
struct ProcessBranch {std::string_view key,name;};
inline constexpr ProcessBranch ProcessBranches[]{{"memory","Memory"}};
inline const ProcessBranch* processBranch(std::string_view key){
    for(const auto& branch:ProcessBranches)if(branch.key==key)return &branch;
    return nullptr;
}
inline constexpr std::string_view ProcessPointerSizeKey="memory.pointersize";
inline constexpr std::string_view ProcessPointerSizeName="PointerSize";
bool processMember(const std::string&,const Program&,const Routine*,std::string& owner,std::string& member);
enum class ProcessAccess : int64_t {Observe=0,Control=1,MemoryRead=2,MemoryWrite=4};
inline constexpr int64_t ProcessAccessMask=7;
inline constexpr bool hasProcessAccess(ProcessAccess actual,ProcessAccess needed){
    return (int64_t(actual)&int64_t(needed))==int64_t(needed);
}
struct ProcessObject {
    explicit ProcessObject(StringCode code):executable(StringValue::bytes("",code)),directory(StringValue::bytes("",code)){}
    StringValue executable,directory;
    std::shared_ptr<ProcessHandle> handle;
    ProcessAccess launchAccess=ProcessAccess::Control;
    bool launched=false;
};
constexpr size_t MaxCommandUnits=32766; // Windows command line, excluding its terminator.
enum class ProcessField {Exists,Name,Path,ParentPid,ParentName,ParentPath,Threads,User,CommandLine,Memory,CpuTimeMs,CreatedAt,SessionId};
enum class ProcessMemoryKind : int64_t {Working,Private,Shared,Commit};
std::optional<int64_t> processMemoryConstant(std::string_view name);
std::optional<int64_t> processAccessConstant(std::string_view name);
const char* systemProcessProperty(std::string_view name);

struct ProcessLaunch {
    std::string executable,directory; // UTF-16LE
    std::vector<std::string> arguments;
    ProcessAccess access=ProcessAccess::Control;
};
struct ProcessModule {
    uint64_t base=0,size=0;
};
class ProcessHandle {
public:
    virtual ~ProcessHandle()=default;
    virtual uint32_t id()const=0;
    virtual std::optional<uint32_t> exitCode(Location)const=0;
    virtual bool kill(Location)const=0;
    virtual uint32_t pointerSize(Location)const=0;
    virtual uint64_t affinity(Location)const=0;
    virtual void setAffinity(uint64_t mask,Location)const=0;
    virtual ProcessModule moduleInfo(std::string_view nameUtf16,Location)const=0;
    virtual bool readMemory(uint64_t address,uint8_t* destination,size_t size,Location)const=0;
    virtual bool writeMemory(uint64_t address,const uint8_t* source,size_t size,Location)const=0;
    virtual bool isReadable(uint64_t address,size_t size,Location)const=0;
};
class ProcessService {
public:
    virtual ~ProcessService()=default;
    virtual std::shared_ptr<ProcessHandle> start(const ProcessLaunch&,Location)const=0;
    virtual std::shared_ptr<ProcessHandle> open(uint32_t pid,ProcessAccess,Location)const=0;
    virtual bool kill(uint32_t pid,uint32_t code,Location)const=0;
    virtual uint32_t currentId()const=0;
    virtual uint64_t systemAffinity(Location)const=0;
    virtual uint64_t currentAffinity(Location)const=0;
    virtual void setCurrentAffinity(uint64_t mask,Location)const=0;
    virtual std::vector<uint32_t> find(std::string_view utf16,bool first,Location)const=0;
    // Text properties are returned as StringValue in UTF-16LE.
    virtual Value query(uint32_t pid,ProcessField,ProcessMemoryKind,Location)const=0;
};
}
