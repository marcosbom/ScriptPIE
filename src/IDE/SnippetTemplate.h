#pragma once
#include <QString>
#include <QVector>
namespace basic {
struct SnippetField {int id=0,start=0,length=0;};
struct ExpandedSnippet {QString text;QVector<SnippetField> fields;int exitPosition=0;};
ExpandedSnippet expandSnippet(const QString& text);
}
