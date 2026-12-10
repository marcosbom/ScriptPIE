#pragma once
#include <QObject>
#include <QTextEdit>
#include <QVector>
class CodeEditor;
class SnippetSession:public QObject {
    struct Range {int id,start,end;};
    CodeEditor* editor_;
    QVector<Range> fields_;
    QVector<int> order_;
    int occurrence_=-1,exit_=0,generation_=0;
    bool internal_=false,navigating_=false,pending_=false;
    void changed(int position,int removed,int added);
    void translate(int position,int removed,int added,int edited);
    void cursorChanged();
    void mirrors();
    void select(int id);
    void navigate(bool backwards);
protected:
    bool eventFilter(QObject* target,QEvent* event)override;
public:
    explicit SnippetSession(CodeEditor* editor);
    void insert(const QString& text);
    void finish();
    void formatEdit(int position,int removed,int added){if(active())translate(position,removed,added,-1);}
    bool active()const{return !fields_.isEmpty();}
    QString current()const;
    QList<QTextEdit::ExtraSelection> selections()const;
};
