#include "MainWindow.h"
#include "Platform.Windows/BundledSpx.h"
#include "ProjectFile.h"
#include "EditorAssistance.h"
#include "Platform.Windows/WindowsNative.h"
#include <algorithm>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QMessageBox>
#include <QProcess>
#include <QFileInfo>
#include <QStringConverter>
#include <QTemporaryDir>
#include <QTextBlock>

CodeEditor* MainWindow::editorForDocument(int document)const{
    if(document==0)return loop_;if(document==1)return functions_;if(document==2)return initialization_;
    return document>=3&&document-3<libraries_.size()?libraries_[document-3].editor:nullptr;
}
CodeEditor* MainWindow::currentEditor()const{return static_cast<CodeEditor*>(editors_->currentWidget());}
int MainWindow::documentForEditor(CodeEditor* editor)const{
    if(editor==loop_)return 0;if(editor==functions_)return 1;if(editor==initialization_)return 2;
    for(int i=0;i<libraries_.size();++i)if(libraries_[i].editor==editor)return i+3;
    return 0;
}
QVector<CodeEditor*> MainWindow::allEditors()const{
    QVector<CodeEditor*> result{loop_,functions_,initialization_};for(const auto& file:libraries_)if(file.editor)result<<file.editor;return result;
}
QString MainWindow::documentName(int document)const{
    if(document==pie::ProjectDependencyDocument)return "Propriedades → Dependências";
    if(document==0)return "Loop";if(document==1)return "Funções e Procedimentos";if(document==2)return "Inicialização";
    return document>=3&&document-3<libraries_.size()?libraries_[document-3].name:QString("Código");
}
void MainWindow::selectEditor(CodeEditor* editor){
    if(!editor)return;
    const int doc=documentForEditor(editor);
    if(editors_->indexOf(editor)<0){
        const int tab=editors_->addTab(editor,documentName(doc));
        if(doc>=3&&doc-3<libraries_.size()){
            const auto& unit=libraries_[doc-3];
            editors_->setTabToolTip(tab,unit.name+" "+QString::fromUtf8(pie::resourceOriginLabel(unit.origin,false))+" — "+QDir::toNativeSeparators(unit.path));
        }
    }
    editors_->setCurrentWidget(editor);
}
QString MainWindow::includeDirectory() const{
    return includeRoot_.isEmpty()?QDir(QCoreApplication::applicationDirPath()).filePath("Include"):includeRoot_;
}
QString MainWindow::libraryDirectory() const{
    return libraryRoot_.isEmpty()?QDir(QCoreApplication::applicationDirPath()).filePath("Library"):libraryRoot_;
}
pie::ProjectPaths MainWindow::projectPaths() const{
    pie::ProjectPaths paths;
    if(!projectPath_.isEmpty())paths.projectDirectory=QFileInfo(projectPath_).absolutePath().toUtf8().toStdString();
    paths.globalIncludeDir=includeDirectory().toUtf8().toStdString();
    paths.globalLibraryDir=libraryDirectory().toUtf8().toStdString();
    paths.bundledLibraries=pie::windowsBundledSpx();
    return paths;
}
std::vector<pie::ProjectDependency> MainWindow::projectDependencies() const{
    std::vector<pie::ProjectDependency> dependencies;
    QString error;
    if(!basic::decodeProjectProperties(projectProperties_,dependencies,error))
        throw pie::Error({0,0,pie::ProjectDependencyDocument},error.toStdString());
    return dependencies;
}
pie::IncludePlan MainWindow::projectIncludePlan(const std::vector<pie::ProjectDependency>& dependencies) const{
    auto plan=pie::prepareIncludes(initialization_->toPlainText().toStdString());
    pie::applyProjectDependencies(plan,dependencies);
    return plan;
}
basic::DirectiveContext MainWindow::directiveContext() const{
    basic::DirectiveContext ctx;
    const auto paths=projectPaths();
    ctx.unsavedProject=paths.projectDirectory.empty();
    for(const auto& item:pie::listAvailableIncludes(paths))
        ctx.includes.push_back({QString::fromUtf8(item.name),QString::fromUtf8(pie::resourceOriginLabel(item.origin,false)),QDir::toNativeSeparators(QString::fromUtf8(item.path))});
    for(const auto& item:pie::listAvailableLibraries(paths))
        ctx.libraries.push_back({QString::fromUtf8(item.name),QString::fromUtf8(pie::resourceOriginLabel(item.origin,true)),QDir::toNativeSeparators(QString::fromUtf8(item.path))});
    return ctx;
}
void MainWindow::refreshLibraries(bool reset){
    if(reset){
        for(auto& file:libraries_)if(file.editor){
            const int tab=editors_->indexOf(file.editor);
            if(tab>=0)editors_->removeTab(tab);
            file.editor->deleteLater();
        }
        libraries_.clear();
    }
    const auto available=pie::listAvailableIncludes(projectPaths());
    for(const auto& entry:available){
        const QString name=QString::fromUtf8(entry.name);
        const QString path=QString::fromUtf8(entry.path);
        auto same=[&](const ExternalSource& unit){return unit.name.compare(name,Qt::CaseInsensitive)==0;};
        auto found=std::find_if(libraries_.begin(),libraries_.end(),same);
        if(found==libraries_.end()){
            libraries_.push_back({name,path,entry.origin,nullptr,{}});
        }else{
            found->path=path;
            found->origin=entry.origin;
            if(found->editor){
                const int tab=editors_->indexOf(found->editor);
                if(tab>=0)editors_->setTabToolTip(tab,found->name+" "+QString::fromUtf8(pie::resourceOriginLabel(found->origin,false))+" — "+QDir::toNativeSeparators(found->path));
            }
        }
    }
}
CodeEditor* MainWindow::openCodeFile(int document,pie::Location source,const std::string* validatedText){
    auto& unit=libraries_[document-3];const auto path=unit.path;
    QFile file(path);
    if(!validatedText&&(!file.open(QIODevice::ReadOnly)||file.size()>1024*1024))throw pie::Error(source,"Nao foi possivel ler "+unit.name.toUtf8().toStdString()+" (limite 1 MiB).");
    const auto bytes=validatedText?QByteArray(validatedText->data(),qsizetype(validatedText->size())):file.readAll();
    QStringDecoder decode(QStringDecoder::Utf8);const QString sourceText=decode(bytes);
    if(decode.hasError())throw pie::Error(source,unit.name.toUtf8().toStdString()+" requer UTF-8 valido.");
    if(unit.editor){
        if(bytes!=unit.baseline&&!unit.editor->document()->isModified()){
            const int oldPosition=unit.editor->textCursor().position();unit.editor->setPlainText(sourceText);
            auto cursor=unit.editor->textCursor();cursor.setPosition(qMin(oldPosition,int(sourceText.size())));unit.editor->setTextCursor(cursor);
            unit.baseline=bytes;
            const int tab=editors_->indexOf(unit.editor);
            if(tab>=0)editors_->setTabToolTip(tab,unit.name+" "+QString::fromUtf8(pie::resourceOriginLabel(unit.origin,false))+" — "+QDir::toNativeSeparators(unit.path));
        }
        return unit.editor;
    }
    auto editor=new CodeEditor;editor->setParent(editors_);unit.editor=editor;unit.baseline=bytes;editor->setPlainText(sourceText);editor->setReadOnly(true);
    editor->setFormattingContext([this]{return sources();},document);
    QList<int> points;
    for(const auto& line:projectExtensions_["codeBreakpoints"].toObject()[unit.name.toCaseFolded()].toArray())if(line.toInt()>0)points.append(line.toInt());
    editor->setBreakpoints(points);
    editor->setBreakpointValidator([this,document](int line){return breakpointAllowed(document,line);});
    connect(editor,&CodeEditor::breakpointsChanged,this,[this]{syncBreakpoints();});
    new EditorAssistance(editor,document,[this]{return sources();},[this](const basic::HelpTopic& topic,bool detailed){return assistanceHelp(topic,detailed);},[this](const basic::HelpTopic& topic){contextualTopic_=topic;updateContextHelp();},[this]{return directiveContext();});
    return editor;
}
bool MainWindow::projectCodeSmoke(QString* detail){
    QTemporaryDir folder;if(!folder.isValid()){*detail="temporary source directory";return false;}
    QDir root(folder.path());if(!root.mkdir("GlobalInclude")||!root.mkdir("Projeto")||!QDir(folder.filePath("Projeto")).mkdir("Include")){*detail="create Include dirs";return false;}
    includeRoot_=folder.filePath("GlobalInclude");
    struct Reset {QString& inc;QString& lib;~Reset(){inc.clear();lib.clear();}} reset{includeRoot_,libraryRoot_};
    const QString code="Module Modulo\nFunction Ler() As Long\n    Return 27\nEnd Function\nEnd Module\n"
        "Class Extra\nPublic:\n    Property Get Filho() As Extra\n        Return Nothing\n    End Property\nEnd Class\n";
    functions_->setPlainText(code);
    QString error;
    if(!writeInclude(folder.filePath("GlobalInclude/Misto.spi"),error)||functions_->toPlainText()!=code){*detail="export SPI: "+error;return false;}
    const QString localOverride="Module Modulo\nFunction Ler() As Long\n    Return 99\nEnd Function\nEnd Module\n"
        "Class Extra\nPublic:\n    Property Get Filho() As Extra\n        Return Nothing\n    End Property\nEnd Class\n";
    resetProject();
    if(!projectPath_.isEmpty()||!functions_->toPlainText().isEmpty()||!initialization_->toPlainText().isEmpty()||!loop_->toPlainText().isEmpty()||watch_->rowCount()!=0){*detail="blank new project";return false;}
    if(editors_->count()!=3||editors_->tabText(2)!="Funções e Procedimentos"||findChild<QComboBox*>("routineList")||findChild<QComboBox*>("codeFileList")||!findChild<QAction*>("newProject")||!findChild<QMenuBar*>("mainMenuBar")){*detail="new project menu action and functions tab";return false;}
    initialization_->setPlainText("#If False Then\n#Include \"Ausente.spi\"\n#EndIf\n#Include \"Misto.spi\"\nPublic Raiz As New Extra\n");
    loop_->setPlainText("Raiz.");
    refreshLibraries();
    if(basic::completions(sources(),0,loop_->toPlainText().size()).items!=QStringList{"Filho"}){*detail="completion from SPI class";return false;}
    loop_->setPlainText("Dim resposta As Long = Modulo.Ler()\n");
    auto compiled=compileProject();pie::Runtime runtime(std::move(compiled));runtime.cycle({});
    if(std::get<int64_t>(runtime.variables().at("resposta"))!=27){*detail="included module did not run";return false;}
    auto editor=editorForDocument(3);
    if(!editor||!editor->isReadOnly()||editors_->count()!=3){*detail="SPI is read-only and not automatically displayed";return false;}
    showError(3,1,"erro de teste",3,5);
    if(currentEditor()!=editor||!editor->isReadOnly()||errors_->item(errors_->rowCount()-1,0)->text()!="Misto.spi"||editor->textCursor().blockNumber()!=2){*detail="SPI diagnostic navigation";return false;}
    editor->setBreakpoints({3});
    const auto project=folder.filePath("Projeto/Projeto.spie");
    if(!saveProject(project,false)||!loadProject(project)){*detail="external breakpoints project round trip";return false;}
    compileProject();
    if(!editorForDocument(3)||!editorForDocument(3)->breakpoints().contains(3)){*detail="SPI breakpoint origin preserved by filename";return false;}
    // Now verify hierarchical local resolution: ./Misto.spi shadows GlobalInclude/Misto.spi and ./Include/LocalSub.spi resolves
    QFile localShadow(folder.filePath("Projeto/Misto.spi"));if(!localShadow.open(QIODevice::WriteOnly)||localShadow.write(localOverride.toUtf8())<0){*detail="local shadow fixture";return false;}localShadow.close();
    QFile subInc(folder.filePath("Projeto/Include/LocalSub.spi"));if(!subInc.open(QIODevice::WriteOnly)||subInc.write("Function SubVal() As Long\n    Return 11\nEnd Function\n")<0){*detail="local subdir fixture";return false;}subInc.close();
    refreshLibraries();
    const auto incComp=basic::completions({"","","#Include \""},2,10,directiveContext());
    if(!incComp.items.contains("Misto.spi")||!incComp.items.contains("LocalSub.spi")||!incComp.displayItems.contains("Misto.spi  [Projeto]")||!incComp.displayItems.contains("LocalSub.spi  [Projeto/Include]")){*detail="hierarchical #Include autocomplete";return false;}
    {
        const auto origInit=initialization_->toPlainText();
        const auto origLoop=loop_->toPlainText();
        initialization_->setPlainText(origInit+"#Include \"LocalSub.spi\"\n");
        loop_->setPlainText("Dim resposta As Long = Modulo.Ler() + SubVal()\n");
        auto shadowed=compileProject();pie::Runtime rt(std::move(shadowed));rt.cycle({});
        if(std::get<int64_t>(rt.variables().at("resposta"))!=110){*detail="local SPI shadow + ./Include resolution";return false;}
        initialization_->setPlainText(origInit);
        loop_->setPlainText(origLoop);
    }
    QFile dependent(folder.filePath("GlobalInclude/Dependente.spi"));
    if(!dependent.open(QIODevice::WriteOnly)||dependent.write("Function Depender() As Boolean\n    Return Raiz Is Nothing\nEnd Function\n")<0){*detail="SPI dependency fixture";return false;}
    dependent.close();
    const auto original=initialization_->toPlainText();
    initialization_->setPlainText(original+"\n#Include \"Dependente.spi\"\n");
    try{compileProject();*detail="SPI must not read the project's Public variable";return false;}
    catch(const pie::Error& error){
        if(error.where.line!=2||documentName(error.where.document)!="Dependente.spi"||
           !QString::fromUtf8(error.what()).contains("Variavel externa em .spi")){
            *detail="unexpected SPI diagnostic: "+QString::fromUtf8(error.what());return false;
        }
    }
    initialization_->setPlainText(original);
    *detail="blank new project, functions tab, SPI export and reuse, hierarchical include resolution and shadowing, directive autocomplete, isolation of SPI variables, diagnostics and breakpoints";
    const auto spxExample=qEnvironmentVariable("SCRIPTPIE_SPX_TEST_PROJECT");
    if(!spxExample.isEmpty()){
        QTemporaryDir spxProject;
        const auto project=spxProject.filePath("Teste_SPX.spie");
        if(!spxProject.isValid()||!QFile::copy(spxExample,project)){*detail="isolated SPX test project";return false;}
        if(!loadProject(project)){*detail="SPX example project could not be opened";return false;}
        auto program=compileProject();program.nativeServices=pie::windowsNativeServices();
        pie::Runtime spx(std::move(program));spx.cycle({});
        if(std::get<int64_t>(spx.variables().at("primeiro"))!=42||std::get<int64_t>(spx.variables().at("segundo"))!=7||
           std::get<int64_t>(spx.variables().at("total"))!=49||std::get<int64_t>(spx.variables().at("resultado"))!=42||
           std::get<int64_t>(spx.variables().at("resultado64"))!=4294967297LL){*detail="SPX function, procedure and native object instances";return false;}
        *detail+="; independent SPX function, procedure, object and 64-bit values";
    }
    resetProject();
    bool acceptedProperties=false;
    QTimer propertiesInput;
    propertiesInput.setSingleShot(true);
    connect(&propertiesInput,&QTimer::timeout,this,[&]{
        auto* dialog=findChild<QDialog*>("projectPropertiesDialog");
        if(!dialog)return;
        auto* name=dialog->findChild<QLineEdit*>("projectName");
        auto* tree=dialog->findChild<QTreeWidget*>("projectDependencies");
        auto* buttons=dialog->findChild<QDialogButtonBox*>();
        if(!name||!tree||!buttons){dialog->reject();return;}
        name->setText("Teste de Dependências");
        for(const auto& file:{"Misto.spi","Regex.spx"}){
            const auto items=tree->findItems(file,Qt::MatchExactly|Qt::MatchRecursive);
            if(items.size()!=1){dialog->reject();return;}
            items.front()->setCheckState(0,Qt::Checked);
            if(items.front()->checkState(0)!=Qt::Checked){dialog->reject();return;}
        }
        acceptedProperties=true;
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    propertiesInput.start(0);
    editProjectProperties();
    propertiesInput.stop();
    if(!acceptedProperties||!propertiesModified_||!windowTitle().contains("Teste de Dependências")){
        *detail="properties dialog and dirty project title";return false;
    }
    loop_->setPlainText("Regex.");
    if(!basic::completions(sources(),0,loop_->toPlainText().size()).items.contains("Matches")){
        *detail="completion from selected SPX without directive";return false;
    }
    loop_->setPlainText("Dim resposta As Long = Modulo.Ler()\nRegex.Text = \"abc\"\n"
                        "If Regex.Matches(\"abc\") Then Debug.Print(\"Dependências OK: \" & (String)resposta)\n"
                        "If XInput.Attached And DualShock.Attached And Registry.KeyExists(\"HKCU\") Then Debug.Print(\"Windows SPX OK\")\n");
    const auto withProperties=folder.filePath("ComPropriedades.spie");
    if(!saveProject(withProperties,false)||!loadProject(withProperties)||propertiesModified_||
       projectDependencies().size()!=2||!initialization_->toPlainText().isEmpty()){
        *detail="properties roundtrip without directives";return false;
    }
    {
        auto fromProperties=compileProject();
        fromProperties.nativeServices=backend_->nativeServices();
        pie::Runtime projectRuntime(std::move(fromProperties));
        const auto cycle=projectRuntime.cycle({});
        projectRuntime.finishObjects();
        if(cycle.logs!=std::vector<std::string>{"Dependências OK: 27","Windows SPX OK"}){
            *detail="SPI and SPX loaded from properties in IDE";return false;
        }
    }
    const auto exe=folder.filePath("ComPropriedades.exe");
    bool exported=false;
    QString exportDetail;
    QTimer exportInput;
    exportInput.setSingleShot(true);
    connect(&exportInput,&QTimer::timeout,this,[&]{
        auto* dialog=findChild<QDialog*>("exportExeDialog");
        if(!dialog){exportDetail="dialog not open";return;}
        auto* path=dialog->findChild<QLineEdit*>("exportExecutablePath");
        if(!path){exportDetail="missing destination field";dialog->reject();return;}
        path->setText(exe);
        const auto buttons=dialog->findChildren<QPushButton*>();
        auto exportButton=std::find_if(buttons.begin(),buttons.end(),[](const QPushButton* button){
            return button->property("exportExecutableButton").toBool();
        });
        if(exportButton==buttons.end()){exportDetail="missing export button";dialog->reject();return;}
        QTimer closeMessage;
        closeMessage.setInterval(10);
        connect(&closeMessage,&QTimer::timeout,dialog,[&]{
            auto* box=dialog->findChild<QMessageBox*>();
            if(box&&box->isVisible()){
                exported=box->windowTitle()=="Executável Exportado";
                exportDetail=box->text()+" "+box->informativeText();
                box->accept();
            }
        });
        closeMessage.start();
        (*exportButton)->click();
        if(!exported)dialog->reject();
    });
    exportInput.start(0);
    exportExecutable();
    exportInput.stop();
    if(!exported||!QFileInfo::exists(exe)){*detail="IDE export selected dependencies: "+exportDetail;return false;}
    QProcess standalone;
    standalone.setWorkingDirectory(folder.path());
    standalone.start(exe,{"--headless-cycles","1"});
    if(!standalone.waitForFinished(10000)||standalone.exitStatus()!=QProcess::NormalExit||standalone.exitCode()!=0){
        QFile log(folder.filePath("ComPropriedades/ComPropriedades.log"));
        *detail="run IDE-generated bundle with selected dependencies: "+standalone.errorString();
        if(log.open(QIODevice::ReadOnly))*detail+="\n"+QString::fromUtf8(log.readAll());
        return false;
    }
    QFile standaloneLog(folder.filePath("ComPropriedades/ComPropriedades.log"));
    if(!standaloneLog.open(QIODevice::ReadOnly)){
        *detail="missing standalone log";
        return false;
    }
    const auto exportLog=standaloneLog.readAll();
    if(!exportLog.contains("Dependências OK: 27")||!exportLog.contains("Windows SPX OK")){
        *detail="standalone uses same SPI and SPX as IDE";return false;
    }
    includeRoot_=folder.filePath("Inexistente");
    try{compileProject();*detail="missing selected dependency compiled";return false;}
    catch(const pie::Error& error){
        if(error.where.document!=pie::ProjectDependencyDocument){*detail="missing dependency diagnostic source";return false;}
    }
    exportExecutable();
    if(errors_->rowCount()==0||errors_->item(errors_->rowCount()-1,0)->text()!="Propriedades → Dependências"){
        *detail="export validates before writing";return false;
    }
    *detail+="; project properties dialog, persisted dependencies, completion, IDE run, export and standalone";
    return true;
}
