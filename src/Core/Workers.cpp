#include "Workers.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include "Hid.h"
#include "Serial.h"
#include "Timer.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace pie {
namespace {
constexpr size_t MaxMessages=64,MaxQueueBytes=1024*1024;
constexpr unsigned MaxActiveWorkers=16;
std::atomic_uint activeWorkers{0};
struct Mailbox {
    std::deque<StringValue> queue;
    size_t bytes=0;
    bool put(const StringValue& value){
        if(queue.size()>=MaxMessages||value.size()>MaxQueueBytes-bytes)return false;
        queue.push_back(StringValue::bytes(value.str(),value.code()));bytes+=value.size();return true;
    }
};
}
struct WorkerState {
    enum class State {Running,Completed,Failed,Killed};
    std::mutex mutex;
    std::condition_variable changed;
    Mailbox inbox,outbox;
    bool cancel=false;
    std::atomic_bool kill{false};
    std::atomic_bool pauseRequested{false};
    bool paused=false;
    State state=State::Running;
    int64_t result=0;
    std::string failure;
};
namespace detail {
bool workerMethod(std::string_view name){return name=="worker.receive"||name=="worker.reply";}
bool workerEntryShape(const Program& p,const Routine* r){
    if(!r||r->external||!r->function||p.classes.count(r->owner)||!r->definitionOwner.empty()||
       r->returnType!="long"||r->arrayResult.array||r->parameters.size()!=1)return false;
    const auto& param=r->parameters.front();
    return !param.byRef&&!param.optional&&!param.array&&param.type=="long";
}
void validateWorkers(Program& p){
    for(const auto& [name,routine]:p.routines){
        if(!routine.workerUse)continue;
        if(!p.workerEntries.count(name))
            throw Error(*routine.workerUse,"Worker requer que a Function seja vinculada por Thread.Execute = AddressOf.");
        if(routine.ordinaryInvocation)
            throw Error(*routine.ordinaryInvocation,"A Function "+name+" usa Worker e so pode ser executada por Thread.Execute.");
    }
    if(p.workerEntries.empty())return;
    std::vector<const Routine*> stack;
    std::set<const Routine*> visited;
    auto push=[&](const Routine* r){if(r&&visited.insert(r).second)stack.push_back(r);};
    for(const auto& name:p.workerEntries)push(&p.routines.at(name));
    while(!stack.empty()){
        const auto* scope=stack.back();stack.pop_back();
        if(auto cls=p.classes.find(scope->owner);cls!=p.classes.end()&&cls->second.spxFactory.empty())throw Error(scope->at,"Worker nao chama metodos de classes do projeto nesta versao.");
        auto nameCheck=[&](const std::string& name,Location at){
            if(name.empty())return;
            const auto root=name.substr(0,name.find('.'));
            if(root=="clipboard")throw Error(at,"Clipboard so pode ser usado no runtime do Loop Principal.");
            if(root=="windows")throw Error(at,"Windows so pode ser usado no runtime do Loop Principal.");
            if(root=="controls")throw Error(at,"Controls so pode ser usado no runtime do Loop Principal.");
            if(root=="processes")throw Error(at,"Processes so pode ser usado no runtime do Loop Principal.");
            if(root=="process"||symbolType(p,scope,root)=="process")throw Error(at,"Process so pode ser usado no runtime do Loop Principal.");
            if(symbolType(p,scope,root)=="wiimote")throw Error(at,"Wiimote so pode ser usado no runtime do Loop Principal.");
            std::string owner,member;
            if(name=="timer"||timerMember(name,p,scope,owner,member))
                throw Error(at,"Timer so pode ser usado no runtime do Loop Principal.");
            if(name=="thread"||threadMember(name,p,scope,owner,member))
                throw Error(at,"Objeto Thread so pode ser usado no runtime do Loop Principal.");
            if(localName(scope,root))return;
            if(p.variables.count(root)||p.arrays.count(root)||p.inputs.count(name)||p.outputTypes.count(name)||root=="system")
                throw Error(at,"Worker nao acessa variavel externa ou dispositivo: "+name);
        };
        std::function<void(const Expression&)> walk=[&](const Expression& e){
            if(!e)return;
            switch(e->kind){
            case Expr::AddressOf:throw Error(e->at,"AddressOf nao pode ser executado dentro de worker.");
            case Expr::NewObject:
                if(auto cls=p.classes.find(e->text);cls!=p.classes.end()&&cls->second.spxFactory.empty())throw Error(e->at,"Worker ainda nao cria classes do projeto.");
                if(e->text=="serial"||e->text=="hid"||e->text=="timer"||e->text=="thread"||e->text=="process"||e->text=="gui")throw Error(e->at,"Servico do host nao disponivel em worker: "+e->text);
                break;
            case Expr::Index:case Expr::StringIndex:case Expr::CollectionItem:case Expr::CollectionMember:
                nameCheck(e->text,e->at);break;
            case Expr::ArrayCall:case Expr::Call:case Expr::Name:{
                if(e->text=="gui"||e->text.rfind("gui.",0)==0||e->text=="dialog"||e->text.rfind("dialog.",0)==0)throw Error(e->at,"Servico do host nao disponivel em worker: "+e->text);
                nameCheck(e->text,e->at);
                auto bound=bindRoutine(p,scope,e->text);
                if(e->expansion)push(e->expansion.get());
                else if(bound.routine&&(e->kind!=Expr::Name||symbolType(p,scope,e->text).empty()))push(bound.routine);
                else if(e->text=="serial"||e->text.rfind("serial.",0)==0||
                        e->text=="hid"||e->text.rfind("hid.",0)==0||
                        (e->text.find('.')!=std::string::npos&&(symbolType(p,scope,e->text.substr(0,e->text.rfind('.')))=="serial"||
                         symbolType(p,scope,e->text.substr(0,e->text.rfind('.')))=="hid")))
                    throw Error(e->at,"Servico do host nao disponivel em worker: "+e->text);
                break;
            }
            default:break;
            }
            for(const auto& child:e->args)walk(child);
        };
        for(const auto& instruction:scope->code.instructions){
            const auto& s=instruction.statement;
            if(s.kind==Statement::Assign||s.kind==Statement::For||s.kind==Statement::ForEach||s.kind==Statement::Resize||s.kind==Statement::Increment)nameCheck(s.name,s.at);
            walk(s.target);walk(s.expression);walk(s.limit);walk(s.step);
            for(const auto& b:s.branches)for(const auto& c:b.conditions){walk(c.first);walk(c.last);}
        }
    }
}
}
namespace {
using WorkerClock=std::chrono::steady_clock;
using State=WorkerState::State;

enum class Request {Pause,Resume,Cancel,Stop};
bool requestWorker(const std::shared_ptr<WorkerState>& state,Request request){
    if(!state)return false;
    std::lock_guard lock(state->mutex);
    if(state->state!=State::Running)return false;
    switch(request){
    case Request::Pause:
        if(state->cancel||state->kill)return false;
        state->pauseRequested=true;break;
    case Request::Resume:
        state->pauseRequested=false;break;
    case Request::Cancel:
        if(state->kill)return false;
        state->cancel=true;state->pauseRequested=false;break;
    case Request::Stop:
        state->kill=true;state->pauseRequested=false;break;
    }
    state->changed.notify_all();return true;
}
// Called with the mailbox mutex held. The acknowledgement and the wait share
// that lock, so a confirmed pause cannot consume another message.
WorkerClock::duration waitWhilePaused(WorkerState& state,std::unique_lock<std::mutex>& lock){
    if(!state.pauseRequested||state.kill||state.cancel)return {};
    state.paused=true;
    const auto begin=WorkerClock::now();
    state.changed.wait(lock,[&]{return !state.pauseRequested||state.kill||state.cancel;});
    state.paused=false;
    return WorkerClock::now()-begin;
}
const char* statusText(const WorkerState& state){
    if(state.state==State::Killed)return "Stopped";
    if(state.state==State::Completed)return "Completed";
    if(state.state==State::Failed)return "Failed";
    if(state.kill)return "Stopping";
    if(state.cancel)return "Cancelling";
    if(state.pauseRequested)return state.paused?"Paused":"Pausing";
    return "Running";
}
bool postWorker(WorkerState& state,const StringValue& body){
    std::lock_guard lock(state.mutex);
    if(state.state!=State::Running||state.cancel||state.kill||!state.inbox.put(body))return false;
    state.changed.notify_all();return true;
}
}

