#pragma once
#include "LanguageAssist.h"
#include <QObject>
#include <QTimer>
#include <QPoint>
#include <functional>
class CodeEditor;
class QListWidget;
class QKeyEvent;
class EditorAssistance:public QObject {
    CodeEditor* editor_;
    QListWidget* popup_;
    int document_,generation_=0;
    bool accepting_=false;
    basic::Completion completion_;
    QTimer hover_;
    QPoint hoverPoint_;
    std::function<QStringList()> sources_;
    std::function<basic::DirectiveContext()> directives_;
    std::function<QString(const basic::HelpTopic&,bool)> render_;
    std::function<void(const basic::HelpTopic&)> context_;
    void updateCompletion();
    void accept(int key,QKeyEvent* event=nullptr);
    void cancelHover();
protected:
    bool eventFilter(QObject* object,QEvent* event)override;
public:
    EditorAssistance(CodeEditor* editor,int document,std::function<QStringList()> sources,
                     std::function<QString(const basic::HelpTopic&,bool)> render,
                     std::function<void(const basic::HelpTopic&)> context,
                     std::function<basic::DirectiveContext()> directives={});
};
