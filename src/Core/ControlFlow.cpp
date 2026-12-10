#include "ControlFlow.h"
namespace pie::detail {
namespace {
class Lowerer {
    Code code;
    bool stepDeclarations_=false;
    int nextRegion=0;
    struct Loop {Statement::Kind kind;std::vector<size_t> exits;};
    std::vector<Loop> loops;
    size_t emit(Instruction::Op op,const Statement& statement,const std::vector<int>& path,int region=0){
        Instruction instruction;instruction.op=op;instruction.statement=statement;instruction.statement.body.clear();instruction.statement.alternative.clear();
        instruction.statement.elseIfs.clear();
        for(auto& branch:instruction.statement.branches)branch.body.clear();
        instruction.path=path;instruction.region=region;instruction.next=code.instructions.size()+1;
        code.instructions.push_back(std::move(instruction));return code.instructions.size()-1;
    }
    std::vector<int> child(std::vector<int> path){path.push_back(++nextRegion);return path;}
    void block(const std::vector<Statement>& statements,const std::vector<int>& path){
        for(const auto& statement:statements){
            if(statement.kind==Statement::If){
                std::vector<std::pair<size_t,size_t>> branches;
                auto conditional=[&](Location at,const Expression& condition,const std::vector<Statement>& body){
                    Statement header;header.kind=Statement::If;header.at=at;header.expression=condition;
                    auto test=emit(Instruction::IfTest,header,path);
                    block(body,child(path));
                    auto jump=emit(Instruction::Jump,header,path);
                    code.instructions[test].target=code.instructions.size();
                    branches.emplace_back(test,jump);
                };
                conditional(statement.at,statement.expression,statement.body);
                for(const auto& branch:statement.elseIfs)conditional(branch.at,branch.condition,branch.body);
                block(statement.alternative,child(path));
                // A failed condition under On Error Resume Next skips the entire If.
                auto end=code.instructions.size();
                for(auto [test,jump]:branches)code.instructions[test].next=code.instructions[jump].target=end;
            }else if(statement.kind==Statement::While||statement.kind==Statement::Do){
                auto inner=child(path);size_t start=code.instructions.size();
                auto test=emit(statement.kind==Statement::While?Instruction::WhileTest:Instruction::DoTest,statement,path);
                loops.push_back({statement.kind,{}});block(statement.body,inner);
                auto repeat=emit(statement.kind==Statement::Do&&statement.postTest?Instruction::DoTest:Instruction::Jump,statement,inner,1);
                code.instructions[repeat].debugAt=statement.endAt;
                code.instructions[repeat].target=start;code.instructions[repeat].next=code.instructions.size();
                code.instructions[test].target=code.instructions[test].next=code.instructions.size();
                for(auto exit:loops.back().exits)code.instructions[exit].target=code.instructions.size();
                loops.pop_back();
            }else if(statement.kind==Statement::For||statement.kind==Statement::ForEach){
                auto inner=child(path);int region=inner.back();auto init=emit(statement.kind==Statement::ForEach?Instruction::EachInit:Instruction::ForInit,statement,path,region);
                auto test=emit(statement.kind==Statement::ForEach?Instruction::EachTest:Instruction::ForTest,statement,inner,region);loops.push_back({statement.kind,{}});block(statement.body,inner);
                auto repeat=emit(statement.kind==Statement::ForEach?Instruction::EachNext:Instruction::ForNext,statement,inner,region);code.instructions[repeat].target=test;
                code.instructions[repeat].debugAt=statement.endAt;
                size_t end=code.instructions.size();code.instructions[init].next=end;code.instructions[test].target=code.instructions[test].next=end;code.instructions[repeat].next=end;
                for(auto exit:loops.back().exits)code.instructions[exit].target=end;
                loops.pop_back();
            }else if(statement.kind==Statement::Select){
                auto select=emit(Instruction::SelectTest,statement,path);std::vector<size_t> ends;
                for(const auto& branch:statement.branches){
                    code.instructions[select].cases.push_back(code.instructions.size());block(branch.body,child(path));ends.push_back(emit(Instruction::Jump,statement,path));
                }
                auto end=code.instructions.size();code.instructions[select].target=code.instructions[select].next=end;
                for(auto jump:ends)code.instructions[jump].target=end;
            }else if(statement.kind==Statement::With){
                auto inner=child(path);int region=inner.back();
                size_t setupStart=code.instructions.size();block(statement.alternative,path);size_t setupEnd=code.instructions.size();
                if(!statement.name.empty())emit(Instruction::WithBind,statement,inner,region);
                block(statement.body,inner);
                size_t end=code.instructions.size();
                for(size_t i=setupStart;i<setupEnd;++i)code.instructions[i].next=end;
            }else if(statement.kind==Statement::ExitLoop){
                auto jump=emit(Instruction::Jump,statement,path);auto target=statement.name=="do"?Statement::Do:Statement::For;
                auto loop=loops.rbegin();while(loop!=loops.rend()&&loop->kind!=target&&!(target==Statement::For&&loop->kind==Statement::ForEach))++loop;
                if(loop==loops.rend())throw Error(statement.at,"Saida de laco sem alvo.",ErrorCode::Internal);
                loop->exits.push_back(jump);
            }else{
                auto index=emit(Instruction::Simple,statement,path);
                if(stepDeclarations_&&statement.kind==Statement::Declare&&statement.expression)code.instructions[index].debugAt=statement.at;
                if(statement.kind==Statement::Label&&!code.labels.emplace(statement.name,index).second)throw Error(statement.at,"Rotulo duplicado na mesma rotina: "+statement.name);
            }
        }
    }
public:
    explicit Lowerer(bool stepDeclarations):stepDeclarations_(stepDeclarations){}
    Code build(const std::vector<Statement>& statements){
        block(statements,{});
        for(auto& instruction:code.instructions){
            const auto& statement=instruction.statement;
            if(instruction.op!=Instruction::Simple)continue;
            if(statement.kind!=Statement::GoTo&&!(statement.kind==Statement::OnError&&statement.type=="goto")&&!(statement.kind==Statement::Resume&&statement.type=="label"))continue;
            auto found=code.labels.find(statement.name);
            if(found==code.labels.end())throw Error(statement.at,"Rotulo inexistente nesta rotina: "+statement.name);
            instruction.target=found->second;const auto& destination=code.instructions[found->second].path;
            if(statement.kind==Statement::GoTo&&!containsScope(destination,instruction.path))throw Error(statement.at,"GoTo nao pode entrar em outro ramo ou bloco de controle.");
            if(statement.kind==Statement::OnError&&!destination.empty())throw Error(statement.at,"O rotulo de On Error deve estar no nivel principal da rotina.");
        }
        return std::move(code);
    }
};
}
void lowerProgram(Program& program){
    program.code=Lowerer(program.scoped).build(program.statements);
    for(auto& [name,routine]:program.routines)routine.code=Lowerer(program.scoped).build(routine.body);
}
void expandLocalDefinitions(Program& program){
    std::map<std::string,std::shared_ptr<const Routine>> expanded;
    std::set<std::string> visiting;
    std::function<void(const Code&)> expandCode;
    std::function<std::shared_ptr<const Routine>(const std::string&,Location)> expandDefinition;
    // Each call site carries an inline block. Immutable instructions may be shared;
    // its arguments and local storage belong to the particular execution of that site.
    std::function<void(const Expression&)> attach=[&](const Expression& expression){
        if(!expression||expression->expansion)return;
        for(const auto& argument:expression->args)attach(argument);
        if(!expression->definitionKey.empty()){
            const auto key=expression->definitionKey;
            expression->expansion=expandDefinition(key,expression->at);
            expression->definitionKey.clear();
        }
    };
    expandCode=[&](const Code& code){
        for(const auto& instruction:code.instructions){
            const auto& s=instruction.statement;
            attach(s.expression);attach(s.target);attach(s.limit);attach(s.step);
            for(const auto& branch:s.branches)for(const auto& condition:branch.conditions){attach(condition.first);attach(condition.last);}
        }
    };
    expandDefinition=[&](const std::string& key,Location at)->std::shared_ptr<const Routine>{
        if(auto hit=expanded.find(key);hit!=expanded.end())return hit->second;
        if(!visiting.insert(key).second)throw Error(at,"Expansao recursiva de #DefSub/#DefFunc: "+program.routines.at(key).shortName);
        auto& definition=program.routines.at(key);
        expandCode(definition.code);
        visiting.erase(key);
        definition.body.clear();
        auto result=std::make_shared<const Routine>(std::move(definition));
        expanded.emplace(key,result);
        return result;
    };
    // Capture keys before moving their templates. Check unused definitions for cycles too.
    std::vector<std::pair<std::string,Location>> definitions;
    for(const auto& [key,routine]:program.routines)if(!routine.definitionOwner.empty())definitions.emplace_back(key,routine.at);
    for(const auto& [key,at]:definitions)expandDefinition(key,at);
    expandCode(program.code);
    for(auto& [key,routine]:program.routines)expandCode(routine.code);
    for(const auto& [key,at]:definitions)program.routines.erase(key);
    for(auto& [key,routine]:program.routines)routine.localDefinitions.clear();
}
}
