#include "Script.h"
#include "VirtualJoy.h"
#include "Joystick.h"
#include "Wiimote.h"
#include "Audio.h"
#include "DialogService.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <exception>

namespace pie {
Runtime::~Runtime(){try{finishObjects();}catch(...) {}}
ClassInstance Runtime::defaultObject(const std::string& name,Location at){
    if(auto found=defaultObjects_.find(name);found!=defaultObjects_.end()&&found->second)return found->second;
    auto expr=std::make_shared<Expr>();
    expr->kind=Expr::NewObject;expr->at=at;expr->text=name;
    auto instance=createObject(expr,true);
    defaultObjects_[name]=instance;
    return instance;
}
ClassInstance Runtime::findObject(const std::string& name,Location at){
    auto value=read(name,at);
    if(auto object=std::get_if<ClassInstance>(&value);object&&*object&&((*object)->initialized||!(*object)->terminating))return *object;
    throw Error(at,"Referencia de objeto nao inicializada: "+name,ErrorCode::Uninitialized);
}
Runtime::Reference Runtime::objectSlot(const std::string& name,const std::string& type){
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    if(scope&&detail::localName(scope,name)){
        auto local=scope->locals.find(name);if(local==scope->locals.end())return {};
        auto& map=local->second.isStatic?executionObjects_.entries:frames_.back()->objects.entries;
        auto found=map.find(local->second.isStatic?scope->name+"/"+name:name);
        if(found!=map.end())return {&found->second,type};
    }else{
        if(auto found=cycleObjects_.entries.find(name);found!=cycleObjects_.entries.end())return {&found->second,type};
        if(auto found=executionObjects_.entries.find(name);found!=executionObjects_.entries.end())return {&found->second,type};
    }
    return {};
}
Runtime::Reference Runtime::objectField(const std::string& name,Location at){
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    auto field=detail::objectMember(program_,scope,name);
    if(!field.field)return {};
    if(!field.allowed)throw Error(at,"Campo privado ou receptor inacessivel: "+name);
    auto object=findObject(field.object,at);
    Reference reference{&object->fields.at(field.field->name),field.field->type};
    reference.owner=std::move(object);
    return field.tail.empty()?reference:fieldReference(reference,field.tail,at);
}
Runtime::Reference Runtime::classPropertyReference(const Routine* getter,const Routine* setter,ClassInstance self,std::string type,Location at){
    Reference result;
    result.type=std::move(type);result.proxy=true;
    if(getter)result.load=[this,getter,self,at]{return invokeRoutine(*getter,{},at,nullptr,self);};
    if(setter)result.store=[this,setter,self,at](const Value& source){
        auto arg=std::make_shared<Expr>();arg->kind=Expr::Literal;arg->at=at;arg->value=source;
        invokeRoutine(*setter,{arg},at,nullptr,self);
    };
    return result;
}
Runtime::Reference Runtime::classPostfixReference(const Expression& e){
    auto receiver=evaluate(e->args[0]);
    auto object=std::get_if<ClassInstance>(&receiver);
    if(!object||!*object)throw Error(e->at,"Referencia de objeto nao inicializada: "+e->text,ErrorCode::Uninitialized);
    const auto* scope=frames_.empty()?nullptr:frames_.back()->routine;
    const auto access=detail::classAccess(program_,scope,e->text,(*object)->type);
    if(access.property.getter)return classPropertyReference(access.property.getter,access.property.setter,*object,access.property.property->type,e->at);
    if(access.field.field&&access.field.allowed){
        Reference result{&(*object)->fields.at(access.field.field->name),access.field.field->type};
        result.owner=*object;
        return result;
    }
    throw Error(e->at,"Membro de classe inacessivel: "+e->text);
}
ClassInstance Runtime::createObject(const Expression& expression,bool isDefault){
    if(finishingObjects_&&++shutdownCreations_>4096)throw Error(expression->at,"Limite de criacoes durante o encerramento.",ErrorCode::ResourceLimit);
    if(liveObjects_.size()>=4096)throw Error(expression->at,"Limite de objetos simultaneos excedido.",ErrorCode::ResourceLimit);
    auto value=std::make_shared<ClassObject>();
    value->type=expression->text;value->at=expression->at;
    const auto& definition=program_.classes.at(value->type);
    if(definition.virtualJoyDefault){
        value->virtualJoy=std::make_shared<VirtualJoyBinding>();
        value->virtualJoy->isDefault=isDefault;
        value->virtualJoy->autoAttach=isDefault;
    }
    if(definition.joystickDefault)value->joystick=createJoystickBinding(isDefault);
    if(definition.wiimoteDefault)bindWiimote(*value,isDefault);
    if(definition.soundClass)value->sound=createSoundBinding();
    for(const auto& field:definition.fields)value->fields.emplace(field.name,field.initial.expression?field.initial.value:initialValue(field.type,field.at));
    liveObjects_.emplace(++objectSequence_,value);
    try{
        if(!definition.spxFactory.empty()){
            value->nativeHandle=std::get<int64_t>(invokeNative(program_.routines.at(definition.spxFactory),expression->args,expression->at,{},nullptr,isDefault));
        }else if(auto constructor=program_.routines.find(value->type+".initialize");constructor!=program_.routines.end())
            invokeRoutine(constructor->second,expression->args,expression->at,nullptr,value);
        value->initialized=true;
    }catch(...){value->terminating=true;value->fields.clear();throw;}
    return value;
}
void Runtime::declareObject(const Statement& statement){
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    auto key=statement.name;
    ObjectSlots* owner=&executionObjects_;
    if(scope&&!statement.isPublic){if(!statement.isStatic)owner=&frames_.back()->objects;else key=scope->name+"/"+key;}
    else if(!scope&&program_.scoped&&!statement.isStatic&&!statement.isPublic)owner=&cycleObjects_;
    if(owner->entries.count(key))return;
    // Reserve the slot during Initialize, so recursive Static declarations cannot construct it twice.
    owner->entries.emplace(key,ClassInstance{});
    owner->order.push_back(key);
    if(statement.expression){
        try{auto value=evaluate(statement.expression);owner->entries.at(key)=std::move(value);}
        catch(...){owner->entries.erase(key);owner->order.erase(std::find(owner->order.begin(),owner->order.end(),key));throw;}
    }
}
void Runtime::terminateObject(ClassObject& object,const ClassInstance& self){
    if(!object.initialized||object.terminating)return;
    object.terminating=true;
    if(object.virtualJoy)closeVirtualJoy(*object.virtualJoy);
    if(object.joystick&&object.joystick->connected&&object.joystick->device.ffbSlot>0){
        noteJoystickFfbDetached(object.joystick->instanceId,object.joystick->device.ffbSlot);
    }
    if(object.sound)closeSoundBinding(*object.sound);
    auto destructor=program_.routines.find(object.type+".terminate");
    if(destructor==program_.routines.end())return;
    auto cancellation=cancelled_;auto deadline=deadline_;auto budget=budget_;auto previousError=error_;
    cancelled_=nullptr;deadline_=std::chrono::steady_clock::now()+std::chrono::milliseconds(50);budget_=0;
    ++debugSuppress_;++destroying_;
    std::exception_ptr failure;
    try{invokeRoutine(destructor->second,{},object.at,nullptr,self);}catch(...){failure=std::current_exception();}
    --destroying_;--debugSuppress_;cancelled_=cancellation;deadline_=deadline;budget_=budget;error_=std::move(previousError);
    if(failure)std::rethrow_exception(failure);
}
void Runtime::sweepObjects(){
    if(destroying_||liveObjects_.empty())return;
    std::exception_ptr failure;
    // The runtime keeps one reference until it can safely run BASIC code at a statement boundary.
    size_t released=0;
    for(;;){
        auto last=std::find_if(liveObjects_.rbegin(),liveObjects_.rend(),[](const auto& entry){return entry.second.use_count()==1;});
        if(last==liveObjects_.rend())break;
        if(++released>4096)throw Error({},"Limite de destruicao encadeada.",ErrorCode::CallLimit);
        auto node=liveObjects_.extract(last->first);auto object=std::move(node.mapped());
        try{terminateObject(*object,object);}catch(...){if(!failure)failure=std::current_exception();}
        object->fields.clear();object->initialized=false;
    }
    if(failure)std::rethrow_exception(failure);
}
void Runtime::snapshotSpxObject(Properties& target,const std::string& name,const ClassInstance& instance,
                                std::map<std::string,ButtonObservation>* buttons)const{
    if(instance&&instance->virtualJoy){snapshotVirtualJoyWatch(target,name,instance);return;}
    if(instance&&instance->joystick){snapshotJoystickWatch(target,name,instance);return;}
    if(instance&&instance->wiimote){
        const auto prefix=instance->type=="wiimotenunchuk"?"nunchuk.":instance->type=="wiimotemotionplus"?"motionplus.":"";
        snapshotWiimoteWatch(target,name,instance->wiimote->slot,prefix,buttons);return;
    }
    if(instance&&instance->type=="audio"){snapshotAudioWatch(target,name);return;}
    if(instance&&instance->sound){snapshotSoundWatch(target,name,instance);return;}
    if(!instance||!instance->initialized||instance->terminating||!program_.nativeServices.call)return;
    auto clsIt=program_.classes.find(instance->type);
    if(clsIt==program_.classes.end()||clsIt->second.spxFactory.empty())return;
    for(const auto& [propName,prop]:clsIt->second.properties){
        if(prop.get.empty())continue;
        auto routineIt=program_.routines.find(prop.get);
        if(routineIt==program_.routines.end()||!routineIt->second.external||!routineIt->second.fromSpx||!routineIt->second.memberPublic)continue;
        try{
            std::vector<NativeArgument> args(1);
            args[0].type="long";args[0].value=instance->nativeHandle;
            if(routineIt->second.spxProvider>=0){
                const auto cookie=spxSession(size_t(routineIt->second.spxProvider),{});
                args.insert(args.begin(),NativeArgument{"long",false,false,cookie});
            }
            NativeOutcome outcome;
            auto value=program_.nativeServices.call(routineIt->second,args,program_.stringCode,{},outcome);
            target[name+"."+propName]=detail::convert(std::move(value),routineIt->second.returnType,{});
        }catch(...){}
    }
}
void Runtime::cycleSpxObjects(){
    if(liveObjects_.empty()||!program_.nativeServices.call)return;
    std::vector<std::pair<ClassInstance,const Routine*>> targets;
    targets.reserve(liveObjects_.size());
    for(const auto& [seq,object]:liveObjects_){
        if(!object||!object->initialized||object->terminating)continue;
        const auto clsIt=program_.classes.find(object->type);
        if(clsIt==program_.classes.end()||clsIt->second.spxCycle.empty())continue;
        const auto routineIt=program_.routines.find(clsIt->second.spxCycle);
        if(routineIt==program_.routines.end())continue;
        targets.emplace_back(object,&routineIt->second);
    }
    for(const auto& [object,routine]:targets){
        std::vector<NativeArgument> args(1);
        args[0].type="long";args[0].value=object->nativeHandle;
        NativeOutcome outcome;
        (void)program_.nativeServices.call(*routine,args,program_.stringCode,object->at,outcome);
    }
}
void Runtime::releaseSlots(ObjectSlots& objects){
    std::exception_ptr failure;
    while(!objects.order.empty()){
        auto key=std::move(objects.order.back());objects.order.pop_back();objects.entries.erase(key);
        try{sweepObjects();}catch(...){if(!failure)failure=std::current_exception();}
    }
    if(failure)std::rethrow_exception(failure);
}
void Runtime::finishObjects(){
    if(finishingObjects_)return;
    finishingObjects_=true;shutdownCreations_=0;
    abortSpxFrame();
    struct StopProviders { Runtime& runtime; ~StopProviders(){runtime.stopSpx();} } stopProviders{*this};
    interruptWorkers();
    std::exception_ptr failure;
    auto attempt=[&](auto operation){try{operation();}catch(...){if(!failure)failure=std::current_exception();}};
    attempt([&]{releaseSlots(cycleObjects_);});
    attempt([&]{releaseSlots(executionObjects_);});
    attempt([&]{defaultObjects_.clear();});
    attempt([&]{sweepObjects();});
    // Cycles can survive normal scope exits. At execution shutdown, finalize the remaining graph once.
    while(!liveObjects_.empty()){
        auto node=liveObjects_.extract(std::prev(liveObjects_.end()));auto object=std::move(node.mapped());
        attempt([&]{terminateObject(*object,object);});
        object->fields.clear();object->initialized=false;
    }
    // Finalizers may have executed a Static declaration.
    cycleObjects_={};executionObjects_={};
    closeStreams();
    closeSerialPorts();
    closeHidDevices();
    stopTimers();
    closeUdp();
    closeProcesses();
    closeGuis();
    closeDialog();
    closeFfb();
    closeKeyboardBlock();
    closeBluetooth();
    closeAudio();
    finishingObjects_=false;
    if(failure)std::rethrow_exception(failure);
}
}
