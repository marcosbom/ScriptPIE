#pragma once
#include "Common/SpxCycle.h"
#include "StringValue.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace pie {
struct Location { int line=1,column=1,document=0; }; // 0: loop; 1: routines; 2: initialization.
class Runtime;
struct DebugPoint {Location at;uint64_t cycle=0,sequence=0;size_t depth=0;std::string routine;bool initializing=false;};
using DebugHook=std::function<void(Runtime&,const DebugPoint&)>;
enum class ErrorCode:int {InvalidArgument=5,Overflow=6,Subscript=9,ArrayLocked=10,DivisionByZero=11,TypeMismatch=13,StringLimit=14,ResumeWithoutError=20,CallLimit=28,BadHandle=52,DeviceIo=57,EndOfFile=62,Uninitialized=91,Budget=1001,Cancelled=1002,ResourceLimit=1003,Internal=1004,Encoding=1005};
struct Error:std::runtime_error {
    Location where;
    ErrorCode code;
    std::string source;
    Error(Location at,const std::string& message,ErrorCode number=ErrorCode::InvalidArgument):std::runtime_error(message),where(at),code(number){}
    bool recoverable()const{return code!=ErrorCode::Budget&&code!=ErrorCode::Cancelled&&code!=ErrorCode::ResourceLimit&&code!=ErrorCode::Internal&&code!=ErrorCode::CallLimit;}
};
struct ErrorState {int number=0;std::string description,source;Location where{0,0,0};};
struct TextMatch {int64_t index=-1,length=0;};
struct TextServices {
    std::function<std::string(const std::string&,bool,Location)> changeCase; // UTF-8, upper/lower.
    std::function<int(const std::string&,const std::string&,bool,Location)> compare; // UTF-8, text/binary.
    std::function<TextMatch(const std::string&,const std::string&,bool,Location)> find; // Text compare, reverse flag; UTF-16 unit offsets (single-byte ANSI characters map to one unit).
};
bool errorProperty(const std::string& name);
struct RecordValue {
    std::string type;std::vector<uint8_t> bytes;
    bool operator<(const RecordValue& other)const{return type<other.type||(type==other.type&&bytes<other.bytes);}
    bool operator>(const RecordValue& other)const{return other<*this;}
};
struct CurrencyValue {int64_t scaled=0;bool operator<(const CurrencyValue& other)const{return scaled<other.scaled;}bool operator>(const CurrencyValue& other)const{return scaled>other.scaled;}};
struct DateValue {double serial=0;bool operator<(const DateValue& other)const;bool operator>(const DateValue& other)const{return other<*this;}};
struct DateServices {std::function<DateValue(Location)> now;};
class SplitState;
using SplitInstance=std::shared_ptr<SplitState>;
struct ClassObject;
using ClassInstance=std::shared_ptr<ClassObject>;
namespace detail {class CollectionState;}
using CollectionInstance=std::shared_ptr<detail::CollectionState>;
class StreamState;
using StreamInstance=std::shared_ptr<StreamState>;
class JsonState;
using JsonInstance=std::shared_ptr<JsonState>;
class SerialObject;
using SerialInstance=std::shared_ptr<SerialObject>;
class HidObject;
using HidInstance=std::shared_ptr<HidObject>;
class TimerState;
using TimerInstance=std::shared_ptr<TimerState>;
struct ThreadObject;
using ThreadInstance=std::shared_ptr<ThreadObject>;
class UdpObject;
class UdpServices;
class ClipboardService;
class WindowService;
class ControlService;
class ProcessService;
class ProcessHandle;
class GuiService;
class DialogService;
class VirtualJoyService;
class FfbOutputService;
class JoystickService;
class KeyboardBlockService;
class BluetoothService;
class AudioService;
class SoundHandle;
struct SoundBinding;
struct AudioRuntimeState;
struct VirtualJoyState;
struct VirtualJoyBinding;
struct VjFeedback;
struct FfbOutputBatch;
struct FfbRuntimeState;
struct JoystickBinding;
struct JoystickRuntimeState;
struct WiimoteBinding;
struct KeyboardBlockState;
struct BluetoothSnapshot;
struct DialogState;
struct GuiObject;
struct GuiControlRef;
using GuiInstance=std::shared_ptr<GuiObject>;
using GuiControlInstance=std::shared_ptr<GuiControlRef>;
using UdpInstance=std::shared_ptr<UdpObject>;
struct ProcessObject;
using ProcessInstance=std::shared_ptr<ProcessObject>;
using Value=std::variant<bool,int64_t,double,StringValue,RecordValue,SplitInstance,DateValue,CurrencyValue,uint64_t,ClassInstance,CollectionInstance,StreamInstance,JsonInstance,SerialInstance,HidInstance,TimerInstance,ThreadInstance,UdpInstance,ProcessInstance,GuiInstance,GuiControlInstance>;
using Properties=std::map<std::string,Value>;
struct InputFrame;
class TemporalState;
class ArrayBuffer;
struct ButtonObservation {bool down=false;int64_t presses=0,releases=0;double held=0;};
std::string lower(std::string text);
std::string display(const Value& value);
double number(const Value& value,Location at={});
bool truth(const Value& value,Location at={});
struct Routine;
struct WorkerState;
struct Expr {
    enum Kind {Literal,Name,Unary,Binary,Call,Group,Index,Member,Cast,Element,StringIndex,NewObject,ArrayCall,CollectionItem,CollectionMember,AddressOf,WithMember,WithCall,MethodCall} kind=Literal;
    Location at;
    std::string text;
    std::string valueType; // Static type of a backend property; empty until resolved.
    Value value=int64_t(0);
    int depth=1;
    int integerWidth=64;
    std::string wrapType;
    bool unsignedShift=false;
    bool explicitCall=false;
    std::string definitionKey; // Compiler-only binding, removed after expansion.
    std::shared_ptr<const Routine> expansion;
    std::vector<std::shared_ptr<Expr>> args; // Null arguments mean an omitted Optional slot.
};
using Expression=std::shared_ptr<Expr>;
struct CaseCondition {
    Location at;
    std::string operation="=";
    Expression first,last; // last is present only for an inclusive To range.
};
struct CaseBranch;
struct IfBranch;
struct Statement {
    enum Kind {Declare,Assign,Increment,If,Print,While,For,ForEach,Resize,Invoke,Return,ExitRoutine,Select,Do,ExitLoop,Constant,Label,GoTo,OnError,Resume,ClearError,With} kind=Assign;
    Location at;
    std::optional<Location> endAt;
    std::string name,type;
    bool isStatic=false,postTest=false,until=false,isArray=false,preserve=false;
    bool isPublic=false,objectAssignment=false;
    bool compound=false;
    Expression expression,limit,step,target;
    std::vector<Statement> body,alternative;
    std::vector<IfBranch> elseIfs;
    std::vector<CaseBranch> branches;
};
struct IfBranch {
    Location at;
    Expression condition;
    std::vector<Statement> body;
};
struct CaseBranch {
    Location at;
    bool otherwise=false;
    std::vector<CaseCondition> conditions;
    std::vector<Statement> body;
};
struct Instruction {
    std::optional<Location> debugAt;
    enum Op {Simple,Jump,IfTest,WhileTest,DoTest,ForInit,ForTest,ForNext,EachInit,EachTest,EachNext,SelectTest,WithBind} op=Simple;
    Statement statement;
    size_t target=0,next=0;
    int region=0;
    std::vector<int> path;
    std::vector<size_t> cases;
};
struct Code {std::vector<Instruction> instructions;std::map<std::string,size_t> labels;};
struct VariableInfo {
    std::string type;bool isStatic=false;Location at;
    bool array=false,dynamic=false;
    Expression lowerExpression,upperExpression;
    int64_t lower=0,upper=-1;
};
struct ConstantInfo {
    std::string type;
    Expression expression;
    Value value=int64_t(0);
    Location at;
    int state=0; // 0: unresolved; 1: resolving; 2: resolved.
    std::string enumGroup;
};
struct EnumInfo {Location at;std::string owner;bool visible=true;std::vector<std::string> members;};
struct ArrayValue {std::string type;int64_t lower=0,upper=-1;std::vector<Value> elements;};
struct BinaryField {std::string name;VariableInfo definition;size_t offset=0,size=0;};
struct TypeInfo {Location at;std::vector<BinaryField> fields;size_t size=0,pack=1,alignment=1;int state=0;};
constexpr size_t MaxArrayElements=16384,MaxLiveArrayElements=65536;
struct Parameter {
    std::string name,type;
    bool byRef=true,optional=false,array=false;
    Expression defaultExpression;
    Value defaultValue=int64_t(0);
    Location at;
};
struct Routine {
    bool external=false,unicode=false,utf8=false,fromSpx=false,virtualJoy=false,ffbOutput=false,joystick=false,wiimote=false,audio=false;std::string library,entry;
    std::string name,returnType;
    int spxProvider=-1;
    bool spxProviderFactory=false;
    bool spxSizedStrings=false;
    std::string shortName,owner;bool memberPublic=true;
    std::string definitionOwner;
    std::map<std::string,std::string> localDefinitions;
    VariableInfo arrayResult;
    bool function=false;
    Location at;
    std::optional<Location> workerUse,ordinaryInvocation;
    std::vector<Parameter> parameters;
    std::map<std::string,VariableInfo> locals;
    std::map<std::string,ConstantInfo> constants;
    std::vector<Statement> body;
    Code code;
};
struct ClassField {std::string name,type;Location at;bool visible=false;ConstantInfo initial;};
struct ClassProperty {std::string type,get,let,set;Location at;std::string spxButton={};};
enum class SpxObjectMode : uint8_t {Instantiable,Default,Singleton};
struct ClassInfo {
    Location at;std::string name;std::vector<ClassField> fields;std::map<std::string,ClassProperty> properties;
    std::string spxFactory={},spxCycle={};SpxObjectMode spxMode=SpxObjectMode::Instantiable;
    bool virtualJoyDefault=false;
    bool joystickDefault=false;
    bool wiimoteDefault=false;
    bool viewOnly=false;
    bool audioSingleton=false;
    bool soundClass=false;
    bool hasDefaultInstance()const{return virtualJoyDefault||joystickDefault||wiimoteDefault||audioSingleton||(!spxFactory.empty()&&spxMode!=SpxObjectMode::Instantiable);}
    bool instantiable()const{return !audioSingleton&&(spxFactory.empty()||spxMode!=SpxObjectMode::Singleton);}
};
struct ClassObject {std::string type;Properties fields;Location at;bool initialized=false,terminating=false;int64_t nativeHandle=0;
    std::shared_ptr<VirtualJoyBinding> virtualJoy;
    std::shared_ptr<const VjFeedback> virtualJoyFeedback;
    std::shared_ptr<JoystickBinding> joystick;
    std::shared_ptr<WiimoteBinding> wiimote;
    std::shared_ptr<SoundBinding> sound;};
