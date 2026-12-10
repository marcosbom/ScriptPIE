#pragma once
#include "Script.h"
#include "BinaryStorage.h"

namespace pie::detail {
inline std::string privateRoutineKey(int document,const std::string& name){return "@file"+std::to_string(document)+":"+name;}
inline std::string privateClassKey(int document,const std::string& name){return "@class"+std::to_string(document)+":"+name;}
inline bool privateClass(const std::string& type){return type.rfind("@class",0)==0;}
inline std::string moduleVariableKey(const std::string& owner,int document,const std::string& name){
    return "@var:"+(owner.empty()?std::to_string(document):owner)+":"+name;
}
inline bool filePrivate(const Routine& routine){return routine.owner.empty()&&!routine.memberPublic&&routine.definitionOwner.empty();}
inline std::string displayRoutineKey(const std::string& key){
    return key.rfind("@file",0)==0?key.substr(key.find(':')+1):key;
}
inline bool functionResultName(const Routine* scope,const std::string& name){
    return scope&&scope->function&&(scope->name==name||scope->shortName==name);
}
inline bool localName(const Routine* scope,const std::string& name){
    if(!scope)return false;
    if((scope->function&&(scope->name==name||scope->shortName==name))||scope->locals.count(name)||scope->constants.count(name))return true;
    for(const auto& parameter:scope->parameters)if(parameter.name==name)return true;
    return false;
}
inline bool visibleGlobal(const Program& program,const Routine* scope,const std::string& name){
    const auto module=program.moduleVariables.find(name);
    if(module!=program.moduleVariables.end())return !scope||scope->at.document<3||scope->at.document==module->second.at.document;
    if(scope&&scope->at.document>=3&&(program.variables.count(name)||program.arrays.count(name)))return false;
    if(!program.scoped||program.publicNames.count(name))return true;
    const bool routineConstant=program.routineConstants.count(name)>0;
    return scope?(scope->at.document==1||scope->at.document>=3)&&routineConstant:!routineConstant;
}
inline const ConstantInfo* moduleConstant(const Program& p,const Routine* scope,const std::string& name){
    auto dot=name.find('.');
    auto owner=dot==std::string::npos?(scope?scope->owner:std::string()):name.substr(0,dot);
    auto group=p.modules.find(owner);if(group==p.modules.end())return nullptr;
    auto member=dot==std::string::npos?name:name.substr(dot+1);auto found=group->second.constants.find(member);
    if(found==group->second.constants.end()||(!found->second&&(!scope||scope->owner!=owner)))return nullptr;
    return &p.constants.at(owner+"."+member);
}
struct EnumBinding {const EnumInfo* group=nullptr;const ConstantInfo* value=nullptr;};
inline EnumBinding enumConstant(const Program& p,const Routine* scope,const std::string& name){
    auto dot=name.rfind('.');if(dot==std::string::npos)return {};
    auto root=name.substr(0,dot);auto found=p.enums.end();
    if(scope&&!scope->owner.empty())found=p.enums.find(scope->owner+"."+root);
    if(found==p.enums.end())found=p.enums.find(root);
    if(found==p.enums.end())return {};
    const auto& group=found->second;
    if(!group.visible&&(!scope||scope->owner!=group.owner))return {&group,nullptr};
    auto member=p.constants.find(found->first+name.substr(dot));
    return {&group,member!=p.constants.end()&&member->second.enumGroup==found->first?&member->second:nullptr};
}
inline const ConstantInfo* constantInfo(const Program& program,const Routine* scope,const std::string& name){
    if(scope){auto found=scope->constants.find(name);if(found!=scope->constants.end())return &found->second;if(localName(scope,name))return nullptr;}
    if(auto member=enumConstant(program,scope,name);member.group)return member.value;
    if(auto found=moduleConstant(program,scope,name))return found;
    if(auto dot=name.find('.');dot!=std::string::npos&&program.modules.count(name.substr(0,dot)))return nullptr;
    if(!visibleGlobal(program,scope,name))return nullptr;
    auto found=program.constants.find(name);return found==program.constants.end()?nullptr:&found->second;
}
inline std::string symbolType(const Program&,const Routine*,const std::string&);
struct ObjectMember {const ClassField* field=nullptr;std::string object,className,tail;bool allowed=false;};
struct PropertyBinding {const ClassProperty* property=nullptr;std::string object;const Routine* getter=nullptr;const Routine* setter=nullptr;const Routine* objectSetter=nullptr;};
struct ClassAccess {ObjectMember field;PropertyBinding property;};
inline ClassAccess classAccess(const Program& p,const Routine* scope,const std::string& name,std::string type={}){
    const auto dot=name.find('.');
    size_t start=0;
    if(type.empty()&&dot==std::string::npos){
        if(!scope||scope->owner.empty()||localName(scope,name)||name=="this")return {};
        type=scope->owner;
    }else if(type.empty()){
        type=symbolType(p,scope,name.substr(0,dot));start=dot+1;
    }
    bool readable=true;
    for(;;){
        auto owner=p.classes.find(type);if(owner==p.classes.end())return {};
        const auto end=name.find('.',start);const auto member=name.substr(start,end-start);
        const auto receiver=start?name.substr(0,start-1):std::string("this");
        const bool sameClass=scope&&scope->owner==type;
        auto property=owner->second.properties.find(member);
        if(property!=owner->second.properties.end()){
            const auto& info=property->second;
            auto access=[&](const std::string& key)->const Routine*{
                auto found=p.routines.find(key);
                return readable&&found!=p.routines.end()&&(sameClass||found->second.memberPublic)?&found->second:nullptr;
            };
            if(end==std::string::npos)return {{},{&info,receiver,access(info.get),access(info.let),access(info.set)}};
            readable=bool(access(info.get));type=info.type;
        }else{
            const ClassField* field=nullptr;
            for(const auto& candidate:owner->second.fields)if(candidate.name==member){field=&candidate;break;}
            if(!field)return {};
            readable=readable&&(field->visible||sameClass);
            if(end==std::string::npos||!p.classes.count(field->type)){
                return {{field,receiver,type,end==std::string::npos?std::string():name.substr(end+1),readable},{}};
            }
            type=field->type;
        }
        start=end+1;
    }
}
inline ObjectMember objectMember(const Program& p,const Routine* scope,const std::string& name){return classAccess(p,scope,name).field;}
inline PropertyBinding objectProperty(const Program& p,const Routine* scope,const std::string& name){return classAccess(p,scope,name).property;}
inline bool receiverAccessible(const Program& p,const Routine* scope,const std::string& name){
    auto binding=classAccess(p,scope,name);
    return (!binding.field.field||binding.field.allowed)&&(!binding.property.property||binding.property.getter);
}
inline std::string symbolType(const Program& program,const Routine* scope,const std::string& name){
    if(name=="this"&&scope&&program.classes.count(scope->owner))return scope->owner;
    auto binding=classAccess(program,scope,name);
    if(binding.property.property)return binding.property.property->type;
    if(const auto& member=binding.field;member.field){
        if(member.tail.empty())return member.field->type;
        FieldPath field;if(binaryField(program,member.field->type,member.tail,field))return field.type+(field.array?"()":"");
        return {};
    }
    auto dot=name.find('.');if(dot!=std::string::npos){
        auto root=symbolType(program,scope,name.substr(0,dot));FieldPath field;
        if(binaryField(program,root,name.substr(dot+1),field))return field.type+(field.array?"()":"");
    }
    if(scope){
        if(scope->function&&(name==scope->name||name==scope->shortName))return scope->returnType+(scope->arrayResult.array?"()":"");
        auto local=scope->locals.find(name);if(local!=scope->locals.end())return local->second.type+(local->second.array?"()":"");
        auto constant=scope->constants.find(name);if(constant!=scope->constants.end())return constant->second.type;
        for(const auto& parameter:scope->parameters)if(parameter.name==name)return parameter.type+(parameter.array?"()":"");
    }
    if(auto member=enumConstant(program,scope,name);member.group)return member.value?member.value->type:std::string();
    if(auto constant=moduleConstant(program,scope,name))return constant->type;
    if(auto dot=name.find('.');dot!=std::string::npos&&program.modules.count(name.substr(0,dot)))return {};
    if(auto cls=program.classes.find(name);cls!=program.classes.end()&&cls->second.hasDefaultInstance())return name;
    if(!visibleGlobal(program,scope,name))return {};
    auto variable=program.variables.find(name);if(variable!=program.variables.end())return variable->second;
    auto array=program.arrays.find(name);if(array!=program.arrays.end())return array->second.type+"()";
    auto constant=program.constants.find(name);return constant==program.constants.end()?std::string():constant->second.type;
}
inline const Routine* localDefinition(const Program& p,const Routine* scope,const std::string& name){
    if(!scope)return nullptr;
    const auto* parent=scope;
    if(!scope->definitionOwner.empty()){
        auto it=p.routines.find(scope->definitionOwner);if(it==p.routines.end())return nullptr;
        parent=&it->second;
        // Parameters and locals of the definition can hide a sibling declaration.
        if(name!=scope->shortName&&localName(scope,name))return nullptr;
    }
    auto found=parent->localDefinitions.find(name);
    if(found==parent->localDefinitions.end())return nullptr;
    auto definition=p.routines.find(found->second);
    return definition==p.routines.end()?nullptr:&definition->second;
}
struct RoutineBinding {const Routine* routine=nullptr;std::string receiver;bool allowed=false;};
inline RoutineBinding bindRoutine(const Program& p,const Routine* scope,const std::string& name){
    if(auto definition=localDefinition(p,scope,name))return {definition,{},true};
    const auto dot=name.rfind('.');
    std::string key=name,receiver;
    if(dot!=std::string::npos){
        auto root=name.substr(0,dot);const auto type=root=="this"&&scope?scope->owner:symbolType(p,scope,root);
        if(p.classes.count(type)){receiver=root;key=type+name.substr(dot);}
    }else if(scope&&!scope->owner.empty()&&!localName(scope,name)){
        auto qualified=scope->owner+"."+name;
        if(p.routines.count(qualified)){key=std::move(qualified);if(p.classes.count(scope->owner))receiver="this";}
    }
    if(dot==std::string::npos&&key==name&&scope&&name.find('@')==std::string::npos){
        auto local=p.routines.find(privateRoutineKey(scope->at.document,name));
        if(local!=p.routines.end())return {&local->second,{},true};
    }
    auto found=p.routines.find(key);if(found==p.routines.end())return {};
    const auto& routine=found->second;
    const bool classMember=p.classes.count(routine.owner)>0;
    const bool access=(!classMember||(!receiver.empty()&&receiverAccessible(p,scope,receiver)&&routine.shortName!="initialize"&&routine.shortName!="terminate"))&&
        (filePrivate(routine)?scope&&scope->at.document==routine.at.document:
         routine.owner.empty()||routine.memberPublic||(scope&&scope->owner==routine.owner));
    return {&routine,std::move(receiver),access};
}
inline std::string arrayType(const Program& program,const Routine* scope,const std::string& name){
    auto type=symbolType(program,scope,name);
    return type.size()>2&&type.substr(type.size()-2)=="()"?type.substr(0,type.size()-2):std::string();
}
inline std::string storageType(const Expression& expression,const Program& program,const Routine* scope){
    if(!expression)return {};
    if(expression->kind==Expr::Name&&objectProperty(program,scope,expression->text).property)return {};
    if(expression->kind==Expr::Call&&(expression->explicitCall||(functionResultName(scope,expression->text)&&scope->arrayResult.array)))return {};
    if(expression->kind==Expr::Name||expression->kind==Expr::Call){auto type=symbolType(program,scope,expression->text);if(expression->kind==Expr::Call&&!expression->args.empty()&&type.size()>2&&type.substr(type.size()-2)=="()")type.resize(type.size()-2);return type;}
    if(expression->kind==Expr::Index)return arrayType(program,scope,expression->text);
    if(expression->kind==Expr::Member){FieldPath field;return binaryField(program,storageType(expression->args[0],program,scope),expression->text,field)?field.type+(field.array?"()":""):std::string();}
    if(expression->kind==Expr::Element){auto type=storageType(expression->args[0],program,scope);return type.size()>2?type.substr(0,type.size()-2):std::string();}
    return {};
}
inline std::string wholeArray(const Expression& expression,const Program& program,const Routine* scope){
    auto type=storageType(expression,program,scope);
    return type.size()>2&&type.substr(type.size()-2)=="()"?expression->text:std::string();
}
inline bool arrayProperty(const std::string& name,std::string& owner,std::string& member){
    auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    owner=name.substr(0,dot);member=name.substr(dot+1);
    return member=="length"||member=="lowerbound"||member=="upperbound"||member=="bytelength";
}
}
