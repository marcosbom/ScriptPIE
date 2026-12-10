#include "Script.h"
#include "BinaryStorage.h"
#include "Collections.h"
#include "Debug.h"
#include "ControlFlow.h"
#include "ValueOps.h"
#include "Symbols.h"
#include "StringEncoding.h"
#include <set>

namespace pie {
bool errorProperty(const std::string& name){
    static const std::set<std::string> names{"err.number","err.description","err.line","err.column","err.document","err.source","err.lastdllerror"};return names.count(name)>0;
}
void Runtime::captureError(const Error& error){error_.number=int(error.code);error_.description=error.what();error_.where=error.where;error_.source=error.source;}
Value Runtime::readError(const std::string& name,Location at)const{
    if(name=="err.lastdllerror")return lastDllError_;
    if(name=="err.number")return int64_t(error_.number);
    if(name=="err.description")return encodeString(error_.description,program_.stringCode,at);
    if(name=="err.source")return encodeString(error_.source,program_.stringCode,at);
    if(name=="err.line")return int64_t(error_.where.line);
    if(name=="err.column")return int64_t(error_.where.column);
    if(name=="err.document")return int64_t(error_.where.document);
    throw Error(at,"Propriedade Err desconhecida: "+name);
}
Runtime::OutputGuard::OutputGuard(Runtime& owner):runtime(owner),mark(owner.outputUndo_.size()),fps(owner.pending_.fps),stagedBudget(owner.pendingBudget_),savedFfb(owner.saveFfbWorking()),savedKeyboardBlock(owner.saveKeyboardBlock()),savedKeyboardBlockDirty(owner.keyboardBlockDirty_),parent(owner.outputGuard_){
    ++runtime.outputDepth_;
    runtime.outputGuard_=this;
}
Runtime::OutputGuard::~OutputGuard(){
    if(!committed){runtime.rollbackOutputs(mark);runtime.pending_.fps=fps;runtime.pendingBudget_=stagedBudget;runtime.restoreFfbWorking(savedFfb);runtime.restoreKeyboardBlock(savedKeyboardBlock,savedKeyboardBlockDirty);}
    if(--runtime.outputDepth_==0)runtime.outputUndo_.clear();
    runtime.outputGuard_=parent;
    for(auto it=spxMarked.rbegin();it!=spxMarked.rend();++it)
        try{runtime.spxEvent(*it,committed?PIE_SPX_ACCEPT:PIE_SPX_ROLLBACK,spxCheckpoint);}catch(...){}
}
void Runtime::rollbackOutputs(size_t mark){
    while(outputUndo_.size()>mark){auto& undo=outputUndo_.back();if(undo.previous)pending_.outputs[undo.name]=std::move(*undo.previous);else pending_.outputs.erase(undo.name);outputUndo_.pop_back();}
}
Runtime::Flow Runtime::execute(const Code& code){
    struct ForState {int64_t end=0,step=1;};
    std::map<int,ForState> loops,savedLoops;
    struct EachState {Array buffer;size_t index=0;};std::map<int,EachState> each,savedEach;
    struct WithState {std::string name,type;};
    std::map<int,WithState> withBindings,savedWithBindings;
    auto releaseWith=[&](const WithState& state){
        const bool isObject=program_.classes.count(state.type)>0||detail::objectType(state.type)||bool(detail::collectionType(state.type));
        if(!isObject)return;
        try{assign(state.name,initialValue(state.type),{},true);sweepObjects();}catch(...){}
    };
    auto clearWithMap=[&](std::map<int,WithState>& map){
        while(!map.empty()){
            auto last=std::prev(map.end());auto state=std::move(last->second);map.erase(last);
            releaseWith(state);
        }
    };
    struct WithCleanup {
        std::function<void()> run;
        ~WithCleanup(){if(run)run();}
    } withCleanup{[&]{clearWithMap(withBindings);clearWithMap(savedWithBindings);}};
    enum class Handler {None,Next,Label};
    Handler handler=Handler::None;size_t handlerTarget=0,pc=0,fault=0,following=0;bool active=false;
    while(pc<code.instructions.size()){
        const auto& instruction=code.instructions[pc];const auto& s=instruction.statement;
        if(debugHook_&&!debugSuppress_)if(auto at=debugLocation(instruction))debugVisit(*at);
        for(auto it=loops.begin();it!=loops.end();)if(std::find(instruction.path.begin(),instruction.path.end(),it->first)==instruction.path.end())it=loops.erase(it);else ++it;
        for(auto it=each.begin();it!=each.end();)if(std::find(instruction.path.begin(),instruction.path.end(),it->first)==instruction.path.end())it=each.erase(it);else ++it;
        for(auto it=withBindings.begin();it!=withBindings.end();){
            if(std::find(instruction.path.begin(),instruction.path.end(),it->first)==instruction.path.end()){auto state=std::move(it->second);it=withBindings.erase(it);releaseWith(state);}
            else ++it;
        }
        try{
            OutputGuard outputs(*this);tick(s.at);
            switch(instruction.op){
            case Instruction::Jump:pc=instruction.target;break;
            case Instruction::IfTest:pc=truth(evaluate(s.expression),s.at)?pc+1:instruction.target;break;
            case Instruction::WhileTest:pc=truth(evaluate(s.expression),s.at)?pc+1:instruction.target;break;
            case Instruction::DoTest:
                if(instruction.region==1)pc=(truth(evaluate(s.expression),s.expression->at)!=s.until)?instruction.target:pc+1;
                else pc=(!s.expression||s.postTest||(truth(evaluate(s.expression),s.expression->at)!=s.until))?pc+1:instruction.target;
                break;
            case Instruction::ForInit:{
                assign(s.name,evaluate(s.expression),s.at);
                auto end=std::get<int64_t>(detail::convert(evaluate(s.limit),"long",s.at));
                auto step=s.step?std::get<int64_t>(detail::convert(evaluate(s.step),"long",s.at)):1;
                if(!step)throw Error(s.at,"STEP nao pode ser zero.");
                loops[instruction.region]={end,step};++pc;break;
            }
            case Instruction::ForTest:{
                auto found=loops.find(instruction.region);if(found==loops.end())throw Error(s.at,"Estado de For ausente.",ErrorCode::Internal);
                auto current=std::get<int64_t>(read(s.name,s.at));const auto& state=found->second;
                pc=(state.step>0?current>state.end:current<state.end)?instruction.target:pc+1;break;
            }
            case Instruction::ForNext:{
                auto found=loops.find(instruction.region);if(found==loops.end())throw Error(s.at,"Estado de Next ausente.",ErrorCode::Internal);
                auto current=std::get<int64_t>(read(s.name,s.at));assign(s.name,detail::binary("+",current,found->second.step,s.at),s.at);pc=instruction.target;break;
            }
            case Instruction::EachInit:{
                if(frames_.empty()&&!values_.count(s.name))assign(s.name,initialValue(program_.variables.at(s.name),s.at),s.at);
                auto slot=arraySlot(s.expression,s.at);each[instruction.region]={slot->buffer?borrowArray(slot,s.at):Array{},0};++pc;break;
            }
            case Instruction::EachTest:{
                auto found=each.find(instruction.region);if(found==each.end())throw Error(s.at,"Estado de For Each ausente.",ErrorCode::Internal);auto& state=found->second;
                if(!state.buffer||state.index>=state.buffer->size())pc=instruction.target;
                else{assign(s.name,state.buffer->get(state.index,s.at),s.at);++pc;}break;
            }
            case Instruction::EachNext:{auto found=each.find(instruction.region);if(found==each.end())throw Error(s.at,"Estado de Next Each ausente.",ErrorCode::Internal);++found->second.index;pc=instruction.target;break;}
            case Instruction::SelectTest:{
                auto selected=evaluate(s.expression);size_t destination=instruction.target;
                for(size_t i=0;i<s.branches.size();++i){
                    const auto& branch=s.branches[i];debugVisit(branch.at);tick(branch.at);bool matches=branch.otherwise;
                    for(const auto& condition:branch.conditions){
                        tick(condition.at);auto first=evaluate(condition.first);
                        if(condition.last)matches=truth(detail::binary(">=",selected,first,condition.at),condition.at)&&truth(detail::binary("<=",selected,evaluate(condition.last),condition.at),condition.at);
                        else matches=truth(detail::binary(condition.operation,selected,first,condition.at),condition.at);
                        if(matches)break;
                    }
                    if(matches){destination=instruction.cases[i];break;}
                }
                pc=destination;break;
            }
            case Instruction::WithBind:
                withBindings[instruction.region]={s.name,s.type};++pc;break;
            case Instruction::Simple:
                switch(s.kind){
                case Statement::Constant:case Statement::Label:++pc;break;
                case Statement::Declare:
                    ++debugSuppress_;try{declare(s);}catch(...){--debugSuppress_;throw;}--debugSuppress_;
                    ++pc;break;
                case Statement::Increment:{
                    auto destination=reference(s.target);if(!destination.exists())throw Error(s.at,"Incremento requer variavel numerica.");
                    const auto delta=std::get<int64_t>(evaluate(s.expression));
                    auto value=detail::binary(delta<0?"-":"+",destination.get(),Value(int64_t(1)),s.at,64,false,
                        detail::wrappingInteger(destination.type)?destination.type:std::string());destination.set(std::move(value),s.at);++pc;break;
                }
                case Statement::Assign:
                    if(s.compound){compoundAssign(s);++pc;break;}
                    if(assignTimerCallback(s)||assignThreadCallback(s)){++pc;break;}
                    if(s.target&&s.target->kind==Expr::CollectionItem)assignCollection(s.target,s.expression);
                    else if(s.isArray)assignArray(s.name,s.expression,s.at);
                    else if(s.target&&s.target->kind==Expr::StringIndex)assignStringIndex(s.target,s.expression,s.at);
                    else if(s.target&&(s.target->kind==Expr::Index||s.target->kind==Expr::Member||s.target->kind==Expr::Element)){auto destination=reference(s.target);auto value=evaluate(s.expression);destination.set(std::move(value),s.at);}
                    else assign(s.name,evaluate(s.expression),s.at,s.objectAssignment);
                    ++pc;break;
                case Statement::Resize:resizeArray(s);++pc;break;
                case Statement::Invoke:evaluate(s.expression);++pc;break;
                case Statement::Print:{
                    if(pending_.logs.size()>=200)throw Error(s.at,"Limite de mensagens por ciclo excedido.",ErrorCode::ResourceLimit);
                    auto value=evaluate(s.expression);pending_.logs.push_back(display(value));++pc;break;
                }
                case Statement::Return:
                    if(s.expression){
                        const auto& routine=*frames_.back()->routine;
                        if(routine.arrayResult.array)assignArray(routine.name,s.expression,s.at);else assign(routine.name,evaluate(s.expression),s.at);
                    }
                    sweepObjects();outputs.committed=true;return Flow::Return;
                case Statement::ExitRoutine:outputs.committed=true;return Flow::Return;
                case Statement::GoTo:pc=instruction.target;break;
                case Statement::OnError:
                    handler=s.type=="goto"?Handler::Label:s.type=="next"?Handler::Next:Handler::None;handlerTarget=instruction.target;error_={};++pc;break;
                case Statement::ClearError:error_={};++pc;break;
                case Statement::Resume:{
                    if(!active)throw Error(s.at,"Resume sem erro ativo.",ErrorCode::ResumeWithoutError);
                    size_t destination=s.type=="next"?following:s.type=="label"?instruction.target:fault;
                    if(s.type=="label"&&!detail::containsScope(code.instructions[destination].path,code.instructions[fault].path))throw Error(s.at,"Resume nao pode entrar em outro ramo ou bloco de controle.");
                    loops=std::move(savedLoops);each=std::move(savedEach);withBindings=std::move(savedWithBindings);active=false;error_={};pc=destination;break;
                }
                default:throw Error(s.at,"Instrucao estruturada nao reduzida.",ErrorCode::Internal);
                }
                break;
            }
            sweepObjects();outputs.committed=true;
        }catch(const Error& original){
            try{sweepObjects();}catch(...){}
            Error failure=original;
            if(failure.source.empty()){
                const auto* scope=frames_.empty()?nullptr:frames_.back()->routine;
                failure.source=!scope?"Loop Principal":scope->definitionOwner.empty()?detail::displayRoutineKey(scope->name):detail::displayRoutineKey(scope->definitionOwner)+"."+scope->shortName;
            }
            if(failure.source==Program::Initialization)failure.source="Inicialização";
            captureError(failure);
            if(!failure.recoverable()||active||handler==Handler::None)throw failure;
            if(handler==Handler::Next){pc=instruction.next;continue;}
            fault=pc;following=instruction.next;savedLoops=loops;savedEach=each;savedWithBindings=std::move(withBindings);withBindings.clear();active=true;loops.clear();each.clear();pc=handlerTarget;
        }
    }
    return Flow::Continue;
}
}
