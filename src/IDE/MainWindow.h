#pragma once
#include "CodeEditor.h"
#include "LanguageAssist.h"
#include "Engine.h"
#include "Platform.Windows/WindowsBackend.h"
#include "Core/ProjectProperties.h"
#include <QMainWindow>
#include <QSplitter>
#include <QTableWidget>
#include <QTreeWidget>
#include <QTabWidget>
#include <QTimer>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QTextBrowser>
#include <QLineEdit>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <memory>
#include <QJsonObject>

class ReferenceBrowser;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow();
    ~MainWindow() override;
    bool smokeTest(QString* detail);
    void openProjectFromCommandLine(const QString& path);
    bool projectCodeSmoke(QString* detail);
protected:
    void closeEvent(QCloseEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool nativeEvent(const QByteArray&,void*,qintptr*) override;
private:
    std::unique_ptr<pie::WindowsBackend> backend_;
    Engine* engine_;
    CodeEditor *loop_,*functions_,*initialization_;
    QTabWidget *editors_,*bottomTabs_;
    QTreeWidget* devices_;
    QTableWidget *watch_,*errors_,*variables_,*performance_;
    QPlainTextEdit* log_;
    QTextBrowser* help_;
    QLabel *state_,*status_,*position_,*filename_,*subtitle_,*noErrors_;
    QPushButton *run_,*stop_;
    QComboBox* fps_;
    QMenuBar* menuBar_=nullptr;
    QMenu *recentMenu_=nullptr,*examplesMenu_=nullptr;
    QAction *runAction_=nullptr,*stopAction_=nullptr;
    ReferenceBrowser* referenceBrowser_=nullptr;
    QString recentPath_;
    QStringList recentFiles_;
    QString examplesDirectory() const;
    QString docsDirectory() const;
    QString includeRoot_;
    QString libraryRoot_;
    QString includeDirectory() const;
    QString libraryDirectory() const;
    pie::ProjectPaths projectPaths() const;
    std::vector<pie::ProjectDependency> projectDependencies() const;
    pie::IncludePlan projectIncludePlan(const std::vector<pie::ProjectDependency>& dependencies) const;
    basic::DirectiveContext directiveContext() const;
    struct ExternalSource {QString name;QString path;pie::ResourceOrigin origin=pie::ResourceOrigin::Global;CodeEditor* editor=nullptr;QByteArray baseline;};
    QVector<ExternalSource> libraries_;
    void refreshLibraries(bool reset=false);
    CodeEditor* openCodeFile(int document,pie::Location source,const std::string* validatedText=nullptr);
    QPushButton *cycle_=nullptr,*step_=nullptr;
    QWidget* findBar_=nullptr;
    QLineEdit* findQuery_=nullptr;
    QCheckBox* findCase_=nullptr;
    QTimer outlineTimer_;
    basic::HelpTopic contextualTopic_;
    void setupAssistance();
    QString assistanceHelp(const basic::HelpTopic& topic,bool detailed)const;
    void updateContextHelp();
    std::set<std::pair<int,int>> debugSites_;
    QSplitter *horizontal_,*vertical_,*left_;
    QTimer deviceTimer_,monitorTimer_,saveTimer_;
    QString projectPath_,sessionPath_;
    QJsonObject projectExtensions_;
    QJsonObject projectProperties_;
    bool propertiesModified_=false;
    QString deviceSignature_;
    uint64_t joystickDisconnectGeneration_=0;
    uint64_t wiimoteDisconnectGeneration_=0;
    bool errorState_=false,loading_=false;
    bool pauseRequested_=false;
    quint64 executionGeneration_=0;
    void toggleExecution();
    void updateExecutionButtons();
    void buildUi();
    void start(pie::DebugControl::Mode mode=pie::DebugControl::Mode::Run);
    void stop();
    void refresh();
    void refreshDevices(const std::vector<pie::Device>&);
    void addWatch(const QString& expression=QString());
    void appendLog(const QString& text);
    void showError(int line,int column,const QString& description,int tab=0,int number=0);
    void setStopped();
    void insertSnippet(const QString& kind);
    void buildMenus(QHBoxLayout* titleBarLayout);
    void loadRecentFiles();
    void saveRecentFiles() const;
    void recordRecentFile(const QString& path);
    void rebuildRecentMenu();
    void rebuildExamplesMenu();
    void openProjectPath(const QString& path);
    void openProject();
    bool loadProject(const QString& path);
    bool saveProject(const QString& path,bool reportError=true);
    bool saveCurrent();
    bool saveAs();
    void newProject();
    void resetProject();
    void updateTitleSubtitle();
    void editProjectProperties();
    QString projectDisplayName() const;
    void openProjectFolder() const;
    void openLibraryManager();
    void importLibrary();
    void importInclude();
    void showShortcutsDialog();
    void showAboutDialog();
    ReferenceBrowser* ensureReferenceBrowser();
    void openObjectBrowser();
    void openDocumentation();
    void openContextReference();
    void exportFunctions();
    void exportExecutable();
    bool writeInclude(const QString& path,QString& error) const;
    CodeEditor* currentEditor()const;
    CodeEditor* editorForDocument(int document)const;
    int documentForEditor(CodeEditor* editor)const;
    void selectEditor(CodeEditor* editor);
    QVector<CodeEditor*> allEditors()const;
    QString documentName(int document)const;
    pie::Program compileProject(std::vector<std::string>* notices=nullptr,pie::ProjectResources* resolved=nullptr)const;
    QStringList sources()const;
    QWidget* createFindBar();
    void setupDebugUi(QHBoxLayout* footer);
    void showFind();
    void findNext(bool backwards=false);
    void goToDeclaration();
    void stepLine();
    void stepOver();
    void stepOut();
    void stepCycle();
    void resumeUi();
    void syncBreakpoints();
    bool breakpointAllowed(int document,int line)const;
    void showPaused();
};
