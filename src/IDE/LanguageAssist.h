#pragma once
#include "BasicFormatter.h"

namespace basic {
struct HelpEntry {
    QString name,signature,description,example,type;
    bool predefined=false;
};
struct DirectiveCandidate {
    QString name,originLabel,fullPath;
};
struct DirectiveContext {
    QVector<DirectiveCandidate> includes;
    QVector<DirectiveCandidate> libraries;
    bool unsavedProject=false;
};
struct Reference {QString word,expression;int start=-1,length=0;};
struct Completion {
    QStringList items;
    QStringList displayItems;
    int start=-1,length=0;
};
struct HelpTopic {
    QString title,signature,description,example,expression,notes;
    Declaration declaration;
    int document=0,position=-1;
    bool valid()const{return !title.isEmpty();}
    QString html()const;
};
const QVector<HelpEntry>& helpCatalog();
QVector<HelpEntry> objectMembers(const QString& object);
Reference referenceAt(const QString& source,int position);
Completion completions(const QStringList& sources,int document,int position,const DirectiveContext& directives={});
HelpTopic helpAt(const QStringList& sources,int document,int position,const DirectiveContext& directives={});
}