bool threadMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member){
    const auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return owner=="thread"||detail::symbolType(program,scope,owner)=="thread";
}
const char* threadProperty(std::string_view member){
    if(member=="value"||member=="lastreturn")return "long";
    if(member=="status"||member=="error")return "string";
    return nullptr;
}
const char* threadMethod(std::string_view member){
    if(member=="post"||member=="poll")return "boolean";
    if(member=="start"||member=="pause"||member=="resume"||member=="stop"||member=="cancel")return "void";
    return nullptr;
}
ThreadObject::~ThreadObject(){requestWorker(run,Request::Stop);}
Value ThreadObject::get(std::string_view member,StringCode code,Location at)const{
    if(member=="value")return value;
    if(member=="lastreturn"){
        if(!run)return int64_t(0);
        std::lock_guard lock(run->mutex);return run->state==State::Completed?run->result:int64_t(0);
    }
    std::string text;
    if(member=="status"){
        if(!run)text="Idle";
        else{std::lock_guard lock(run->mutex);text=statusText(*run);}
    }else if(member=="error"){
        if(run){std::lock_guard lock(run->mutex);text=run->failure;}
    }else throw Error(at,"Propriedade Thread nao legivel: "+std::string(member));
    return encodeString(text,code,at);
}

void Runtime::interruptWorkers()noexcept{
    for(const auto& entry:threadObjects_)if(auto object=entry.lock())requestWorker(object->run,Request::Stop);
}
void Runtime::workerCheckpoint(Location at,bool forceTimeCheck){
    const auto interrupted=[&]{if(worker_->kill)throw Error(at,"Worker interrompido.",ErrorCode::Cancelled);};
    interrupted();
    if(worker_->pauseRequested){
        std::unique_lock lock(worker_->mutex);
        deadline_+=waitWhilePaused(*worker_,lock);
        interrupted();
    }
    if(++budget_>50000||((forceTimeCheck||(budget_&127)==0)&&WorkerClock::now()>deadline_)){
        std::unique_lock lock(worker_->mutex);
        worker_->changed.wait_for(lock,std::chrono::milliseconds(1),[&]{return worker_->kill.load()||worker_->pauseRequested.load();});
        waitWhilePaused(*worker_,lock);
        interrupted();
        budget_=0;deadline_=WorkerClock::now()+std::chrono::milliseconds(15);
    }
}
StringValue Runtime::workerMessage(const Expression& argument,Location at){
    auto text=std::get<StringValue>(detail::convert(evaluate(argument),"string",at));
    return text.transport()?encodeString(text.str(),program_.stringCode,at):text;
}
Value Runtime::receiveWorker(WorkerState& state,const Expression& argument,int64_t ms,bool inside,Location at){
    auto target=reference(argument);
    if(!target.exists()||target.type!="string")throw Error(argument->at,"Recepcao requer String gravavel.",ErrorCode::TypeMismatch);
    std::optional<StringValue> payload;
    const auto started=WorkerClock::now();
    {
        std::unique_lock lock(state.mutex);
        auto& mailbox=inside?state.inbox:state.outbox;
        if(inside){
            auto until=started+std::chrono::milliseconds(ms);
            const auto wake=[&]{return !mailbox.queue.empty()||state.cancel||state.kill||state.pauseRequested;};
            for(;;){
                until+=waitWhilePaused(state,lock);
                if(!mailbox.queue.empty()||state.cancel||state.kill||!ms||WorkerClock::now()>=until)break;
                state.changed.wait_until(lock,until,wake);
            }
        }
        if((!inside||(!state.cancel&&!state.kill))&&!mailbox.queue.empty()){
            payload=std::move(mailbox.queue.front());mailbox.bytes-=payload->size();mailbox.queue.pop_front();
        }
    }
    if(inside)deadline_+=WorkerClock::now()-started;
    tick(at);
    if(!payload)return false;
    target.set(std::move(*payload),at);return true;
}
std::shared_ptr<WorkerState> Runtime::startWorker(const std::string& entry,int64_t argument,Location at){
    if(finishingObjects_)throw Error(at,"Nao se pode iniciar worker durante o encerramento.");
    if(!program_.workerEntries.count(entry))throw Error(at,"Entrada de worker invalida.",ErrorCode::Internal);
    if(!workerProgram_){
        auto result=std::make_shared<Program>();
        result->scoped=program_.scoped;result->stringCode=program_.stringCode;
        result->routines=program_.routines;result->types=program_.types;result->enums=program_.enums;result->modules=program_.modules;result->classes=program_.classes;
        result->constants=program_.constants;result->publicNames=program_.publicNames;result->routineConstants=program_.routineConstants;
        result->dateServices=program_.dateServices;result->textServices=program_.textServices;
        result->udpServices=program_.udpServices;
        result->filesAppPath=program_.filesAppPath;result->filesLocalPath=program_.filesLocalPath;
        result->nativeServices.independent=program_.nativeServices.independent;
        workerProgram_=std::move(result);
    }
    auto state=std::make_shared<WorkerState>();auto plan=workerProgram_;
    if(activeWorkers.fetch_add(1)>=MaxActiveWorkers){--activeWorkers;throw Error(at,"Limite de 16 workers em execucao.",ErrorCode::BadHandle);}
    try{
        // An outstanding native call must not hold up the main Runtime's shutdown.
        std::thread([state,plan,entry,argument,at]{
            State final=State::Completed;int64_t result=0;std::string failure;
            try{
                Program independent=*plan;
                if(auto create=independent.nativeServices.independent)create(independent.nativeServices);
                Runtime runtime(std::move(independent));runtime.worker_=state;
                static const Properties noInputs;
                runtime.inputs_=&noInputs;runtime.deadline_=WorkerClock::now()+std::chrono::milliseconds(15);
                const auto& routine=runtime.program_.routines.at(entry);
                auto literal=std::make_shared<Expr>();literal->at=at;literal->value=argument;
                result=std::get<int64_t>(runtime.invokeRoutine(routine,{literal},at,nullptr,{}));
                runtime.finishObjects();
            }catch(const std::exception& error){final=State::Failed;failure=error.what();}
            catch(...){final=State::Failed;failure="Erro interno no worker.";}
            {
                std::lock_guard lock(state->mutex);
                state->state=state->kill?State::Killed:final;
                state->result=result;if(state->state==State::Failed)state->failure=std::move(failure);
                state->inbox={};--activeWorkers;
            }
            state->changed.notify_all();
        }).detach();
    }catch(...){--activeWorkers;throw Error(at,"Nao foi possivel iniciar worker.",ErrorCode::DeviceIo);}
    return state;
}
bool Runtime::workerCancelled(Location at){
    if(!worker_)throw Error(at,"Worker indisponivel neste runtime.",ErrorCode::BadHandle);
    std::lock_guard lock(worker_->mutex);return worker_->cancel;
}
Value Runtime::workerCall(const std::string& name,const std::vector<Expression>& args,Location at){
    if(!worker_)throw Error(at,"Worker indisponivel neste runtime.",ErrorCode::BadHandle);
    if(name=="worker.receive"){
        int64_t ms=0;
        if(args.size()==2&&args[1]){
            auto value=evaluate(args[1]);
            if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
                throw Error(args[1]->at,"Worker.Receive requer timeout inteiro.",ErrorCode::TypeMismatch);
            ms=std::get<int64_t>(detail::convert(std::move(value),"long",args[1]->at));
        }
        if(ms<0||ms>60000)throw Error(at,"Timeout de Worker.Receive deve estar entre 0 e 60000 ms.");
        return receiveWorker(*worker_,args[0],ms,true,at);
    }
    if(name!="worker.reply")throw Error(at,"Metodo Worker desconhecido: "+name,ErrorCode::Internal);
    auto body=workerMessage(args[0],at);std::lock_guard lock(worker_->mutex);
    return !worker_->kill&&worker_->outbox.put(body);
}
ThreadInstance Runtime::newThread(Location at){
    if(worker_)throw Error(at,"Objeto Thread so pode ser usado no runtime do Loop Principal.",ErrorCode::BadHandle);
    threadObjects_.erase(std::remove_if(threadObjects_.begin(),threadObjects_.end(),[](const auto& item){return item.expired();}),threadObjects_.end());
    if(threadObjects_.size()>=64)throw Error(at,"Limite de 64 instancias Thread.",ErrorCode::ResourceLimit);
    auto object=std::make_shared<ThreadObject>();threadObjects_.push_back(object);return object;
}
ThreadInstance Runtime::threadObject(const std::string& owner,Location at){
    if(worker_)throw Error(at,"Objeto Thread so pode ser usado no runtime do Loop Principal.",ErrorCode::BadHandle);
    if(owner=="thread"){if(!thread_)thread_=newThread(at);return thread_;}
    auto value=read(owner,at);
    if(auto thread=std::get_if<ThreadInstance>(&value);thread&&*thread)return *thread;
    throw Error(at,"Instancia Thread ainda nao inicializada: "+owner,ErrorCode::Uninitialized);
}
Value Runtime::threadGet(const std::string& owner,const std::string& part,Location at){
    return threadObject(owner,at)->get(part,program_.stringCode,at);
}
void Runtime::threadSet(const std::string& owner,const std::string& part,const Value& value,Location at){
    if(part!="value")throw Error(at,"Propriedade Thread nao gravavel: "+part);
    if(!std::holds_alternative<int64_t>(value)&&!std::holds_alternative<uint64_t>(value))
        throw Error(at,"Thread.Value requer Long.",ErrorCode::TypeMismatch);
    threadObject(owner,at)->value=std::get<int64_t>(detail::convert(value,"long",at));
}
bool Runtime::assignThreadCallback(const Statement& statement){
    const auto& name=statement.name;
    if(name.size()<9||name.compare(name.size()-8,8,".execute")!=0)return false;
    auto scope=frames_.empty()?nullptr:frames_.back()->routine;
    std::string owner,member;
    if(!threadMember(name,program_,scope,owner,member))return false;
    auto object=threadObject(owner,statement.at);
    const auto& expression=statement.expression;
    object->entry=expression->kind==Expr::AddressOf?expression->text:std::string();
    object->entryAt=expression->at;
    return true;
}
Value Runtime::threadCall(const std::string& owner,const std::string& part,const std::vector<Expression>& arguments,Location at){
    auto object=threadObject(owner,at);
    auto run=object->run;
    if(part=="start"){
        if(run){std::lock_guard lock(run->mutex);if(run->state==State::Running)return int64_t(0);}
        if(object->entry.empty())throw Error(at,"Configure Thread.Execute antes de chamar Start.",ErrorCode::BadHandle);
        object->run=startWorker(object->entry,object->value,object->entryAt);
    }else if(part=="pause")requestWorker(run,Request::Pause);
    else if(part=="resume")requestWorker(run,Request::Resume);
    else if(part=="stop")requestWorker(run,Request::Stop);
    else if(part=="cancel")requestWorker(run,Request::Cancel);
    else if(part=="post"){
        auto body=workerMessage(arguments.at(0),at);return run&&postWorker(*run,body);
    }else if(part=="poll")return run?receiveWorker(*run,arguments.at(0),0,false,at):Value(false);
    else throw Error(at,"Metodo Thread desconhecido: "+part);
    return int64_t(0);
}
}
