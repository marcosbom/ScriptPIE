#include "Script.h"
#include "Collections.h"
#include "Debug.h"
#include "BinaryStorage.h"
#include "Sorting.h"
#include "Serial.h"
#include "Hid.h"
#include "Wiimote.h"
#include "Split.h"
#include "Stream.h"
#include "Json.h"
#include "Workers.h"
#include "ValueOps.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ControlFlow.h"
#include "BasicStrings.h"
#include "Date.h"
#include "TypeInfo.h"
#include "Format.h"
#include "Math.h"
#include "Temporal.h"
#include "Timer.h"
#include "Udp.h"
#include "Clipboard.h"
#include "WindowsService.h"
#include "Controls.h"
#include "ProcessService.h"
#include "GuiService.h"
#include "DialogService.h"
#include "VirtualJoy.h"
#include "Ffb.h"
#include "Joystick.h"
#include "KeyboardBlock.h"
#include "Bluetooth.h"
#include "Audio.h"
#include "Version.h"
#include "Files.h"
#include <cmath>
#include <algorithm>

namespace pie {
Runtime::Runtime(Program program):program_(std::move(program)),temporal_(std::make_shared<TemporalState>()){
    if(program_.code.instructions.empty()&&!program_.statements.empty())detail::lowerProgram(program_);
    for(const auto& [name,constant]:program_.constants)values_[name]=constant.value;
    debugBoundary_=std::none_of(program_.code.instructions.begin(),program_.code.instructions.end(),[](const auto& instruction){return bool(debugLocation(instruction));});
}
namespace {
template<class T> void nameModuleSnapshots(std::map<std::string,T>& result,const Program& p,const Routine* scope){
    for(auto it=result.begin();it!=result.end();){
        const auto dot=it->first.find('.');const auto root=it->first.substr(0,dot);
        auto found=p.moduleVariables.find(root);if(found==p.moduleVariables.end()){++it;continue;}
        const auto& v=found->second;
        const bool inside=scope&&(v.owner.empty()?scope->at.document==v.at.document:scope->owner==v.owner);
        if(!v.exported&&!inside){it=result.erase(it);continue;}
        const auto suffix=dot==std::string::npos?std::string():it->first.substr(dot);
        auto node=result.extract(it++);
        if(v.exported&&!v.owner.empty())result.try_emplace(v.owner+"."+v.name+suffix,node.mapped());
        if(inside||(v.exported&&p.exportedVariables.at(v.name).size()==1)){
            node.key()=v.name+suffix;result.insert(std::move(node));
        }
    }
}
}
Properties Runtime::inspectedVariables(bool locals,std::map<std::string,ButtonObservation>* buttons)const{
    auto result=values_;
    result["system.cycleinstructionlimit"]=int64_t(pendingBudget_.instructions);
    result["system.version"]=encodeString(appVersion(),program_.stringCode);
    for(auto it=result.begin();it!=result.end();)if(it->first.rfind("@with$",0)==0)it=result.erase(it);else ++it;
    auto visibleArrays=arrays_;
    if(program_.scoped&&(!locals||frames_.empty()))for(const auto& name:program_.routineConstants)result.erase(name);
    if(locals&&!frames_.empty()){
        const auto& frame=*frames_.back();
        if(program_.scoped){
            for(auto it=result.begin();it!=result.end();)if(!detail::visibleGlobal(program_,frame.routine,it->first))it=result.erase(it);else ++it;
            for(auto it=visibleArrays.begin();it!=visibleArrays.end();)if(!detail::visibleGlobal(program_,frame.routine,it->first))it=visibleArrays.erase(it);else ++it;
        }
        for(auto it=visibleArrays.begin();it!=visibleArrays.end();)if(detail::localName(frame.routine,it->first)&&!frame.arrays.count(it->first))it=visibleArrays.erase(it);else ++it;
        for(const auto& [name,cell]:frame.cells)if(name.rfind("@with$",0)!=0)result[name]=cell.get();
        for(const auto& [name,constant]:frame.routine->constants)result[name]=constant.value;
        for(const auto& [name,array]:frame.arrays)visibleArrays[name]=array;
    }
    if(split_)for(auto& entry:split_->snapshot("split"))result[entry.first]=std::move(entry.second);
    auto snapshotStream=[&](std::string name,const StreamInstance& stream){
        if(!stream)return;
        for(const auto* part:{"file","mode","encoding","newline","isopen","position"})result[name+"."+part]=stream->get(part,{});
    };
    snapshotStream("stream",stream_);
    auto snapshotTimer=[&](const std::string& name,const TimerState& state){
        for(const auto* member:{"interval","count","elapsed","running","id","lastreturn"})result[name+"."+member]=state.get(member,timerClock_,{});
    };
    if(timer_)snapshotTimer("timer",*timer_);else snapshotTimer("timer",TimerState(0));
    for(auto& [name,value]:result)if(auto state=std::get_if<TimerInstance>(&value)){
        if(*state)snapshotTimer(name,**state);
        value=encodeString(display(value),program_.stringCode);
    }
    auto snapshotSerial=[&](const std::string& name,const SerialInstance& state){
        if(state)for(const auto* member:{"port","baud","databits","parity","stopbits","flowcontrol","dtr","rts","isopen","connected","error","available","pending"})
            result[name+"."+member]=state->snapshotProperty(member);
    };
    snapshotSerial("serial",serial_);
    auto snapshotHid=[&](const std::string& name,const HidInstance& state){
        if(state)for(const auto* member:{"path","access","queuereports","isopen","connected","error","available","pending","inputreportlength","outputreportlength","featurereportlength"})
            result[name+"."+member]=state->snapshotProperty(member);
    };
    snapshotHid("hid",hid_);
    auto snapshotUdp=[&](const std::string& name,const UdpObject& state){
        for(const auto* member:{"localaddress","localport","boundport","targetaddress","targetport","broadcast","listener","encoding","lastsenderaddress","lastsenderport","lastsize","dropped"})
            result[name+"."+member]=state.get(member,{});
    };
    if(udp_)snapshotUdp("udp",*udp_);
    for(auto& [name,value]:result)if(auto state=std::get_if<UdpInstance>(&value)){
        if(*state)snapshotUdp(name,**state);
        value=encodeString(display(value),program_.stringCode);
    }
    const auto snapshotProcess=[&](const std::string& name,const ProcessInstance& state){
        if(!state)return;
        result[name+".executable"]=state->executable;
        result[name+".directory"]=state->directory;
        result[name+".pid"]=int64_t(state->handle?state->handle->id():0);
        try{
            const auto status=state->handle?state->handle->exitCode({}):std::optional<uint32_t>{};
            result[name+".running"]=bool(state->handle)&&!status;
            if(status)result[name+".exitcode"]=int64_t(*status);
        }catch(const Error&){} // Watch does not change the script's error state.
    };
    snapshotProcess("process",process_);
    for(auto& [name,value]:result)if(auto state=std::get_if<ProcessInstance>(&value)){
        snapshotProcess(name,*state);value=encodeString(display(value),program_.stringCode);
    }
    for(auto& [name,value]:result){
        if(std::holds_alternative<GuiInstance>(value)||std::holds_alternative<GuiControlInstance>(value)){
            value=encodeString(display(value),program_.stringCode);
        }
    }
    const auto snapshotThread=[&](const std::string& name,const ThreadInstance& state){
        if(state)for(const auto* member:{"value","status","lastreturn","error"})
            result[name+"."+member]=state->get(member,program_.stringCode,{});
    };
    snapshotThread("thread",thread_);
    for(auto& [name,value]:result)if(auto state=std::get_if<ThreadInstance>(&value)){
        snapshotThread(name,*state);
        value=encodeString(display(value),program_.stringCode);
    }
    for(auto& [name,value]:result)if(auto state=std::get_if<SerialInstance>(&value)){
        snapshotSerial(name,*state);value=encodeString(display(value),program_.stringCode);
    }
    for(auto& [name,value]:result)if(auto state=std::get_if<HidInstance>(&value)){
        snapshotHid(name,*state);value=encodeString(display(value),program_.stringCode);
    }
    for(auto& [name,value]:result)if(auto stream=std::get_if<StreamInstance>(&value)){
        snapshotStream(name,*stream);
        value=encodeString(display(value),program_.stringCode);
    }
    std::vector<std::pair<std::string,SplitInstance>> objects;for(const auto& entry:result)if(auto object=std::get_if<SplitInstance>(&entry.second);object&&*object)objects.emplace_back(entry.first,*object);
    for(const auto& object:objects)for(auto& entry:object.second->snapshot(object.first))result[entry.first]=std::move(entry.second);
    for(const auto& [name,instance]:defaultObjects_)snapshotSpxObject(result,name,instance,buttons);
    if(!defaultObjects_.count("virtualjoy"))snapshotVirtualJoyWatch(result,"virtualjoy",{});
    if(!defaultObjects_.count("joystick"))snapshotJoystickWatch(result,"joystick",{});
    if(!defaultObjects_.count("wiimote"))snapshotWiimoteWatch(result,"wiimote",1,{},buttons);
    if(!defaultObjects_.count("audio"))snapshotAudioWatch(result,"audio");
    if(program_.usesKeyboardBlock||keyboardBlock_)
        result["keyboard.blockedkeys"]=encodeString(keyboardBlock_?keyboardBlock_->blockedKeysString():std::string{},program_.stringCode);
    if(program_.usesBluetooth||bluetooth_){
        const auto s=bluetooth_?*bluetooth_:BluetoothSnapshot{};
        result["bluetooth.available"]=s.available;
        result["bluetooth.radioname"]=encodeString(s.radioName,program_.stringCode);
        result["bluetooth.radioaddress"]=encodeString(s.radioAddress,program_.stringCode);
        result["bluetooth.busy"]=s.busy;
        result["bluetooth.status"]=encodeString(s.status,program_.stringCode);
        result["bluetooth.lastmessage"]=encodeString(s.lastMessage,program_.stringCode);
        result["bluetooth.lasterror"]=encodeString(s.lastError,program_.stringCode);
        result["bluetooth.count"]=int64_t(s.devices.size());
    }
    std::vector<std::pair<std::string,ClassInstance>> spxObjects;
    auto collectSpx=[&](const std::string& name,const Value& value){
        const auto* object=std::get_if<ClassInstance>(&value);
        if(!object||!*object||name.rfind("@with$",0)==0)return;
        if(auto cls=program_.classes.find((*object)->type);cls!=program_.classes.end()&&(!cls->second.spxFactory.empty()||cls->second.virtualJoyDefault||cls->second.joystickDefault||(*object)->wiimote||cls->second.soundClass)){
            spxObjects.emplace_back(name,*object);
            result[name]=encodeString(cls->second.name,program_.stringCode);
        }
    };
    const Routine* activeScope=locals&&!frames_.empty()?frames_.back()->routine:nullptr;
    for(const auto& [name,object]:executionObjects_.entries){
        if(name.find('/')!=std::string::npos)continue;
        if(activeScope&&program_.scoped&&!detail::visibleGlobal(program_,activeScope,name))continue;
        collectSpx(name,object);
    }
    if(!activeScope)for(const auto& [name,object]:cycleObjects_.entries)collectSpx(name,object);
    else for(const auto& [name,object]:frames_.back()->objects.entries)collectSpx(name,object);
    for(const auto& [name,value]:result)collectSpx(name,value);
    for(const auto& [name,object]:spxObjects)snapshotSpxObject(result,name,object,buttons);
    std::vector<std::pair<std::string,const RecordValue*>> roots;
    for(auto& [name,value]:result)if(auto record=std::get_if<RecordValue>(&value)){
        if(fixedStringUnits(record->type))value=readBinary(record->bytes.data(),record->type,program_);
        else roots.emplace_back(name,record);
    }
    std::function<void(const std::string&,const uint8_t*,const std::string&)> fields;
    fields=[&](const std::string& prefix,const uint8_t* data,const std::string& type){
        for(const auto& field:program_.types.at(type).fields){auto name=prefix+"."+field.name;auto at=data+field.offset;
            if(field.definition.array){result[name]="Array "+field.definition.type;result[name+".length"]=int64_t(field.size/binarySize(field.definition.type,program_));result[name+".bytelength"]=int64_t(field.size);}
            else{result[name]=readBinary(at,field.definition.type,program_);if(program_.types.count(field.definition.type))fields(name,at,field.definition.type);}
        }
    };
    for(const auto& [name,record]:roots)fields(name,record->bytes.data(),record->type);
    for(const auto& name:{"err.number","err.description","err.line","err.column","err.document","err.source","err.lastdllerror"})result[name]=readError(name,{});
    for(const auto& [name,slot]:visibleArrays){auto value=slot->buffer;
        result[name]=value?"Array "+slot->type+"("+std::to_string(value->lower)+" To "+std::to_string(value->upper)+")":"Array "+slot->type+" (sem dimensoes)";
        if(slot->type!="string")result[name+".bytelength"]=int64_t(value?value->byteSize():0);
        result[name+".length"]=int64_t(value?value->size():0);if(value){result[name+".lowerbound"]=value->lower;result[name+".upperbound"]=value->upper;}
    }
    nameModuleSnapshots(result,program_,locals&&!frames_.empty()?frames_.back()->routine:nullptr);
    return result;
}
std::map<std::string,ArrayValue> Runtime::arraySnapshots(bool locals)const{
    std::map<std::string,ArrayValue> result;auto visibleArrays=arrays_;Properties localValues;const Properties* visibleValues=&values_;
    if(locals&&!frames_.empty()){
        const auto& frame=*frames_.back();localValues=values_;visibleValues=&localValues;
        if(program_.scoped){
            for(auto it=localValues.begin();it!=localValues.end();)if(!detail::visibleGlobal(program_,frame.routine,it->first))it=localValues.erase(it);else ++it;
            for(auto it=visibleArrays.begin();it!=visibleArrays.end();)if(!detail::visibleGlobal(program_,frame.routine,it->first))it=visibleArrays.erase(it);else ++it;
        }
        for(auto it=visibleArrays.begin();it!=visibleArrays.end();)if(detail::localName(frame.routine,it->first)&&!frame.arrays.count(it->first))it=visibleArrays.erase(it);else ++it;
        for(const auto& [name,array]:frame.arrays)visibleArrays[name]=array;
        for(const auto& [name,cell]:frame.cells)if(name.rfind("@with$",0)!=0)localValues[name]=cell.get();
    }
    for(const auto& [name,slot]:visibleArrays){auto value=slot->buffer;ArrayValue snapshot;snapshot.type=slot->type;if(value){snapshot.lower=value->lower;snapshot.upper=value->upper;snapshot.elements.reserve(value->size());for(size_t i=0;i<value->size();++i)snapshot.elements.push_back(value->get(i));}result.emplace(name,std::move(snapshot));}
    std::function<void(const std::string&,const uint8_t*,const std::string&)> fields;
    fields=[&](const std::string& prefix,const uint8_t* data,const std::string& type){
        for(const auto& field:program_.types.at(type).fields){auto name=prefix+"."+field.name;auto address=data+field.offset;
            if(field.definition.array){ArrayValue snapshot;snapshot.type=field.definition.type;snapshot.lower=field.definition.lower;snapshot.upper=field.definition.upper;size_t stride=binarySize(snapshot.type,program_);for(size_t offset=0;offset<field.size;offset+=stride)snapshot.elements.push_back(readBinary(address+offset,snapshot.type,program_));result.emplace(name,std::move(snapshot));}
            else if(program_.types.count(field.definition.type))fields(name,address,field.definition.type);
        }
    };
    for(const auto& [name,value]:*visibleValues)if(name.rfind("@with$",0)!=0)if(auto record=std::get_if<RecordValue>(&value))if(program_.types.count(record->type))fields(name,record->bytes.data(),record->type);
    nameModuleSnapshots(result,program_,locals&&!frames_.empty()?frames_.back()->routine:nullptr);
    return result;
}
void Runtime::tick(Location at,bool forceTimeCheck){
    if(worker_&&!destroying_){workerCheckpoint(at,forceTimeCheck);return;}
    if(cancelled_&&cancelled_->load())throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);
    const bool fixedBudget=initializing_||destroying_;
    const int instructions=fixedBudget?CycleBudget::DefaultInstructions:cycleBudget_.instructions;
    ++budget_;
    if(instructions>0&&budget_>size_t(instructions))throw Error(at,"Limite de instrucoes excedido ("+std::to_string(instructions)+").",ErrorCode::Budget);
    if(fixedBudget&&(forceTimeCheck||(budget_&127)==0)&&std::chrono::steady_clock::now()>deadline_)
        throw Error(at,"Limite de tempo da inicializacao ou finalizacao excedido.",ErrorCode::Budget);
}
Value Runtime::read(const std::string& name,Location at){
    if(boundReceiver_&&name==boundReceiver_->name)return boundReceiver_->value;
    if(detail::filesProperty(name))return encodeString(name=="files.apppath"?program_.filesAppPath:program_.filesLocalPath,program_.stringCode,at);
    if(name=="system.fps")return int64_t(pending_.fps.value_or(fps_));
    if(name=="system.version")return encodeString(appVersion(),program_.stringCode,at);
    if(auto property=detail::cycleBudgetProperty(name);property!=detail::CycleBudgetProperty::None){
        if(worker_)throw Error(at,"Limites do Loop nao estao disponiveis em Worker.");
        return int64_t(pendingBudget_.instructions);
    }
    if(systemProcessProperty(name))return systemProcessGet(name,at);
    if(errorProperty(name))return readError(name,at);
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(name=="this"&&!frames_.empty()&&frames_.back()->self)return frames_.back()->self;
    if(auto cls=program_.classes.find(name);cls!=program_.classes.end()&&cls->second.hasDefaultInstance()&&!(scope&&detail::localName(scope,name)))return defaultObject(name,at);
    if(name=="stream")return streamState("stream",at);
    if(name=="json")return jsonState("json",at);
    if(name=="timer")return timerState("timer",at);
    if(name=="udp")return udpState("udp",at);
    if(name=="thread")return threadObject("thread",at);
    if(name=="process")return processObject("process",at);
    if(name=="gui")return guiObject("gui",at);
    if(name=="worker.cancelled")return workerCancelled(at);
    std::string udpOwner,udpPart;
    if(udpMember(name,program_,scope,udpOwner,udpPart))return udpState(udpOwner,at)->get(udpPart,at);
    std::string processOwner,processPart;if(processMember(name,program_,scope,processOwner,processPart))return processGet(processOwner,processPart,at);
    std::string guiOwner,guiPart;if(guiMember(name,program_,scope,guiOwner,guiPart))return guiGet(guiOwner,guiPart,at);
    GuiControlKind guiCtrlKind=GuiControlKind::Label;
    if(guiControlMember(name,program_,scope,guiOwner,guiCtrlKind,guiPart))return guiControlGet(guiControlObject(guiOwner,at),guiPart,at);
    if(dialogProperty(name))return dialogGet(name,at);
    if(keyboardBlockProperty(name))return keyboardBlockGet(name,at);
    if(bluetoothProperty(name))return bluetoothGet(name,at);
    std::string timerOwner,timerPart;
    if(timerMember(name,program_,scope,timerOwner,timerPart))return timerState(timerOwner,at)->get(timerPart,timerClock_,at);
    std::string threadOwner,threadPart;
    if(threadMember(name,program_,scope,threadOwner,threadPart))return threadGet(threadOwner,threadPart,at);
    if(name=="serial")return serialState("serial",at);
    if(name=="hid")return hidState("hid",at);
    std::string serialOwner,serialPart;
    if(serialMember(name,program_,scope,serialOwner,serialPart))return serialGet(serialOwner,serialPart,at);
    std::string hidOwner,hidPart;
    if(hidMember(name,program_,scope,hidOwner,hidPart))return hidGet(hidOwner,hidPart,at);
    std::string streamOwner,streamPart;if(streamMember(name,program_,scope,streamOwner,streamPart))return streamGet(streamOwner,streamPart,at);
    if(name=="split"){if(!split_)split_=std::make_shared<SplitState>(program_.stringCode);return split_;}
    std::string splitOwner,splitPart;if(splitMember(name,program_,scope,splitOwner,splitPart))return splitState(splitOwner,at)->get(splitPart,at);
    if(auto property=detail::objectProperty(program_,scope,name);property.property){
        if(!property.getter)throw Error(at,"Property Get nao disponivel: "+name);
        return invokeRoutine(*property.getter,{},at,nullptr,findObject(property.object,at));
    }
    if(auto constant=detail::constantInfo(program_,scope,name))return constant->value;
    auto variable=reference(name,at);if(variable.exists())return variable.get();
    std::string object,member;
    if(detail::arrayProperty(name,object,member)&&!detail::arrayType(program_,scope,object).empty()){
        auto slot=arraySlot(object,at);if(member=="length")return int64_t(slot->buffer?slot->buffer->size():0);if(member=="bytelength")return int64_t(slot->buffer?slot->buffer->byteSize():0);auto storage=borrowArray(slot,at);return member=="lowerbound"?storage->lower:storage->upper;
    }
    auto input=inputs_->find(name);if(input!=inputs_->end()){
        if(auto text=std::get_if<pie::StringValue>(&input->second))return encodeString(*text,program_.stringCode,at);
        return input->second;
    }
    auto routine=detail::bindRoutine(program_,scope,name);if(routine.routine){
        if(!routine.routine->function)throw Error(at,"Sub nao produz valor: "+name);
        return invoke(name,{},at);
    }
    throw Error(at,"Nome nao inicializado ou indisponivel: "+name,ErrorCode::Uninitialized);
}
Value Runtime::evaluate(const Expression& e){
    tick(e->at);
    switch(e->kind){
    case Expr::CollectionItem:{
        auto item=collectionReference(e);
        if(!item.exists())throw Error(e->at,"Use o indice ou um destino array inteiro para este item.",ErrorCode::TypeMismatch);
        return item.get();
    }
    case Expr::CollectionMember:return invokeCollection(e);
    case Expr::NewObject:
        if(e->text=="stream")return newStream(e->at);
        if(e->text=="json")return std::make_shared<JsonState>();
        if(e->text=="timer")return newTimer(e->at);
        if(e->text=="udp")return newUdp(e->at);
        if(e->text=="process")return newProcess(e->at);
        if(e->text=="gui")return newGui(e->at);
        if(e->text=="thread")return newThread(e->at);
        if(e->text=="serial")return newSerial(e->at);
        if(e->text=="hid")return newHid(e->at);
        if(detail::collectionType(e->text))return newCollection(e);
        if(e->text=="split")return std::make_shared<SplitState>(program_.stringCode);
        return createObject(e);
    case Expr::Literal:return e->value;
    case Expr::AddressOf:throw Error(e->at,"AddressOf requer uma operacao que aceite rotinas.",ErrorCode::Internal);
    case Expr::Name:return read(e->text,e->at);
    case Expr::StringIndex:{
        auto source=e->args.size()==2?evaluate(e->args[1]):read(e->text,e->at);auto text=std::get_if<StringValue>(&source);if(!text)throw Error(e->at,"Indexacao requer String.",ErrorCode::TypeMismatch);
        auto value=evaluate(e->args[0]);auto index=std::get_if<int64_t>(&value);if(!index)throw Error(e->args[0]->at,"Indice de String requer inteiro.",ErrorCode::TypeMismatch);
        if(*index<1||uint64_t(*index)>text->length())throw Error(e->args[0]->at,"Indice de String fora de 1 a Len(String).",ErrorCode::Subscript);
        return text->substr(size_t(*index-1)*text->unitWidth(),text->unitWidth());
    }
    case Expr::Index:return reference(e).get();
    case Expr::Element:{
        if(e->args[0]->kind==Expr::ArrayCall){
            auto buffer=borrowArray(arraySlot(e->args[0],e->at),e->at);
            auto value=evaluate(e->args[1]);const auto index=std::get_if<int64_t>(&value);
            if(!index)throw Error(e->args[1]->at,"Indice de array deve ser inteiro.",ErrorCode::TypeMismatch);
            if(*index<buffer->lower||*index>buffer->upper)throw Error(e->args[1]->at,"Indice fora dos limites.",ErrorCode::Subscript);
            return buffer->get(size_t(uint64_t(*index)-uint64_t(buffer->lower)),e->at);
        }
        return reference(e).get();
    }
    case Expr::ArrayCall:throw Error(e->at,"Array inteiro nao e um valor escalar.",ErrorCode::TypeMismatch);
    case Expr::Member:{
        if(program_.classes.count(e->args[0]->valueType))return classPostfixReference(e).get();
        if(guiControlType(e->args[0]->valueType))return guiControlPostfixReference(e).get();
        if(e->args[0]->kind==Expr::ArrayCall||((e->args[0]->kind==Expr::CollectionItem||e->args[0]->kind==Expr::CollectionMember)&&e->args[0]->valueType.size()>2&&e->args[0]->valueType.substr(e->args[0]->valueType.size()-2)=="()")){
            auto slot=arraySlot(e->args[0],e->at);
            if(e->text=="length")return int64_t(slot->buffer?slot->buffer->size():0);
            if(e->text=="bytelength")return int64_t(slot->buffer?slot->buffer->byteSize():0);
            auto storage=borrowArray(slot,e->at);
            return e->text=="lowerbound"?storage->lower:storage->upper;
        }
        auto owner=reference(e->args[0]);
        if(owner.exists()&&owner.type.size()>2&&owner.type.substr(owner.type.size()-2)=="()"){
            if(e->text=="length")return int64_t(uint64_t(owner.upper)-uint64_t(owner.lower)+1);
            if(e->text=="lowerbound")return owner.lower;
            if(e->text=="upperbound")return owner.upper;
            if(e->text=="bytelength")return int64_t((uint64_t(owner.upper)-uint64_t(owner.lower)+1)*binarySize(owner.type.substr(0,owner.type.size()-2),program_,e->at));
        }
        auto field=owner.exists()?fieldReference(owner,e->text,e->at):Reference{};if(field.exists())return field.get();
        auto value=evaluate(e->args[0]);
        if(auto record=std::get_if<RecordValue>(&value)){FieldPath member;if(!binaryField(program_,record->type,e->text,member)||member.array)throw Error(e->at,"Campo de Type invalido.");return readBinary(record->bytes.data()+member.offset,member.type,program_,e->at);}
        throw Error(e->at,"Valor nao possui esta propriedade.");
    }
    case Expr::MethodCall:{
        auto receiver=evaluate(e->args[0]);
        std::vector<Expression> callArgs(e->args.begin()+1,e->args.end());
        if(auto ctrl=std::get_if<GuiControlInstance>(&receiver);ctrl&&*ctrl)return guiControlCall(*ctrl,e->text,callArgs,e->at);
        if(auto object=std::get_if<ClassInstance>(&receiver);object&&*object){
            auto method=program_.routines.find((*object)->type+"."+e->text);
            if(method!=program_.routines.end()&&(method->second.virtualJoy||method->second.ffbOutput||method->second.joystick)&&method->second.memberPublic)
                return invokeRoutine(method->second,callArgs,e->at,nullptr,*object);
        }
        throw Error(e->at,"Valor nao possui este metodo: "+e->text);
    }
    case Expr::Group:return evaluate(e->args[0]);
    case Expr::Cast:return detail::explicitCast(evaluate(e->args[0]),e->text,e->at,program_.stringCode,[&]{tick(e->at,true);});
    case Expr::Unary:return detail::unary(e->text,evaluate(e->args[0]),e->at,e->integerWidth,e->unsignedShift,e->wrapType);
    case Expr::Binary:{
        auto a=evaluate(e->args[0]);
        if(e->text=="is"||e->text=="is not"){
            auto b=evaluate(e->args[1]);auto x=detail::referenceIdentity(a),y=detail::referenceIdentity(b);
            if(!x||!y)throw Error(e->at,"Is requer referencias de objeto.",ErrorCode::TypeMismatch);
            return (*x==*y)==(e->text=="is");
        }
        if(e->text=="and"&&std::holds_alternative<bool>(a)&&!std::get<bool>(a))return false;
        if(e->text=="or"&&std::holds_alternative<bool>(a)&&std::get<bool>(a))return true;
        return detail::binary(e->text,a,evaluate(e->args[1]),e->at,e->integerWidth,e->unsignedShift,e->wrapType);
    }
    case Expr::Call:
        if(detail::workerMethod(e->text))return workerCall(e->text,e->args,e->at);
        if(e->expansion)return invokeRoutine(*e->expansion,e->args,e->at,nullptr,frames_.empty()?ClassInstance{}:frames_.back()->self);
        if(!program_.routines.count(e->text)&&detail::temporalFunction(e->text)){
            tick(e->at);
            if(e->text=="every")return temporal_->every(e.get(),number(evaluate(e->args[0]),e->args[0]->at),e->at);
            double duration=e->text=="helddown"?number(evaluate(e->args[1]),e->args[1]->at):0;
            const auto& source=e->args[0];
            auto scope=frames_.empty()?nullptr:frames_.back()->routine;
            if(source->kind==Expr::Name){
                if(auto prop=detail::objectProperty(program_,scope,source->text);
                   prop.property&&prop.getter&&!prop.property->spxButton.empty())
                    return spxTemporalQuery(findObject(prop.object,source->at),*prop.property,e->text,duration,e->at);
                if(auto prop=detail::objectProperty(program_,scope,source->text);prop.getter&&prop.getter->wiimote)
                    return wiimoteTemporalQuery(findObject(prop.object,source->at),prop.getter->shortName.substr(5),e->text,duration,e->at);
                if(auto prop=detail::objectProperty(program_,scope,source->text);
                   prop.property&&prop.getter&&prop.getter->owner=="joystick"){
                    int btn=0;
                    if(isJoystickButtonMember(prop.getter->shortName.substr(5),btn))
                        return joystickTemporalQuery(findObject(prop.object,source->at),btn,e->text,duration,e->at);
                }
            }else if(source->kind==Expr::Member&&!source->args.empty()){
                auto receiver=evaluate(source->args[0]);
                auto object=std::get_if<ClassInstance>(&receiver);
                int btn=0;
                if(object&&*object){
                    const auto access=detail::classAccess(program_,scope,source->text,(*object)->type);
                    if(access.property.getter&&!access.property.property->spxButton.empty())
                        return spxTemporalQuery(*object,*access.property.property,e->text,duration,e->at);
                    if(access.property.getter&&access.property.getter->wiimote)
                        return wiimoteTemporalQuery(*object,access.property.getter->shortName.substr(5),e->text,duration,e->at);
                    if((*object)->joystick&&isJoystickButtonMember(source->text,btn))
                        return joystickTemporalQuery(*object,btn,e->text,duration,e->at);
                }
                throw Error(source->at,"Referencia de controle nao inicializada.",ErrorCode::Uninitialized);
            }
            return temporal_->query(e->text,source->text,duration,e->at);
        }
        return invoke(e->text,e->args,e->at);
    }
    throw Error(e->at,"Expressao invalida.",ErrorCode::Internal);
}
std::pair<Value,std::string> Runtime::evaluateTyped(const Expression& e){
    if(e->kind==Expr::Group)return evaluateTyped(e->args[0]);
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if((e->kind==Expr::Name||e->kind==Expr::Index||e->kind==Expr::Member||e->kind==Expr::Element)&&!detail::constantInfo(program_,scope,e->text)){
        tick(e->at);auto storage=reference(e);if(storage.exists())return {storage.get(),fixedStringUnits(storage.type)?"string":storage.type};
    }
    auto value=evaluate(e);auto type=e->valueType;if(type.empty()||type=="any"||type=="number")type=detail::valueType(value);return {std::move(value),type};
}
Value Runtime::invoke(const std::string& name,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult){
    tick(at);std::string splitOwner,splitPart;auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(detail::filesSignature(name)&&!program_.routines.count(name))return invokeFiles(name,arguments,at,arrayResult);
    if(clipboardSignature(name))return clipboardCall(name,arguments,at);
    if(windowsSignature(name))return windowsCall(name,arguments,at,arrayResult);
    if(controlsSignature(name))return controlsCall(name,arguments,at,arrayResult);
    if(processesSignature(name))return processesCall(name,arguments,at,arrayResult);
    std::string processOwner,processPart;if(processMember(name,program_,scope,processOwner,processPart))return processCall(processOwner,processPart,arguments,at);
    std::string guiOwner,guiPart;if(guiMember(name,program_,scope,guiOwner,guiPart))return guiCall(guiOwner,guiPart,arguments,at);
    GuiControlKind guiCtrlKind=GuiControlKind::Label;
    if(guiControlMember(name,program_,scope,guiOwner,guiCtrlKind,guiPart))return guiControlCall(guiControlObject(guiOwner,at),guiPart,arguments,at);
    if(dialogSignature(name))return dialogCall(name,arguments,at);
    if(keyboardBlockSignature(name))return keyboardBlockCall(name,arguments,at);
    if(bluetoothSignature(name))return bluetoothCall(name,arguments,at);
    if(splitMember(name,program_,scope,splitOwner,splitPart))return splitCall(splitOwner,splitPart,arguments,at);
    std::string streamOwner,streamPart;if(streamMember(name,program_,scope,streamOwner,streamPart))return streamCall(streamOwner,streamPart,arguments,at);
    std::string jsonOwner,jsonPart;if(jsonMember(name,program_,scope,jsonOwner,jsonPart))return jsonCall(jsonOwner,jsonPart,arguments,at);
    std::string timerOwner,timerPart;if(timerMember(name,program_,scope,timerOwner,timerPart))return timerCall(timerOwner,timerPart,at);
    std::string udpOwner,udpPart;if(udpMember(name,program_,scope,udpOwner,udpPart))return udpCall(udpOwner,udpPart,arguments,at);
    std::string threadOwner,threadPart;if(threadMember(name,program_,scope,threadOwner,threadPart))return threadCall(threadOwner,threadPart,arguments,at);
    std::string serialOwner,serialPart;if(serialMember(name,program_,scope,serialOwner,serialPart))return serialCall(serialOwner,serialPart,arguments,at,arrayResult);
    std::string hidOwner,hidPart;if(hidMember(name,program_,scope,hidOwner,hidPart))return hidCall(hidOwner,hidPart,arguments,at,arrayResult);
    auto found=detail::bindRoutine(program_,scope,name);
    if(!found.routine){
        if(detail::rotationFunction(name)){
            auto value=evaluateTyped(arguments.at(0));
            auto count=evaluate(arguments.at(1));
            const auto width=detail::integerWidth(value.second);
            return detail::rotateBits(name=="rotl",value.first,count,width?width:64,detail::unsignedInteger(value.second),at);
        }
        if(detail::colorFunction(name)){
            auto r=evaluate(arguments.at(0)),g=evaluate(arguments.at(1)),b=evaluate(arguments.at(2));
            std::optional<Value> a;if(arguments.size()==4&&arguments[3])a=evaluate(arguments[3]);
            return detail::packRgb(r,g,b,a,at);
        }
        if(name=="ansiptrtostring"||name=="unicodeptrtostring"){
            if(!program_.nativeServices.readText)throw Error(at,"Servico de ponteiros String nao disponivel.");
            auto value=evaluate(arguments.at(0));auto pointer=std::get_if<int64_t>(&value);if(!pointer)throw Error(at,"Ponteiro requer inteiro Long.",ErrorCode::TypeMismatch);
            auto begin=std::chrono::steady_clock::now();
            try{auto result=program_.nativeServices.readText(*pointer,name=="unicodeptrtostring",program_.stringCode,at);deadline_+=std::chrono::steady_clock::now()-begin;return result;}
            catch(...){deadline_+=std::chrono::steady_clock::now()-begin;throw;}
        }
        if(name=="format"||name=="vartype"||name=="typename"){
            auto typed=evaluateTyped(arguments.at(0));
            if(name=="vartype")return std::holds_alternative<ClassInstance>(typed.first)?int64_t(9):detail::varType(typed.second);
            if(name=="typename"){auto cls=program_.classes.find(typed.second);return encodeString(cls!=program_.classes.end()?cls->second.name:detail::typeName(typed.second),program_.stringCode,at);}
            auto maskValue=evaluate(arguments.at(1));auto mask=std::get_if<StringValue>(&maskValue);if(!mask)throw Error(at,"Format requer mascara String.",ErrorCode::TypeMismatch);return detail::formatValue(typed.first,typed.second,*mask,program_.stringCode,at,[&]{tick(at,true);});
        }
        if(detail::sortingFunction(name))return sortCall(name,arguments,at);
        if(binaryFunction(name))return binaryCall(name,arguments,at);
        if(detail::dateSignature(name)){std::vector<std::optional<Value>> values;for(const auto& arg:arguments)values.push_back(arg?std::optional<Value>(evaluate(arg)):std::nullopt);auto result=detail::dateFunction(name,values,at,[&]{tick(at,true);},program_.dateServices);tick(at,true);return result;}
        if(detail::mathSignature(name)){
            std::vector<std::optional<Value>> values;
            for(const auto& argument:arguments)values.push_back(argument?std::optional<Value>(evaluate(argument)):std::nullopt);
            tick(at,true);auto result=detail::mathFunction(name,values,at);tick(at,true);
            return result;
        }
        if(detail::basicStringSignature(name)){
            std::vector<std::optional<Value>> values;
            for(const auto& argument:arguments)values.push_back(argument?std::optional<Value>(evaluate(argument)):std::nullopt);
            return detail::basicString(name,values,program_.stringCode,at,[&]{tick(at,true);},program_.textServices);
        }
        if(name=="lbound"||name=="ubound"){
            if(arguments.size()!=1||!arguments[0])throw Error(at,"LBound/UBound requer um array.");
            auto storage=array(arguments[0],at);return name=="lbound"?storage->lower:storage->upper;
        }
        std::vector<Value> values;for(auto& argument:arguments){if(!argument)throw Error(at,"Argumento nativo ausente.");values.push_back(evaluate(argument));}
        return detail::builtin(name,values,at);
    }
    if(!found.allowed)throw Error(at,"Rotina inacessivel: "+name);
    return invokeRoutine(*found.routine,arguments,at,arrayResult,found.receiver.empty()?nullptr:findObject(found.receiver,at));
}
Value Runtime::invokeRoutine(const Routine& routine,const std::vector<Expression>& arguments,Location at,ArraySlotPtr* arrayResult,ClassInstance self){
    const auto& name=routine.name;
    if(routine.virtualJoy)return virtualJoyCall(routine,arguments,at,arrayResult,self);
    if(routine.ffbOutput)return ffbOutputCall(routine,arguments,at,self);
    if(routine.joystick)return joystickCall(routine,arguments,at,self);
    if(routine.wiimote)return wiimoteCall(routine,arguments,at,self);
    if(routine.audio)return audioCall(routine,arguments,at,self);
    if(routine.external){
        if(!routine.owner.empty()&&program_.classes.count(routine.owner)){
            if(!self)throw Error(at,"Metodo nativo sem instancia: "+routine.name,ErrorCode::Internal);
            return invokeNative(routine,arguments,at,self->nativeHandle,arrayResult);
        }
        return invokeNative(routine,arguments,at,{},arrayResult);
    }
    if(frames_.size()>=32)throw Error(at,"Limite de 32 chamadas aninhadas excedido.",ErrorCode::CallLimit);
    if(arguments.size()>routine.parameters.size())throw Error(at,"Argumentos em excesso: "+name);
    auto frame=std::make_unique<Frame>();frame->routine=&routine;frame->self=std::move(self);
    // Evaluate arguments left-to-right in the caller's scope, before pushing the callee.
    for(size_t i=0;i<routine.parameters.size();++i){
        const auto& parameter=routine.parameters[i];tick(parameter.at);
        Cell cell;cell.type=parameter.type;cell.initialized=true;
        Expression argument=i<arguments.size()?arguments[i]:Expression();
        if(parameter.array){
            if(!argument)throw Error(at,"Argumento array obrigatorio: "+parameter.name);
            auto storage=arraySlot(argument,argument->at);
            if(storage->type!=parameter.type)throw Error(argument->at,"Tipo do array incompativel: "+parameter.name);
            if(!parameter.byRef){VariableInfo copy;copy.type=parameter.type;copy.at=argument->at;storage=makeArraySlot(copy,storage);}
            frame->arrays.emplace(parameter.name,std::move(storage));continue;
        }
        if(parameter.type=="any"){
            if(!argument)throw Error(at,"Argumento Any obrigatorio ausente.");
            Reference actual;auto scope=frames_.empty()?nullptr:frames_.back()->routine;
            if(parameter.byRef&&(argument->kind==Expr::Name||argument->kind==Expr::Index||argument->kind==Expr::Member||argument->kind==Expr::Element)&&!detail::constantInfo(program_,scope,argument->text))actual=reference(argument);
            if(actual.exists()){cell.type=actual.type;cell.alias=actual;}else{auto typed=evaluateTyped(argument);cell.type=typed.second;cell.value=std::move(typed.first);}
            frame->cells.emplace(parameter.name,std::move(cell));continue;
        }
        if(!argument){
            if(!parameter.optional)throw Error(at,"Argumento obrigatorio ausente: "+parameter.name);
            cell.value=parameter.defaultValue;
        }else{
            Reference actual;auto scope=frames_.empty()?nullptr:frames_.back()->routine;
            if(parameter.byRef&&(argument->kind==Expr::Name||argument->kind==Expr::Index||argument->kind==Expr::Member||argument->kind==Expr::Element)&&!detail::constantInfo(program_,scope,argument->text))actual=reference(argument);
            if(actual.exists()){
                if(actual.type!=parameter.type)throw Error(argument->at,"Tipo ByRef incompativel: "+parameter.name,ErrorCode::TypeMismatch);
                cell.alias=actual;
            }else if(fixedStringUnits(parameter.type)){
                cell.value=initialValue(parameter.type,argument->at);
                writeBinary(std::get<RecordValue>(cell.value).bytes.data(),parameter.type,evaluate(argument),program_,argument->at);
            }else cell.value=detail::convert(evaluate(argument),parameter.type,argument->at);
        }
        frame->cells.emplace(parameter.name,std::move(cell));
    }
    if(routine.arrayResult.array)frame->arrays.emplace(name,makeArraySlot(routine.arrayResult));
    else if(routine.function){Cell result;result.type=routine.returnType;result.value=initialValue(result.type);result.initialized=true;frame->cells.emplace(name,std::move(result));}
    for(const auto& [local,definition]:routine.locals){
        if(!definition.array&&program_.classes.count(definition.type))continue;
        if(definition.array){
            ArraySlotPtr storage;
            if(definition.isStatic){auto& persistent=staticArrays_[name][local];if(!persistent)persistent=makeArraySlot(definition);storage=persistent;}
            else storage=makeArraySlot(definition);
            frame->arrays.emplace(local,std::move(storage));continue;
        }
        tick(definition.at);Cell cell;cell.type=definition.type;cell.value=initialValue(cell.type);
        if(definition.isStatic){
            auto& persistent=statics_[name][local];
            if(persistent.type.empty()){persistent.type=cell.type;persistent.value=initialValue(cell.type);}
            if(fixedStringUnits(cell.type)){
                Reference ref;ref.type=cell.type;
                ref.bytes=[slot=&persistent.value]{return std::get<RecordValue>(*slot).bytes.data();};
                ref.load=[this,slot=&persistent.value,type=cell.type,at=definition.at]{return readBinary(std::get<RecordValue>(*slot).bytes.data(),type,program_,at);};
                ref.store=[this,slot=&persistent.value,type=cell.type,at=definition.at](const Value& source){
                    if(auto record=std::get_if<RecordValue>(&source);record&&record->type==type){*slot=*record;return;}
                    writeBinary(std::get<RecordValue>(*slot).bytes.data(),type,source,program_,at);
                };
                cell.alias=std::move(ref);
            }else cell.alias=Reference{&persistent.value,cell.type};
        }
        frame->cells.emplace(local,std::move(cell));
    }
    frames_.push_back(std::move(frame));
    Value result=int64_t(0);std::exception_ptr failure;
    try{
        execute(routine.code);
        if(routine.arrayResult.array){if(arrayResult)*arrayResult=frames_.back()->arrays.at(name);}
        else if(routine.function)result=frames_.back()->cells.at(name).get();
    }catch(...){failure=std::current_exception();}
    auto completed=std::move(frames_.back());frames_.pop_back();
    try{releaseSlots(completed->objects);}catch(...){if(!failure)failure=std::current_exception();}
    completed.reset();
    try{sweepObjects();}catch(...){if(!failure)failure=std::current_exception();}
    if(failure)std::rethrow_exception(failure);
    return result;
}
Runtime::Reference Runtime::compoundReference(const Expression& target){
    const auto& name=target->text;
    const auto at=target->at;
    if(target->kind!=Expr::Name)return reference(target);
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(auto binding=detail::objectProperty(program_,scope,name);binding.property){
        return classPropertyReference(binding.getter,binding.setter,findObject(binding.object,at),binding.property->type,at);
    }
    std::shared_ptr<const BoundReceiver> held;
    if(auto dot=name.rfind('.');dot!=name.npos){
        auto owner=name.substr(0,dot);
        if(!detail::objectType(owner)&&detail::objectType(detail::symbolType(program_,scope,owner)))
            held=std::make_shared<BoundReceiver>(BoundReceiver{owner,read(owner,at)});
    }
    if(!held){if(auto stored=reference(target);stored.exists())return stored;}
    // Integrated properties already dispatch by name. Bind their receiver only
    // during each accessor, so arbitrary BASIC code on the right sees live state.
    auto access=[this,held](auto&& call){
        struct Guard {
            const BoundReceiver*& slot;const BoundReceiver* previous;
            ~Guard(){slot=previous;}
        } guard{boundReceiver_,boundReceiver_};
        if(held)boundReceiver_=held.get();
        return call();
    };
    Reference result; // Integrated setters already perform their own checked conversion.
    result.load=[this,access,name,at]{return access([&]{return read(name,at);});};
    result.store=[this,access,name,at](const Value& v){access([&]{assign(name,v,at);});};
    return result;
}
void Runtime::compoundAssign(const Statement& s){
    auto destination=compoundReference(s.target);
    if(!destination.exists()||!destination.writable())throw Error(s.at,"Atribuicao composta requer destino legivel e gravavel.");
    auto left=destination.get();
    const auto& op=*s.expression;
    const auto* flag=std::get_if<bool>(&left);
    if(!(flag&&((op.text=="and"&&!*flag)||(op.text=="or"&&*flag)))){
        auto right=evaluate(op.args[1]);
        left=detail::binary(op.text,left,right,op.at,op.integerWidth,op.unsignedShift,op.wrapType);
    }
    destination.set(std::move(left),op.at);
}
void Runtime::assign(const std::string& name,Value value,Location at,bool objectAssignment){
    if(name=="system.fps"){pending_.fps=detail::checkedFps(value,at);return;}
    if(auto property=detail::cycleBudgetProperty(name);property!=detail::CycleBudgetProperty::None){
        if(worker_||destroying_)throw Error(at,"Limites do Loop nao podem ser alterados aqui.");
        constexpr int maxValue=10000000;
        const double n=number(value,at);
        if(!std::isfinite(n)||n<0||n>maxValue||std::trunc(n)!=n)
            throw Error(at,"System.CycleInstructionLimit requer inteiro de 0 a "+std::to_string(maxValue)+" (0 desativa o limite).");
        pendingBudget_.instructions=int(n);
        return;
    }
    if(name=="system.affinity"){systemProcessSetAffinity(value,at);return;}
    std::string splitOwner,splitPart;auto splitScope=frames_.empty()?nullptr:frames_.back()->routine;
    std::string timerOwner,timerPart;if(timerMember(name,program_,splitScope,timerOwner,timerPart)){
        if(timerPart!="interval")throw Error(at,"Propriedade Timer nao gravavel: "+name);
        timerState(timerOwner,at)->setInterval(std::get<int64_t>(detail::convert(std::move(value),"long",at)),timerClock_);return;
    }
    std::string threadOwner,threadPart;if(threadMember(name,program_,splitScope,threadOwner,threadPart)){threadSet(threadOwner,threadPart,value,at);return;}
    std::string udpOwner,udpPart;if(udpMember(name,program_,splitScope,udpOwner,udpPart)){
        udpState(udpOwner,at)->set(udpPart,value,program_.udpServices.get(),at);return;
    }
    std::string serialOwner,serialPart;if(serialMember(name,program_,splitScope,serialOwner,serialPart)){serialSet(serialOwner,serialPart,value,at);return;}
    std::string processOwner,processPart;if(processMember(name,program_,splitScope,processOwner,processPart)){processSet(processOwner,processPart,value,at);return;}
    std::string guiOwner,guiPart;if(guiMember(name,program_,splitScope,guiOwner,guiPart)){guiSet(guiOwner,guiPart,value,at);return;}
    GuiControlKind guiCtrlKind=GuiControlKind::Label;
    if(guiControlMember(name,program_,splitScope,guiOwner,guiCtrlKind,guiPart)){guiControlSet(guiControlObject(guiOwner,at),guiPart,value,at);return;}
    if(dialogProperty(name)){dialogSet(name,value,at);return;}
    std::string hidOwner,hidPart;if(hidMember(name,program_,splitScope,hidOwner,hidPart)){hidSet(hidOwner,hidPart,value,at);return;}
    std::string streamOwner,streamPart;if(streamMember(name,program_,splitScope,streamOwner,streamPart)){streamSet(streamOwner,streamPart,value,at);return;}
    if(splitMember(name,program_,splitScope,splitOwner,splitPart)){splitState(splitOwner,at)->set(splitPart,value,at);return;}
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(auto property=detail::objectProperty(program_,scope,name);property.property){
        auto setter=objectAssignment?property.objectSetter:property.setter;
        if(!setter)throw Error(at,std::string(objectAssignment?"Property Set":"Property Let")+" nao disponivel: "+name);
        auto argument=std::make_shared<Expr>();argument->kind=Expr::Literal;argument->at=at;argument->value=std::move(value);
        invokeRoutine(*setter,{argument},at,nullptr,findObject(property.object,at));
        return;
    }
    if(detail::constantInfo(program_,scope,name))throw Error(at,"Const nao pode ser alterada: "+name);
    if(!frames_.empty()){
        auto key=scope->function&&scope->shortName==name?scope->name:name;
        auto local=frames_.back()->cells.find(key);
        if(local!=frames_.back()->cells.end()){reference(name,at).set(std::move(value),at);return;}
    }
    if(auto field=objectField(name,at);field.exists()){field.set(std::move(value),at);return;}
    if(name.find('.')!=std::string::npos){auto field=reference(name,at);if(field.exists()){field.set(std::move(value),at);return;}}
    auto type=program_.variables.find(name);
    if(objectAssignment){
        const auto objectType=detail::symbolType(program_,scope,name);
        auto slot=detail::objectType(objectType)||detail::collectionType(objectType)?reference(name,at):objectSlot(name,objectType);
        if(!slot.exists())throw Error(at,"Variavel de objeto ainda nao inicializada: "+name,ErrorCode::Uninitialized);
        slot.set(std::move(value),at);return;
    }
    if(type!=program_.variables.end()&&detail::visibleGlobal(program_,scope,name)){
        if(fixedStringUnits(type->second)){
            auto& slot=values_[name];
            if(!std::holds_alternative<RecordValue>(slot))slot=initialValue(type->second,at);
            if(auto record=std::get_if<RecordValue>(&value);record&&record->type==type->second)slot=std::move(value);
            else writeBinary(std::get<RecordValue>(slot).bytes.data(),type->second,value,program_,at);
            return;
        }
        values_[name]=detail::convert(std::move(value),type->second,at);return;
    }
    auto expected=program_.outputTypes.find(name);
    if(expected==program_.outputTypes.end())throw Error(at,"Destino desconhecido: "+name);
    if(initializing_)throw Error(at,"Saidas de teclado e mouse so podem ser publicadas no Loop.");
    if(expected->second.type==PropertyInfo::Boolean)value=detail::strictBool(value,at);
    if(expected->second.type==PropertyInfo::Integer){
        const auto n=std::get<int64_t>(detail::convert(std::move(value),"long",at));
        if(n<expected->second.minimum||n>expected->second.maximum)throw Error(at,"Valor de saida fora dos limites: "+name);
        value=n;
    }
    if(expected->second.type==PropertyInfo::Number){double n=number(value,at);if(!std::isfinite(n)||n<expected->second.minimum||n>expected->second.maximum)throw Error(at,"Valor de saida fora dos limites: "+name);}
    // Last write wins across normalized (Mouse.X/Y) and pixel (Mouse.CursorPosX/Y) absolute axes.
    const char* conflict=name=="mouse.x"?"mouse.cursorposx":name=="mouse.cursorposx"?"mouse.x":name=="mouse.y"?"mouse.cursorposy":name=="mouse.cursorposy"?"mouse.y":nullptr;
    if(conflict){
        if(auto old=pending_.outputs.find(conflict);old!=pending_.outputs.end()){
            if(outputDepth_)outputUndo_.push_back({conflict,old->second});
            pending_.outputs.erase(old);
        }
    }
    stageOutput(name,std::move(value));
}
void Runtime::stageOutput(const std::string& name,Value value){
    if(outputDepth_){auto previous=pending_.outputs.find(name);outputUndo_.push_back({name,previous==pending_.outputs.end()?std::optional<Value>():std::optional<Value>(previous->second)});}
    pending_.outputs[name]=std::move(value);
}
void Runtime::declare(const Statement& statement){
    if(program_.classes.count(statement.type)){declareObject(statement);return;}
    const bool persistent=frames_.empty()||statement.isPublic;
    if(statement.isArray){
        if(persistent&&!arrays_.count(statement.name))arrays_[statement.name]=makeArraySlot(program_.arrays.at(statement.name));
        return;
    }
    if(persistent){
        if(!values_.count(statement.name))assign(statement.name,statement.expression?evaluate(statement.expression):initialValue(statement.type),statement.at);
        return;
    }
    auto& frame=*frames_.back();
    Cell& cell=statement.isStatic?statics_[frame.routine->name].at(statement.name):frame.cells.at(statement.name);
    if(cell.initialized)return;
    if(cell.initializing)throw Error(statement.at,"Inicializacao circular de Static/Dim: "+statement.name);
    cell.initializing=true;
    try{
        if(statement.expression)assign(statement.name,evaluate(statement.expression),statement.at);
        cell.initialized=true;cell.initializing=false;
    }catch(...){cell.initializing=false;throw;}
}
CycleResult Runtime::cycle(const Properties& inputs,const std::atomic_bool* cancelled){
    return cycleFrame(InputFrame{inputs,{},InputClock::now()},cancelled);
}
const Properties& Runtime::inputSnapshot()const{return temporal_->values();}
const std::map<std::string,ButtonObservation>& Runtime::temporalSnapshot()const{return temporal_->observations();}
CycleResult Runtime::initialize(const InputFrame& frame,const std::atomic_bool* cancelled){
    if(!needsInitialization())return {};
    const Location at{1,1,2};
    if(startupAttempted_)throw Error(at,"Inicializacao interrompida; inicie uma nova execucao.");
    startupAttempted_=initializing_=true;
    cancelled_=cancelled;pending_={};budget_=0;error_={};outputUndo_.clear();outputDepth_=0;
    pendingBudget_=cycleBudget_;
    deadline_=std::chrono::steady_clock::now()+std::chrono::seconds(1);
    try{
        ensureSpxFrame(true,cancelled);
        if(auto rate=frame.values.find("system.fps");rate!=frame.values.end())fps_=detail::checkedFps(rate->second,at);
        snapshotJoystick();
        InputFrame effective=frame;
        populateJoystickTemporal(effective);
        beginCycleTemporal(effective);
        timerClock_=frame.at;
        snapshotVirtualJoy(frame.at);
        snapshotFfb();
        snapshotBluetooth();
        snapshotAudio();
        for(const auto& declaration:program_.moduleDefaults){tick(declaration.at);declare(declaration);}
        for(const auto& routine:program_.moduleInitializers)invoke(routine,{},at);
        if(program_.scoped)invoke(Program::Initialization,{},at);
        prepareSpxOutputs();
        if(pending_.fps)fps_=*pending_.fps;
        cycleBudget_=pendingBudget_;
        extractFfbOutputs();
        extractKeyboardBlock();
        *temporal_=TemporalState{};
        startupComplete_=true;initializing_=false;return std::move(pending_);
    }catch(...){initializing_=false;try{finishObjects();}catch(...){}closeSerialPorts();closeHidDevices();throw;}
}
CycleResult Runtime::cycleFrame(const InputFrame& frame,const std::atomic_bool* cancelled){
    auto startup=initialize(frame,cancelled);
    SpxFrameGuard guard{*this};
    ensureSpxFrame(false,cancelled);
    // Keep the last completed values available to the monitor, then discard them
    // before any instruction or breakpoint in the next cycle.
    for(const auto& name:program_.loopTemporaries){
        values_.erase(name);arrays_.erase(name);
    }
    cancelled_=cancelled;pending_={};budget_=0;error_={};outputUndo_.clear();outputDepth_=0;
    pendingBudget_=cycleBudget_;
    if(auto rate=frame.values.find("system.fps");rate!=frame.values.end())fps_=detail::checkedFps(rate->second,{});
    snapshotGuis();
    snapshotDialog();
    snapshotVirtualJoy(frame.at);
    snapshotJoystick();
    snapshotFfb();
    snapshotBluetooth();
    snapshotAudio();
    cycleSpxObjects();
    InputFrame effective=frame;
    populateJoystickTemporal(effective);
    beginCycleTemporal(effective);
    tick({},true);
    timerClock_=frame.at;
    if(debugBoundary_)debugVisit({0,0,0});
    try{execute(program_.code);dispatchTimers();}
    catch(...){try{releaseSlots(cycleObjects_);}catch(...){}throw;}
    releaseSlots(cycleObjects_);
    prepareSpxOutputs();
    if(!startup.logs.empty())pending_.logs.insert(pending_.logs.begin(),std::make_move_iterator(startup.logs.begin()),std::make_move_iterator(startup.logs.end()));
    if(startup.fps&&!pending_.fps)pending_.fps=startup.fps;
    if(pending_.fps)fps_=*pending_.fps;
    cycleBudget_=pendingBudget_;
    extractVirtualJoyOutputs();
    extractFfbOutputs();
    extractKeyboardBlock();
    if(startup.keyboardBlock&&!pending_.keyboardBlock)pending_.keyboardBlock=startup.keyboardBlock;
    temporal_->setFps(fps_);temporal_->finish();if(debugCycle_<UINT64_MAX)++debugCycle_;
    guard.complete=true;
    return std::move(pending_);
}
}
