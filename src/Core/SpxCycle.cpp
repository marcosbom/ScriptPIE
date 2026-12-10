#include "Script.h"
#include "Temporal.h"

#include <algorithm>
#include <cstddef>
#include <exception>

namespace pie {
struct SpxRuntimeData {
    explicit SpxRuntimeData(size_t count):sessions(count){}
    struct Session {
        int64_t cookie=0;
        bool started=false;
        std::map<int64_t,PieSpxButton> buttons;
    };
    enum class Frame { Idle, Capturing, Ready };
    std::vector<Session> sessions;
    Frame frame=Frame::Idle;
    bool initialization=false,paused=false;
    uint64_t frameNumber=0,checkpoint=0,cycle=0;
    const std::atomic_bool* cancel=nullptr;
    std::exception_ptr checkpointFailure;
};

namespace {
std::string buttonName(size_t provider,int64_t id){
    return "@spx:"+std::to_string(provider)+":"+std::to_string(id);
}
struct HookContext {
    std::map<int64_t,PieSpxButton>* buttons;
    const std::atomic_bool* cancel;
    const NativeServices* services;
    int32_t error=0;
};
int32_t addButton(void* pointer,const PieSpxButton* sample) noexcept {
    auto& context=*static_cast<HookContext*>(pointer);
    if(context.error)return context.error;
    if(!sample||sample->id<=0||sample->presses<0||sample->releases<0||sample->down>1||
       sample->has_held_ns>1||(!sample->down&&sample->has_held_ns))
        return context.error=int32_t(ErrorCode::InvalidArgument);
    if(context.buttons->size()>=8192)return context.error=int32_t(ErrorCode::ResourceLimit);
    try{
        if(!context.buttons->emplace(sample->id,*sample).second)
            return context.error=int32_t(ErrorCode::InvalidArgument);
    }catch(...){return context.error=int32_t(ErrorCode::ResourceLimit);}
    return 0;
}
int32_t cancellation(void* pointer) noexcept {
    const auto* cancel=static_cast<HookContext*>(pointer)->cancel;
    return cancel&&cancel->load()?1:0;
}
void* findService(void* pointer,const char* name) noexcept {
    const auto& services=static_cast<HookContext*>(pointer)->services->providerService;
    try{return name&&services?services(name):nullptr;}
    catch(...){return nullptr;}
}
}

void Runtime::spxEvent(size_t index,uint32_t phase,uint64_t token){
    auto& session=spx_->sessions.at(index);
    const auto& definition=program_.spxProviders.at(index);
    const bool capture=phase==PIE_SPX_CAPTURE;
    const bool cleanup=phase==PIE_SPX_ABORT||phase==PIE_SPX_STOP||phase==PIE_SPX_ROLLBACK||phase==PIE_SPX_ACCEPT;
    HookContext context{capture?&session.buttons:nullptr,cleanup?nullptr:spx_->cancel,&program_.nativeServices};
    const auto size=definition.hostServices?sizeof(PieSpxCycleEvent):offsetof(PieSpxCycleEvent,service);
    const PieSpxCycleEvent event{uint32_t(size),PIE_SPX_CYCLE_ABI,phase,
        spx_->initialization?uint32_t(PIE_SPX_INITIALIZATION):0u,spx_->cycle,token,&context,
        capture?&addButton:nullptr,&cancellation,definition.hostServices&&phase==PIE_SPX_START?&findService:nullptr};
    try{
        const auto call=program_.nativeServices.cycleProvider(definition.binary,definition.entry,session.cookie,event,definition.at);
        const auto status=call?call:context.error;
        if(status)throw Error(definition.at,"Provider SPX "+definition.entry+": fase "+std::to_string(phase)+
            ", erro "+std::to_string(status)+".",status>0?static_cast<ErrorCode>(status):ErrorCode::DeviceIo);
    }catch(...){
        if((phase==PIE_SPX_ACCEPT||phase==PIE_SPX_ROLLBACK)&&!spx_->checkpointFailure)
            spx_->checkpointFailure=std::current_exception();
        throw;
    }
}

void Runtime::startSpxFrame(bool initialization,const std::atomic_bool* cancelled){
    if(program_.spxProviders.empty())return;
    if(!program_.nativeServices.cycleProvider)
        throw Error(program_.spxProviders.front().at,"Backend nao suporta Provider SPX.");
    if(!spx_)spx_=std::make_shared<SpxRuntimeData>(program_.spxProviders.size());
    abortSpxFrame();
    spx_->initialization=initialization;
    spx_->cycle=debugCycle_;
    spx_->cancel=cancelled;
    ++spx_->frameNumber;
    SpxFrameGuard guard{*this};
    for(size_t i=0;i<spx_->sessions.size();++i){
        auto& session=spx_->sessions[i];
        if(!session.started){spxEvent(i,PIE_SPX_START);session.started=true;}
        session.buttons.clear();
    }
    spx_->frame=SpxRuntimeData::Frame::Capturing;
    for(size_t i=0;i<spx_->sessions.size();++i)spxEvent(i,PIE_SPX_CAPTURE);
    guard.complete=true;
}

void Runtime::ensureSpxFrame(bool initialization,const std::atomic_bool* cancelled){
    if(!spx_||spx_->frame!=SpxRuntimeData::Frame::Capturing||spx_->initialization!=initialization)
        startSpxFrame(initialization,cancelled);
}

InputFrame Runtime::captureCycleInput(const std::function<InputFrame()>& capture,
                                     const std::atomic_bool* cancelled,bool initialization){
    SpxFrameGuard guard{*this};
    startSpxFrame(initialization,cancelled);
    auto frame=capture();
    guard.complete=true;
    return frame;
}

void Runtime::addSpxInputs(InputFrame& frame)const{
    if(!spx_)return;
    for(size_t i=0;i<spx_->sessions.size();++i){
        for(const auto& [id,button]:spx_->sessions[i].buttons){
            const auto key=buttonName(i,id);
            ButtonSample sample;
            sample.down=button.down!=0;
            sample.presses=button.presses;
            sample.releases=button.releases;
            sample.generation=button.generation;
            if(button.has_held_ns){
                const auto available=std::chrono::duration_cast<std::chrono::nanoseconds>(frame.at.time_since_epoch()).count();
                const auto held=std::min(button.held_ns,uint64_t(std::max<int64_t>(0,available)));
                sample.downSince=frame.at-std::chrono::duration_cast<InputClock::duration>(std::chrono::nanoseconds(held));
            }
            frame.buttons.emplace(key,std::move(sample));
        }
    }
}

void Runtime::beginCycleTemporal(InputFrame& frame){
    addSpxInputs(frame);
    temporal_->begin(frame,program_.temporalInputs);
    temporal_->setFps(fps_);
    inputs_=&temporal_->values();
}

void Runtime::prepareSpxOutputs(){
    if(!spx_)return;
    if(spx_->checkpointFailure)std::rethrow_exception(spx_->checkpointFailure);
    for(size_t i=0;i<spx_->sessions.size();++i){
        if(spx_->cancel&&spx_->cancel->load())throw Error({},"Execucao interrompida.",ErrorCode::Cancelled);
        spxEvent(i,PIE_SPX_AFTER_TIMERS);
    }
    spx_->frame=SpxRuntimeData::Frame::Ready;
    pending_.spxFrame=spx_->frameNumber;
}

void Runtime::publishCycle(const CycleResult& result,const std::function<void(const Properties&)>& publish,
                           bool initialization){
    if(result.spxFrame&&(!spx_||spx_->frame!=SpxRuntimeData::Frame::Ready||
       result.spxFrame!=spx_->frameNumber||initialization!=spx_->initialization))
        throw Error({},"Lote de saidas SPX fora do ciclo.",ErrorCode::Internal);
    SpxFrameGuard guard{*this};
    if(spx_&&spx_->cancel&&spx_->cancel->load())return;
    if(!initialization){
        publish(result.outputs);
        publishVirtualJoy(result);
    }
    publishFfb(result);
    publishKeyboardBlock(result);
    if(result.spxFrame){
        for(size_t i=0;i<spx_->sessions.size();++i){
            if(spx_->cancel&&spx_->cancel->load())return;
            spxEvent(i,PIE_SPX_PUBLISH);
        }
        spx_->frame=SpxRuntimeData::Frame::Idle;
        spx_->cancel=nullptr;
    }
    guard.complete=true;
}

void Runtime::setSpxPaused(bool paused){
    if(!spx_||spx_->paused==paused)return;
    for(size_t i=0;i<spx_->sessions.size();++i)
        if(spx_->sessions[i].started)spxEvent(i,paused?PIE_SPX_PAUSE:PIE_SPX_RESUME);
    spx_->paused=paused;
}

void Runtime::abortSpxFrame() noexcept {
    if(!spx_)return;
    spx_->cancel=nullptr;
    if(spx_->frame==SpxRuntimeData::Frame::Idle)return;
    spx_->frame=SpxRuntimeData::Frame::Idle;
    for(size_t i=spx_->sessions.size();i>0;--i)
        if(spx_->sessions[i-1].started)try{spxEvent(i-1,PIE_SPX_ABORT);}catch(...){}
}

void Runtime::stopSpx() noexcept {
    if(!spx_)return;
    for(size_t i=spx_->sessions.size();i>0;--i)
        if(spx_->sessions[i-1].started)try{spxEvent(i-1,PIE_SPX_STOP);}catch(...){}
    spx_.reset();
}

int64_t Runtime::spxSession(size_t provider,Location at)const{
    if(worker_||!spx_||!spx_->sessions.at(provider).started)
        throw Error(at,"Provider SPX requer uma sessao do Loop Principal.",ErrorCode::Uninitialized);
    return spx_->sessions[provider].cookie;
}

void Runtime::OutputGuard::checkpointSpx(size_t provider){
    if(!runtime.spx_||runtime.spx_->frame!=SpxRuntimeData::Frame::Capturing)return;
    if(std::find(spxMarked.begin(),spxMarked.end(),provider)!=spxMarked.end())return;
    if(parent)parent->checkpointSpx(provider);
    if(!spxCheckpoint)spxCheckpoint=++runtime.spx_->checkpoint;
    spxMarked.push_back(provider);
    try{runtime.spxEvent(provider,PIE_SPX_CHECKPOINT,spxCheckpoint);}
    catch(...){spxMarked.pop_back();throw;}
}

Value Runtime::spxTemporalQuery(const ClassInstance& object,const ClassProperty& property,
                               const std::string& function,double duration,Location at){
    const auto& key=program_.routines.at(property.spxButton);
    const auto provider=size_t(key.spxProvider);
    const auto cookie=spxSession(provider,at);
    std::vector<NativeArgument> args{{"long",false,false,cookie},{"long",false,false,object->nativeHandle}};
    NativeOutcome outcome;
    const auto id=std::get<int64_t>(program_.nativeServices.call(key,args,program_.stringCode,at,outcome));
    return temporal_->queryDynamic(function,buttonName(provider,id),duration,at);
}
}
