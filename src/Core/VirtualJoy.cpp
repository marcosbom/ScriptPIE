#include "VirtualJoy.h"
#include "Ffb.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>

namespace pie {
namespace {
using Clock=std::chrono::steady_clock;
constexpr double pi=3.14159265358979323846;
constexpr std::array<const char*,VirtualJoyAxes> axisNames{{"x","y","z","rx","ry","rz","slider","dial","wheel"}};
constexpr const char* prefix="@virtualjoy:";
constexpr const char* conditionNames[]={"deadband","positivecoefficient","negativecoefficient","positivesaturation","negativesaturation"};
std::string outputKey(int id,const std::string& name){return std::string(prefix)+std::to_string(id)+":"+name;}
int axisIndex(const std::string& member){auto found=std::find(axisNames.begin(),axisNames.end(),member);return found==axisNames.end()?-1:int(found-axisNames.begin());}
int suffixIndex(const std::string& member,size_t start){return std::stoi(member.substr(start))-1;}
bool isConditionName(const std::string& member){return std::find(std::begin(conditionNames),std::end(conditionNames),member)!=std::end(conditionNames);}
const char* deviceStatus(VjDevice status){switch(status){case VjDevice::Missing:return "Missing";case VjDevice::Free:return "Free";case VjDevice::Busy:return "Busy";case VjDevice::Owned:return "Owned";case VjDevice::Unknown:return "Unknown";}return "Unknown";}
void enumValues(Program& p,const std::string& name,std::initializer_list<const char*> values){
    EnumInfo group;int64_t i=0;
    for(const auto* member:values){
        auto key=name+"."+lower(member);auto node=std::make_shared<Expr>();node->value=i;
        p.constants.emplace(key,ConstantInfo{"long",node,Value(i),{},2,name});group.members.push_back(key);++i;
    }
    p.enums.emplace(name,std::move(group));
}
struct Builder {
    Program& p;
    std::string name;
    ClassInfo& cls;
    Builder(Program& program,const std::string& display):p(program),name(lower(display)),cls(p.classes[name]){cls.name=display;}
    std::string method(const std::string& member,const std::string& result,std::initializer_list<std::pair<const char*,const char*>> args={},bool visible=true,bool optional=false){
        Routine r;r.name=name+"."+member;r.shortName=member;r.owner=name;r.function=!result.empty();r.memberPublic=visible;r.virtualJoy=true;
        r.returnType=result;
        if(result=="long()"){
            r.returnType=r.arrayResult.type="long";r.arrayResult.array=r.arrayResult.dynamic=true;
        }
        for(auto [arg,type]:args){
            Parameter param;param.name=arg;param.type=type;param.byRef=false;param.optional=optional;
            if(optional){param.defaultExpression=std::make_shared<Expr>();param.defaultExpression->value=int64_t(0);}
            r.parameters.push_back(std::move(param));
        }
        auto key=r.name;p.routines.emplace(key,std::move(r));return key;
    }
    void prop(const std::string& member,const std::string& type,bool write=false){
        // Property accessors are visible to classAccess but their internal names are not BASIC identifiers.
        auto get=method("@get:"+member,type);
        auto set=write?method("@set:"+member,"",{{"value",type.c_str()}}):std::string{};
        cls.properties.emplace(member,ClassProperty{type,get,set,{},{}});
    }
};
const VjFeedback& feedbackOrEmpty(const std::shared_ptr<const VjFeedback>& pointer){static const VjFeedback empty;return pointer?*pointer:empty;}
Value field(const std::map<std::string,Value>& data,const std::string& key,const std::string& type){
    auto it=data.find(key);return it==data.end()?detail::initial(type):it->second;
}
Value feedbackProperty(const VjFeedback& f,const std::string& member){
    if(member=="synchronized")return f.synchronized;
    if(member=="enabled")return f.enabled;
    if(member=="paused")return f.paused;
    if(member=="active")return f.active;
    if(member=="gain")return f.gain;
    if(member=="effectcount")return int64_t(f.effects.size());
    if(member=="forcevalid")return f.forceValid;
    if(member=="forcex")return f.x;
    if(member=="forcey")return f.y;
    if(member=="forcemagnitude")return f.magnitude;
    if(member=="forcedirection")return f.direction;
    return int64_t(0);
}
Value effectProperty(const VjEffect* effect,const std::string& member,const std::string& type){
    if(member=="exists")return effect!=nullptr;
    if(member=="playing")return effect&&effect->playing;
    if(member=="type")return effect?effect->type:int64_t(0);
    if(!effect)return detail::initial(type);
    return field(isConditionName(member)?effect->conditions[0]:effect->data,member,type);
}
}
void installVirtualJoy(Program& p){
    enumValues(p,"virtualjoyaxis",{"X","Y","Z","Rx","Ry","Rz","Slider","Dial","Wheel"});
    enumValues(p,"virtualjoypovtype",{"None","Discrete","Continuous"});
    installFfbEnums(p);
    Builder joy(p,"VirtualJoy");joy.cls.virtualJoyDefault=true;
    for(auto member:{"installed","available","attached","connected"})joy.prop(member,"boolean");
    for(auto member:{"status","driverversion","dllversion","lasterror"})joy.prop(member,"string");
    for(auto member:{"count","id","buttoncount","povcount"})joy.prop(member,"long");
    for(auto axis:axisNames)joy.prop(axis,"double",true);
    for(int i=1;i<=VirtualJoyButtons;++i)joy.prop("button"+std::to_string(i),"boolean",true);
    joy.prop("ffb","virtualjoyffb");
    joy.method("devices","long()");joy.method("refresh","");
    joy.method("devicestatus","string",{{"id","long"}});
    joy.method("attach","boolean",{{"id","long"}});
    for(auto member:{"detach","reset"})joy.method(member,"",{{"id","long"}},true,true);
    for(auto member:{"hasaxis","hasbutton","haspov"})joy.method(member,"boolean",{{"index","long"}});
    joy.method("povtype","long",{{"index","long"}});
    joy.method("setaxis","",{{"axis","long"},{"value","double"}});
    joy.method("setbutton","",{{"index","long"},{"value","boolean"}});
    joy.method("setpov","",{{"index","long"},{"angle","double"}});
    Builder ffb(p,"VirtualJoyFfb");
    for(auto member:{"supported","synchronized","enabled","paused","active","forcevalid"})ffb.prop(member,"boolean");
    for(auto member:{"gain","forcex","forcey","forcemagnitude","forcedirection"})ffb.prop(member,"double");
    ffb.prop("status","string");ffb.prop("effectcount","long");
    ffb.method("supports","boolean",{{"kind","long"}});
    ffb.method("effectid","long",{{"index","long"}});
    ffb.method("effect","virtualjoyeffect",{{"id","long"}});
    Builder effect(p,"VirtualJoyEffect");
    for(auto member:{"exists","playing"})effect.prop(member,"boolean");
    for(auto member:{"type","duration","period","attacktime","fadetime"})effect.prop(member,"long");
    for(auto member:{"magnitude","direction","phase","gain","offset","startmagnitude","endmagnitude","attacklevel","fadelevel"})effect.prop(member,"double");
    for(auto member:conditionNames)effect.prop(member,"double");
    effect.method("hasparameter","boolean",{{"name","string"}});
    effect.method("condition","virtualjoycondition",{{"axis","long"}});
    Builder condition(p,"VirtualJoyCondition");condition.prop("present","boolean");condition.prop("centeroffset","double");
    for(auto member:conditionNames)condition.prop(member,"double");
}

void VirtualJoyFeedbackModel::apply(const VjEvent& e){
    if(e.kind==VjEvent::Lost){state_.synchronized=false;state_.status="OutOfSync";return;}
    if(e.kind==VjEvent::Control){
        switch(e.code){
        case 1:state_.enabled=true;break;
        case 2:state_.enabled=false;break;
        case 3:for(auto& [id,effect]:state_.effects)effect.playing=false;break;
        case 4:state_={};state_.enabled=state_.synchronized=true;state_.status="Ready";pausedAt_={};complete_=true;break;
        case 5:if(!state_.paused){state_.paused=true;pausedAt_=e.at;}break;
        case 6:if(state_.paused){for(auto& [id,effect]:state_.effects)if(effect.playing)effect.since+=e.at-std::max(pausedAt_,effect.since);state_.paused=false;}break;
        default:complete_=false;break;
        }
        return;
    }
    if(e.kind==VjEvent::Gain){state_.gain=std::clamp(number(field(e.data,"gain","double")),0.0,1.0);return;}
    if(e.kind==VjEvent::Unsupported){complete_=false;return;}
    if(e.block<1||e.block>255){state_.synchronized=false;state_.status="OutOfSync";return;}
    if(e.kind==VjEvent::Free){state_.effects.erase(e.block);return;}
    auto& effect=state_.effects[e.block];
    if(e.kind==VjEvent::Solo)for(auto& [id,other]:state_.effects)other.playing=false;
    if(e.kind==VjEvent::Start||e.kind==VjEvent::Solo){effect.playing=true;effect.since=e.at;effect.loops=uint32_t(std::clamp(e.code,1,255));return;}
    if(e.kind==VjEvent::Stop){effect.playing=false;return;}
    if(e.kind==VjEvent::Effect)effect.type=e.code;
    if(e.kind==VjEvent::Condition&&e.code>=0&&e.code<2){for(auto& [key,value]:e.data)effect.conditions[size_t(e.code)][key]=value;return;}
    for(auto& [key,value]:e.data)effect.data[key]=value;
}
VjFeedback VirtualJoyFeedbackModel::snapshot(Clock::time_point at){
    VjFeedback result=state_;result.active=false;result.forceValid=result.synchronized&&complete_;
    result.x=result.y=result.magnitude=result.direction=0;
    if(!result.synchronized&&result.status=="NotAcquired")result.status="WaitingForReset";
    const auto t=state_.paused?std::min(at,pausedAt_):at;
    for(auto& [id,effect]:result.effects){
        if(effect.playing){
            auto duration=effect.data.find("duration");
            if(duration!=effect.data.end()){
                const auto ms=std::get<int64_t>(duration->second);
                if(ms>=0&&effect.loops!=255&&t>=effect.since&&t-effect.since>=std::chrono::milliseconds(ms*effect.loops)){
                    effect.playing=false;state_.effects.at(id).playing=false;
                }
            }
        }
        if(!effect.playing||!result.enabled||result.paused)continue;
        result.active=true;
        auto mag=effect.data.find("magnitude"),dir=effect.data.find("direction"),gain=effect.data.find("gain");
        if(effect.type!=1||mag==effect.data.end()||dir==effect.data.end()||gain==effect.data.end()||!effect.data.count("duration")){
            result.forceValid=false;continue;
        }
        if(auto envelope=effect.data.find("envelope");envelope!=effect.data.end()&&truth(envelope->second)){
            result.forceValid=false;continue;
        }
        const double theta=number(dir->second)*pi/180,amount=number(mag->second)*number(gain->second)*result.gain;
        result.x+=amount*std::sin(theta);result.y-=amount*std::cos(theta);
    }
    if(!result.forceValid){result.x=result.y=0;return result;}
    const double length=std::hypot(result.x,result.y);
    if(length<1e-12){result.x=result.y=0;return result;}
    if(length>1){result.x/=length;result.y/=length;}
    result.magnitude=std::min(length,1.0);
    result.direction=std::fmod(std::atan2(result.x,-result.y)*180/pi+360.0,360.0);
    return result;
}

Value Runtime::virtualJoyCall(const Routine& routine,const std::vector<Expression>& args,Location at,ArraySlotPtr* arrayResult,const ClassInstance& self){
    if(!self)throw Error(at,"Instancia VirtualJoy ausente.",ErrorCode::Uninitialized);
    if(worker_)throw Error(at,"VirtualJoy pertence ao Loop Principal.");
    tick(at);
    std::vector<Value> values;
    for(size_t i=0;i<routine.parameters.size();++i){const auto& p=routine.parameters[i];values.push_back(i<args.size()&&args[i]?detail::convert(evaluate(args[i]),p.type,at):p.defaultValue);}
    auto integer=[&](size_t index){return std::get<int64_t>(values.at(index));};
    auto text=[&](const std::string& s){return encodeString(s,program_.stringCode,at);};
    auto view=[&](const std::string& type){auto obj=std::make_shared<ClassObject>();obj->type=type;obj->initialized=true;obj->at=at;return obj;};
    const auto& name=routine.shortName;
    const bool getter=name.rfind("@get:",0)==0,setter=name.rfind("@set:",0)==0;
    const auto member=getter||setter?name.substr(5):name;
    if(self->type=="virtualjoycondition")return field(self->fields,member,routine.returnType);
    if(self->type=="virtualjoyeffect"){
        const auto& f=feedbackOrEmpty(self->virtualJoyFeedback);auto found=f.effects.find(int(self->nativeHandle));const auto* e=found==f.effects.end()?nullptr:&found->second;
        if(member=="hasparameter"){
            auto key=lower(stringToUtf8(std::get<StringValue>(values[0]),program_.stringCode,at));
            return e&&(isConditionName(key)?e->conditions[0].count(key):e->data.count(key));
        }
        if(member=="condition"){
            auto i=integer(0);auto result=view("virtualjoycondition");
            if(e&&i>=0&&i<2)result->fields=e->conditions[size_t(i)];
            result->fields["present"]=!result->fields.empty();return result;
        }
        return effectProperty(e,member,routine.returnType);
    }
    if(self->type=="virtualjoyffb"){
        const auto& f=feedbackOrEmpty(self->virtualJoyFeedback);
        if(member=="status")return text(f.status);
        if(member=="supported")return bool(self->nativeHandle&1);
        if(member=="supports"){auto i=integer(0);return i>0&&i<16&&bool(self->nativeHandle&(int64_t(1)<<i));}
        if(member=="effectid"){
            const auto i=integer(0);if(i<1||uint64_t(i)>f.effects.size())return int64_t(0);
            return int64_t(std::next(f.effects.begin(),i-1)->first);
        }
        if(member=="effect"){
            const auto id=integer(0);auto result=view("virtualjoyeffect");result->virtualJoyFeedback=self->virtualJoyFeedback;
            result->nativeHandle=id>=1&&id<=255?id:0;return result;
        }
        return feedbackProperty(f,member);
    }
    if(!self->virtualJoy)throw Error(at,"Instancia de VirtualJoy invalida.",ErrorCode::Internal);
    auto& binding=*self->virtualJoy;
    if(!virtualJoy_)virtualJoy_=std::make_shared<VirtualJoyState>();
    auto& runtime=*virtualJoy_;
    auto& inventory=runtime.inventory;
    if(member=="installed")return inventory.installed;
    if(member=="available")return inventory.available;
    if(member=="status")return text(inventory.status);
    if(member=="driverversion")return text(inventory.driverVersion);
    if(member=="dllversion")return text(inventory.dllVersion);
    if(member=="count")return int64_t(inventory.devices.size());
    if(member=="refresh"){runtime.refresh=true;if(initializing_)snapshotVirtualJoy(timerClock_);return int64_t(0);}
    if(member=="devicestatus"){
        auto id=integer(0);if(id<1||id>VirtualJoyIds)return text("Unknown");
        if(auto owner=runtime.owners.find(int(id));owner!=runtime.owners.end()&&!owner->second.expired())return text("Owned");
        auto item=inventory.devices.find(int(id));return text(item==inventory.devices.end()?(inventory.status=="Ready"?"Missing":"Unknown"):deviceStatus(item->second));
    }
    if(member=="devices"){
        if(arrayResult){
            VariableInfo definition;definition.type="long";definition.lower=1;definition.upper=int64_t(inventory.devices.size());definition.dynamic=true;definition.at=at;
            *arrayResult=makeArraySlot(definition);
            if(!inventory.devices.empty()){
                auto buffer=makeArray(definition);size_t i=0;
                for(const auto& device:inventory.devices)buffer->set(i++,int64_t(device.first),at);
                (*arrayResult)->buffer=std::move(buffer);
            }
        }
        return int64_t(0);
    }
    auto tryAttach=[&](int64_t id)->bool{
        if(id<1||id>VirtualJoyIds){binding.error="ID vJoy fora da faixa.";return false;}
        if(binding.id==id)return true;
        if(auto owner=runtime.owners.find(int(id));owner!=runtime.owners.end()&&!owner->second.expired()){
            binding.error="ID vJoy ja conectado a outra instancia.";return false;
        }
        auto service=program_.virtualJoyService;
        if(!service){binding.error="Servico vJoy indisponivel.";return false;}
        const auto deviceId=int(id);
        // Throttle failed retries per device, even when several script objects try the same ID.
        if(!initializing_){
            auto retry=runtime.retryAfter.find(deviceId);
            if(retry!=runtime.retryAfter.end()&&timerClock_<retry->second){
                if(binding.error.empty())binding.error="Aguardando nova tentativa de aquisicao vJoy.";
                return false;
            }
        }
        VjCaps caps;std::string error;
        const bool ok=streamIo([&]{return service->acquire(deviceId,caps,error);},at);
        if(!ok){
            binding.error=error.empty()?"Falha ao conectar vJoy.":std::move(error);
            runtime.retryAfter[deviceId]=timerClock_+std::chrono::milliseconds(250);
            if(initializing_)runtime.refresh=true;
            return false;
        }
        if(binding.id!=0&&binding.id!=deviceId)closeVirtualJoy(binding);
        runtime.retryAfter.erase(deviceId);
        if(!initializing_)runtime.refresh=true;
        binding.id=deviceId;binding.error.clear();binding.published={};binding.caps=caps;binding.feedback.reset();
        if(caps.ffb)binding.feedback=std::make_shared<const VjFeedback>(service->feedback(deviceId,timerClock_));
        runtime.owners[deviceId]=self->virtualJoy;
        return true;
    };
    if(member=="attach"){
        binding.autoAttach=false;
        return tryAttach(integer(0));
    }
    if(member=="detach"){
        binding.autoAttach=false;
    }else if(binding.isDefault&&binding.autoAttach&&binding.id==0){
        tryAttach(1);
    }
    if(member=="id")return int64_t(binding.id);
    if(member=="attached"||member=="connected")return binding.id!=0;
    if(member=="lasterror")return text(binding.error);
    if(member=="ffb"){
        auto result=view("virtualjoyffb");result->virtualJoyFeedback=binding.feedback;
        if(binding.id)result->nativeHandle=(binding.caps.effects.to_ulong()&~1UL)|unsigned(binding.caps.ffb);
        return result;
    }
    if(member=="buttoncount")return int64_t(binding.caps.buttons);
    if(member=="povcount")return int64_t(std::count_if(binding.caps.povs.begin(),binding.caps.povs.end(),[](VjPov mode){return mode!=VjPov::None;}));
    if(member=="hasaxis"){auto i=integer(0);return i>=0&&i<VirtualJoyAxes&&binding.caps.axes[size_t(i)];}
    if(member=="hasbutton"){auto i=integer(0);return i>=1&&i<=binding.caps.buttons;}
    if(member=="haspov"||member=="povtype"){
        auto i=integer(0);auto type=i>=1&&i<=VirtualJoyPovs?binding.caps.povs[size_t(i-1)]:VjPov::None;
        if(member=="haspov")return type!=VjPov::None;
        return int64_t(type);
    }
    if(member=="detach"||member=="reset"){
        const auto id=integer(0);
        if(id!=0&&id!=binding.id)throw Error(at,"ID nao vinculado a esta instancia VirtualJoy.");
        if(binding.id){
            if(initializing_){if(member=="detach")closeVirtualJoy(binding);}
            else stageVirtualJoy(outputKey(binding.id,member),true);
        }
        return int64_t(0);
    }
    auto axis=axisIndex(member);
    auto button=member.rfind("button",0)==0?suffixIndex(member,6):-1;
    if(getter){if(axis>=0)return binding.published.axes[size_t(axis)];if(button>=0)return binding.published.buttons[size_t(button)];}
    if(!setter&&member!="setaxis"&&member!="setbutton"&&member!="setpov")throw Error(at,"Membro VirtualJoy desconhecido: "+member,ErrorCode::Internal);
    if(!binding.id)throw Error(at,"VirtualJoy sem dispositivo conectado.",ErrorCode::BadHandle);
    if(initializing_)throw Error(at,"Saidas VirtualJoy so podem ser publicadas no Loop.");
    if(member=="setpov"){
        auto i=integer(0);if(i<1)throw Error(at,"Indice de POV requer base 1.",ErrorCode::Subscript);
        if(i>VirtualJoyPovs||binding.caps.povs[size_t(i-1)]==VjPov::None)return int64_t(0);
        const double value=number(values[1],at);
        if(value!=-1&&(!std::isfinite(value)||value<0||value>=360||(binding.caps.povs[size_t(i-1)]==VjPov::Discrete&&std::fmod(value,90.0)!=0)))throw Error(at,"Angulo de POV invalido.");
        stageVirtualJoy(outputKey(binding.id,"pov"+std::to_string(i)),value);return int64_t(0);
    }
    if(member=="setaxis"){
        auto i=integer(0);if(i<0||i>=VirtualJoyAxes)throw Error(at,"Eixo VirtualJoy invalido.");axis=int(i);
    }
    if(member=="setbutton"){
        auto i=integer(0);if(i<1)throw Error(at,"Indice de botao requer base 1.",ErrorCode::Subscript);
        if(i>binding.caps.buttons)return int64_t(0);
        button=int(i-1);
    }
    const auto& input=values[setter?0:1];
    if(axis>=0&&binding.caps.axes[size_t(axis)]){
        const double value=number(input,at);if(!std::isfinite(value)||value< -1||value>1)throw Error(at,"Valor de eixo VirtualJoy fora da faixa.");
        stageVirtualJoy(outputKey(binding.id,axisNames[size_t(axis)]),value);
    }
    if(button>=0&&button<binding.caps.buttons)stageVirtualJoy(outputKey(binding.id,"button"+std::to_string(button+1)),detail::strictBool(input,at));
    return int64_t(0);
}
void Runtime::stageVirtualJoy(std::string key,Value value){
    // Reset participates in the same instruction rollback as individual writes, in source order.
    auto store=[&](const std::string& k,Value v){
        auto prev=pending_.outputs.find(k);
        if(outputDepth_)outputUndo_.push_back({k,prev==pending_.outputs.end()?std::optional<Value>{}:std::optional<Value>{prev->second}});
        pending_.outputs[k]=std::move(v);
    };
    if(key.size()>=6&&key.substr(key.size()-6)==":reset"){
        const auto root=key.substr(0,key.size()-5);
        for(auto it=pending_.outputs.lower_bound(root);it!=pending_.outputs.end()&&it->first.rfind(root,0)==0;){
            if(it->first==root+"detach"){++it;continue;}
            if(outputDepth_)outputUndo_.push_back({it->first,it->second});
            it=pending_.outputs.erase(it);
        }
    }
    store(key,std::move(value));
}
void Runtime::extractVirtualJoyOutputs(){
    for(auto it=pending_.outputs.lower_bound(prefix);it!=pending_.outputs.end()&&it->first.rfind(prefix,0)==0;)
        pending_.virtualJoy.insert(pending_.outputs.extract(it++));
}
void Runtime::snapshotVirtualJoy(Clock::time_point at){
    if(!program_.usesVirtualJoy&&!virtualJoy_)return;
    if(!virtualJoy_)virtualJoy_=std::make_shared<VirtualJoyState>();
    auto service=program_.virtualJoyService;if(!service)return;
    if(virtualJoy_->refresh){
        const auto started=Clock::now();
        virtualJoy_->inventory=service->inventory();
        deadline_+=Clock::now()-started;
        virtualJoy_->refresh=false;
    }
    for(auto& [id,owner]:virtualJoy_->owners)if(auto binding=owner.lock()){
        VjFeedback state;
        if(binding->caps.ffb)state=service->feedback(id,at);
        else state.status="Unsupported";
        binding->feedback=std::make_shared<const VjFeedback>(std::move(state));
    }
}
void Runtime::closeVirtualJoy(VirtualJoyBinding& binding)noexcept{
    const int id=binding.id;if(!id)return;
    if(auto service=program_.virtualJoyService){
        try{std::string error;if(!service->publish(id,VjFrame{},error))binding.error=std::move(error);}catch(...){}
        service->release(id);
    }
    if(virtualJoy_){virtualJoy_->owners.erase(id);virtualJoy_->refresh=true;}
    binding.id=0;binding.caps={};binding.published={};binding.feedback.reset();
}
void Runtime::publishVirtualJoy(const CycleResult& result){
    if(!virtualJoy_||!program_.virtualJoyService)return;
    auto& owners=virtualJoy_->owners;
    std::vector<int> releasing;
    for(const auto& [id,weak]:owners)if(auto binding=weak.lock()){
        const auto root=outputKey(id,"");
        if(result.virtualJoy.count(root+"detach")){releasing.push_back(id);continue;}
        auto frame=result.virtualJoy.count(root+"reset")?VjFrame{}:binding->published;
        for(auto it=result.virtualJoy.lower_bound(root);it!=result.virtualJoy.end()&&it->first.rfind(root,0)==0;++it){
            const auto member=it->first.substr(root.size());
            if(auto axis=axisIndex(member);axis>=0)frame.axes[size_t(axis)]=std::get<double>(it->second);
            else if(member.rfind("button",0)==0)frame.buttons[size_t(suffixIndex(member,6))]=std::get<bool>(it->second);
            else if(member.rfind("pov",0)==0)frame.povs[size_t(suffixIndex(member,3))]=std::get<double>(it->second);
        }
        std::string error;
        if(program_.virtualJoyService->publish(id,frame,error))binding->published=frame;
        else{binding->error=error.empty()?"Falha de publicacao VirtualJoy.":std::move(error);releasing.push_back(id);}
    }
    for(auto id:releasing)if(auto binding=owners.at(id).lock()){
        auto error=binding->error;closeVirtualJoy(*binding);if(!error.empty())binding->error=std::move(error);
    }
}
void Runtime::snapshotVirtualJoyWatch(Properties& target,const std::string& name,const ClassInstance& self)const{
    if(!virtualJoy_)return;
    auto add=[&](const std::string& suffix,Value value){target[name+"."+suffix]=std::move(value);};
    auto text=[&](const std::string& s){return encodeString(s,program_.stringCode);};
    const auto& inventory=virtualJoy_->inventory;
    add("installed",inventory.installed);add("available",inventory.available);add("status",text(inventory.status));
    add("driverversion",text(inventory.driverVersion));add("dllversion",text(inventory.dllVersion));add("count",int64_t(inventory.devices.size()));
    const VirtualJoyBinding empty;const auto& b=self&&self->virtualJoy?*self->virtualJoy:empty;
    add("id",int64_t(b.id));add("attached",b.id!=0);add("lasterror",text(b.error));add("buttoncount",int64_t(b.caps.buttons));
    add("connected",b.id!=0);
    add("povcount",int64_t(std::count_if(b.caps.povs.begin(),b.caps.povs.end(),[](VjPov p){return p!=VjPov::None;})));
    for(size_t i=0;i<axisNames.size();++i)add(axisNames[i],b.published.axes[i]);
    for(int i=0;i<b.caps.buttons;++i)add("button"+std::to_string(i+1),bool(b.published.buttons[size_t(i)]));
    const auto& f=feedbackOrEmpty(b.feedback);
    add("ffb.status",text(f.status));add("ffb.supported",b.caps.ffb);
    for(auto member:{"synchronized","enabled","paused","active","gain","effectcount","forcevalid","forcex","forcey","forcemagnitude","forcedirection"})add(std::string("ffb.")+member,feedbackProperty(f,member));
    for(const auto& [id,effect]:f.effects){
        const auto root="ffb.effect("+std::to_string(id)+").";
        add(root+"exists",true);add(root+"type",effect.type);add(root+"playing",effect.playing);
        for(const auto& [key,value]:effect.data)if(key!="envelope")add(root+key,value);
        for(auto member:conditionNames)if(auto it=effect.conditions[0].find(member);it!=effect.conditions[0].end())add(root+member,it->second);
        for(int i=0;i<2;++i){
            const auto croot=root+"condition("+std::to_string(i)+").";
            add(croot+"present",!effect.conditions[size_t(i)].empty());
            for(const auto& [key,value]:effect.conditions[size_t(i)])add(croot+key,value);
        }
    }
}
}