struct ModuleInfo {Location at;std::map<std::string,bool> constants;};
struct ModuleVariable {std::string name,owner;Location at;bool exported=false;};
struct NativeArgument {
    std::string type;bool byRef=false,isArray=false;Value value=int64_t(0);void* data=nullptr;size_t bytes=0,count=0;
};
struct NativeArrayResult {
    bool active=false;
    size_t count=0;
    std::vector<uint8_t> rawBytes;
    std::vector<StringValue> strings;
};
struct NativeOutcome {std::chrono::steady_clock::duration duration{};int64_t lastError=0;bool captured=false;std::function<int32_t()> pulse;NativeArrayResult arrayResult;};
struct NativeServices {
    std::function<Value(const Routine&,std::vector<NativeArgument>&,StringCode,Location,NativeOutcome&)> call;
    std::function<StringValue(int64_t,bool,StringCode,Location)> readText;
    std::function<void(NativeServices&)> independent;
    std::function<int32_t(const std::string&,const std::string&,int64_t&,const PieSpxCycleEvent&,Location)> cycleProvider;
    std::function<void*(std::string_view)> providerService;
};
struct SpxProviderDefinition { std::string binary,entry; Location at; bool hostServices=false; };
struct SpxRuntimeData;

struct SerialConfig {
    std::string port,parity="none",flowControl="none";
    int64_t baud=9600,dataBits=8;
    double stopBits=1;
    bool dtr=true,rts=true;
};
struct SerialPortInfo {std::string name,description,id;};
class SerialPort {
public:
    virtual ~SerialPort()=default;
    virtual bool connected() const noexcept=0;
    virtual uint32_t error() const noexcept=0;
    virtual size_t available(Location)=0;
    virtual size_t pending(Location)=0;
    virtual size_t read(uint8_t*,size_t,Location)=0;
    virtual size_t write(const uint8_t*,size_t,Location)=0;
    virtual void line(bool dtr,bool enabled,Location)=0;
    virtual void close() noexcept=0;
};
struct SerialServices {
    std::function<std::vector<SerialPortInfo>(Location)> list;
    std::function<std::shared_ptr<SerialPort>(const SerialConfig&,Location)> open;
};
struct HidDeviceInfo {
    std::string path,name,manufacturer,serialNumber;
    int64_t vid=-1,pid=-1,usagePage=-1,usage=-1;
};
struct HidConfig {std::string path,access="readwrite";int64_t queueReports=64;};
struct HidReportInfo {size_t inputBytes=0,outputBytes=0,featureBytes=0;std::vector<uint8_t> inputIds,outputIds,featureIds;};
class HidConnection {
public:
    virtual ~HidConnection()=default;
    virtual const HidReportInfo& reports() const noexcept=0;
    virtual bool connected() const noexcept=0;
    virtual uint32_t error() const noexcept=0;
    virtual size_t available(Location)=0;
    virtual size_t pending(Location)=0;
    virtual size_t read(uint8_t*,size_t,Location)=0;
    virtual size_t write(const uint8_t*,size_t,Location)=0;
    virtual size_t getFeature(uint8_t*,size_t,Location)=0;
    virtual size_t setFeature(const uint8_t*,size_t,Location)=0;
    virtual void close() noexcept=0;
};
struct HidServices {
    std::function<std::vector<HidDeviceInfo>(int64_t vid,int64_t pid,Location)> list;
    std::function<std::shared_ptr<HidConnection>(const HidConfig&,Location)> open;
};
struct WiimoteServices {
    std::function<void(int slot,int64_t level,Location)> setIrSensitivity;
    std::function<void(int slot,Location)> forceRestart;
    std::function<size_t(int slot,bool eeprom,uint32_t address,uint8_t* data,size_t count,Location)> readMemory;
    std::function<size_t(int slot,bool eeprom,uint32_t address,const uint8_t* data,size_t count,Location)> writeMemory;
};

