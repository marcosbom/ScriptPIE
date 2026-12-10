#pragma once
#include <QStringList>
#include <QVector>

namespace basic {
struct Edit {
    int start = 0;
    int length = 0;
    QString replacement;
};
// Positions use QTextDocument/QString UTF-16 offsets. Comments, strings and character literals are opaque.
QVector<Edit> formatLine(const QStringList& sources, int document, int line);
QVector<Edit> formatLines(const QStringList& sources, int document, int first, int last);
QVector<Edit> formatDocument(const QStringList& sources, int document);
QVector<Edit> indentDocument(const QString& source);
struct Declaration {
    QString name,kind,type,scope,owner;
    int document=0,position=-1,line=1,column=1;
    bool array=false,constant=false,shared=false;
    bool memberPublic=false,filePrivate=false,moduleVariable=false;
    bool spxDefault=false,spxSingleton=false;
};
Declaration findDeclaration(const QStringList& sources,int document,int position);
QVector<Declaration> routineDeclarations(const QStringList& sources);
QVector<Declaration> declarationList(const QStringList& sources);
bool declarationVisible(const Declaration& declaration,int document,const QString& scope,bool scoped);
QString codeMask(const QString& source);
QString scopeAt(const QStringList& sources,int document,int position);
QString classAt(const QVector<Declaration>& entries,int document,int position);
QString applyEdits(QString source, const QVector<Edit>& edits);
int mapPosition(int position, const QVector<Edit>& edits);
}
