#include "MainWindow.h"
#include "Core/Debug.h"
#include "Core/Symbols.h"
#include <QShortcut>
#include <QTextCursor>
#include <QRegularExpression>
#include <QTextBlock>
#include <QFile>
#include <QDir>
#include <QStringConverter>

QStringList MainWindow::sources()const{
    QStringList result{loop_->toPlainText(),functions_->toPlainText()};
    const auto initialization=initialization_->toPlainText();result<<initialization;
    pie::IncludePlan plan;
    std::set<std::string> active;
    try{plan=projectIncludePlan(projectDependencies());for(const auto& entry:plan.active)active.insert(pie::lower(entry.first));}catch(const pie::Error&){}
    for(const auto& item:libraries_){
        QString text;
        if(active.count(pie::lower(item.name.toUtf8().toStdString()))&&item.editor){
            text=item.editor->toPlainText();
        }else if(active.count(pie::lower(item.name.toUtf8().toStdString()))&&!item.path.isEmpty()){
            QFile file(item.path);
            if(file.open(QIODevice::ReadOnly)&&file.size()<=1024*1024){QStringDecoder decode(QStringDecoder::Utf8);text=decode(file.readAll());if(decode.hasError())text.clear();}
        }
        result<<text;
    }
    const auto paths=projectPaths();
    auto addLibrary=[&](const std::string& name,const pie::ProjectPaths& searchPaths){
        const auto resolved=pie::resolveLibraryManifest(name,searchPaths);
        if(!resolved)return;
        QFile file(QString::fromUtf8(resolved->path));
        if(!file.open(QIODevice::ReadOnly)||file.size()>16384)return;
        const auto stub=pie::spxIdeStub(file.readAll().toStdString(),name);
        if(!stub.empty())result<<QString::fromUtf8(stub);
    };
    std::set<std::string> explicitLibraries;
    for(const auto& [name,at]:plan.libraries){
        addLibrary(name,paths);
        explicitLibraries.insert(pie::lower(name));
    }
    pie::ProjectPaths bundledPaths;
    bundledPaths.globalLibraryDir=paths.globalLibraryDir;
    for(const auto& library:paths.bundledLibraries)
        if(!explicitLibraries.count(pie::lower(library.manifest)))addLibrary(library.manifest,bundledPaths);
    return result;
}
QWidget* MainWindow::createFindBar(){
    findBar_=new QWidget;findBar_->setObjectName("findBar");auto row=new QHBoxLayout(findBar_);row->setContentsMargins(5,4,5,4);row->setSpacing(6);
    row->addWidget(new QLabel("Buscar:"));findQuery_=new QLineEdit;findQuery_->setObjectName("findQuery");findQuery_->setPlaceholderText("Ctrl+F / F3");row->addWidget(findQuery_,1);
    findCase_=new QCheckBox("Aa");findCase_->setToolTip("Diferenciar maiúsculas e minúsculas");row->addWidget(findCase_);
    auto next=new QPushButton("Próximo");next->setObjectName("findNext");row->addWidget(next);
    auto close=new QPushButton("X");close->setObjectName("findClose");close->setToolTip("Fechar busca (Esc)");close->setFixedSize(28,28);close->setStyleSheet("QPushButton{padding:0;margin:0;font-family:Segoe UI;font-size:15px;font-weight:700;text-align:center;} QPushButton:hover{background:#44305f;}");row->addWidget(close);
    connect(next,&QPushButton::clicked,this,[this]{findNext();});connect(findQuery_,&QLineEdit::returnPressed,this,[this]{findNext();});
    connect(close,&QPushButton::clicked,this,[this]{findBar_->hide();currentEditor()->setFocus();});
    auto escape=new QShortcut(QKeySequence(Qt::Key_Escape),findBar_);escape->setContext(Qt::WidgetWithChildrenShortcut);connect(escape,&QShortcut::activated,this,[this]{findBar_->hide();currentEditor()->setFocus();});
    findBar_->hide();return findBar_;
}
void MainWindow::setupDebugUi(QHBoxLayout* footer){
    cycle_=new QPushButton("1 ciclo");cycle_->setObjectName("debugCycle");cycle_->setToolTip("Avançar até o início do próximo ciclo, respeitando breakpoints");
    cycle_->setStyleSheet("border:0;padding:2px 5px;background:transparent;color:#d6b2f5;");footer->addWidget(cycle_);
    connect(cycle_,&QPushButton::clicked,this,&MainWindow::stepCycle);connect(step_,&QPushButton::clicked,this,&MainWindow::stepLine);
    outlineTimer_.setSingleShot(true);outlineTimer_.setInterval(200);
    connect(&outlineTimer_,&QTimer::timeout,this,[this]{if(!engine_->running())refreshLibraries();});
    loop_->setBreakpointValidator([this](int line){return breakpointAllowed(0,line);});functions_->setBreakpointValidator([this](int line){return breakpointAllowed(1,line);});
    initialization_->setBreakpointValidator([this](int line){return breakpointAllowed(2,line);});
    for(auto editor:{loop_,functions_,initialization_}){
        connect(editor,&QPlainTextEdit::textChanged,this,[this]{outlineTimer_.start();});
        connect(editor,&CodeEditor::breakpointsChanged,this,[this]{syncBreakpoints();if(!loading_)saveTimer_.start(800);});
    }
    connect(engine_,&Engine::debugPaused,this,[this](int,int,int,const QString&,qulonglong){showPaused();},Qt::QueuedConnection);
}
void MainWindow::showFind(){
    currentEditor()->formatCurrentLine();auto selected=currentEditor()->textCursor().selectedText();if(!selected.isEmpty()&&!selected.contains(QChar::ParagraphSeparator))findQuery_->setText(selected);
    findBar_->show();findQuery_->setFocus();findQuery_->selectAll();
}
void MainWindow::findNext(bool backwards){
    if(findQuery_->text().isEmpty()){showFind();return;}
    if(currentEditor()->findText(findQuery_->text(),findCase_->isChecked(),backwards)){findQuery_->setStyleSheet("");currentEditor()->ensureCursorVisible();}
    else findQuery_->setStyleSheet("border:1px solid #b84d5b;");
}
void MainWindow::goToDeclaration(){
    auto source=currentEditor();source->formatCurrentLine();
    const auto reference=basic::referenceAt(source->toPlainText(),source->textCursor().position());
    if(reference.expression.contains('.'))try{
        auto program=compileProject();
        const int document=documentForEditor(source),line=source->textCursor().blockNumber()+1;
        const pie::Routine* scope=nullptr;
        for(const auto& [name,routine]:program.routines)if(routine.at.document==document&&routine.at.line<=line&&
           (!scope||routine.at.line>scope->at.line))scope=&routine;
        auto expr=reference.expression;expr.remove(QRegularExpression("\\s+"));
        const auto qualified=expr.toLower().toUtf8().toStdString();
        const auto target=pie::detail::bindRoutine(program,scope,qualified);
        const auto property=pie::detail::objectProperty(program,scope,qualified);
        const auto* destination=target.allowed?target.routine:property.getter?property.getter:property.setter?property.setter:property.objectSetter;
        if(destination){
            const auto at=destination->at;if(auto editor=editorForDocument(at.document)){
                selectEditor(editor);auto block=editor->document()->findBlockByNumber(at.line-1);
                if(block.isValid()){QTextCursor cursor(block);editor->setTextCursor(cursor);editor->centerCursor();editor->setFocus();return;}
            }
        }
    }catch(const pie::Error&){}
    if(!engine_->running())refreshLibraries();
    auto target=basic::findDeclaration(sources(),documentForEditor(source),source->textCursor().position());
    if(target.position<0){appendLog("Declaração não encontrada para o identificador atual.");return;}
    auto editor=editorForDocument(target.document);
    if(!editor&&target.document>=3&&target.document-3<libraries_.size())try{editor=openCodeFile(target.document,{target.line,1,target.document});}catch(const pie::Error& e){appendLog(QString::fromUtf8(e.what()));}
    if(!editor&&target.document>=3+libraries_.size()){appendLog("Símbolo declarado na biblioteca .spx externa.");return;}
    if(!editor)return;selectEditor(editor);QTextCursor cursor(editor->document());cursor.setPosition(target.position);editor->setTextCursor(cursor);editor->centerCursor();editor->setFocus();
}
void MainWindow::resumeUi(){pauseRequested_=false;++executionGeneration_;for(auto editor:allEditors())editor->clearExecution();updateExecutionButtons();state_->setText("●  Executando");state_->setStyleSheet("color:#76ec91;font-weight:600;");updateContextHelp();}
void MainWindow::stepLine(){if(!engine_->running()){start(pie::DebugControl::Mode::Line);return;}if(!engine_->paused())return;engine_->debugLine();resumeUi();}
void MainWindow::stepOver(){if(engine_->debugOver())resumeUi();}
void MainWindow::stepOut(){if(engine_->debugOut())resumeUi();}
void MainWindow::stepCycle(){if(!engine_->running()){start(pie::DebugControl::Mode::Cycle);return;}engine_->debugCycle();resumeUi();}
void MainWindow::showPaused(){
    if(!engine_->running()||!engine_->paused())return;
    pauseRequested_=false;++executionGeneration_;
    auto point=engine_->debugPoint();
    for(auto editor:allEditors())editor->clearExecution();
    if(point.at.line>0)if(auto editor=editorForDocument(point.at.document)){selectEditor(editor);editor->showExecution(point.at.line,point.at.column);}
    updateExecutionButtons();state_->setText("●  Pausado");state_->setStyleSheet("color:#ffe17b;font-weight:600;");refresh();updateContextHelp();
}
void MainWindow::syncBreakpoints(){pie::DebugControl::Breakpoints points;for(auto editor:allEditors()){auto doc=documentForEditor(editor);for(int line:editor->breakpoints())points.emplace(doc,line);}engine_->setBreakpoints(std::move(points));}
bool MainWindow::breakpointAllowed(int document,int line)const{
    if(engine_->running())return debugSites_.count({document,line})>0;
    try{auto program=compileProject();for(auto at:pie::debugLocations(program))if(at.document==document&&at.line==line)return true;return false;}
    catch(const pie::Error&){auto text=editorForDocument(document)->document()->findBlockByNumber(line-1).text().trimmed();static const QRegularExpression declaration("^(dim|static|const|type|declare|function|sub|public|private|end\\s+(type|function|sub))\\b",QRegularExpression::CaseInsensitiveOption);return !text.isEmpty()&&!text.startsWith("//")&&(!declaration.match(text).hasMatch()||text.contains('='));}
}