struct PropertyInfo {
    enum Type {Any,Boolean,Number,String,Integer};
    bool writable=false;
    Type type=Any;
    double minimum=-1.7976931348623157e308,maximum=1.7976931348623157e308;
    bool temporal=false; // Readable physical key/button (including aggregate modifiers).
};
struct Program {
    static constexpr const char* Initialization="@initialization";
    bool scoped=false;
    std::set<std::string> publicNames,routineConstants,loopTemporaries;
    std::map<std::string,TypeInfo> types;
    std::map<std::string,EnumInfo> enums;
    std::map<std::string,ClassInfo> classes;
    std::map<std::string,ModuleInfo> modules;
    std::map<std::string,ModuleVariable> moduleVariables;
    std::map<std::string,std::vector<std::string>> exportedVariables;
    std::vector<Statement> moduleDefaults;
    std::vector<std::string> moduleInitializers;
    std::vector<SpxProviderDefinition> spxProviders;
    DateServices dateServices;
    TextServices textServices;
    NativeServices nativeServices;
    std::string filesAppPath;
    std::string filesLocalPath;
    SerialServices serialServices;
    HidServices hidServices;
    WiimoteServices wiimoteServices;
    std::shared_ptr<const UdpServices> udpServices;
    std::shared_ptr<const ClipboardService> clipboardService;
    std::shared_ptr<const WindowService> windowService;
    std::shared_ptr<const ControlService> controlService;
    std::shared_ptr<const ProcessService> processService;
    std::shared_ptr<const GuiService> guiService;
    std::shared_ptr<const DialogService> dialogService;
    std::shared_ptr<VirtualJoyService> virtualJoyService;
    std::shared_ptr<FfbOutputService> ffbOutputService;
    std::shared_ptr<JoystickService> joystickService;
    std::shared_ptr<KeyboardBlockService> keyboardBlockService;
    std::shared_ptr<BluetoothService> bluetoothService;
    std::shared_ptr<AudioService> audioService;
    bool usesVirtualJoy=false;
    bool usesFfbOutput=false;
    bool usesJoystick=false;
    bool usesKeyboardBlock=false;
    bool usesBluetooth=false;
    bool usesAudio=false;
    std::set<std::string> workerEntries;
    StringCode stringCode=StringCode::Unicode;
    bool hasStringCode=false;
    Location stringCodeAt;
    std::vector<Statement> statements;
    Code code;
    std::map<std::string,std::string> variables;
    std::map<std::string,VariableInfo> arrays;
    std::map<std::string,ConstantInfo> constants;
    std::map<std::string,Routine> routines;
    std::map<std::string,PropertyInfo> outputTypes;
    std::map<std::string,Location> inputs;
    std::map<std::string,Location> temporalInputs;
};
using ResolveProperty=std::function<bool(const std::string&,PropertyInfo&)>;
Program compile(const std::string& source,const ResolveProperty& resolver);
Program compile(const std::string& main,const std::string& routines,const ResolveProperty& resolver);
Program compile(const std::string& main,const std::string& routines,const std::string& initialization,const ResolveProperty& resolver);
struct CycleResult {Properties outputs;std::vector<std::string> logs;std::optional<int> fps;Properties virtualJoy;std::shared_ptr<const FfbOutputBatch> ffb;std::shared_ptr<const KeyboardBlockState> keyboardBlock;uint64_t spxFrame=0;};
class Runtime {
public:
    explicit Runtime(Program program);
    ~Runtime();
    void finishObjects();
    CycleResult cycle(const Properties& inputs,const std::atomic_bool* cancelled=nullptr);
    CycleResult cycleFrame(const InputFrame& frame,const std::atomic_bool* cancelled=nullptr);
    CycleResult initialize(const InputFrame& frame,const std::atomic_bool* cancelled=nullptr);
    bool needsInitialization()const{return !startupComplete_&&(program_.scoped||!program_.moduleDefaults.empty());}
    InputFrame captureCycleInput(const std::function<InputFrame()>& capture,const std::atomic_bool* cancelled,bool initialization=false);
    void publishCycle(const CycleResult& result,const std::function<void(const Properties&)>& publish,bool initialization=false);
    void setSpxPaused(bool paused);
    void publishVirtualJoy(const CycleResult& result);
    void publishFfb(const CycleResult& result);
    void publishKeyboardBlock(const CycleResult& result);
    const Properties& inputSnapshot()const;
    const std::map<std::string,ButtonObservation>& temporalSnapshot()const;
    const Properties& variables()const{return values_;}
    Properties inspectedVariables(bool locals=false,std::map<std::string,ButtonObservation>* buttons=nullptr)const;
    std::map<std::string,ArrayValue> arraySnapshots(bool locals=false)const;
    void setDebugHook(DebugHook hook){debugHook_=std::move(hook);}
    void closeSerialPorts() noexcept;
    void closeHidDevices() noexcept;
    void closeFfb() noexcept;
    void closeKeyboardBlock() noexcept;
    void closeBluetooth() noexcept;
    void closeAudio() noexcept;
    int configuredFps()const{return pending_.fps.value_or(fps_);}
    void withNativeBuffer(const std::string& name,const std::function<void(void*,size_t,size_t,const std::string&)>& operation);
private:
    struct Reference {
        Reference()=default;
        Reference(Value* source,std::string name):value(source),type(std::move(name)){}
        Value* value=nullptr;std::string type;ClassInstance owner;
        std::function<Value()> load;
        std::function<void(const Value&)> store;
        std::function<uint8_t*()> bytes;
        std::function<StringValue*()> text;
        StringValue* stringStorage()const;
        int64_t lower=0,upper=-1;
        bool proxy=false;
        bool exists()const{return value||bool(load);}
        Value get()const{return value?*value:load();}
        void set(Value value,Location at)const;
        uint8_t* data()const;
        bool writable()const{return value||bool(store);}
    };
    struct BoundReceiver {std::string name;Value value;};
    const BoundReceiver* boundReceiver_=nullptr;
    Reference classPropertyReference(const Routine*,const Routine*,ClassInstance,std::string,Location);
    Reference classPostfixReference(const Expression&);
    Reference guiControlPostfixReference(const Expression&);
    Reference compoundReference(const Expression&);
    void compoundAssign(const Statement&);
    struct Cell {
        std::string type;Value value=int64_t(0);Reference alias;
        bool initialized=false,initializing=false;
        Value get()const{return alias.exists()?alias.get():value;}
    };
    using Array=std::shared_ptr<ArrayBuffer>;
    struct ArraySlot {std::string type;bool dynamic=false;size_t locks=0;Array buffer;};
    using ArraySlotPtr=std::shared_ptr<ArraySlot>;
    struct ArrayLease {ArraySlotPtr slot;Array buffer;explicit ArrayLease(ArraySlotPtr value):slot(std::move(value)),buffer(slot->buffer){++slot->locks;}~ArrayLease(){--slot->locks;}};
    struct ObjectSlots {std::map<std::string,Value> entries;std::vector<std::string> order;};
    struct Frame {const Routine* routine=nullptr;ClassInstance self;ObjectSlots objects;std::map<std::string,Cell> cells;std::map<std::string,ArraySlotPtr> arrays;};
    ObjectSlots cycleObjects_,executionObjects_;
    std::map<std::string,ClassInstance> defaultObjects_;
    std::map<uint64_t,ClassInstance> liveObjects_;
    uint64_t objectSequence_=0;
    unsigned destroying_=0;
    bool finishingObjects_=false;
    size_t shutdownCreations_=0;
    Program program_;
    Properties values_;
    std::shared_ptr<size_t> arrayElements_=std::make_shared<size_t>(0);
    std::map<std::string,ArraySlotPtr> arrays_;
    std::map<std::string,std::map<std::string,ArraySlotPtr>> staticArrays_;
    std::vector<std::unique_ptr<Frame>> frames_;
    std::map<std::string,std::map<std::string,Cell>> statics_;
    const Properties* inputs_=nullptr;
    std::shared_ptr<TemporalState> temporal_;
    TimerInstance timer_;
    std::vector<std::weak_ptr<TimerState>> timers_;
    std::chrono::steady_clock::time_point timerClock_{};
    int64_t nextTimerId_=1;
    TimerInstance newTimer(Location,bool standard=false);
    TimerInstance timerState(const std::string&,Location);
    Value timerCall(const std::string&,const std::string&,Location);
    bool assignTimerCallback(const Statement&);
    void dispatchTimers();
    void stopTimers() noexcept;
    UdpInstance udp_;
    std::vector<std::weak_ptr<UdpObject>> udpObjects_;
    UdpInstance newUdp(Location);
    UdpInstance udpState(const std::string&,Location);
    Value udpCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    void closeUdp() noexcept;
    Value clipboardCall(const std::string&,const std::vector<Expression>&,Location);
    Value windowsCall(const std::string&,const std::vector<Expression>&,Location,ArraySlotPtr*);
    Value controlsCall(const std::string&,const std::vector<Expression>&,Location,ArraySlotPtr*);
    Value processesCall(const std::string&,const std::vector<Expression>&,Location,ArraySlotPtr*);
    Value processCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    Value processGet(const std::string&,const std::string&,Location);
    Value systemProcessGet(const std::string&,Location);
    void systemProcessSetAffinity(const Value&,Location);
    void processSet(const std::string&,const std::string&,const Value&,Location);
    ProcessInstance newProcess(Location);
    ProcessInstance processObject(const std::string&,Location);
    void closeProcesses()noexcept;
    ProcessInstance process_;
    std::vector<std::weak_ptr<ProcessObject>> processObjects_;
    GuiInstance gui_;
    std::vector<std::weak_ptr<GuiObject>> guiObjects_;
    GuiInstance newGui(Location);
    GuiInstance guiObject(const std::string&,Location);
    GuiControlInstance guiControlObject(const std::string&,Location);
    Value guiGet(const std::string&,const std::string&,Location);
    void guiSet(const std::string&,const std::string&,const Value&,Location);
    Value guiCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    Value guiControlGet(const GuiControlInstance&,const std::string&,Location);
    void guiControlSet(const GuiControlInstance&,const std::string&,const Value&,Location);
    Value guiControlCall(const GuiControlInstance&,const std::string&,const std::vector<Expression>&,Location);
    void snapshotGuis();
    void closeGuis()noexcept;
    std::unique_ptr<DialogState> dialog_;
    DialogState& dialogState();
    Value dialogGet(const std::string&,Location);
    void dialogSet(const std::string&,const Value&,Location);
    Value dialogCall(const std::string&,const std::vector<Expression>&,Location);
    void snapshotDialog();
    void closeDialog()noexcept;
    std::shared_ptr<VirtualJoyState> virtualJoy_;
    Value virtualJoyCall(const Routine&,const std::vector<Expression>&,Location,ArraySlotPtr*,const ClassInstance&);
    void snapshotVirtualJoy(std::chrono::steady_clock::time_point);
    void snapshotVirtualJoyWatch(Properties&,const std::string&,const ClassInstance&) const;
    void closeVirtualJoy(VirtualJoyBinding&) noexcept;
    void stageVirtualJoy(std::string,Value);
    void extractVirtualJoyOutputs();
    std::shared_ptr<FfbRuntimeState> ffb_;
    ClassInstance joystickFfbObject(const std::shared_ptr<JoystickBinding>&,Location at);
    Value ffbOutputCall(const Routine&,const std::vector<Expression>&,Location,const ClassInstance&);
    void noteJoystickFfbDetached(int instanceId,int prevSlot) noexcept;
    void snapshotFfb();
    void extractFfbOutputs();
    void snapshotFfbWatchFor(Properties&,const std::string&,const std::shared_ptr<JoystickBinding>&,const JoystickBinding*) const;
    std::shared_ptr<FfbOutputBatch> saveFfbWorking() const;
    void restoreFfbWorking(const std::shared_ptr<FfbOutputBatch>&);
    std::shared_ptr<JoystickRuntimeState> joystick_;
    std::shared_ptr<JoystickBinding> createJoystickBinding(bool isDefault);
    Value joystickCall(const Routine&,const std::vector<Expression>&,Location,const ClassInstance&);
    void snapshotJoystick();
    void populateJoystickTemporal(InputFrame&) const;
    Value joystickTemporalQuery(const ClassInstance&,int button1Based,const std::string& function,double duration,Location at) const;
    void snapshotJoystickWatch(Properties&,const std::string&,const ClassInstance&) const;
    std::shared_ptr<KeyboardBlockState> keyboardBlock_;
    bool keyboardBlockDirty_=false;
    Value keyboardBlockGet(const std::string&,Location) const;
    Value keyboardBlockCall(const std::string&,const std::vector<Expression>&,Location);
    std::shared_ptr<KeyboardBlockState> saveKeyboardBlock() const;
    void restoreKeyboardBlock(const std::shared_ptr<KeyboardBlockState>&,bool savedDirty);
    void extractKeyboardBlock();
    std::shared_ptr<BluetoothSnapshot> bluetooth_;
    void snapshotBluetooth();
    Value bluetoothGet(const std::string&,Location) const;
    Value bluetoothCall(const std::string&,const std::vector<Expression>&,Location);
    std::shared_ptr<AudioRuntimeState> audio_;
    std::shared_ptr<SoundBinding> createSoundBinding();
    void closeSoundBinding(SoundBinding&) noexcept;
    Value audioCall(const Routine&,const std::vector<Expression>&,Location,const ClassInstance&);
    void snapshotAudio();
    void snapshotAudioWatch(Properties&,const std::string&) const;
    void snapshotSoundWatch(Properties&,const std::string&,const ClassInstance&) const;
    SerialInstance serial_;
    std::vector<std::weak_ptr<SerialObject>> serials_;
    std::vector<SerialPortInfo> serialPorts_;
    bool serialPortsListed_=false;
    SerialInstance newSerial(Location);
    SerialInstance serialState(const std::string&,Location);
    Value serialGet(const std::string&,const std::string&,Location);
    void serialSet(const std::string&,const std::string&,const Value&,Location);
    Value serialCall(const std::string&,const std::string&,const std::vector<Expression>&,Location,ArraySlotPtr*);
    HidInstance hid_;
    std::vector<std::weak_ptr<HidObject>> hids_;
    std::vector<HidDeviceInfo> hidDevices_;
    bool hidListed_=false;
    HidInstance newHid(Location);
    HidInstance hidState(const std::string&,Location);
    Value hidGet(const std::string&,const std::string&,Location);
    void hidSet(const std::string&,const std::string&,const Value&,Location);
    Value hidCall(const std::string&,const std::string&,const std::vector<Expression>&,Location,ArraySlotPtr*);
    void bindWiimote(ClassObject& object,bool isDefault);
    Value wiimoteCall(const Routine&,const std::vector<Expression>&,Location,const ClassInstance&);
    Value wiimoteTransfer(int slot,const std::string& member,const std::vector<Expression>& arguments,Location at);
    Value readWiimote(int slot,const std::string& member,Location at)const;
    Value wiimoteTemporalQuery(const ClassInstance&,const std::string& member,const std::string& function,double duration,Location at)const;
    void snapshotWiimoteWatch(Properties&,const std::string&,int slot,std::string_view prefix,
                             std::map<std::string,ButtonObservation>* buttons)const;
    SplitInstance split_;
    StreamInstance stream_;
    JsonInstance json_;
    std::shared_ptr<WorkerState> worker_;
    std::shared_ptr<const Program> workerProgram_;
    void interruptWorkers()noexcept;
    void workerCheckpoint(Location,bool);
    Value workerCall(const std::string&,const std::vector<Expression>&,Location);
    bool workerCancelled(Location);
    std::shared_ptr<WorkerState> startWorker(const std::string&,int64_t,Location);
    Value receiveWorker(WorkerState&,const Expression&,int64_t,bool,Location);
    StringValue workerMessage(const Expression&,Location);
    std::vector<std::weak_ptr<ThreadObject>> threadObjects_;
    ThreadInstance thread_;
    ThreadInstance newThread(Location);
    ThreadInstance threadObject(const std::string&,Location);
    Value threadGet(const std::string&,const std::string&,Location);
    void threadSet(const std::string&,const std::string&,const Value&,Location);
    bool assignThreadCallback(const Statement&);
    Value threadCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    JsonInstance jsonState(const std::string&,Location);
    Value jsonCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    std::vector<std::weak_ptr<StreamState>> streams_;
    StreamInstance newStream(Location);
    StreamInstance streamState(const std::string&,Location);
    Value streamGet(const std::string&,const std::string&,Location);
    void streamSet(const std::string&,const std::string&,const Value&,Location);
    Value streamCall(const std::string&,const std::string&,const std::vector<Expression>&,Location);
    void closeStreams() noexcept;
    template<class Operation> auto streamIo(Operation&& operation,Location at){
        tick(at,true);
        const auto begin=std::chrono::steady_clock::now();
        struct Timer {
            std::chrono::steady_clock::time_point& deadline;
            std::chrono::steady_clock::time_point begin;
            ~Timer(){deadline+=std::chrono::steady_clock::now()-begin;}
        } timer{deadline_,begin};
        return operation();
    }
    SplitInstance splitState(const std::string& owner,Location at);
    Value splitCall(const std::string& owner,const std::string& member,const std::vector<Expression>& arguments,Location at);
    void assignStringIndex(const Expression& target,const Expression& source,Location at);
    int fps_=60;
    struct CycleBudget {
        static constexpr int DefaultInstructions=50000;
        int instructions=DefaultInstructions;
    } cycleBudget_, pendingBudget_;
    CycleResult pending_;
    ErrorState error_;
    int64_t lastDllError_=0;
    DebugHook debugHook_;
    uint64_t debugCycle_=0,debugSequence_=0;
    unsigned debugSuppress_=0;
    bool debugBoundary_=false;
    bool startupAttempted_=false,startupComplete_=false,initializing_=false;
    struct OutputUndo {std::string name;std::optional<Value> previous;};
    std::vector<OutputUndo> outputUndo_;
    size_t outputDepth_=0;
    struct OutputGuard {
        Runtime& runtime;size_t mark;std::optional<int> fps;bool committed=false;
        CycleBudget stagedBudget;
        std::shared_ptr<FfbOutputBatch> savedFfb;
        std::shared_ptr<KeyboardBlockState> savedKeyboardBlock;
        bool savedKeyboardBlockDirty=false;
        OutputGuard* parent=nullptr;
        uint64_t spxCheckpoint=0;
        std::vector<size_t> spxMarked;
        explicit OutputGuard(Runtime& owner);
        ~OutputGuard();
        void checkpointSpx(size_t provider);
    };
    OutputGuard* outputGuard_=nullptr;
    std::shared_ptr<SpxRuntimeData> spx_;
    struct SpxFrameGuard {
        Runtime& runtime;
        bool complete=false;
        ~SpxFrameGuard(){if(!complete)runtime.abortSpxFrame();}
    };
    void startSpxFrame(bool initialization,const std::atomic_bool* cancelled);
    void ensureSpxFrame(bool initialization,const std::atomic_bool* cancelled);
    void addSpxInputs(InputFrame& frame)const;
    void beginCycleTemporal(InputFrame& frame);
    void prepareSpxOutputs();
    void abortSpxFrame()noexcept;
    void stopSpx()noexcept;
    void spxEvent(size_t provider,uint32_t phase,uint64_t token=0);
    int64_t spxSession(size_t provider,Location at)const;
    Value spxTemporalQuery(const ClassInstance& object,const ClassProperty& property,
                          const std::string& function,double duration,Location at);
    const std::atomic_bool* cancelled_=nullptr;
    size_t budget_=0;
    std::chrono::steady_clock::time_point deadline_;
    void tick(Location at,bool forceTimeCheck=false);
    void debugVisit(Location at);
    Value evaluate(const Expression& expression);
    std::pair<Value,std::string> evaluateTyped(const Expression& expression);
    Value invoke(const std::string& name,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult=nullptr);
    Value invokeRoutine(const Routine& routine,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult,ClassInstance self);
    ClassInstance defaultObject(const std::string& name,Location at);
    ClassInstance findObject(const std::string& name,Location at);
    Reference objectSlot(const std::string& name, const std::string& type);
    ClassInstance createObject(const Expression& expression,bool isDefault=false);
    Reference objectField(const std::string& name,Location at);
    void declareObject(const Statement& statement);
    void snapshotSpxObject(Properties& target,const std::string& name,const ClassInstance& instance,
                           std::map<std::string,ButtonObservation>* buttons)const;
    void cycleSpxObjects();
    void releaseSlots(ObjectSlots& objects);
    void sweepObjects();
    void terminateObject(ClassObject& object, const ClassInstance& self);
    Value invokeNative(const Routine& routine,const std::vector<Expression>& arguments,Location at,std::optional<int64_t> receiver={},ArraySlotPtr* arrayResult=nullptr,bool defaultInstance=false);
    Value invokeFiles(const std::string& name,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult);
    Reference reference(const std::string& name,Location at);
    Reference reference(const Expression& target);
    Array array(const std::string& name,Location at);
    Array array(const Expression& expression,Location at);
    Reference fieldReference(Reference owner,const std::string& path,Location at);
    Value initialValue(const std::string& type,Location at={})const;
    Value binaryCall(const std::string& name,const std::vector<Expression>& arguments,Location at);
    Value sortCall(const std::string& name,const std::vector<Expression>& arguments,Location at);
    Array makeArray(const VariableInfo& definition,const ArrayBuffer* source=nullptr,size_t credit=0);
    ArraySlotPtr makeArraySlot(const VariableInfo& definition,const ArraySlotPtr& source={});
    ArraySlotPtr arraySlot(const std::string& name,Location at);
    ArraySlotPtr arraySlot(const Expression& expression,Location at);
    Array borrowArray(const ArraySlotPtr& slot,Location at);
    void resizeArray(const Statement& statement);
    void assignArray(const std::string& name,const Expression& source,Location at);
    void copyArray(const ArraySlotPtr& target,const ArraySlotPtr& input,Location at,bool movable);
    CollectionInstance collection(const std::string&,Location);
    Value newCollection(const Expression&);
    Value invokeCollection(const Expression&);
    Reference collectionReference(const Expression&);
    void assignCollection(const Expression&,const Expression&);
    ArrayValue collectionArrayInput(const Expression&);
    ArraySlotPtr collectionArraySlot(const ArrayValue&,Location);
    ArraySlotPtr collectionArray(const Expression&);
    Value read(const std::string& name,Location at);
    enum class Flow {Continue,Return,ExitDo,ExitFor};
    Flow execute(const Code& code);
    void rollbackOutputs(size_t mark);
    void captureError(const Error& error);
    Value readError(const std::string& name,Location at)const;
    void declare(const Statement& statement);
    void assign(const std::string& name,Value value,Location at,bool objectAssignment=false);
    void stageOutput(const std::string& name,Value value);
};
}
