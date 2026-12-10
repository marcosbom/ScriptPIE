#pragma once
#include "BasicFormatter.h"
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QWidget>
#include <functional>

class CodeEditor;
class SnippetSession;
class LineNumbers : public QWidget {
    CodeEditor* editor_;
public:
    explicit LineNumbers(CodeEditor* editor);
    QSize sizeHint() const override;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
};
class CodeHighlighter : public QSyntaxHighlighter {
public:
    explicit CodeHighlighter(QTextDocument* document) : QSyntaxHighlighter(document) {}
protected:
    void highlightBlock(const QString& text) override;
};
class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
    friend class SnippetSession;
    SnippetSession* snippet_=nullptr;
    bool snippetFormatting_=false;
    LineNumbers* numbers_;
    int errorLine_ = -1;
    int executionLine_ = -1;
    std::function<bool(int)> breakpointAllowed_;
    bool formatting_ = false;
    int sourceIndex_ = 0;
    QTextBlock activeBlock_;
    std::function<QStringList()> sources_;
    void cursorMoved();
    void formatBlock(int line);
    void applyFormatting(const QVector<basic::Edit>& edits);
    QStringList formattingSources() const;
    void changeIndent(bool remove);
    void refreshSelections();
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    ~CodeEditor() override;
    void setPlainText(const QString& text);
    void setFormattingContext(std::function<QStringList()> sources, int index);
    void formatCurrentLine();
    void formatDocument();
    void formatIndented();
    bool findText(const QString& text,bool sensitive=false,bool backwards=false);
    void showExecution(int line,int column);
    void clearExecution();
    int executionLine()const{return executionLine_;}
    QList<int> breakpoints()const;
    void setBreakpoints(const QList<int>& lines);
    void setBreakpointValidator(std::function<bool(int)> validate){breakpointAllowed_=std::move(validate);}
    void toggleBreakpoint(int line=-1);
    int lineAtY(int y)const;
    int numberWidth() const;
    void paintNumbers(QPaintEvent* event);
    void showError(int line, int column);
    void clearError();
    void toggleComment();
    void insertSnippet(const QString& text);
    bool snippetActive()const;
    QString snippetField()const;
    void finishSnippet();
signals:
    void breakpointsChanged();
protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void insertFromMimeData(const QMimeData* source) override;
};
