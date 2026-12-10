#pragma once
#include "Core/ProjectSource.h"
#include <QWidget>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

class QTabWidget;
class QComboBox;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QListWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QTextBrowser;
class QLabel;
class QSplitter;
class QFrame;

class ReferenceBrowser : public QWidget {
public:
    struct Callbacks {
        std::function<pie::ProjectPaths()> projectPaths;
        std::function<QStringList()> sources;
        std::function<QString()> docsDirectory;
        std::function<void(const QString&)> insertText;
        std::function<void(const QString&)> insertLibraryDirective;
        std::function<void(int, int)> goToLocation; // document, line (1-based)
        std::function<void()> openDocsFolder;
    };

    explicit ReferenceBrowser(Callbacks callbacks);
    ~ReferenceBrowser() override;

    void refreshAll();
    void showObjectBrowser(const QString& target = {});
    void showDocumentation(const QString& docFileName = {});
    void openContextHelp(const QString& expression);

    // Accessors for automated smoke testing
    int libraryCount() const;
    int classCount() const;
    int docCount() const;
    bool selectSymbol(const QString& expression);
    QString currentDetailPlainText() const;
    QString currentDocTitle() const;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    enum class SymbolKind {
        Globals,
        Object,
        SubObject,
        Enum,
        SpxObject,
        SpxModule,
        ProjectClass,
        ProjectType,
        ProjectEnum,
        ProjectGlobals
    };

    enum class MemberKind {
        Method,
        Property,
        Constant,
        Keyword
    };

    struct MemberItem {
        QString name;
        QString signature;
        QString returnType;
        QString description;
        QString example;
        QString accessNote; // e.g. "Somente leitura", "Leitura e escrita"
        MemberKind kind = MemberKind::Property;
        int document = -1;
        int line = 0;
    };

    struct ClassItem {
        QString library;       // e.g. "ScriptPIE", "Speech.spx", "Projeto Atual"
        QString name;          // e.g. "Clipboard", "<globais>", "Speech"
        QString displayName;   // e.g. "Clipboard", "<globais>"
        QString description;
        QString example;
        QString originNote;    // e.g. "Global (Library/)", "DLL ausente"
        QString spxFileName;   // non-empty for .spx libraries
        QString docFile;       // optional linked docs/*.md filename
        SymbolKind kind = SymbolKind::Object;
        int document = -1;
        int line = 0;
        QVector<MemberItem> members;
    };

    struct NavPoint {
        QString library;
        QString className;
        QString memberName;
    };

    struct DocEntry {
        QString fileName;
        QString fullPath;
        QString title;
        QString category;
        QString markdown;
        QString searchBlob;
    };

    Callbacks callbacks_;
    QString geometryPath_;

    QTabWidget* tabs_ = nullptr;

    // --- Tab 0: Object Browser ---
    QComboBox* libraryCombo_ = nullptr;
    QPushButton* objBackBtn_ = nullptr;
    QPushButton* objFwdBtn_ = nullptr;
    QPushButton* objRefreshBtn_ = nullptr;
    QLineEdit* objSearchEdit_ = nullptr;
    QPushButton* objClearSearchBtn_ = nullptr;
    QLabel* objSearchCount_ = nullptr;
    QTableWidget* searchResults_ = nullptr;
    QSplitter* objVerticalSplit_ = nullptr;
    QSplitter* objColumnsSplit_ = nullptr;
    QListWidget* classList_ = nullptr;
    QLabel* membersHeader_ = nullptr;
    QListWidget* memberList_ = nullptr;
    QLabel* detailHeaderLabel_ = nullptr;
    QPushButton* btnInsert_ = nullptr;
    QPushButton* btnCopy_ = nullptr;
    QPushButton* btnGoToDecl_ = nullptr;
    QPushButton* btnInsertLib_ = nullptr;
    QPushButton* btnOpenGuide_ = nullptr;
    QTextBrowser* detailView_ = nullptr;

    QStringList libraryNames_;
    QVector<ClassItem> classes_;
    QVector<int> visibleClassIndices_;
    int currentClassIndex_ = -1;
    int currentMemberIndex_ = -1;
    QVector<NavPoint> objHistory_;
    int objHistoryPos_ = -1;
    bool navigatingHistory_ = false;
    QString currentInsertSnippet_;
    QString currentCopyText_;
    QString currentGuideFile_;
    QString currentSpxFile_;
    int currentDeclDoc_ = -1;
    int currentDeclLine_ = 0;

    // --- Tab 1: Interactive Documentation ---
    QPushButton* docBackBtn_ = nullptr;
    QPushButton* docFwdBtn_ = nullptr;
    QLineEdit* docSearchEdit_ = nullptr;
    QLabel* docMatchLabel_ = nullptr;
    QPushButton* docOpenFolderBtn_ = nullptr;
    QTreeWidget* docTree_ = nullptr;
    QTextBrowser* docView_ = nullptr;

    QVector<DocEntry> docs_;
    int currentDocIndex_ = -1;
    QVector<int> docHistory_;
    int docHistoryPos_ = -1;
    bool navigatingDocHistory_ = false;

    void buildUi();
    void buildObjectBrowserTab(QWidget* page);
    void buildDocumentationTab(QWidget* page);
    void applyStyleSheet();
    void loadWindowGeometry();
    void saveWindowGeometry() const;
    void presentWindow();

    // Object Browser helpers
    void rebuildCatalog();
    void populateCoreLibrary();
    void populateSpxLibraries();
    void populateProjectLibrary();
    void rebuildLibraryCombo(const QString& keepSelection);
    void rebuildClassList();
    void rebuildMemberList();
    void updateDetailPanel();
    void runObjectSearch();
    void navigateTo(const QString& library, const QString& className, const QString& memberName, bool recordHistory = true);
    void pushObjHistory(const NavPoint& pt);
    void updateObjHistoryButtons();
    bool projectAlreadyIncludesLibrary(const QString& spxFileName) const;

    // Documentation helpers
    void rebuildDocs();
    void rebuildDocTree(const QString& filter);
    void openDocByIndex(int index, const QString& highlightQuery = {}, bool recordHistory = true);
    bool openDocByFileName(const QString& fileName, const QString& highlightQuery = {});
    void updateDocHistoryButtons();
};
