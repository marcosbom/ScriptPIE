#include "SnippetTemplate.h"
#include <QRegularExpression>
#include <QHash>
namespace basic {
ExpandedSnippet expandSnippet(const QString& source){
    static const QRegularExpression marker("\\$\\{([0-9]+)(?::([^}]*))?\\}");
    QHash<int,QString> defaults;auto definitions=marker.globalMatch(source);
    while(definitions.hasNext()){auto m=definitions.next();int id=m.captured(1).toInt();if(id>0&&!m.captured(2).isNull()&&!defaults.contains(id))defaults[id]=m.captured(2);}
    ExpandedSnippet result;int offset=0;bool exit=false;auto matches=marker.globalMatch(source);
    while(matches.hasNext()){
        auto match=matches.next();result.text+=source.mid(offset,match.capturedStart()-offset);int id=match.captured(1).toInt();
        if(id==0){result.exitPosition=result.text.size();exit=true;}
        else{auto value=defaults.value(id);result.fields.push_back({id,int(result.text.size()),int(value.size())});result.text+=value;}
        offset=match.capturedEnd();
    }
    result.text+=source.mid(offset);if(!exit)result.exitPosition=result.text.size();return result;
}
}
