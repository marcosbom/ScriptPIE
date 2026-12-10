#include "LanguageAssist.h"
#include "Common/IntegerLiteral.h"
#include "Core/ProcessService.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace basic {
namespace {
bool part(QChar c){return c.isLetterOrNumber()||c=='_';}
int skipSpace(const QString& mask,int end){while(end>0&&mask[end-1].isSpace()&&mask[end-1]!='\n')--end;return end;}
int expressionStart(const QString& mask,int end){
    end=skipSpace(mask,end);int begin=end,result=end;
    for(;;){
        if(begin>0&&mask[begin-1]==')'){
            int depth=1;--begin;while(begin>0&&depth){auto c=mask[--begin];if(c==')')++depth;else if(c=='(')--depth;}if(depth)return result;begin=skipSpace(mask,begin);
        }
        int wordEnd=begin;while(begin>0&&part(mask[begin-1]))--begin;if(begin==wordEnd)return result;
        result=begin;
        int dot=skipSpace(mask,begin);if(dot<1||mask[dot-1]!='.')return begin;
        begin=skipSpace(mask,dot-1);
    }
}
Declaration resolve(const QStringList& sources,int doc,int position,const QVector<Declaration>& entries){
    auto d=findDeclaration(sources,doc,position);for(const auto& entry:entries)if(entry.document==d.document&&entry.position==d.position)return entry;return d;
}
QString inferredType(const QStringList& sources,const Declaration& d){
    if(!d.type.isEmpty())return d.type;
    if(d.position<0)return {};
    auto tail=sources[d.document].mid(d.position+d.name.size()).section('\n',0,0).trimmed();
    if(tail.startsWith('=')){auto value=tail.mid(1).trimmed();if(value.startsWith('"'))return "string";if(value.compare("true",Qt::CaseInsensitive)==0||value.compare("false",Qt::CaseInsensitive)==0)return "boolean";auto literal=value;if(literal.startsWith('-')||literal.startsWith('+'))literal=literal.mid(1).trimmed();if(pie::literal::parse(literal.toStdString()).status==pie::literal::Status::Valid)return "long";bool ok=false;value.toLongLong(&ok);if(ok)return "long";value.toDouble(&ok);if(ok)return "double";}
    return {};
}
bool sameName(const QString& left,const QString& right){return left.compare(right,Qt::CaseInsensitive)==0;}
const QStringList& integratedInstanceTypes(){
    static const QStringList types{"Split","Stream","Json","Serial","HID","Timer","Thread","UDP","Process","Gui","VirtualJoy","Joystick","Wiimote","XInput","DualShock","Sound"};
    return types;
}
int classDocument(const QVector<Declaration>& entries,const QString& name,int document){
    int exported=-1;
    for(const auto& d:entries)if(d.kind=="class"&&sameName(d.name,name)){
        if(d.filePrivate){if(d.document==document)return document;}
        else exported=d.document;
    }
    return exported;
}
bool classType(const QVector<Declaration>& entries,const QString& name,int document){return classDocument(entries,name,document)>=0;}
bool classMember(const Declaration& d,const QString& type,const QString& currentClass){
    return (d.kind=="classField"||d.kind=="method"||d.kind.startsWith("property"))&&sameName(d.owner,type)&&
        (d.memberPublic||sameName(d.owner,currentClass))&&!(d.kind=="method"&&(sameName(d.name,"Initialize")||sameName(d.name,"Terminate")||sameName(d.name,"New")||sameName(d.name,"Destroy")));
}
QString classReceiver(const QString& owner,const QString& currentClass,const QStringList& sources,int document,int first,const QVector<Declaration>& entries){
    // The parser stores ordinary member paths as dotted names. Resolve each segment by its declared type.
    auto parts=owner.split('.');for(auto& name:parts)name=name.trimmed();
    if(parts.isEmpty()||parts.front().isEmpty())return {};
    int segment=0;QString type;
    if(sameName(parts.front(),"This")){type=currentClass;++segment;}
    else{
        auto base=resolve(sources,document,first,entries);
        if(base.position>=0&&sameName(base.name,parts.front())){
            if(base.array)return {};
            if(base.kind=="class"){if(!base.spxDefault&&!base.spxSingleton)return {};type=base.name;++segment;}
            else{type=inferredType(sources,base);++segment;}
        }
        else type=currentClass;
    }
    for(;segment<parts.size();++segment){
        const int ownerDoc=classDocument(entries,type,document);if(ownerDoc<0)return {};
        QString next;
        for(const auto& member:entries)if(member.document==ownerDoc&&classMember(member,type,currentClass)&&sameName(member.name,parts[segment])&&
          (member.kind=="classField"||member.kind=="propertyget")){next=member.type;break;}
        if(next.isEmpty())return {};
        type=next;
    }
    return type;
}
QString virtualJoyReceiver(const QString& owner,const QString& currentClass,const QStringList& sources,int document,int first,const QVector<Declaration>& entries){
    static const QRegularExpression path(R"(^(.+?)\s*\.\s*FFB(?:\s*\.\s*(Effect)\s*\([^()]*\)(?:\s*\.\s*(Condition)\s*\([^()]*\))?)?$)",QRegularExpression::CaseInsensitiveOption);
    const auto normalized=owner.trimmed();
    const auto match=path.match(normalized);
    const auto root=match.hasMatch()?match.captured(1).trimmed():normalized;
    const auto type=sameName(root,"VirtualJoy")?QString("VirtualJoy"):sameName(root,"Joystick")?QString("Joystick"):classReceiver(root,currentClass,sources,document,first,entries);
    if(sameName(type,"VirtualJoy")){
        if(!match.hasMatch())return "VirtualJoy";
        if(!match.captured(3).isEmpty())return "VirtualJoyCondition";
        if(!match.captured(2).isEmpty())return "VirtualJoyEffect";
        return "VirtualJoyFfb";
    }
    if(sameName(type,"Joystick")){
        if(!match.hasMatch())return "Joystick";
        if(!match.captured(3).isEmpty())return "FfbOutputCondition";
        if(!match.captured(2).isEmpty())return "FfbOutputEffect";
        return "FfbOutput";
    }
    return {};
}
QString processReceiver(const QString& owner,const QString& currentClass,const QStringList& sources,int document,int first,const QVector<Declaration>& entries){
    const auto isProcess=[&](const QString& target){
        return sameName(target,"Process")||sameName(classReceiver(target,currentClass,sources,document,first,entries),"Process");
    };
    if(isProcess(owner))return "Process";
    const auto dot=owner.lastIndexOf('.');
    if(dot>0){
        const auto part=owner.mid(dot+1).trimmed().toCaseFolded().toStdString();
        if(const auto* branch=pie::processBranch(part);branch&&isProcess(owner.left(dot).trimmed()))
            return "Process."+QString::fromLatin1(branch->name.data(),qsizetype(branch->name.size()));
    }
    return {};
}
QString wiimoteReceiver(const QString& owner,const QString& currentClass,const QStringList& sources,int document,int first,const QVector<Declaration>& entries){
    const auto dot=owner.lastIndexOf('.');
    const auto root=(dot<0?owner:owner.left(dot)).trimmed();
    const auto type=classReceiver(root,currentClass,sources,document,first,entries);
    if(dot<0&&sameName(type,"WiimoteNunchuk"))return "Wiimote.Nunchuk";
    if(dot<0&&sameName(type,"WiimoteMotionPlus"))return "Wiimote.MotionPlus";
    if(!sameName(root,"Wiimote")&&!sameName(type,"Wiimote"))return {};
    if(dot<0)return "Wiimote";
    const auto child=owner.mid(dot+1).trimmed();
    if(sameName(child,"Nunchuk"))return "Wiimote.Nunchuk";
    if(sameName(child,"MotionPlus"))return "Wiimote.MotionPlus";
    return {};
}
QString guiControlDisplayType(const QString& method){
    static const QHash<QString,QString> map{{"label","GuiLabel"},{"button","GuiButton"},{"textbox","GuiTextBox"},{"checkbox","GuiCheckBox"},{"slider","GuiSlider"},{"progress","GuiProgress"},{"canvas","GuiCanvas"},{"frame","GuiFrame"},{"combobox","GuiComboBox"},{"listbox","GuiListBox"},{"radio","GuiRadio"}};
    return map.value(method.trimmed().toCaseFolded());
}
QString guiReceiver(const QString& owner,const QString& currentClass,const QStringList& sources,int document,int first,const QVector<Declaration>& entries){
    const auto trimmed=owner.trimmed();
    const auto isGui=[&](const QString& target){
        return sameName(target,"Gui")||sameName(classReceiver(target,currentClass,sources,document,first,entries),"Gui");
    };
    if(isGui(trimmed))return "Gui";
    for(const auto& ctrlType:QStringList{"GuiLabel","GuiButton","GuiTextBox","GuiCheckBox","GuiSlider","GuiProgress","GuiCanvas","GuiFrame","GuiComboBox","GuiListBox","GuiRadio"}){
        if(sameName(classReceiver(trimmed,currentClass,sources,document,first,entries),ctrlType))return ctrlType;
    }
    if(trimmed.endsWith(')')){
        int depth=0,open=-1;
        for(int i=trimmed.size()-1;i>=0;--i){
            if(trimmed[i]==')')++depth;
            else if(trimmed[i]=='('){if(--depth==0){open=i;break;}}
        }
        if(open>0){
            const auto head=trimmed.left(open).trimmed();
            const auto dot=head.lastIndexOf('.');
            if(dot>0){
                const auto ctrl=guiControlDisplayType(head.mid(dot+1));
                const auto parent=guiReceiver(head.left(dot),currentClass,sources,document,first,entries);
                if(!ctrl.isEmpty()&&(sameName(parent,"Gui")||sameName(parent,"Gui.Create")))return ctrl;
            }
        }
    }
    const auto dot=trimmed.lastIndexOf('.');
    if(dot>0&&sameName(trimmed.mid(dot+1).trimmed(),"Create")&&isGui(trimmed.left(dot).trimmed()))return "Gui.Create";
    return {};
}
struct WithContext {QString owner;int position=-1;};
WithContext activeWithOwner(const QString& source,const QString& mask,int position){
    QVector<WithContext> stack;
    int cursor=0;
    while(cursor<position&&cursor<mask.size()){
        int end=cursor;
        while(end<position&&end<mask.size()&&mask[end]!='\n'&&mask[end]!=':')++end;
        const auto segmentMask=mask.mid(cursor,end-cursor);
        const auto trimmed=segmentMask.trimmed();
        if(!trimmed.isEmpty()){
            static const QRegularExpression resetScope(R"(^(?:(?:Public|Private)\s+)?(?:Sub|Function|Property|Class|Module)\b|^End\s+(?:Sub|Function|Property|Class|Module)\b)",QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression endWith(R"(^End\s+With\b)",QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression openWith(R"(^With\s+(.+)$)",QRegularExpression::CaseInsensitiveOption);
            if(resetScope.match(trimmed).hasMatch()){
                stack.clear();
            }else if(endWith.match(trimmed).hasMatch()){
                if(!stack.isEmpty())stack.removeLast();
            }else if(const auto match=openWith.match(trimmed);match.hasMatch()){
                const int leading=int(segmentMask.indexOf(trimmed));
                const int exprStart=cursor+leading+int(match.capturedStart(1));
                const int exprLen=int(match.capturedLength(1));
                auto target=source.mid(exprStart,exprLen).trimmed();
                if(target.startsWith('.')&&!stack.isEmpty()){
                    stack.push_back({stack.last().owner+target,stack.last().position});
                }else{
                    int first=exprStart;while(first<source.size()&&source[first].isSpace())++first;
                    stack.push_back({target,first});
                }
            }
        }
        cursor=end+1;
    }
    return stack.isEmpty()?WithContext{}:stack.last();
}
QString routineHeader(const QString& source,const Declaration& d){
    int start=source.lastIndexOf('\n',d.position)+1,end=source.indexOf('\n',d.position);if(end<0)end=source.size();
    auto mask=codeMask(source);int depth=0;bool opened=false;
    for(int i=d.position+d.name.size();i<source.size();++i){
        if(mask[i]=='('){++depth;opened=true;}else if(mask[i]==')'){if(--depth==0&&opened){int lineEnd=source.indexOf('\n',i);end=lineEnd<0?source.size():lineEnd;break;}}
        if(mask[i]=='\n'&&!opened&&!source.mid(start,i-start).trimmed().endsWith('_'))break;
    }
    auto result=source.mid(start,end-start);result.replace(QRegularExpression("_\\s*\\n\\s*")," ");return result.trimmed();
}
QString commentsBefore(const QString& source,int position){
    int start=source.lastIndexOf('\n',position)+1;
    QStringList result;
    auto preceding=[&](int end){return end<=0?0:int(source.lastIndexOf('\n',end-1)+1);};
    while(start>0){
        const int end=start-1,first=preceding(end);
        const auto line=source.mid(first,end-first).trimmed();
        if(line.startsWith("//")){
            if(line.startsWith("// @spx-")){start=first;continue;}
            result.prepend(line.mid(2).trimmed());start=first;continue;
        }
        if(!line.endsWith("*/"))break;
        int cursor=first;auto block=line;auto marker=block.indexOf("/*");
        while(marker<0&&cursor>0){
            const int end=cursor-1;cursor=preceding(end);
            const auto previous=source.mid(cursor,end-cursor);
            marker=previous.indexOf("/*");block=previous+'\n'+block;
        }
        if(marker<0||!block.left(marker).trimmed().isEmpty()||block.indexOf("*/")!=block.size()-2)break;
        auto body=block.mid(marker+2,block.size()-marker-4).split('\n');
        for(auto& row:body){row=row.trimmed();if(row.startsWith('*'))row=row.mid(1).trimmed();}
        while(!body.isEmpty()&&body.front().isEmpty())body.removeFirst();
        while(!body.isEmpty()&&body.back().isEmpty())body.removeLast();
        if(!body.isEmpty())result.prepend(body.join('\n'));
        start=cursor;
    }
    return result.join('\n').trimmed();
}
bool numericType(const QString& type){return QStringList{"byte","short","integer","long","float","double"}.contains(type.toCaseFolded());}
HelpEntry builtin(const QString& word){for(const auto& e:helpCatalog())if(e.name.compare(word,Qt::CaseInsensitive)==0)return e;return {};}
}
Reference referenceAt(const QString& source,int position){
    Reference result;if(position<0||position>=source.size())return result;auto mask=codeMask(source);
    if(!part(mask[position]))return result;
    int begin=position,end=position+1;while(begin>0&&part(mask[begin-1]))--begin;while(end<mask.size()&&part(mask[end]))++end;
    result.word=source.mid(begin,end-begin);result.start=begin;result.length=end-begin;int first=expressionStart(mask,end);result.expression=source.mid(first,end-first);return result;
}
Completion completions(const QStringList& sources,int document,int position,const DirectiveContext& directives){
    Completion result;if(document<0||document>=sources.size()||position<0||position>sources[document].size())return result;
    const auto& source=sources[document];
    if(document==2){
        const int lineStart=source.lastIndexOf('\n',position>0?position-1:0)+1;
        const QString beforeInLine=source.mid(lineStart,position-lineStart);
        static const QRegularExpression directiveArg(R"(^[ \t]*#(Include|Library)[ \t]+"([^"\r\n]*)\z)",QRegularExpression::CaseInsensitiveOption);
        const auto matched=directiveArg.match(beforeInLine);
        if(matched.hasMatch()){
            const bool isLibrary=matched.captured(1).compare("Library",Qt::CaseInsensitive)==0;
            const QString prefix=matched.captured(2);
            const int begin=lineStart+int(matched.capturedStart(2));
            int end=position;
            while(end<source.size()&&source[end]!='"'&&source[end]!='\n'&&source[end]!='\r')++end;
            const auto& pool=isLibrary?directives.libraries:directives.includes;
            QVector<DirectiveCandidate> filtered;
            QSet<QString> seen;
            for(const auto& item:pool){
                if(item.name.startsWith(prefix,Qt::CaseInsensitive)&&!seen.contains(item.name.toCaseFolded())){
                    seen.insert(item.name.toCaseFolded());
                    filtered.push_back(item);
                }
            }
            std::sort(filtered.begin(),filtered.end(),[](const DirectiveCandidate& a,const DirectiveCandidate& b){return a.name.compare(b.name,Qt::CaseInsensitive)<0;});
            for(const auto& item:filtered){
                result.items<<item.name;
                result.displayItems<<(item.originLabel.isEmpty()?item.name:(item.name+"  "+item.originLabel));
            }
            result.start=begin;result.length=end-begin;
            return result;
        }
    }
    auto mask=codeMask(source);
    // The mask deliberately erases literal/comment bytes without changing UTF-16 offsets.
    if(position>0&&mask[position-1]!=source[position-1])return result;
    int begin=position;while(begin>0&&part(mask[begin-1]))--begin;
    if(begin<position&&!mask[begin].isLetter()&&mask[begin]!='_')return result;
    QString prefix=source.mid(begin,position-begin);int after=position;while(after<source.size()&&part(mask[after]))++after;
    auto before=mask.left(begin);QStringList candidates;auto entries=declarationList(sources);QString scope=scopeAt(sources,document,position);
    const auto currentClass=classAt(entries,document,position);
    static const QRegularExpression lateNew(R"(\bSet[ \t]+([A-Za-z_][A-Za-z_0-9]*(?:[ \t]*\.[ \t]*[A-Za-z_][A-Za-z_0-9]*)*)[ \t]*=[ \t]*New[ \t]+\z)",QRegularExpression::CaseInsensitiveOption);
    const auto constructor=lateNew.match(before);
    if(QRegularExpression(R"(\bAs[ \t]+New[ \t]+\z)",QRegularExpression::CaseInsensitiveOption).match(before).hasMatch()){
        candidates=integratedInstanceTypes();candidates<<"List"<<"Dictionary";for(const auto& d:entries)if(d.kind=="class"&&!d.spxSingleton&&declarationVisible(d,document,scope,sources.size()>=3))candidates<<d.name;
    }else if(constructor.hasMatch()){
        const auto type=inferredType(sources,resolve(sources,document,int(constructor.capturedEnd(1))-1,entries));
        if(integratedInstanceTypes().contains(type,Qt::CaseInsensitive)){
            for(const auto& name:integratedInstanceTypes())if(sameName(type,name))candidates<<name;
        }else{
            if(type.isEmpty())candidates=integratedInstanceTypes();
            for(const auto& d:entries)if(d.kind=="class"&&!d.spxSingleton&&declarationVisible(d,document,scope,sources.size()>=3))candidates<<d.name;
            if(type.startsWith("list<",Qt::CaseInsensitive))candidates<<"List";
            if(type.startsWith("dictionary<",Qt::CaseInsensitive))candidates<<"Dictionary";
        }
    }
    else if(QRegularExpression("\\bAs[ \\t]+Wrap[ \\t]+\\z",QRegularExpression::CaseInsensitiveOption).match(before).hasMatch()){
        candidates={"SByte","Byte","Short","UShort","Integer","UInteger","Long","ULong"};
    }
    else if(QRegularExpression("\\bAs[ \\t]+\\z",QRegularExpression::CaseInsensitiveOption).match(before).hasMatch()){
        candidates={"SByte","Byte","Short","UShort","Integer","UInteger","Long","ULong","Wrap","Float","Double","Boolean","String","Date","Currency"};
        for(const auto& d:entries)if(d.kind=="type")candidates<<d.name;
        bool nativeTypeContext=QRegularExpression("\\bDeclare\\b",QRegularExpression::CaseInsensitiveOption).match(before.mid(before.lastIndexOf('\n')+1)).hasMatch();if(!nativeTypeContext){candidates<<integratedInstanceTypes()<<"List"<<"Dictionary";for(const auto& d:entries)if(d.kind=="class"&&!d.spxSingleton&&declarationVisible(d,document,scope,sources.size()>=3))candidates<<d.name;int parameterStart=before.lastIndexOf('\n');while(parameterStart>0&&before.left(parameterStart).trimmed().endsWith('_'))parameterStart=before.lastIndexOf('\n',parameterStart-1);auto header=before.mid(parameterStart+1);int depth=header.count('(')-header.count(')');if(depth>0&&QRegularExpression("\\b(?:Sub|Function)\\b",QRegularExpression::CaseInsensitiveOption).match(header).hasMatch())candidates<<"Any";if(QRegularExpression("\\b(?:Dim|Static|Public)\\b",QRegularExpression::CaseInsensitiveOption).match(before.mid(before.lastIndexOf('\n')+1)).hasMatch())candidates<<"New";}
        int statement=before.lastIndexOf('\n');while(statement>0&&mask.left(statement).trimmed().endsWith('_'))statement=before.lastIndexOf('\n',statement-1);
        if(QRegularExpression("\\bDeclare\\b",QRegularExpression::CaseInsensitiveOption).match(before.mid(statement+1)).hasMatch()){
            int depth=0,argument=statement+1;
            for(int i=statement+1;i<before.size();++i){if(before[i]=='('){if(depth++==0)argument=i+1;}else if(before[i]==')')--depth;else if(before[i]==','&&depth==1)argument=i+1;}
            bool byValue=QRegularExpression("\\bByVal\\b",QRegularExpression::CaseInsensitiveOption).match(before.mid(argument)).hasMatch();
            if(depth>0&&!byValue)candidates<<"Any";
            else for(const auto& d:entries)if(d.kind=="type")candidates.removeAll(d.name);
        }
    }else if(skipSpace(mask,begin)>0&&mask[skipSpace(mask,begin)-1]=='.'){
        int dot=skipSpace(mask,begin)-1;int ownerEnd=skipSpace(mask,dot);int ownerStart=expressionStart(mask,ownerEnd);
        QString owner;int resolveEnd=ownerEnd;
        if(ownerStart==ownerEnd){
            const auto enclosing=activeWithOwner(source,mask,dot);
            if(enclosing.owner.isEmpty())return result;
            owner=enclosing.owner;ownerStart=enclosing.position;resolveEnd=enclosing.position+enclosing.owner.size();
        }else{
            owner=source.mid(ownerStart,ownerEnd-ownerStart).trimmed();
            const int beforeOwner=skipSpace(mask,ownerStart);
            if(beforeOwner>0&&mask[beforeOwner-1]=='.'&&expressionStart(mask,skipSpace(mask,beforeOwner-1))==skipSpace(mask,beforeOwner-1)){
                const auto enclosing=activeWithOwner(source,mask,beforeOwner-1);
                if(!enclosing.owner.isEmpty()){owner=enclosing.owner+"."+owner;ownerStart=enclosing.position;}
            }
        }
        auto userType=classReceiver(owner,currentClass,sources,document,ownerStart,entries);
        if(const int ownerDoc=classDocument(entries,userType,document);ownerDoc>=0){
            for(const auto& entry:entries)if(entry.document==ownerDoc&&classMember(entry,userType,currentClass))candidates<<entry.name;
        }else{
        const auto process=processReceiver(owner,currentClass,sources,document,ownerStart,entries);
        const auto gui=process.isEmpty()?guiReceiver(owner,currentClass,sources,document,ownerStart,entries):QString();
        const auto vj=virtualJoyReceiver(owner,currentClass,sources,document,ownerStart,entries);
        const auto wii=wiimoteReceiver(owner,currentClass,sources,document,ownerStart,entries);
        const auto resolved=!wii.isEmpty()?wii:!vj.isEmpty()?vj:!process.isEmpty()?process:(!gui.isEmpty()?gui:owner);
        auto members=objectMembers(resolved);
        for(const auto& e:members)candidates<<e.name;
        for(const auto& e:entries)if(e.moduleVariable&&sameName(e.owner,owner)&&declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.name;
        for(const auto& e:entries)if(e.kind=="routine"&&sameName(e.owner,owner)&&e.memberPublic&&declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.name;
        for(const auto& e:entries)if(e.kind=="enumMember"&&e.owner.compare(owner,Qt::CaseInsensitive)==0&&
           declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.name;
        if(members.isEmpty()&&process.isEmpty()&&gui.isEmpty()){
            int word=resolveEnd-1;if(word>=0&&mask[word]==')'){int depth=1;--word;while(word>=0&&depth){if(mask[word]==')')++depth;else if(mask[word]=='(')--depth;--word;}while(word>=0&&mask[word].isSpace())--word;}
            auto d=resolve(sources,document,word,entries);auto type=inferredType(sources,d);bool indexed=owner.endsWith(')');
            const int generic=type.indexOf('<');
            if(generic>=0&&type.endsWith('>')){
                const bool list=type.startsWith("list<");
                if(indexed){
                    type=type.mid(generic+1,type.size()-generic-2).section(',',-1);
                    if(type.endsWith("()"))candidates<<"Length"<<"LowerBound"<<"UpperBound"<<"ByteLength";
                    else for(const auto& field:entries)if(field.kind=="field"&&field.owner.compare(type,Qt::CaseInsensitive)==0)candidates<<field.name;
                }else{
                    candidates<<"Clear"<<"Count"<<"Load"<<"Save";
                    if(list)candidates<<"Add"<<"Insert"<<"RemoveAt";
                    else candidates<<"AddNew"<<"ContainsKey"<<"Delete"<<"Keys"<<"TryGet";
                }
            }
            else if(integratedInstanceTypes().contains(type,Qt::CaseInsensitive)&&!d.array)for(const auto& member:objectMembers(type))candidates<<member.name;
            else if(d.array&&!indexed)candidates<<"Length"<<"LowerBound"<<"UpperBound";
            else if(type.compare("string",Qt::CaseInsensitive)==0)return result;
            else for(const auto& field:entries)if(field.kind=="field"&&field.owner.compare(type,Qt::CaseInsensitive)==0)candidates<<field.name;
        }
        }
    }else if(QRegularExpression("(?<![<>=!])=[ \\t]*\\z").match(before).hasMatch()){
        int equal=before.lastIndexOf('=');int leftEnd=skipSpace(mask,equal);int leftStart=expressionStart(mask,leftEnd);QString lhs=source.mid(leftStart,leftEnd-leftStart);
        const int beforeLhs=skipSpace(mask,leftStart);
        if(beforeLhs>0&&mask[beforeLhs-1]=='.'&&expressionStart(mask,skipSpace(mask,beforeLhs-1))==skipSpace(mask,beforeLhs-1)){
            const auto enclosing=activeWithOwner(source,mask,beforeLhs-1);
            if(!enclosing.owner.isEmpty()){lhs=enclosing.owner+"."+lhs;leftStart=enclosing.position;}
        }
        int lineStart=source.lastIndexOf('\n',equal)+1;auto declaration=QRegularExpression("\\b(?:Dim|Static|Const)\\s+(\\w+)",QRegularExpression::CaseInsensitiveOption).match(mask.mid(lineStart,equal-lineStart));
        int namePosition=leftEnd-1;if(namePosition>=0&&mask[namePosition]==')'){int depth=1;--namePosition;while(namePosition>=0&&depth){if(mask[namePosition]==')')++depth;else if(mask[namePosition]=='(')--depth;--namePosition;}while(namePosition>=0&&mask[namePosition].isSpace())--namePosition;}if(declaration.hasMatch())namePosition=lineStart+int(declaration.capturedStart(1));
        auto d=resolve(sources,document,namePosition,entries);QString type=inferredType(sources,d).toCaseFolded();
        QString matchedEnum;
        int dot=lhs.lastIndexOf('.');
        if(dot>0){
            auto owner=lhs.left(dot).trimmed();
            auto propName=lhs.mid(dot+1).trimmed();
            auto userType=classReceiver(owner,currentClass,sources,document,leftStart,entries);
            if(const int ownerDoc=classDocument(entries,userType,document);ownerDoc>=0){
                for(const auto& m:entries)if(m.document==ownerDoc&&classMember(m,userType,currentClass)&&sameName(m.name,propName)&&!m.type.isEmpty()){type=m.type.toCaseFolded();break;}
                const QString candidateEnum=userType+propName;
                for(const auto& e:entries)if(e.kind=="enum"&&sameName(e.name,candidateEnum)&&declarationVisible(e,document,scope,sources.size()>=3)){matchedEnum=e.name;break;}
            }else{
                const auto wii=wiimoteReceiver(owner,currentClass,sources,document,leftStart,entries);
                auto members=objectMembers(wii.isEmpty()?owner:wii);if(members.isEmpty()){auto root=resolve(sources,document,leftStart,entries);auto rootType=inferredType(sources,root);if(sameName(rootType,"split")||sameName(rootType,"stream")||sameName(rootType,"serial")||sameName(rootType,"hid")||sameName(rootType,"timer")||sameName(rootType,"thread")||sameName(rootType,"udp"))members=objectMembers(rootType);}for(const auto& m:members)if(m.name.compare(propName,Qt::CaseInsensitive)==0)type=m.type.toCaseFolded();
            }
        }
        if(type=="addressof")candidates<<"AddressOf"<<"Nothing";
        else if(!matchedEnum.isEmpty()){
            for(const auto& e:entries)if(e.kind=="enumMember"&&sameName(e.owner,matchedEnum)&&declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.owner+"."+e.name;
        }
        else if(dot>0&&sameName(lhs.mid(dot+1).trimmed(),"LaunchAccess")&&
                sameName(processReceiver(lhs.left(dot).trimmed(),currentClass,sources,document,leftStart,entries),"Process")){
            for(const auto& mode:objectMembers("ProcessAccess"))candidates<<"ProcessAccess."+mode.name;
        }
        else if(dot>0&&sameName(lhs.mid(dot+1).trimmed(),"Align")&&
                sameName(guiReceiver(lhs.left(dot).trimmed(),currentClass,sources,document,leftStart,entries),"GuiLabel")){
            for(const auto& mode:objectMembers("GuiAlign"))candidates<<"GuiAlign."+mode.name;
        }
        else if(dot>0&&sameName(lhs.left(dot).trimmed(),"Dialog")&&sameName(lhs.mid(dot+1).trimmed(),"InputMode")){
            for(const auto& mode:objectMembers("DialogInputMode"))candidates<<"DialogInputMode."+mode.name;
        }
        else if(dot>0&&sameName(lhs.left(dot).trimmed(),"Dialog")&&sameName(lhs.mid(dot+1).trimmed(),"Validation")){
            for(const auto& mode:objectMembers("DialogValidation"))candidates<<"DialogValidation."+mode.name;
        }
        else if(QRegularExpression(R"(^[ \t]*Set\b)",QRegularExpression::CaseInsensitiveOption).match(mask.mid(lineStart,equal-lineStart)).hasMatch()){
            candidates<<"Nothing"<<"New";
            for(const auto& name:integratedInstanceTypes())if(sameName(type,name))candidates<<name;
            for(const auto& e:entries)if(e.kind=="class"&&e.spxDefault&&sameName(type,e.name)&&declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.name;
            if(!currentClass.isEmpty()&&sameName(type,currentClass))candidates<<"This";
            for(const auto& e:entries)if(e.kind=="variable"&&!e.array&&(classType(entries,e.type,document)||integratedInstanceTypes().contains(e.type,Qt::CaseInsensitive)||
              e.type.startsWith("list<",Qt::CaseInsensitive)||e.type.startsWith("dictionary<",Qt::CaseInsensitive))&&
              (type.isEmpty()||sameName(e.type,type))&&declarationVisible(e,document,scope,sources.size()>=3))candidates<<e.name;
        }else{
        for(const auto& e:helpCatalog())if(e.predefined&&(type.isEmpty()?e.type=="Boolean":e.type.compare(type,Qt::CaseInsensitive)==0||(numericType(type)&&numericType(e.type))))candidates<<e.name;
        QSet<QString> localNames;for(const auto& e:entries)if(!scope.isEmpty()&&e.scope==scope)localNames.insert(e.name.toCaseFolded());
        for(const auto& e:entries)if(e.constant&&declarationVisible(e,document,scope,sources.size()>=3)){
            if((e.scope.isEmpty()&&localNames.contains(e.name.toCaseFolded()))||(e.document==d.document&&e.position==d.position))continue;
            auto t=inferredType(sources,e);if(type.isEmpty()||t.compare(type,Qt::CaseInsensitive)==0||(numericType(t)&&numericType(type)))
                candidates<<(e.kind=="enumMember"?e.owner+"."+e.name:e.name);
        }
        }
    }else return result;
    QSet<QString> seen;for(const auto& name:candidates)if(name.startsWith(prefix,Qt::CaseInsensitive)&&!seen.contains(name.toCaseFolded())){seen.insert(name.toCaseFolded());result.items<<name;}
    std::sort(result.items.begin(),result.items.end(),[](const QString& a,const QString& b){return a.compare(b,Qt::CaseInsensitive)<0;});
    result.start=begin;result.length=after-begin;return result;
}
QString HelpTopic::html()const{
    if(!valid())return {};
    QString result="<h3 style='color:#c68eec'>"+title.toHtmlEscaped()+"</h3><pre style='white-space:pre-wrap;color:#72d5f6'>"+signature.toHtmlEscaped()+"</pre>";
    if(!description.isEmpty())result+="<p>"+description.toHtmlEscaped().replace('\n',"<br>")+"</p>";
    if(!example.isEmpty())result+="<b>Exemplo:</b><pre style='white-space:pre-wrap;color:#e8b8f6'>"+example.toHtmlEscaped()+"</pre>";
    return result;
}
HelpTopic helpAt(const QStringList& sources,int document,int position,const DirectiveContext& directives){
    HelpTopic topic;if(document<0||document>=sources.size())return topic;const auto& source=sources[document];
    if(document==2&&position>=0&&position<source.size()){
        const int lineStart=source.lastIndexOf('\n',position)+1;
        int lineEnd=source.indexOf('\n',position);if(lineEnd<0)lineEnd=source.size();
        const QString line=source.mid(lineStart,lineEnd-lineStart);
        static const QRegularExpression directiveLine(R"dir(^[ \t]*#(Include|Library)[ \t]+"([^"\r\n]+)")dir",QRegularExpression::CaseInsensitiveOption);
        const auto matched=directiveLine.match(line);
        if(matched.hasMatch()){
            const int col=position-lineStart;
            if(col>=matched.capturedStart(1)-1&&col<=matched.capturedEnd(2)){
                const bool isLibrary=matched.captured(1).compare("Library",Qt::CaseInsensitive)==0;
                const QString name=matched.captured(2);
                const auto& pool=isLibrary?directives.libraries:directives.includes;
                topic.document=document;topic.position=position;
                topic.title=(isLibrary?"#Library ":"#Include ")+name;
                for(const auto& item:pool){
                    if(item.name.compare(name,Qt::CaseInsensitive)==0){
                        topic.signature=item.originLabel+" "+item.fullPath;
                        topic.notes=topic.signature;
                        topic.description=isLibrary?"Manifesto .spx resolvido pela hierarquia (./ -> ./Library -> Global).":"Arquivo .spi resolvido pela hierarquia (./ -> ./Include -> Global).";
                        return topic;
                    }
                }
                topic.signature="Arquivo não encontrado";
                topic.description=directives.unsavedProject?"Projeto ainda não salvo: busca restrita à pasta global do executável.":"Não encontrado na pasta do projeto, na subpasta local nem na pasta global do executável.";
                return topic;
            }
        }
    }
    auto reference=referenceAt(source,position);if(reference.start<0)return topic;
    topic.document=document;topic.position=position;topic.expression=reference.expression;auto entries=declarationList(sources);auto d=resolve(sources,document,position,entries);
    if(d.position>=0){
        if(d.kind=="enum"||d.kind=="enumMember"){
            topic.declaration=d;topic.title=d.kind=="enum"?d.name:d.owner+"."+d.name;
            topic.signature=d.kind=="enum"?"Enum "+d.name:topic.title+" As Long";
            topic.description="Constantes inteiras de compilação. Os valores podem ser atribuídos a Byte, Short, Integer ou Long quando couberem no destino.";
            return topic;
        }
        topic.declaration=d;topic.title=d.name;QString type=inferredType(sources,d);topic.signature=d.name+(d.array?"()":QString())+(type.isEmpty()?QString():" As "+type);
        QString displayType=type;for(const auto& t:QStringList{"Byte","Short","Integer","Long","Float","Double","Boolean","String","Date","Currency","Any","Split","Stream","Json","Serial","HID","Timer","Thread","UDP","Process","Gui","GuiLabel","GuiButton","GuiTextBox","GuiCheckBox","GuiSlider","GuiProgress","GuiCanvas","GuiFrame","GuiComboBox","GuiListBox","GuiRadio"})if(t.compare(type,Qt::CaseInsensitive)==0)displayType=t;for(const auto& t:entries)if((t.kind=="type"||t.kind=="class")&&t.name.compare(type,Qt::CaseInsensitive)==0)displayType=t.name;
        topic.signature=d.name+(d.array?"()":QString())+(type.isEmpty()?QString():" As "+displayType);
        if(d.kind=="routine"||d.kind=="method"||d.kind=="localDefinition"||d.kind.startsWith("property"))topic.signature=routineHeader(sources[d.document],d);
        else if(d.kind=="class"||d.kind=="module"){
            if(d.kind=="class"&&d.spxDefault)topic.signature=d.name+" / Dim X As New "+d.name;
            else if(d.kind=="class"&&d.spxSingleton)topic.signature=d.name+" (Singleton)";
            else topic.signature=(d.kind=="class"?(d.filePrivate?"Private Class ":"Class "):"Module ")+d.name;
        }
        else if(d.kind=="type"){
            int first=sources[d.document].lastIndexOf('\n',d.position)+1;auto end=QRegularExpression("^\\s*End\\s+Type\\b",QRegularExpression::MultilineOption|QRegularExpression::CaseInsensitiveOption).match(codeMask(sources[d.document]),d.position);
            if(end.hasMatch()){int last=sources[d.document].indexOf('\n',int(end.capturedEnd()));if(last<0)last=sources[d.document].size();topic.signature=sources[d.document].mid(first,last-first).trimmed();}
        }
        QString kind=d.kind=="localDefinition"?"Definição local":d.kind=="routine"?"Rotina":d.kind=="class"?"Classe":d.kind=="module"?"Módulo":d.kind=="method"?"Método":d.kind.startsWith("property")?"Propriedade":d.kind=="type"?"Tipo":d.kind=="field"?"Campo":d.kind=="label"?"Rótulo":d.constant?"Constante":"Variável/parâmetro";
        QString spxLib;
        if(d.document>=3&&sources[d.document].startsWith("// @spx-library:"))spxLib=sources[d.document].section('\n',0,0).mid(16).trimmed();
        QString origin=!spxLib.isEmpty()?("na biblioteca "+spxLib):d.document>=3?"no arquivo .spi":d.document==2?"na aba Inicialização":d.document==1?"na aba Funções e Procedimentos":"na aba Loop Principal";
        QString visibility=d.moduleVariable?(d.shared?"Variável pública de módulo.":"Variável privada de módulo."):d.filePrivate?"Acesso privado ao arquivo que contém a declaração.":!d.scope.isEmpty()?"Escopo local: "+d.scope.section(':',1)+".":
            sources.size()>=3&&d.kind=="variable"?(d.shared?"Escopo público do projeto.":"Escopo da aba."):"Escopo global/de módulo.";
        topic.description=kind+" — "+origin+", linha "+QString::number(d.line)+". "+visibility;
        if(type.compare("string",Qt::CaseInsensitive)==0&&!d.array&&d.kind!="routine"){topic.signature+="\n"+d.name+"(indice As Long) As String";topic.description+="\nLeitura/escrita direta base 1, de 1 ate Len("+d.name+"). Retorna uma unidade ANSI/Unicode como String, inclusive Chr(0). Escrita: Texto(indice) = \"a\"; exige exatamente uma unidade, valida antes de modificar e preserva o tamanho e as copias. Use Len/LenB para os comprimentos; String nao possui membros com ponto.";}
        if(d.array)topic.description+="\nDim nome() As Tipo declara array dinamico. ReDim define limites em runtime; Preserve conserva os elementos e exige o mesmo limite inferior. ByRef compartilha o descritor; ByVal copia. For Each visita valores em ordem crescente dos indices.";
        if(!d.owner.isEmpty())topic.description+=" Pertence a "+d.owner+".";
        topic.notes=commentsBefore(sources[d.document],d.position);
        if(!topic.notes.isEmpty())topic.description+="\n"+topic.notes;
        if(d.kind=="routine"){
            topic.description+="\nByRef é padrão quando não indicado; Optional tem valor padrão constante. Esta ajuda não chama a rotina.";
            if(QRegularExpression(R"(\)\s+As\s+\w+\s*\([^\n]*\)\s*(?://.*)?$)",QRegularExpression::CaseInsensitiveOption).match(topic.signature).hasMatch())
                topic.description+="\nRetorna um array tipado. Use ReDim no resultado dinâmico; os limites fixos são parte da assinatura. Em caso de ambiguidade, use (Nome)(índice) para ler o resultado ou Call Nome(...) para recursão.";
        }
        return topic;
    }
    auto literal=pie::literal::parse(reference.word.toStdString());
    if(literal.status==pie::literal::Status::Valid&&reference.expression==reference.word&&(reference.start+reference.length>=source.size()||source[reference.start+reference.length]!='.')){
        topic.title=literal.base==16?"Literal hexadecimal":"Literal binario";
        topic.signature=QString::fromStdString(pie::literal::normalized(reference.word.toStdString()))+" As Long";
        topic.description="Valor decimal: "+QString::number(qlonglong(pie::literal::signedValue(literal.bits)))+". Inteiro Long de 64 bits; o preenchimento visual nao altera o tipo. Hexadecimal usa grupos 2/4/8/16; binario 8/16/32/64. Zeros ja escritos sao preservados. O padrao completo de 64 bits e interpretado com sinal.";
        return topic;
    }
    int rootStart=int(reference.start)+int(reference.length)-int(reference.expression.size());
    {
        const auto mask=codeMask(source);
        const int beforeExpr=skipSpace(mask,rootStart);
        if(beforeExpr>0&&mask[beforeExpr-1]=='.'&&expressionStart(mask,skipSpace(mask,beforeExpr-1))==skipSpace(mask,beforeExpr-1)){
            const auto enclosing=activeWithOwner(source,mask,beforeExpr-1);
            if(!enclosing.owner.isEmpty()){reference.expression=enclosing.owner+"."+reference.expression;rootStart=enclosing.position;}
        }
    }
    int dot=reference.expression.lastIndexOf('.');
    if(dot>=0){
        QString object=reference.expression.left(dot).trimmed(),receiver=object;auto members=objectMembers(object);
        const auto process=processReceiver(object,classAt(entries,document,position),sources,document,rootStart,entries);
        const auto gui=process.isEmpty()?guiReceiver(object,classAt(entries,document,position),sources,document,rootStart,entries):QString();
        if(!process.isEmpty()){receiver=process;members=objectMembers(process);}
        else if(!gui.isEmpty()){receiver=gui;members=objectMembers(gui);}
        const auto vj=virtualJoyReceiver(object,classAt(entries,document,position),sources,document,rootStart,entries);
        if(!vj.isEmpty()){receiver=vj;members=objectMembers(vj);}
        const auto wii=wiimoteReceiver(object,classAt(entries,document,position),sources,document,rootStart,entries);
        if(!wii.isEmpty()){receiver=wii;members=objectMembers(wii);}
        if(members.isEmpty()&&process.isEmpty()&&gui.isEmpty()){
            int root=rootStart;
            auto type=inferredType(sources,resolve(sources,document,root,entries));
            if(integratedInstanceTypes().contains(type,Qt::CaseInsensitive)){receiver=type;members=objectMembers(type);}
        }
        for(const auto& e:members)if(sameName(e.name,reference.word)){topic.title=object+"."+e.name;topic.signature=e.signature;if(!sameName(receiver,object))topic.signature.replace(receiver+".",object+".",Qt::CaseInsensitive);topic.description=e.description;topic.example=e.example;return topic;}
        if(reference.word.compare("Length",Qt::CaseInsensitive)==0||reference.word.compare("ByteLength",Qt::CaseInsensitive)==0||reference.word.compare("LowerBound",Qt::CaseInsensitive)==0||reference.word.compare("UpperBound",Qt::CaseInsensitive)==0){
            int parentEnd=reference.start-1;while(parentEnd>=0&&(source[parentEnd]=='.'||source[parentEnd].isSpace()))--parentEnd;
            if(parentEnd>=0&&source[parentEnd]==')'){int depth=1;--parentEnd;while(parentEnd>=0&&depth){if(source[parentEnd]==')')++depth;else if(source[parentEnd]=='(')--depth;--parentEnd;}}
            auto parent=resolve(sources,document,parentEnd,entries);
            if(parent.position>=0&&parent.array&&!object.endsWith(')')){topic.title=reference.word;topic.signature=reference.expression+" As Long";topic.description=reference.word.compare("ByteLength",Qt::CaseInsensitive)==0?"Quantidade de bytes do array.":reference.word.compare("Length",Qt::CaseInsensitive)==0?"Quantidade de elementos do array.":"Limite inclusivo do array. Propriedade somente leitura.";return topic;}
        }
        return topic;
    }
    auto e=builtin(reference.word);if(!e.name.isEmpty()){topic.title=e.name;topic.signature=e.signature;topic.description=e.description;topic.example=e.example;
        if(sources.size()>=3&&e.name=="Dim"){
            topic.description=document==0?"Declara variável ou array privado do Loop, reinicializado a cada ciclo. Use Static para conservar valores.":
                document==2?"Declara variável ou array privado da Inicialização, descartado ao terminar a aba. Use Public para compartilhar dados.":
                            "Declara variável ou array local à chamada da rotina. Use Static para conservar valores entre chamadas.";
        }
        if(reference.word.compare("String",Qt::CaseInsensitive)==0&&QRegularExpression("\\bAs\\s*$",QRegularExpression::CaseInsensitiveOption).match(codeMask(source.left(reference.start))).hasMatch()){
            const auto following=source.mid(reference.start+reference.word.size());
            const bool fixed=QRegularExpression("^[ \\t]*\\*").match(following).hasMatch();
            topic.signature=fixed?"String * N":"String";
            const QString fixedInfo="Em campos de Type e arrays, String * N reserva N unidades mais um terminador protegido, sem cabeçalho. Atribuição trunca ou preenche com NUL. Len/LenB excluem o terminador; SizeOf inclui. Índices de texto começam em 1.";
            topic.description=fixed?fixedInfo:QString("String variável usa cabeçalho DWORD, dados ANSI ou Unicode UTF-16 e terminador. ")+fixedInfo;
        }
        return topic;
    }
    auto members=objectMembers(reference.word);if(!members.isEmpty()){topic.title=reference.word;topic.signature=reference.word+".propriedade";QStringList names;for(const auto& member:members)if(names.size()<30)names<<member.name;topic.description="Objeto da linguagem. Digite ponto para listar propriedades.\n"+names.join(", ");return topic;}
    return topic;
}
}
