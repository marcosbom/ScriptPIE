#include "Debug.h"
#include "Symbols.h"
#include <algorithm>
namespace pie {
std::optional<Location> debugLocation(const Instruction& instruction){
    const auto& statement=instruction.statement;
    if(instruction.op==Instruction::ForTest||instruction.op==Instruction::EachTest||instruction.op==Instruction::WithBind)return {};
    if(instruction.op==Instruction::Simple&&!instruction.debugAt&&(statement.kind==Statement::Declare||statement.kind==Statement::Constant||statement.kind==Statement::Label))return {};
    if(instruction.op==Instruction::Jump&&!instruction.debugAt&&statement.kind!=Statement::ExitLoop)return {};
    return instruction.debugAt.value_or(statement.at);
}
std::vector<Location> debugLocations(const Program& program){
    std::vector<Location> result;
    std::set<const Routine*> visited;
    std::function<void(const Code&)> code;
    std::function<void(const Expression&)> expression=[&](const Expression& e){
        if(!e)return;
        for(const auto& argument:e->args)expression(argument);
        if(e->expansion&&visited.insert(e->expansion.get()).second)code(e->expansion->code);
    };
    code=[&](const Code& body){for(const auto& instruction:body.instructions){
        if(auto at=debugLocation(instruction))result.push_back(*at);
        const auto& s=instruction.statement;
        expression(s.expression);expression(s.target);expression(s.limit);expression(s.step);
        if(instruction.op==Instruction::SelectTest)for(const auto& branch:s.branches){
            result.push_back(branch.at);
            for(const auto& c:branch.conditions){expression(c.first);expression(c.last);}
        }
    }};
    code(program.code);for(const auto& entry:program.routines)if(!entry.second.external)code(entry.second.code);
    std::sort(result.begin(),result.end(),[](Location a,Location b){return a.document!=b.document?a.document<b.document:a.line!=b.line?a.line<b.line:a.column<b.column;});
    result.erase(std::unique(result.begin(),result.end(),[](Location a,Location b){return a.document==b.document&&a.line==b.line&&a.column==b.column;}),result.end());return result;
}
void Runtime::debugVisit(Location at){
    if(!debugHook_||debugSuppress_)return;
    DebugPoint point;point.at=at;point.cycle=debugCycle_;point.sequence=++debugSequence_;point.depth=frames_.size()-(initializing_&&!frames_.empty()?1:0);
    point.initializing=initializing_;
    point.routine=frames_.empty()?"Loop Principal":detail::displayRoutineKey(frames_.back()->routine->name);
    if(!frames_.empty()&&!frames_.back()->routine->definitionOwner.empty()){
        const auto& def=*frames_.back()->routine;point.routine=detail::displayRoutineKey(def.definitionOwner)+"."+def.shortName;
    }
    if(point.routine==Program::Initialization)point.routine="Inicialização";
    auto begin=std::chrono::steady_clock::now();
    try{debugHook_(*this,point);deadline_+=std::chrono::steady_clock::now()-begin;}
    catch(...){deadline_+=std::chrono::steady_clock::now()-begin;throw;}
    if(cancelled_&&cancelled_->load())throw Error(at,"Execucao interrompida.",ErrorCode::Cancelled);
}
}
