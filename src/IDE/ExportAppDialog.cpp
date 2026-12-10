#include "MainWindow.h"
#include "Runtime/AppBundle.h"
#include "Core/ProjectSource.h"
#include "Core/Version.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <filesystem>
#include <set>

namespace {

QString sanitizeAppName(QString raw) {
    raw = raw.trimmed();
    raw.remove(QRegularExpression(R"([\\/:*?"<>|])"));
    if (raw.isEmpty()) raw = "MeuApp";
    return raw;
}

QString exporterConfigPath() {
    const QString dataDir = QDir(QCoreApplication::applicationDirPath()).filePath("data");
    QDir().mkpath(dataDir);
    return QDir(dataDir).filePath("exporter.json");
}

QString loadSavedGithubRepo() {
    QFile f(exporterConfigPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return {};
    return doc.object().value("githubRepo").toString().trimmed();
}

void saveGithubRepo(const QString& repo) {
    if (qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")) return;
    QJsonObject obj;
    obj["githubRepo"] = repo.trimmed();
    QSaveFile out(exporterConfigPath());
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    out.commit();
}

QString locateRuntimeFile(const QStringList& relativeCandidates) {
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString& rel : relativeCandidates) {
        const QString full = QDir::cleanPath(appDir.filePath(rel));
        if (QFileInfo::exists(full) && QFileInfo(full).isFile()) return full;
    }
    return {};
}

} // namespace

void MainWindow::openProjectFromCommandLine(const QString& path) {
    if (path.isEmpty()) return;
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return;
    if (engine_->running()) stop();
    loadProject(fi.absoluteFilePath());
}

void MainWindow::exportExecutable() {
    const QString runtimeStub = locateRuntimeFile({"ScriptPIERuntime.exe", "runtime/ScriptPIERuntime.exe"});
    const QString runtimeDll = locateRuntimeFile({"Library/pie_runtime.dll", "pie_runtime.dll"});
    const QString sdlDll = locateRuntimeFile({"SDL3.dll", "Library/SDL3.dll"});

    if (runtimeStub.isEmpty() || runtimeDll.isEmpty() || sdlDll.isEmpty()) {
        QMessageBox::warning(
            this,
            "Exportar Executável (.exe)",
            QString("Arquivos do Runtime não encontrados nesta instalação:\n\n"
                    "• ScriptPIERuntime.exe: %1\n"
                    "• pie_runtime.dll: %2\n"
                    "• SDL3.dll: %3")
                .arg(runtimeStub.isEmpty() ? "ausente" : "OK",
                     runtimeDll.isEmpty() ? "ausente" : "OK",
                     sdlDll.isEmpty() ? "ausente" : "OK"));
        return;
    }

    pie::ProjectResources resources;
    auto validate = [&](QWidget* parent) {
        try {
            compileProject(nullptr, &resources);
            return true;
        } catch (const pie::Error& error) {
            showError(error.where.line, error.where.column, QString::fromUtf8(error.what()),
                      error.where.document, int(error.code));
            if(parent!=this)QMessageBox::warning(parent, "Exportar Executável", QString::fromUtf8(error.what()));
        } catch (const std::exception& error) {
            QMessageBox::warning(parent, "Exportar Executável", QString::fromUtf8(error.what()));
        }
        return false;
    };
    if(!validate(this))return;
    const bool usesSpeechSpx = std::any_of(resources.manifests.begin(), resources.manifests.end(),
        [](const pie::ResolvedSpx& item){return pie::lower(item.name)=="speech.spx";});

    QDialog dlg(this);
    dlg.setObjectName("exportExeDialog");
    dlg.setWindowTitle("Exportar Aplicativo Executável (.exe)");
    dlg.resize(650, 560);
    dlg.setStyleSheet(styleSheet());

    auto* root = new QVBoxLayout(&dlg);
    root->setContentsMargins(16, 16, 16, 14);
    root->setSpacing(10);

    auto* intro = new QLabel(
        "Gera um <b>único arquivo .exe</b> auto-suficiente (sem Qt). Ao dar dois cliques, ele extrai para a "
        "subpasta <code>.\\&lt;Nome&gt;\\</code> o projeto <code>.spie</code>, <code>Library\\</code> e "
        "<code>Include\\</code> (preservando edições futuras), grava o log em disco e roda na bandeja do sistema.");
    intro->setWordWrap(true);
    intro->setStyleSheet("color:#c7cde0;");
    root->addWidget(intro);

    const QString defaultName = projectPath_.isEmpty() ? QString("MeuApp") : sanitizeAppName(QFileInfo(projectPath_).completeBaseName());
    const QString defaultDir = projectPath_.isEmpty()
        ? QDir(QCoreApplication::applicationDirPath()).filePath("dist")
        : QFileInfo(projectPath_).absolutePath();

    auto* form = new QFormLayout;
    form->setSpacing(8);

    auto* nameEdit = new QLineEdit(defaultName);
    auto* outEdit = new QLineEdit(QDir::toNativeSeparators(QDir(defaultDir).filePath(defaultName + ".exe")));
    outEdit->setObjectName("exportExecutablePath");
    auto* browseBtn = new QPushButton("Procurar…");
    browseBtn->setCursor(Qt::PointingHandCursor);
    auto* outRow = new QHBoxLayout;
    outRow->addWidget(outEdit, 1);
    outRow->addWidget(browseBtn);

    auto* repoEdit = new QLineEdit(loadSavedGithubRepo());
    repoEdit->setPlaceholderText("ex.: seu-usuario/ScriptPIE  (opcional — usado pelo botão 'Depurar no ScriptPIE')");

    form->addRow("Nome do aplicativo:", nameEdit);
    form->addRow("Executável de saída:", outRow);
    form->addRow("GitHub (Depurar):", repoEdit);
    root->addLayout(form);

    connect(nameEdit, &QLineEdit::textChanged, &dlg, [outEdit](const QString& text) {
        const QString clean = sanitizeAppName(text);
        const QFileInfo cur(outEdit->text());
        const QString dir = cur.absolutePath().isEmpty() ? QCoreApplication::applicationDirPath() : cur.absolutePath();
        outEdit->setText(QDir::toNativeSeparators(QDir(dir).filePath(clean + ".exe")));
    });
    connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, outEdit, nameEdit] {
        QString chosen = QFileDialog::getSaveFileName(
            &dlg,
            "Salvar Aplicativo Executável",
            outEdit->text(),
            "Aplicativo Windows (*.exe)");
        if (chosen.isEmpty()) return;
        if (!chosen.endsWith(".exe", Qt::CaseInsensitive)) chosen += ".exe";
        outEdit->setText(QDir::toNativeSeparators(chosen));
        nameEdit->setText(sanitizeAppName(QFileInfo(chosen).completeBaseName()));
    });

    // Detected dependencies list
    auto* depLabel = new QLabel("Dependências detectadas automaticamente:");
    depLabel->setStyleSheet("font-weight:600;color:#d6b8ff;margin-top:4px;");
    root->addWidget(depLabel);

    auto* depList = new QListWidget;
    depList->setMaximumHeight(125);
    depList->setStyleSheet("QListWidget{background:#151926;border:1px solid #454b5e;border-radius:6px;padding:4px;}");
    depList->addItem("Projeto atual (<Nome>.spie)");
    depList->addItem(QString::fromUtf8(pie::bundle::RuntimeLibraryEntry)+" + Library/SDL3.dll (motor sem Qt)");
    for (const auto& include : resources.includes) depList->addItem("Include/"+QString::fromUtf8(include.name));
    for (const auto& library : resources.manifests) {
        depList->addItem("Library/"+QString::fromUtf8(library.name));
        depList->addItem("Library/"+QString::fromUtf8(library.binaryName));
    }
    root->addWidget(depList);

    QCheckBox* includeSpeechModels = nullptr;
    const QString speechAssetsDir = QDir(libraryDirectory()).filePath("speech");
    if (usesSpeechSpx && QDir(speechAssetsDir).exists()) {
        includeSpeechModels = new QCheckBox("Incluir modelos offline de voz (Library/speech/ — PT-BR e EN-US)");
        includeSpeechModels->setChecked(true);
        root->addWidget(includeSpeechModels);
    }

    // Extra user files (.wav, .ini, images, etc.)
    auto* extraHeader = new QHBoxLayout;
    auto* extraLbl = new QLabel("Arquivos extras opcionais (áudios, .ini, imagens — extraídos na subpasta do app):");
    extraLbl->setStyleSheet("font-weight:600;color:#d6b8ff;");
    auto* addExtraBtn = new QPushButton("Adicionar arquivos…");
    auto* remExtraBtn = new QPushButton("Remover");
    for (auto* b : {addExtraBtn, remExtraBtn}) b->setCursor(Qt::PointingHandCursor);
    extraHeader->addWidget(extraLbl, 1);
    extraHeader->addWidget(addExtraBtn);
    extraHeader->addWidget(remExtraBtn);
    root->addLayout(extraHeader);

    auto* extraList = new QListWidget;
    extraList->setMaximumHeight(100);
    extraList->setStyleSheet("QListWidget{background:#151926;border:1px solid #454b5e;border-radius:6px;padding:4px;}");
    root->addWidget(extraList, 1);

    connect(addExtraBtn, &QPushButton::clicked, &dlg, [&dlg, extraList, defaultDir] {
        const QStringList files = QFileDialog::getOpenFileNames(
            &dlg, "Selecionar arquivos extras para embutir", defaultDir, "Todos os arquivos (*.*)");
        for (const QString& f : files) {
            bool dup = false;
            for (int i = 0; i < extraList->count(); ++i) {
                if (extraList->item(i)->data(Qt::UserRole).toString().compare(f, Qt::CaseInsensitive) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                auto* item = new QListWidgetItem(QFileInfo(f).fileName() + "  —  " + QDir::toNativeSeparators(f));
                item->setData(Qt::UserRole, f);
                extraList->addItem(item);
            }
        }
    });
    connect(remExtraBtn, &QPushButton::clicked, &dlg, [extraList] {
        delete extraList->takeItem(extraList->currentRow());
    });

    auto* buttons = new QHBoxLayout;
    auto* btnExport = new QPushButton("Gerar Executável (.exe)");
    btnExport->setProperty("exportExecutableButton",true);
    btnExport->setObjectName("run");
    auto* btnCancel = new QPushButton("Cancelar");
    for (auto* b : {btnExport, btnCancel}) b->setCursor(Qt::PointingHandCursor);
    buttons->addStretch(1);
    buttons->addWidget(btnCancel);
    buttons->addWidget(btnExport);
    root->addLayout(buttons);

    connect(btnCancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(btnExport, &QPushButton::clicked, &dlg, [&] {
        const QString appName = sanitizeAppName(nameEdit->text());
        QString outPath = outEdit->text().trimmed();
        if (outPath.isEmpty()) {
            QMessageBox::warning(&dlg, "Exportar Executável", "Informe o caminho do arquivo .exe de saída.");
            return;
        }
        if (!outPath.endsWith(".exe", Qt::CaseInsensitive)) outPath += ".exe";
        if (!validate(&dlg)) return;
        const QString repo = repoEdit->text().trimmed();
        saveGithubRepo(repo);

        QTemporaryDir tempDir;
        if (!tempDir.isValid()) {
            QMessageBox::warning(&dlg, "Exportar Executável", "Não foi possível criar diretório temporário.");
            return;
        }
        const QString tempSpie = tempDir.filePath(appName + ".spie");
        if (!saveProject(tempSpie, false)) {
            QMessageBox::warning(&dlg, "Exportar Executável", "Não foi possível serializar o projeto atual.");
            return;
        }

        std::vector<pie::bundle::BundleEntryInput> entries;
        std::set<std::string> seenRel;
        auto addEntry = [&](const QString& rel, const QString& full) {
            const std::string key = pie::bundle::normalizeRelativePath(rel.toUtf8().toStdString());
            std::string lower = key;
            for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (seenRel.count(lower)) return;
            seenRel.insert(lower);
            entries.push_back({key, std::filesystem::u8path(full.toUtf8().toStdString())});
        };

        addEntry(appName + ".spie", tempSpie);
        addEntry(pie::bundle::RuntimeLibraryEntry, runtimeDll);
        addEntry("Library/SDL3.dll", sdlDll);

        // If any SPX extension is bundled, also include MinGW runtime DLLs in Library/ so SPX DLLs run anywhere.
        if (!resources.manifests.empty()) {
            for (const QString& mingwDll : QStringList{"libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"}) {
                const QString found = locateRuntimeFile({mingwDll, "Library/" + mingwDll});
                if (!found.isEmpty()) addEntry("Library/" + mingwDll, found);
            }
        }

        for (const auto& include : resources.includes) {
            addEntry("Include/"+QString::fromUtf8(include.name),QString::fromUtf8(include.resource.path));
        }
        for (const auto& library : resources.manifests) {
            addEntry("Library/"+QString::fromUtf8(library.name),QString::fromUtf8(library.manifest.path));
            addEntry("Library/"+QString::fromUtf8(library.binaryName),QString::fromUtf8(library.binary.path));
        }

        if (includeSpeechModels && includeSpeechModels->isChecked()) {
            QDirIterator it(speechAssetsDir, QDir::Files, QDirIterator::Subdirectories);
            const QDir libDir(libraryDirectory());
            while (it.hasNext()) {
                const QString full = it.next();
                const QString rel = "Library/" + libDir.relativeFilePath(full);
                addEntry(rel, full);
            }
        }

        for (int i = 0; i < extraList->count(); ++i) {
            const QString full = extraList->item(i)->data(Qt::UserRole).toString();
            addEntry(QFileInfo(full).fileName(), full);
        }

        if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) {
            QMessageBox::warning(&dlg, "Exportar Executável", "Não foi possível criar a pasta de destino.");
            return;
        }
        QTemporaryDir staging(QDir(QFileInfo(outPath).absolutePath()).filePath(".scriptpie-export-XXXXXX"));
        if (!staging.isValid()) {
            QMessageBox::warning(&dlg, "Exportar Executável", "Não foi possível criar a pasta temporária de saída.");
            return;
        }
        const auto stagedExe=staging.filePath("App.exe");
        std::string err;
        const bool ok = pie::bundle::writeSelfExtractingBundle(
            std::filesystem::u8path(runtimeStub.toUtf8().toStdString()),
            std::filesystem::u8path(stagedExe.toStdString()),
            appName.toUtf8().toStdString(),
            (appName + ".spie").toUtf8().toStdString(),
            repo.toUtf8().toStdString(),
            entries,
            err);

        if (!ok) {
            QMessageBox::critical(&dlg, "Exportar Executável",
                                  "Falha ao gerar o executável:\n\n" + QString::fromUtf8(err));
            return;
        }
        if (!MoveFileExW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(stagedExe).utf16()),
                         reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(QFileInfo(outPath).absoluteFilePath()).utf16()),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            QMessageBox::critical(&dlg, "Exportar Executável",
                                  QString("Não foi possível instalar o executável no destino (Win32 %1).").arg(GetLastError()));
            return;
        }

        const qint64 bytes = QFileInfo(outPath).size();
        const double mb = double(bytes) / (1024.0 * 1024.0);
        appendLog(QString("Executável exportado: %1 (%2 MB, %3 arquivos)")
                      .arg(outPath).arg(mb, 0, 'f', 2).arg(entries.size()));

        QMessageBox done(&dlg);
        done.setWindowTitle("Executável Exportado");
        done.setIcon(QMessageBox::Information);
        done.setText(QString("Aplicativo gerado com sucesso!\n\n"
                             "Arquivo: %1\n"
                             "Tamanho: %2 MB (%3 arquivos compactados)\n\n"
                             "Ao dar dois cliques, ele extrai para a subpasta .\\%4\\ e roda na bandeja do sistema.")
                         .arg(QDir::toNativeSeparators(outPath))
                         .arg(mb, 0, 'f', 2)
                         .arg(entries.size())
                         .arg(appName));
        auto* openDirBtn = done.addButton("Abrir pasta", QMessageBox::ActionRole);
        done.addButton("OK", QMessageBox::AcceptRole);
        done.exec();
        if (done.clickedButton() == openDirBtn) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(outPath).absolutePath()));
        }
        dlg.accept();
    });

    dlg.exec();
}
