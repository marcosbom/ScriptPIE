#include "MainWindow.h"
#include "ReferenceBrowser.h"
#include "Core/Version.h"
#include <QApplication>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace {

constexpr int MaxRecentProjects = 10;

QString canonicalCleanPath(const QString& path) {
    if (path.isEmpty()) return {};
    QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical);
}

QString extractSpxBinaryName(const QString& manifestPath) {
    QFile f(manifestPath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QString text = QString::fromUtf8(f.read(16384));
    static const QRegularExpression re(R"(^\s*Binary\s+\"([^\"]+)\")", QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(text);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

bool directivePresentInInit(const QString& initText, const QString& keyword, const QString& filename) {
    const QString escaped = QRegularExpression::escape(filename);
    const QRegularExpression re(
        QString(R"(^\s*#%1\s+\"%2\")").arg(keyword, escaped),
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    return re.match(initText).hasMatch();
}

void insertDirectiveIntoEditor(CodeEditor* editor, const QString& directiveLine) {
    if (!editor) return;
    QString text = editor->toPlainText();
    if (!text.isEmpty() && !text.startsWith('\n')) {
        text = directiveLine + "\n" + text;
    } else {
        text = directiveLine + "\n" + text;
    }
    editor->setPlainText(text);
}

struct ExampleFolderMeta {
    const char* key;
    const char* label;
    int order;
};

QString exampleFolderLabel(const QString& folderName, int* sortOrder = nullptr) {
    static const ExampleFolderMeta kFolders[] = {
        {"basico",             "Básico",                 10},
        {"tipos",              "Tipos e Estruturas",     20},
        {"texto",              "Texto e Strings",        30},
        {"funcoes_modulos",    "Funções e Módulos",      40},
        {"spx_minimo",         "SPX Mínimo",             45},
        {"tempo_concorrencia", "Tempo e Concorrência",   50},
        {"matematica_dsp",     "Matemática e DSP",       60},
        {"controles",          "Controles e Jogos",      70},
        {"wiimote",            "Wiimote",                75},
        {"hardware",           "Hardware e Comunicação", 80},
        {"audio_voz",          "Áudio e Voz",            90},
        {"windows_sistema",    "Windows e Sistema",     100},
        {"ide_depuracao",      "IDE e Depuração",       110},
    };
    const QString low = folderName.toLower();
    for (const auto& entry : kFolders) {
        if (low == QLatin1String(entry.key)) {
            if (sortOrder) *sortOrder = entry.order;
            return QString::fromUtf8(entry.label);
        }
    }
    if (sortOrder) *sortOrder = 1000;
    QString pretty = folderName;
    pretty.replace('_', ' ');
    return pretty;
}

bool populateExamplesRecursive(QMenu* menu, const QDir& dir, const QString& baseDir,
                               const std::function<void(const QString&)>& onOpen) {
    bool addedAny = false;

    QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    std::sort(subdirs.begin(), subdirs.end(), [](const QFileInfo& a, const QFileInfo& b) {
        int oa = 0, ob = 0;
        const QString la = exampleFolderLabel(a.fileName(), &oa);
        const QString lb = exampleFolderLabel(b.fileName(), &ob);
        if (oa != ob) return oa < ob;
        return la.compare(lb, Qt::CaseInsensitive) < 0;
    });
    for (const QFileInfo& subInfo : subdirs) {
        QMenu* subMenu = new QMenu(exampleFolderLabel(subInfo.fileName()), menu);
        subMenu->setToolTipsVisible(true);
        if (populateExamplesRecursive(subMenu, QDir(subInfo.absoluteFilePath()), baseDir, onOpen)) {
            menu->addMenu(subMenu);
            addedAny = true;
        } else {
            delete subMenu;
        }
    }

    const QFileInfoList files = dir.entryInfoList(QStringList{"*.spie"}, QDir::Files, QDir::Name | QDir::IgnoreCase);
    if (!files.isEmpty() && addedAny) {
        menu->addSeparator();
    }
    for (const QFileInfo& fileInfo : files) {
        const QString fullPath = fileInfo.absoluteFilePath();
        QString label = fileInfo.completeBaseName();
        label.replace('_', ' ');
        QAction* act = menu->addAction(label);
        const QString rel = QDir(baseDir).relativeFilePath(fullPath);
        act->setToolTip(QDir::toNativeSeparators(rel));
        QObject::connect(act, &QAction::triggered, menu, [onOpen, fullPath] { onOpen(fullPath); });
        addedAny = true;
    }
    return addedAny;
}

bool extractZipWithTar(const QString& zipPath, const QString& destinationDir, QString& error) {
    QDir().mkpath(destinationDir);
    QProcess proc;
    proc.setProgram("tar.exe");
    proc.setArguments({"-xf", QDir::toNativeSeparators(zipPath), "-C", QDir::toNativeSeparators(destinationDir)});
    proc.start();
    if (!proc.waitForStarted(5000)) {
        error = "Não foi possível iniciar tar.exe para extrair o pacote ZIP.";
        return false;
    }
    if (!proc.waitForFinished(120000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString errOut = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
        error = errOut.isEmpty() ? "Falha ao extrair o pacote ZIP." : errOut;
        return false;
    }
    return true;
}

bool zipHasTopLevelLibraryFolder(const QString& zipPath) {
    QProcess proc;
    proc.setProgram("tar.exe");
    proc.setArguments({"-tf", QDir::toNativeSeparators(zipPath)});
    proc.start();
    if (!proc.waitForFinished(15000) || proc.exitCode() != 0) return false;
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    for (const QString& rawLine : out.split('\n', Qt::SkipEmptyParts)) {
        const QString line = rawLine.trimmed().replace('\\', '/');
        if (line.startsWith("Library/", Qt::CaseInsensitive)) return true;
    }
    return false;
}

} // namespace

QString MainWindow::examplesDirectory() const {
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates{
        appDir.filePath("examples"),
        QDir::cleanPath(appDir.filePath("../../examples")),
        QDir::cleanPath(appDir.filePath("../examples")),
    };
    for (const QString& path : candidates) {
        if (QDir(path).exists()) return path;
    }
    return appDir.filePath("examples");
}

QString MainWindow::docsDirectory() const {
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates{
        appDir.filePath("docs"),
        QDir::cleanPath(appDir.filePath("../../docs")),
        QDir::cleanPath(appDir.filePath("../docs")),
    };
    for (const QString& path : candidates) {
        if (QDir(path).exists()) return path;
    }
    return appDir.filePath("docs");
}

ReferenceBrowser* MainWindow::ensureReferenceBrowser() {
    if (referenceBrowser_) return referenceBrowser_;
    ReferenceBrowser::Callbacks cb;
    cb.projectPaths = [this] { return projectPaths(); };
    cb.sources = [this] { return sources(); };
    cb.docsDirectory = [this] { return docsDirectory(); };
    cb.insertText = [this](const QString& snippet) {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) {
            ed->insertPlainText(snippet);
            activateWindow();
            raise();
            ed->setFocus();
        }
    };
    cb.insertLibraryDirective = [this](const QString& spxName) {
        if (spxName.isEmpty()) return;
        if (!directivePresentInInit(initialization_->toPlainText(), "Library", spxName)) {
            insertDirectiveIntoEditor(initialization_, QString("#Library \"%1\"").arg(spxName));
            appendLog("Adicionado na Inicialização: #Library \"" + spxName + "\"");
        }
    };
    cb.goToLocation = [this](int doc, int line1) {
        if (auto* ed = editorForDocument(doc)) {
            selectEditor(ed);
            const QTextBlock block = ed->document()->findBlockByNumber(qMax(0, line1 - 1));
            if (block.isValid()) {
                QTextCursor c(block);
                ed->setTextCursor(c);
                ed->centerCursor();
            }
            activateWindow();
            raise();
            ed->setFocus();
        }
    };
    cb.openDocsFolder = [this] {
        const QString docs = docsDirectory();
        if (QDir(docs).exists()) QDesktopServices::openUrl(QUrl::fromLocalFile(docs));
        else QMessageBox::information(this, "Documentação", "Pasta docs/ não encontrada nesta instalação.");
    };
    referenceBrowser_ = new ReferenceBrowser(std::move(cb));
    return referenceBrowser_;
}

void MainWindow::openObjectBrowser() {
    ensureReferenceBrowser()->showObjectBrowser();
}

void MainWindow::openDocumentation() {
    ensureReferenceBrowser()->showDocumentation();
}

void MainWindow::openContextReference() {
    QString expr;
    if (auto* ed = currentEditor()) {
        const auto ref = basic::referenceAt(ed->toPlainText(), ed->textCursor().position());
        expr = !ref.expression.isEmpty() ? ref.expression : ref.word;
    }
    ensureReferenceBrowser()->openContextHelp(expr);
}

void MainWindow::updateTitleSubtitle() {
    const QString ver = QString::fromUtf8(pie::appVersion());
    const QString proj = projectDisplayName();
    if (subtitle_) {
        subtitle_->setText(QString("v%1  │  %2").arg(ver, proj));
    }
    setWindowTitle(QString("%1 — ScriptPIE v%2").arg(proj, ver));
}

void MainWindow::loadRecentFiles() {
    recentFiles_.clear();
    if (recentPath_.isEmpty()) return;
    QFile f(recentPath_);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) return;
    for (const QJsonValue& v : doc.array()) {
        const QString p = canonicalCleanPath(v.toString());
        if (!p.isEmpty() && QFileInfo::exists(p) && !recentFiles_.contains(p, Qt::CaseInsensitive)) {
            recentFiles_.append(p);
            if (recentFiles_.size() >= MaxRecentProjects) break;
        }
    }
}

void MainWindow::saveRecentFiles() const {
    if (recentPath_.isEmpty() || qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")) return;
    QJsonArray arr;
    for (const QString& p : recentFiles_) arr.append(p);
    QSaveFile out(recentPath_);
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    out.commit();
}

void MainWindow::recordRecentFile(const QString& path) {
    if (path.isEmpty() || qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")) return;
    const QString clean = canonicalCleanPath(path);
    const QString cleanSession = canonicalCleanPath(sessionPath_);
    if (clean.isEmpty() || clean.compare(cleanSession, Qt::CaseInsensitive) == 0) return;
    if (!clean.endsWith(".spie", Qt::CaseInsensitive)) return;

    for (int i = recentFiles_.size() - 1; i >= 0; --i) {
        if (recentFiles_[i].compare(clean, Qt::CaseInsensitive) == 0) {
            recentFiles_.removeAt(i);
        }
    }
    recentFiles_.prepend(clean);
    while (recentFiles_.size() > MaxRecentProjects) recentFiles_.removeLast();
    saveRecentFiles();
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu() {
    if (!recentMenu_) return;
    recentMenu_->clear();
    int shown = 0;
    for (const QString& path : recentFiles_) {
        if (!QFileInfo::exists(path)) continue;
        ++shown;
        const QString label = QString("%1. %2").arg(shown).arg(QFileInfo(path).fileName());
        QAction* act = recentMenu_->addAction(label);
        act->setToolTip(QDir::toNativeSeparators(path));
        connect(act, &QAction::triggered, this, [this, path] { openProjectPath(path); });
        if (shown >= MaxRecentProjects) break;
    }
    if (shown == 0) {
        QAction* empty = recentMenu_->addAction("(Nenhum projeto recente)");
        empty->setEnabled(false);
    } else {
        recentMenu_->addSeparator();
        QAction* clearAct = recentMenu_->addAction("Limpar lista de recentes");
        connect(clearAct, &QAction::triggered, this, [this] {
            recentFiles_.clear();
            saveRecentFiles();
            rebuildRecentMenu();
        });
    }
}

void MainWindow::rebuildExamplesMenu() {
    if (!examplesMenu_) return;
    examplesMenu_->clear();
    const QString dirPath = examplesDirectory();
    const QDir dir(dirPath);
    if (!dir.exists() || !populateExamplesRecursive(examplesMenu_, dir, dirPath, [this](const QString& path) { openProjectPath(path); })) {
        QAction* empty = examplesMenu_->addAction("(Nenhum exemplo encontrado em examples/)");
        empty->setEnabled(false);
    }
}

void MainWindow::openProjectPath(const QString& path) {
    if (path.isEmpty()) return;
    if (!QFileInfo::exists(path)) {
        QMessageBox::warning(this, "Abrir projeto", "Arquivo não encontrado:\n" + QDir::toNativeSeparators(path));
        return;
    }
    if (engine_->running()) stop();
    if (!saveProject(sessionPath_, false)) {
        appendLog("A sessão atual não pôde ser preservada.");
        return;
    }
    if (!loadProject(path)) {
        QMessageBox::warning(this, "Abrir projeto", "Arquivo inválido. Veja o log.");
    }
}

bool MainWindow::saveCurrent() {
    if (projectPath_.isEmpty()) return saveAs();
    if (!saveProject(projectPath_)) return false;
    refreshLibraries();
    filename_->setText(QFileInfo(projectPath_).fileName());
    updateTitleSubtitle();
    for (auto editor : {loop_, functions_, initialization_}) editor->document()->setModified(false);
    propertiesModified_ = false;
    recordRecentFile(projectPath_);
    appendLog("Projeto salvo: " + projectPath_);
    return true;
}

void MainWindow::openProjectFolder() const {
    const QString dir = projectPath_.isEmpty()
        ? QCoreApplication::applicationDirPath()
        : QFileInfo(projectPath_).absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void MainWindow::buildMenus(QHBoxLayout* titleBarLayout) {
    menuBar_ = new QMenuBar;
    menuBar_->setObjectName("mainMenuBar");
    menuBar_->setNativeMenuBar(false);
    menuBar_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

    // --- Arquivo ---
    QMenu* fileMenu = menuBar_->addMenu("&Arquivo");
    fileMenu->setObjectName("fileMenu");

    QAction* actNew = fileMenu->addAction("Novo projeto");
    actNew->setObjectName("newProject");
    actNew->setShortcut(QKeySequence::New);
    connect(actNew, &QAction::triggered, this, &MainWindow::newProject);

    QAction* actOpen = fileMenu->addAction("Abrir projeto…");
    actOpen->setObjectName("openProject");
    actOpen->setShortcut(QKeySequence::Open);
    connect(actOpen, &QAction::triggered, this, &MainWindow::openProject);

    recentMenu_ = fileMenu->addMenu("Recentes");
    recentMenu_->setObjectName("recentMenu");
    recentMenu_->setToolTipsVisible(true);
    connect(recentMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);

    examplesMenu_ = fileMenu->addMenu("Exemplos");
    examplesMenu_->setObjectName("examplesMenu");
    examplesMenu_->setToolTipsVisible(true);
    connect(examplesMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildExamplesMenu);

    fileMenu->addSeparator();

    QAction* actSave = fileMenu->addAction("Salvar");
    actSave->setObjectName("saveProject");
    actSave->setShortcut(QKeySequence::Save);
    connect(actSave, &QAction::triggered, this, &MainWindow::saveCurrent);

    QAction* actSaveAs = fileMenu->addAction("Salvar como…");
    actSaveAs->setObjectName("saveProjectAs");
    actSaveAs->setShortcut(QKeySequence("Ctrl+Shift+S"));
    connect(actSaveAs, &QAction::triggered, this, &MainWindow::saveAs);

    fileMenu->addSeparator();

    QAction* actExportSpi = fileMenu->addAction("Exportar Funções como .spi…");
    actExportSpi->setObjectName("exportSpiAction");
    connect(actExportSpi, &QAction::triggered, this, &MainWindow::exportFunctions);

    QAction* actExportExe = fileMenu->addAction("Exportar Executável (.exe)…");
    actExportExe->setObjectName("exportExeAction");
    connect(actExportExe, &QAction::triggered, this, &MainWindow::exportExecutable);

    QAction* actOpenFolder = fileMenu->addAction("Abrir pasta do projeto");
    connect(actOpenFolder, &QAction::triggered, this, &MainWindow::openProjectFolder);

    fileMenu->addSeparator();

    QAction* actExit = fileMenu->addAction("Sair\tAlt+F4");
    connect(actExit, &QAction::triggered, this, &QWidget::close);

    // --- Editar ---
    QMenu* editMenu = menuBar_->addMenu("&Editar");
    editMenu->setObjectName("editMenu");

    connect(editMenu->addAction("Desfazer\tCtrl+Z"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) ed->undo();
    });
    connect(editMenu->addAction("Refazer\tCtrl+Y"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) ed->redo();
    });
    editMenu->addSeparator();
    connect(editMenu->addAction("Recortar\tCtrl+X"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) ed->cut();
    });
    connect(editMenu->addAction("Copiar\tCtrl+C"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor()) ed->copy();
    });
    connect(editMenu->addAction("Colar\tCtrl+V"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) ed->paste();
    });
    connect(editMenu->addAction("Selecionar tudo\tCtrl+A"), &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor()) ed->selectAll();
    });
    editMenu->addSeparator();

    QAction* actFind = editMenu->addAction("Localizar…");
    actFind->setShortcut(QKeySequence::Find);
    connect(actFind, &QAction::triggered, this, &MainWindow::showFind);

    QAction* actFindNext = editMenu->addAction("Localizar próxima");
    actFindNext->setShortcut(QKeySequence("F3"));
    connect(actFindNext, &QAction::triggered, this, [this] { findNext(false); });

    QAction* actFindPrev = editMenu->addAction("Localizar anterior");
    actFindPrev->setShortcut(QKeySequence("Shift+F3"));
    connect(actFindPrev, &QAction::triggered, this, [this] { findNext(true); });

    editMenu->addSeparator();

    QAction* actFormat = editMenu->addAction("Formatar e indentar");
    actFormat->setShortcut(QKeySequence("Ctrl+T"));
    connect(actFormat, &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor(); ed && !ed->isReadOnly()) ed->formatIndented();
    });

    QAction* actGoToDecl = editMenu->addAction("Ir para declaração");
    actGoToDecl->setShortcut(QKeySequence("Shift+F2"));
    connect(actGoToDecl, &QAction::triggered, this, &MainWindow::goToDeclaration);

    // --- Projeto ---
    QMenu* projectMenu = menuBar_->addMenu("&Projeto");
    projectMenu->setObjectName("projectMenu");
    auto* propertiesAction=projectMenu->addAction("Propriedades…");
    propertiesAction->setObjectName("projectPropertiesAction");
    propertiesAction->setShortcut(QKeySequence("Alt+Return"));
    connect(propertiesAction,&QAction::triggered,this,&MainWindow::editProjectProperties);
    projectMenu->addSeparator();

    QAction* actManager = projectMenu->addAction("Gerenciar Bibliotecas e Includes (.spx / .spi)…");
    actManager->setObjectName("libraryManagerAction");
    connect(actManager, &QAction::triggered, this, &MainWindow::openLibraryManager);

    projectMenu->addSeparator();

    connect(projectMenu->addAction("Importar Biblioteca (.spx / .zip)…"), &QAction::triggered, this, &MainWindow::importLibrary);
    connect(projectMenu->addAction("Importar Include (.spi)…"), &QAction::triggered, this, &MainWindow::importInclude);
    connect(projectMenu->addAction("Exportar Funções como .spi…"), &QAction::triggered, this, &MainWindow::exportFunctions);

    projectMenu->addSeparator();

    connect(projectMenu->addAction("Abrir pasta Library"), &QAction::triggered, this, [this] {
        const QString dir = libraryDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    connect(projectMenu->addAction("Abrir pasta Include"), &QAction::triggered, this, [this] {
        const QString dir = includeDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    connect(projectMenu->addAction("Atualizar bibliotecas"), &QAction::triggered, this, [this] {
        refreshLibraries(true);
        if (referenceBrowser_) referenceBrowser_->refreshAll();
        appendLog("Bibliotecas e includes atualizados.");
    });

    // --- Executar ---
    // Note: F5/F8/F12 are handled on key release by ReleaseKeys; display shortcut text without QAction::setShortcut
    // so Qt does not fire a duplicate key-press trigger.
    QMenu* runMenu = menuBar_->addMenu("E&xecutar");
    runMenu->setObjectName("runMenu");

    runAction_ = runMenu->addAction("Executar / Pausar\tF5");
    connect(runAction_, &QAction::triggered, this, &MainWindow::toggleExecution);

    connect(runMenu->addAction("Passo para dentro\tF8"), &QAction::triggered, this, &MainWindow::stepLine);
    connect(runMenu->addAction("Passar por cima\tShift+F8"), &QAction::triggered, this, &MainWindow::stepOver);
    connect(runMenu->addAction("Sair da rotina\tCtrl+F8"), &QAction::triggered, this, &MainWindow::stepOut);
    connect(runMenu->addAction("Avançar 1 ciclo"), &QAction::triggered, this, &MainWindow::stepCycle);

    stopAction_ = runMenu->addAction("Parar\tF12");
    stopAction_->setEnabled(false);
    connect(stopAction_, &QAction::triggered, this, &MainWindow::stop);

    runMenu->addSeparator();

    QAction* actBp = runMenu->addAction("Alternar Breakpoint");
    actBp->setShortcut(QKeySequence("F9"));
    connect(actBp, &QAction::triggered, this, [this] {
        if (auto* ed = currentEditor()) ed->toggleBreakpoint();
    });

    connect(runMenu->addAction("Limpar Saída (Log)"), &QAction::triggered, this, [this] {
        if (log_) log_->clear();
    });

    // --- Ajuda ---
    QMenu* helpMenu = menuBar_->addMenu("A&juda");
    helpMenu->setObjectName("helpMenu");

    QAction* actObjBrowser = helpMenu->addAction("Navegador de Objetos…");
    actObjBrowser->setObjectName("objectBrowserAction");
    actObjBrowser->setShortcut(QKeySequence("F2"));
    connect(actObjBrowser, &QAction::triggered, this, &MainWindow::openObjectBrowser);

    QAction* actDocs = helpMenu->addAction("Documentação Interativa…");
    actDocs->setObjectName("documentationAction");
    actDocs->setShortcut(QKeySequence("F1"));
    connect(actDocs, &QAction::triggered, this, &MainWindow::openContextReference);

    helpMenu->addSeparator();

    connect(helpMenu->addAction("Abrir pasta de Documentação (docs)"), &QAction::triggered, this, [this] {
        const QString docs = docsDirectory();
        if (QDir(docs).exists()) QDesktopServices::openUrl(QUrl::fromLocalFile(docs));
        else QMessageBox::information(this, "Documentação", "Pasta docs/ não encontrada nesta instalação.");
    });

    QAction* actShortcuts = helpMenu->addAction("Atalhos de Teclado…");
    actShortcuts->setObjectName("shortcutsAction");
    connect(actShortcuts, &QAction::triggered, this, &MainWindow::showShortcutsDialog);

    helpMenu->addSeparator();

    QAction* actAbout = helpMenu->addAction("Sobre o ScriptPIE…");
    actAbout->setObjectName("aboutAction");
    connect(actAbout, &QAction::triggered, this, &MainWindow::showAboutDialog);

    for (QAction* act : menuBar_->findChildren<QAction*>()) {
        if (!act->shortcut().isEmpty()) {
            act->setShortcutContext(Qt::WindowShortcut);
            addAction(act);
        }
    }
    titleBarLayout->addWidget(menuBar_);
}

void MainWindow::importLibrary() {
    const QString selected = QFileDialog::getOpenFileName(
        this,
        "Importar Biblioteca (.spx) ou Pacote (.zip)",
        QCoreApplication::applicationDirPath(),
        "Bibliotecas e Pacotes (*.spx *.zip);;Manifesto SPX (*.spx);;Pacote ZIP (*.zip)");
    if (selected.isEmpty()) return;

    const bool hasSavedProject = !projectPath_.isEmpty();
    bool installInProject = false;
    if (hasSavedProject) {
        QMessageBox box(this);
        box.setWindowTitle("Destino da Biblioteca");
        box.setText("Onde deseja instalar esta biblioteca?");
        box.setInformativeText(QString("Global: %1\nProjeto: %2")
            .arg(QDir::toNativeSeparators(libraryDirectory()),
                 QDir::toNativeSeparators(QDir(QFileInfo(projectPath_).absolutePath()).filePath("Library"))));
        auto* btnGlobal = box.addButton("Global (Library/)", QMessageBox::AcceptRole);
        auto* btnProj = box.addButton("Projeto atual (./Library/)", QMessageBox::ActionRole);
        box.addButton("Cancelar", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == btnProj) installInProject = true;
        else if (box.clickedButton() != btnGlobal) return;
    }

    const QString targetLibDir = installInProject
        ? QDir(QFileInfo(projectPath_).absolutePath()).filePath("Library")
        : libraryDirectory();
    QDir().mkpath(targetLibDir);

    const QFileInfo srcInfo(selected);
    if (srcInfo.suffix().compare("zip", Qt::CaseInsensitive) == 0) {
        const bool hasLibFolder = zipHasTopLevelLibraryFolder(selected);
        const QString destDir = hasLibFolder
            ? (installInProject ? QFileInfo(projectPath_).absolutePath() : QCoreApplication::applicationDirPath())
            : targetLibDir;
        QString err;
        if (!extractZipWithTar(selected, destDir, err)) {
            QMessageBox::warning(this, "Importar Pacote", "Erro ao extrair pacote:\n" + err);
            return;
        }
        refreshLibraries(true);
        appendLog("Pacote de biblioteca extraído em: " + QDir::toNativeSeparators(destDir));
        QMessageBox::information(this, "Importar Pacote",
            "Pacote importado com sucesso em:\n" + QDir::toNativeSeparators(destDir));
        return;
    }

    // Single .spx file (+ matching binary DLL in same directory if present)
    const QString dstSpx = QDir(targetLibDir).filePath(srcInfo.fileName());
    if (QFileInfo::exists(dstSpx)) {
        if (QMessageBox::question(this, "Importar Biblioteca",
                QString("Substituir o arquivo existente?\n%1").arg(QDir::toNativeSeparators(dstSpx)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        QFile::remove(dstSpx);
    }
    if (!QFile::copy(selected, dstSpx)) {
        QMessageBox::warning(this, "Importar Biblioteca", "Não foi possível copiar " + srcInfo.fileName());
        return;
    }

    QString summary = "Importado: " + srcInfo.fileName();
    const QString binName = extractSpxBinaryName(dstSpx);
    if (!binName.isEmpty()) {
        const QString srcBin = srcInfo.dir().filePath(binName);
        if (QFileInfo::exists(srcBin)) {
            const QString dstBin = QDir(targetLibDir).filePath(binName);
            if (QFileInfo::exists(dstBin)) QFile::remove(dstBin);
            if (QFile::copy(srcBin, dstBin)) {
                summary += " + " + binName;
            }
        } else {
            summary += QString("\nAviso: binário \"%1\" não estava na mesma pasta do .spx.").arg(binName);
        }
    }

    refreshLibraries(true);
    appendLog(summary);
    QMessageBox::information(this, "Importar Biblioteca", summary);
}

void MainWindow::importInclude() {
    const QString selected = QFileDialog::getOpenFileName(
        this,
        "Importar Include (.spi)",
        QCoreApplication::applicationDirPath(),
        "Include ScriptPIE (*.spi)");
    if (selected.isEmpty()) return;

    const bool hasSavedProject = !projectPath_.isEmpty();
    bool installInProject = false;
    if (hasSavedProject) {
        QMessageBox box(this);
        box.setWindowTitle("Destino do Include");
        box.setText("Onde deseja instalar este arquivo .spi?");
        auto* btnGlobal = box.addButton("Global (Include/)", QMessageBox::AcceptRole);
        auto* btnProj = box.addButton("Projeto atual (./Include/)", QMessageBox::ActionRole);
        box.addButton("Cancelar", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == btnProj) installInProject = true;
        else if (box.clickedButton() != btnGlobal) return;
    }

    const QString targetIncDir = installInProject
        ? QDir(QFileInfo(projectPath_).absolutePath()).filePath("Include")
        : includeDirectory();
    QDir().mkpath(targetIncDir);

    const QFileInfo srcInfo(selected);
    const QString dst = QDir(targetIncDir).filePath(srcInfo.fileName());
    if (QFileInfo::exists(dst)) {
        if (QMessageBox::question(this, "Importar Include",
                QString("Substituir o arquivo existente?\n%1").arg(QDir::toNativeSeparators(dst)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        QFile::remove(dst);
    }
    if (!QFile::copy(selected, dst)) {
        QMessageBox::warning(this, "Importar Include", "Não foi possível copiar " + srcInfo.fileName());
        return;
    }
    refreshLibraries(true);
    appendLog("Include importado: " + QDir::toNativeSeparators(dst));
}

void MainWindow::openLibraryManager() {
    QDialog dlg(this);
    dlg.setWindowTitle("Gerenciador de Bibliotecas (.spx) e Includes (.spi)");
    dlg.resize(780, 500);
    dlg.setStyleSheet(styleSheet());

    auto* root = new QVBoxLayout(&dlg);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto* tabs = new QTabWidget;
    root->addWidget(tabs, 1);

    // --- Tab 1: SPX Libraries ---
    auto* libPage = new QWidget;
    auto* libLayout = new QVBoxLayout(libPage);
    libLayout->setContentsMargins(10, 10, 10, 10);
    libLayout->setSpacing(8);

    auto* libTable = new QTableWidget;
    libTable->setColumnCount(5);
    libTable->setHorizontalHeaderLabels({"Biblioteca (.spx)", "Origem", "Binário", "Status", "Inicialização"});
    libTable->verticalHeader()->hide();
    libTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    libTable->setSelectionMode(QAbstractItemView::SingleSelection);
    libTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    libTable->horizontalHeader()->setStretchLastSection(true);
    libTable->setColumnWidth(0, 160);
    libTable->setColumnWidth(1, 130);
    libTable->setColumnWidth(2, 140);
    libTable->setColumnWidth(3, 130);
    libLayout->addWidget(libTable, 1);

    auto* libButtons = new QHBoxLayout;
    auto* btnInsertLib = new QPushButton("Inserir #Library");
    auto* btnImportLib = new QPushButton("Importar .spx / .zip…");
    auto* btnRemoveLib = new QPushButton("Remover");
    auto* btnOpenLibDir = new QPushButton("Abrir pasta Library");
    for (auto* b : {btnInsertLib, btnImportLib, btnRemoveLib, btnOpenLibDir}) {
        b->setCursor(Qt::PointingHandCursor);
        libButtons->addWidget(b);
    }
    libButtons->addStretch(1);
    libLayout->addLayout(libButtons);
    tabs->addTab(libPage, "Bibliotecas Nativas (.spx)");

    // --- Tab 2: SPI Includes ---
    auto* incPage = new QWidget;
    auto* incLayout = new QVBoxLayout(incPage);
    incLayout->setContentsMargins(10, 10, 10, 10);
    incLayout->setSpacing(8);

    auto* incTable = new QTableWidget;
    incTable->setColumnCount(4);
    incTable->setHorizontalHeaderLabels({"Include (.spi)", "Origem", "Inicialização", "Caminho"});
    incTable->verticalHeader()->hide();
    incTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    incTable->setSelectionMode(QAbstractItemView::SingleSelection);
    incTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    incTable->horizontalHeader()->setStretchLastSection(true);
    incTable->setColumnWidth(0, 170);
    incTable->setColumnWidth(1, 130);
    incTable->setColumnWidth(2, 110);
    incLayout->addWidget(incTable, 1);

    auto* incButtons = new QHBoxLayout;
    auto* btnInsertInc = new QPushButton("Inserir #Include");
    auto* btnImportInc = new QPushButton("Importar .spi…");
    auto* btnExportInc = new QPushButton("Exportar Funções (.spi)…");
    auto* btnRemoveInc = new QPushButton("Remover");
    auto* btnOpenIncDir = new QPushButton("Abrir pasta Include");
    for (auto* b : {btnInsertInc, btnImportInc, btnExportInc, btnRemoveInc, btnOpenIncDir}) {
        b->setCursor(Qt::PointingHandCursor);
        incButtons->addWidget(b);
    }
    incButtons->addStretch(1);
    incLayout->addLayout(incButtons);
    tabs->addTab(incPage, "Includes BASIC (.spi)");

    auto reloadTables = [&] {
        const auto paths = projectPaths();
        const QString initText = initialization_->toPlainText();

        const auto libs = pie::listAvailableLibraries(paths);
        libTable->setRowCount(int(libs.size()));
        for (int r = 0; r < int(libs.size()); ++r) {
            const QString name = QString::fromUtf8(libs[r].name);
            const QString fullPath = QString::fromUtf8(libs[r].path);
            const QString origin = QString::fromUtf8(pie::resourceOriginLabel(libs[r].origin, true));
            const QString binName = extractSpxBinaryName(fullPath);
            const auto resolvedBin = binName.isEmpty()
                ? std::optional<pie::ResolvedResource>{}
                : pie::resolveLibraryBinary(binName.toUtf8().toStdString(), paths);
            const QString status = resolvedBin ? QString("✓ Pronta") : QString("⚠ DLL ausente");
            const bool active = directivePresentInInit(initText, "Library", name);

            auto* nameItem = new QTableWidgetItem(name);
            nameItem->setData(Qt::UserRole, fullPath);
            nameItem->setToolTip(QDir::toNativeSeparators(fullPath));
            auto* statusItem = new QTableWidgetItem(status);
            statusItem->setForeground(resolvedBin ? QColor("#83df9b") : QColor("#ffbe6b"));
            auto* activeItem = new QTableWidgetItem(active ? "Ativa" : "—");
            if (active) activeItem->setForeground(QColor("#bd83ef"));

            libTable->setItem(r, 0, nameItem);
            libTable->setItem(r, 1, new QTableWidgetItem(origin));
            libTable->setItem(r, 2, new QTableWidgetItem(binName.isEmpty() ? "—" : binName));
            libTable->setItem(r, 3, statusItem);
            libTable->setItem(r, 4, activeItem);
        }

        const auto incs = pie::listAvailableIncludes(paths);
        incTable->setRowCount(int(incs.size()));
        for (int r = 0; r < int(incs.size()); ++r) {
            const QString name = QString::fromUtf8(incs[r].name);
            const QString fullPath = QString::fromUtf8(incs[r].path);
            const QString origin = QString::fromUtf8(pie::resourceOriginLabel(incs[r].origin, false));
            const bool active = directivePresentInInit(initText, "Include", name);

            auto* nameItem = new QTableWidgetItem(name);
            nameItem->setData(Qt::UserRole, fullPath);
            auto* activeItem = new QTableWidgetItem(active ? "Ativo" : "—");
            if (active) activeItem->setForeground(QColor("#bd83ef"));

            incTable->setItem(r, 0, nameItem);
            incTable->setItem(r, 1, new QTableWidgetItem(origin));
            incTable->setItem(r, 2, activeItem);
            incTable->setItem(r, 3, new QTableWidgetItem(QDir::toNativeSeparators(fullPath)));
        }
    };
    reloadTables();

    connect(btnInsertLib, &QPushButton::clicked, &dlg, [&] {
        const int row = libTable->currentRow();
        if (row < 0) return;
        const QString name = libTable->item(row, 0)->text();
        if (directivePresentInInit(initialization_->toPlainText(), "Library", name)) {
            QMessageBox::information(&dlg, "Biblioteca já incluída",
                QString("#Library \"%1\" já está na aba Inicialização.").arg(name));
            return;
        }
        insertDirectiveIntoEditor(initialization_, QString("#Library \"%1\"").arg(name));
        appendLog(QString("Adicionado na Inicialização: #Library \"%1\"").arg(name));
        reloadTables();
    });
    connect(btnImportLib, &QPushButton::clicked, &dlg, [&] { importLibrary(); reloadTables(); });
    connect(btnRemoveLib, &QPushButton::clicked, &dlg, [&] {
        const int row = libTable->currentRow();
        if (row < 0) return;
        const QString path = libTable->item(row, 0)->data(Qt::UserRole).toString();
        if (QMessageBox::question(&dlg, "Remover Biblioteca",
                "Remover o manifesto abaixo?\n" + QDir::toNativeSeparators(path),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        if (!QFile::remove(path)) {
            QMessageBox::warning(&dlg, "Remover Biblioteca", "Não foi possível remover o arquivo.");
            return;
        }
        refreshLibraries(true);
        reloadTables();
    });
    connect(btnOpenLibDir, &QPushButton::clicked, &dlg, [this] {
        const QString dir = libraryDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });

    connect(btnInsertInc, &QPushButton::clicked, &dlg, [&] {
        const int row = incTable->currentRow();
        if (row < 0) return;
        const QString name = incTable->item(row, 0)->text();
        if (directivePresentInInit(initialization_->toPlainText(), "Include", name)) {
            QMessageBox::information(&dlg, "Include já ativo",
                QString("#Include \"%1\" já está na aba Inicialização.").arg(name));
            return;
        }
        insertDirectiveIntoEditor(initialization_, QString("#Include \"%1\"").arg(name));
        appendLog(QString("Adicionado na Inicialização: #Include \"%1\"").arg(name));
        reloadTables();
    });
    connect(btnImportInc, &QPushButton::clicked, &dlg, [&] { importInclude(); reloadTables(); });
    connect(btnExportInc, &QPushButton::clicked, &dlg, [&] { exportFunctions(); reloadTables(); });
    connect(btnRemoveInc, &QPushButton::clicked, &dlg, [&] {
        const int row = incTable->currentRow();
        if (row < 0) return;
        const QString path = incTable->item(row, 0)->data(Qt::UserRole).toString();
        if (QMessageBox::question(&dlg, "Remover Include",
                "Remover o arquivo .spi abaixo?\n" + QDir::toNativeSeparators(path),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        if (!QFile::remove(path)) {
            QMessageBox::warning(&dlg, "Remover Include", "Não foi possível remover o arquivo.");
            return;
        }
        refreshLibraries(true);
        reloadTables();
    });
    connect(btnOpenIncDir, &QPushButton::clicked, &dlg, [this] {
        const QString dir = includeDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });

    auto* footer = new QHBoxLayout;
    footer->addStretch(1);
    auto* closeBtn = new QPushButton("Fechar");
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    footer->addWidget(closeBtn);
    root->addLayout(footer);

    dlg.exec();
}

void MainWindow::showShortcutsDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Atalhos de Teclado — ScriptPIE");
    dlg.resize(520, 440);
    dlg.setStyleSheet(styleSheet());

    auto* layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto* table = new QTableWidget;
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({"Atalho", "Ação"});
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(0, 150);

    const QList<QPair<QString, QString>> rows{
        {"Ctrl+N", "Novo projeto"},
        {"Ctrl+O", "Abrir projeto (.spie)"},
        {"Ctrl+S", "Salvar projeto"},
        {"Ctrl+Shift+S", "Salvar projeto como…"},
        {"Ctrl+F", "Localizar no editor"},
        {"F3 / Shift+F3", "Localizar próxima / anterior"},
        {"Ctrl+T", "Formatar e indentar código"},
        {"F1", "Documentação / Ajuda contextual do símbolo"},
        {"F2", "Navegador de Objetos (janela flutuante)"},
        {"Shift+F2", "Ir para declaração"},
        {"F5 (ao soltar)", "Executar / Pausar / Continuar"},
        {"F8 (ao soltar)", "Passo para dentro (Step Into)"},
        {"Shift+F8", "Passar por cima (Step Over)"},
        {"Ctrl+F8", "Sair da rotina (Step Out)"},
        {"F9", "Alternar breakpoint na linha"},
        {"F12 (ao soltar)", "Parar execução"},
        {"Ctrl+Alt+F12", "Parada de emergência global"},
    };
    table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        auto* k = new QTableWidgetItem(rows[i].first);
        k->setForeground(QColor("#bd83ef"));
        table->setItem(i, 0, k);
        table->setItem(i, 1, new QTableWidgetItem(rows[i].second));
    }
    layout->addWidget(table, 1);

    auto* closeBtn = new QPushButton("Fechar");
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(closeBtn);
    layout->addLayout(row);

    dlg.exec();
}

void MainWindow::showAboutDialog() {
    QDialog dlg(this);
    dlg.setObjectName("aboutDialog");
    dlg.setWindowTitle("Sobre o ScriptPIE");
    dlg.resize(560, 400);
    dlg.setStyleSheet(styleSheet());

    auto* root = new QVBoxLayout(&dlg);
    root->setContentsMargins(18, 18, 18, 16);
    root->setSpacing(12);

    auto* head = new QHBoxLayout;
    auto* logoLbl = new QLabel;
    logoLbl->setPixmap(windowIcon().pixmap(52, 52));
    head->addWidget(logoLbl);

    auto* titleCol = new QVBoxLayout;
    auto* brand = new QLabel(QString("Script<span style='color:#b67be9'>PIE</span>  <span style='font-size:15px;color:#93e8ac'>v%1</span>")
                                 .arg(QString::fromUtf8(pie::appVersion())));
    brand->setStyleSheet("font-size:26px;font-weight:700;");
    auto* sub = new QLabel("IDE portátil e motor cíclico de automação por scripts (Windows x64)");
    sub->setStyleSheet("color:#b8bfd4;");
    titleCol->addWidget(brand);
    titleCol->addWidget(sub);
    head->addLayout(titleCol, 1);
    root->addLayout(head);

    QStringList spxNames;
    for (const auto& lib : pie::listAvailableLibraries(projectPaths())) {
        spxNames.append(QString::fromUtf8(lib.name));
    }
    const QString spxList = spxNames.isEmpty() ? "(nenhuma)" : spxNames.join(", ");

    auto* info = new QTextBrowser;
    info->setOpenExternalLinks(false);
    info->setStyleSheet("QTextBrowser{background:#151926;border:1px solid #454b5e;border-radius:6px;padding:10px;font-size:13px;}");
    info->setHtml(QString(
        "<p><b>Versão:</b> %1 (Windows x64 portátil)</p>"
        "<p><b>Base técnica:</b> C++17 • Qt %2 • SDL3 • dyncall 1.4 • Raw Input / DirectInput / XInput / WASAPI / Win32</p>"
        "<p><b>Extensões .spx detectadas:</b> %3</p>"
        "<p><b>Pasta de execução:</b> <code>%4</code></p>"
        "<p style='color:#9aa3bc;margin-top:8px;'>Parada de emergência global sempre ativa em <b>Ctrl+Alt+F12</b>.</p>")
        .arg(QString::fromUtf8(pie::appVersion()),
             QString::fromUtf8(qVersion()),
             spxList.toHtmlEscaped(),
             QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toHtmlEscaped()));
    root->addWidget(info, 1);

    auto* buttons = new QHBoxLayout;
    auto* btnLicenses = new QPushButton("Licenças de Terceiros");
    auto* btnDocs = new QPushButton("Documentação");
    auto* btnClose = new QPushButton("Fechar");
    for (auto* b : {btnLicenses, btnDocs, btnClose}) b->setCursor(Qt::PointingHandCursor);

    connect(btnLicenses, &QPushButton::clicked, &dlg, [this] {
        const QDir appDir(QCoreApplication::applicationDirPath());
        QString target = appDir.filePath("THIRD_PARTY.md");
        if (!QFileInfo::exists(target)) target = QDir::cleanPath(appDir.filePath("../../THIRD_PARTY.md"));
        if (!QFileInfo::exists(target)) target = appDir.filePath("licenses");
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    });
    connect(btnDocs, &QPushButton::clicked, &dlg, [this] {
        const QDir appDir(QCoreApplication::applicationDirPath());
        QString docs = appDir.filePath("docs");
        if (!QDir(docs).exists()) docs = QDir::cleanPath(appDir.filePath("../../docs"));
        QDesktopServices::openUrl(QUrl::fromLocalFile(docs));
    });
    connect(btnClose, &QPushButton::clicked, &dlg, &QDialog::accept);

    buttons->addWidget(btnLicenses);
    buttons->addWidget(btnDocs);
    buttons->addStretch(1);
    buttons->addWidget(btnClose);
    root->addLayout(buttons);

    dlg.exec();
}
