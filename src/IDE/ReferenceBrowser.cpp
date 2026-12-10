#include "ReferenceBrowser.h"
#include "LanguageAssist.h"
#include "BasicFormatter.h"
#include "Core/Version.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSet>
#include <QSplitter>
#include <QSvgRenderer>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace {

QIcon svgIcon(const QString& kind, const QString& color) {
    static const QMap<QString, QString> paths{
        {"globals",  "<circle cx='12' cy='12' r='9'/><path d='M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18'/>"},
        {"object",   "<path d='m12 3 8 4.5v9L12 21l-8-4.5v-9L12 3Z'/><path d='M12 12 4 7.5M12 12l8-4.5M12 12v9'/>"},
        {"subobject","<rect x='4' y='4' width='16' height='16' rx='2'/><path d='M9 9h6v6H9z'/>"},
        {"enum",     "<path d='M8 6h12M8 12h12M8 18h12M4 6h.01M4 12h.01M4 18h.01'/>"},
        {"spx",      "<path d='M12 2 3 7l9 5 9-5-9-5Z'/><path d='m3 12 9 5 9-5M3 17l9 5 9-5'/>"},
        {"project",  "<path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8Z'/><path d='M14 2v6h6M9 14l2 2 4-4'/>"},
        {"method",   "<path d='m13 2-9 11h7l-1 9 9-11h-7l1-9Z'/>"},
        {"property", "<path d='M4 7h16M4 12h10M4 17h13'/><circle cx='18' cy='12' r='2'/>"},
        {"constant", "<path d='m12 3 8 9-8 9-8-9 8-9Z'/>"},
        {"keyword",  "<path d='m8 6-6 6 6 6m8-12 6 6-6 6'/>"},
        {"folder",   "<path d='M3 19V5h6l3 3h9v11H3Z'/>"},
        {"doc",      "<path d='M5 2h9l5 5v15H5V2Zm9 0v6h5M8 12h8M8 16h6'/>"},
        {"back",     "<path d='m15 18-6-6 6-6'/>"},
        {"forward",  "<path d='m9 18 6-6-6-6'/>"},
        {"refresh",  "<path d='M21 12a9 9 0 1 1-2.64-6.36L21 8'/><path d='M21 3v5h-5'/>"},
        {"search",   "<circle cx='11' cy='11' r='7'/><path d='m20 20-3.5-3.5'/>"},
        {"logo",     "<path d='M19 3A10 10 0 1 0 22 10H12V2c3 0 5 0 7 1ZM12 12l7 2-2 8-5-10Z'/>"}
    };
    const QString body = paths.value(kind, paths.value("object"));
    const QByteArray svg = ("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='"
        + color + "' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>" + body + "</svg>").toUtf8();
    QSvgRenderer renderer(svg);
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    renderer.render(&p);
    return QIcon(pixmap);
}

QString htmlEsc(const QString& s) {
    return s.toHtmlEscaped();
}

QString docFileForObject(const QString& name) {
    const QString k = name.toCaseFolded();
    if (k == "audio" || k == "sound" || k == "audiowave") return "AUDIO_API.md";
    if (k == "speech") return "SPEECH_API.md";
    if (k == "clipboard") return "CLIPBOARD_API.md";
    if (k == "controls") return "CONTROLS_API.md";
    if (k == "windows" || k == "windowstate" || k.startsWith("gui") || k.startsWith("dialog")) return "DESKTOP_AUTOMATION_DESIGN.md";
    if (k == "files" || k == "stream") return "FILES_API.md";
    if (k == "filter") return "FILTERS_API.md";
    if (k == "hid") return "HID_IO_API.md";
    if (k == "http") return "HTTP_API_DESIGN.md";
    if (k == "joystick") return "JOYSTICK_IDENTITY.md";
    if (k.startsWith("ffboutput")) return "FFB_DESIGN.md";
    if (k == "json") return "JSON_API.md";
    if (k == "keyboard") return "KEYBOARD_BLOCK_API.md";
    if (k == "mouse") return "MOUSE_API.md";
    if (k == "mahony" || k == "madgwick") return "ORIENTATION_FUSION.md";
    if (k == "processes" || k == "process" || k == "process.memory" || k == "processaccess" || k == "memorykind") return "PROCESSES_API.md";
    if (k == "profile") return "PROFILE_API.md";
    if (k == "regex") return "REGEX_API.md";
    if (k == "registry") return "REGISTRY_API.md";
    if (k == "serial") return "SERIAL_API.md";
    if (k == "split") return "SPLIT_API.md";
    if (k == "system") return "SYSTEM_API.md";
    if (k == "thread" || k == "worker") return "THREADS_DESIGN.md";
    if (k == "timer") return "TIMER_DESIGN.md";
    if (k == "udp") return "UDP_DESIGN.md";
    if (k.startsWith("virtualjoy") || k == "ffbaxis" || k == "ffbeffectkind") return "JOYSTICK_OUTPUT_DESIGN.md";
    if (k.startsWith("wiimote")) return "WIIMOTE_API.md";
    if (k.startsWith("xinput")) return "XINPUT_API.md";
    if (k.startsWith("dualshock")) return "DUALSHOCK_API.md";
    if (k == "bluetooth") return "BLUETOOTH_API.md";
    return {};
}

QString categoryForDocFile(const QString& fileName) {
    const QString up = fileName.toUpper();
    if (up == "README.MD" || up == "ROADMAP.MD" || up == "PROJECT_FORMAT.MD" || up == "PROJECT_CODE.MD" || up == "VERSIONING.MD")
        return "1. Visão Geral & Início";
    if (up.contains("STRING") || up.contains("NUMERIC") || up.contains("INTEGER") || up.contains("MATH")
        || up.contains("CURRENCY") || up.contains("DATE") || up.contains("FORMAT_ANY") || up.contains("ARRAY")
        || up.contains("BINARY") || up.contains("ENUM") || up.contains("COMPOUND") || up.contains("INITIALIZATION")
        || up.contains("SORTING") || up.contains("SPLIT"))
        return "2. Linguagem, Tipos & Funções";
    if (up.contains("KEYBOARD") || up.contains("MOUSE") || up.contains("JOYSTICK") || up.contains("XINPUT") || up.contains("DUALSHOCK")
        || up.contains("WIIMOTE") || up.contains("FFB") || up.contains("DEVICE_") || up.contains("ORIENTATION")
        || up.contains("FILTERS"))
        return "3. Entrada, Controles & FFB";
    if (up.contains("AUDIO") || up.contains("SPEECH"))
        return "4. Áudio & Voz (Speech)";
    if (up.contains("DESKTOP") || up.contains("CONTROLS") || up.contains("CLIPBOARD") || up.contains("PROCESSES")
        || up.contains("SYSTEM_API") || up.contains("REGISTRY"))
        return "5. Interface & Automação Windows";
    if (up.contains("SERIAL") || up.contains("HID") || up.contains("BLUETOOTH") || up.contains("UDP") || up.contains("HTTP"))
        return "6. Comunicação, Rede & Hardware";
    if (up.contains("FILES") || up.contains("JSON") || up.contains("PROFILE") || up.contains("REGEX")
        || up.contains("TIMER") || up.contains("THREADS") || up.contains("DECLARE"))
        return "7. Arquivos, Dados & Concorrência";
    return "8. IDE, Depuração & Arquitetura";
}

QString extractMarkdownTitle(const QString& markdown, const QString& fallbackFile) {
    const QStringList lines = markdown.split('\n');
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith("# ")) {
            QString title = line.mid(2).trimmed();
            title.remove('`');
            if (!title.isEmpty()) return title;
        }
    }
    QString base = QFileInfo(fallbackFile).completeBaseName();
    base.replace('_', ' ');
    return base;
}

QString highlightMatchesInPlainHtml(const QString& htmlSegment, const QString& query) {
    if (query.trimmed().isEmpty()) return htmlSegment;
    const QString escapedQuery = htmlEsc(query.trimmed());
    QRegularExpression rx(QRegularExpression::escape(escapedQuery), QRegularExpression::CaseInsensitiveOption);
    QString out = htmlSegment;
    out.replace(rx, "<span style='background:#6c3ee6;color:#ffffff;padding:0 2px;border-radius:3px;'>\\0</span>");
    return out;
}

QString formatInlineMarkdown(const QString& line, const QString& highlightQuery) {
    // Process inline code `...` first so bold/italic/links inside code stay literal.
    QString out;
    int pos = 0;
    const int n = line.size();
    while (pos < n) {
        const int tick = line.indexOf('`', pos);
        if (tick < 0) {
            QString chunk = htmlEsc(line.mid(pos));
            // Links [label](url)
            static const QRegularExpression linkRx(R"(\[([^\]]+)\]\(([^)]+)\))");
            chunk.replace(linkRx, "<a href='\\2' style='color:#bd83ef;text-decoration:none;'>\\1</a>");
            // Bold **text**
            static const QRegularExpression boldRx(R"(\*\*([^*]+)\*\*)");
            chunk.replace(boldRx, "<b style='color:#f3effe;'>\\1</b>");
            // Italic *text*
            static const QRegularExpression italicRx(R"(\*([^*]+)\*)");
            chunk.replace(italicRx, "<i>\\1</i>");
            out += highlightQuery.isEmpty() ? chunk : highlightMatchesInPlainHtml(chunk, highlightQuery);
            break;
        }
        if (tick > pos) {
            QString chunk = htmlEsc(line.mid(pos, tick - pos));
            static const QRegularExpression linkRx(R"(\[([^\]]+)\]\(([^)]+)\))");
            chunk.replace(linkRx, "<a href='\\2' style='color:#bd83ef;text-decoration:none;'>\\1</a>");
            static const QRegularExpression boldRx(R"(\*\*([^*]+)\*\*)");
            chunk.replace(boldRx, "<b style='color:#f3effe;'>\\1</b>");
            static const QRegularExpression italicRx(R"(\*([^*]+)\*)");
            chunk.replace(italicRx, "<i>\\1</i>");
            out += highlightQuery.isEmpty() ? chunk : highlightMatchesInPlainHtml(chunk, highlightQuery);
        }
        const int endTick = line.indexOf('`', tick + 1);
        if (endTick < 0) {
            out += htmlEsc(line.mid(tick));
            break;
        }
        const QString codeText = htmlEsc(line.mid(tick + 1, endTick - tick - 1));
        out += "<span style='font-family:Consolas,monospace;background:#1d1b2c;color:#c9b8ff;padding:1px 4px;border-radius:3px;'>"
            + (highlightQuery.isEmpty() ? codeText : highlightMatchesInPlainHtml(codeText, highlightQuery))
            + "</span>";
        pos = endTick + 1;
    }
    return out;
}

QString markdownToDarkHtml(const QString& markdown, const QString& fileName, const QString& highlightQuery) {
    QString html;
    html += "<div style='color:#d8d3ea;font-family:\"Segoe UI\",sans-serif;font-size:13px;line-height:1.55;'>";
    html += QString("<div style='color:#837ca3;font-size:11px;margin-bottom:8px;'>docs/%1</div>").arg(htmlEsc(fileName));

    const QStringList lines = markdown.split('\n');
    bool inCode = false;
    bool inUl = false;
    bool inOl = false;
    bool inTable = false;
    QStringList codeLines;

    auto closeLists = [&] {
        if (inUl) { html += "</ul>"; inUl = false; }
        if (inOl) { html += "</ol>"; inOl = false; }
    };
    auto closeTable = [&] {
        if (inTable) { html += "</table><br/>"; inTable = false; }
    };

    for (int i = 0; i < lines.size(); ++i) {
        QString raw = lines[i];
        if (raw.endsWith('\r')) raw.chop(1);
        const QString trimmed = raw.trimmed();

        if (trimmed.startsWith("```")) {
            if (!inCode) {
                closeLists();
                closeTable();
                inCode = true;
                codeLines.clear();
            } else {
                QString block = htmlEsc(codeLines.join('\n'));
                if (!highlightQuery.isEmpty()) block = highlightMatchesInPlainHtml(block, highlightQuery);
                html += "<table width='100%' cellspacing='0' cellpadding='10' style='background:#100f1a;border:1px solid #2b2740;margin:8px 0;'><tr><td>"
                        "<pre style='margin:0;font-family:Consolas,monospace;font-size:12px;color:#d6e4ff;white-space:pre-wrap;'>"
                        + block + "</pre></td></tr></table>";
                inCode = false;
                codeLines.clear();
            }
            continue;
        }
        if (inCode) {
            codeLines << raw;
            continue;
        }

        if (trimmed.isEmpty()) {
            closeLists();
            closeTable();
            continue;
        }

        // Horizontal rule
        if (trimmed == "---" || trimmed == "***" || trimmed == "___") {
            closeLists();
            closeTable();
            html += "<hr style='border:none;border-top:1px solid #2b2740;margin:12px 0;'/>";
            continue;
        }

        // Markdown table row
        if (trimmed.startsWith('|') && trimmed.endsWith('|') && trimmed.count('|') >= 2) {
            closeLists();
            auto parseCells = [](const QString& row) {
                QString inner = row.trimmed();
                if (inner.startsWith('|')) inner.remove(0, 1);
                if (inner.endsWith('|')) inner.chop(1);
                QStringList cells = inner.split('|');
                for (QString& c : cells) c = c.trimmed();
                return cells;
            };
            const QStringList cells = parseCells(trimmed);
            bool isSeparator = true;
            for (const QString& c : cells) {
                static const QRegularExpression sepRx("^:?-{2,}:?$");
                if (!sepRx.match(c).hasMatch()) { isSeparator = false; break; }
            }
            if (isSeparator) continue;

            bool isHeader = false;
            if (!inTable && i + 1 < lines.size()) {
                const QString nextTrim = lines[i + 1].trimmed();
                if (nextTrim.startsWith('|') && nextTrim.contains("---")) isHeader = true;
            }
            if (!inTable) {
                html += "<table width='100%' cellspacing='0' cellpadding='6' style='border-collapse:collapse;border:1px solid #2c2842;margin:8px 0;background:#141320;'>";
                inTable = true;
            }
            html += "<tr>";
            for (const QString& c : cells) {
                if (isHeader) {
                    html += "<th align='left' style='background:#1f1c31;color:#d6b8ff;border:1px solid #2c2842;font-weight:600;'>"
                        + formatInlineMarkdown(c, highlightQuery) + "</th>";
                } else {
                    html += "<td style='border:1px solid #252238;color:#d8d3ea;vertical-align:top;'>"
                        + formatInlineMarkdown(c, highlightQuery) + "</td>";
                }
            }
            html += "</tr>";
            continue;
        }
        closeTable();

        // Headings
        if (trimmed.startsWith("#### ")) {
            closeLists();
            html += "<h4 style='color:#c7a4ff;margin:12px 0 4px 0;font-size:13px;'>" + formatInlineMarkdown(trimmed.mid(5), highlightQuery) + "</h4>";
            continue;
        }
        if (trimmed.startsWith("### ")) {
            closeLists();
            html += "<h3 style='color:#cfaeff;margin:14px 0 6px 0;font-size:14px;'>" + formatInlineMarkdown(trimmed.mid(4), highlightQuery) + "</h3>";
            continue;
        }
        if (trimmed.startsWith("## ")) {
            closeLists();
            html += "<h2 style='color:#ddcbff;margin:16px 0 6px 0;font-size:16px;border-bottom:1px solid #2a2640;padding-bottom:3px;'>" + formatInlineMarkdown(trimmed.mid(3), highlightQuery) + "</h2>";
            continue;
        }
        if (trimmed.startsWith("# ")) {
            closeLists();
            html += "<h1 style='color:#ffffff;margin:4px 0 10px 0;font-size:20px;'>" + formatInlineMarkdown(trimmed.mid(2), highlightQuery) + "</h1>";
            continue;
        }

        // Blockquote
        if (trimmed.startsWith("> ")) {
            closeLists();
            html += "<table width='100%' cellspacing='0' cellpadding='8' style='background:#181629;border-left:3px solid #8c52ff;margin:6px 0;'><tr><td style='color:#c8c1e0;'>"
                + formatInlineMarkdown(trimmed.mid(2), highlightQuery) + "</td></tr></table>";
            continue;
        }

        // Unordered list
        if (trimmed.startsWith("- ") || trimmed.startsWith("* ")) {
            if (inOl) { html += "</ol>"; inOl = false; }
            if (!inUl) { html += "<ul style='margin:4px 0 8px 18px;'>"; inUl = true; }
            html += "<li style='margin:2px 0;'>" + formatInlineMarkdown(trimmed.mid(2), highlightQuery) + "</li>";
            continue;
        }

        // Ordered list
        static const QRegularExpression olRx("^\\d+\\.\\s+(.+)$");
        const auto olMatch = olRx.match(trimmed);
        if (olMatch.hasMatch()) {
            if (inUl) { html += "</ul>"; inUl = false; }
            if (!inOl) { html += "<ol style='margin:4px 0 8px 18px;'>"; inOl = true; }
            html += "<li style='margin:2px 0;'>" + formatInlineMarkdown(olMatch.captured(1), highlightQuery) + "</li>";
            continue;
        }

        closeLists();
        html += "<p style='margin:6px 0;'>" + formatInlineMarkdown(trimmed, highlightQuery) + "</p>";
    }
    closeLists();
    closeTable();
    if (inCode && !codeLines.isEmpty()) {
        html += "<pre style='background:#100f1a;border:1px solid #2b2740;padding:10px;font-family:Consolas,monospace;color:#d6e4ff;'>"
            + htmlEsc(codeLines.join('\n')) + "</pre>";
    }
    html += "</div>";
    return html;
}

QString stripSpxAlias(const QString& line) {
    static const QRegularExpression aliasRx(R"(\s+Alias\s+"[^"]*"\s*$)", QRegularExpression::CaseInsensitiveOption);
    QString out = line.trimmed();
    out.remove(aliasRx);
    return out.trimmed();
}

} // namespace

ReferenceBrowser::ReferenceBrowser(Callbacks callbacks)
    : QWidget(nullptr, Qt::Window), callbacks_(std::move(callbacks)) {
    setObjectName("referenceBrowserWindow");
    setWindowTitle(QString("Navegador de Objetos e Documentação — ScriptPIE v%1")
        .arg(QString::fromUtf8(pie::appVersion())));
    setWindowIcon(svgIcon("logo", "#bd83ef"));
    setMinimumSize(780, 520);
    resize(1080, 720);

    const QString dataDir = QDir(QCoreApplication::applicationDirPath()).filePath("data");
    QDir().mkpath(dataDir);
    geometryPath_ = QDir(dataDir).filePath("reference-window.json");

    applyStyleSheet();
    buildUi();
    loadWindowGeometry();
    refreshAll();
}

ReferenceBrowser::~ReferenceBrowser() {
    saveWindowGeometry();
}

void ReferenceBrowser::closeEvent(QCloseEvent* event) {
    saveWindowGeometry();
    QWidget::closeEvent(event);
}

void ReferenceBrowser::applyStyleSheet() {
    setStyleSheet(R"(
        QWidget#referenceBrowserWindow { background:#0d0c14; color:#e4dff5; font-family:'Segoe UI',sans-serif; font-size:13px; }
        QTabWidget::pane { border:1px solid #262338; background:#12111c; border-radius:6px; top:-1px; }
        QTabBar::tab { background:#171525; color:#9d96bc; border:1px solid #262338; border-bottom:none; padding:8px 18px; margin-right:4px; border-top-left-radius:6px; border-top-right-radius:6px; font-weight:600; }
        QTabBar::tab:selected { background:#231e3b; color:#ffffff; border-color:#6942b8; }
        QTabBar::tab:hover:!selected { background:#1e1b30; color:#dcd6f2; }
        QLineEdit, QComboBox { background:#191727; color:#ece8fa; border:1px solid #2f2b47; border-radius:5px; padding:5px 9px; min-height:22px; }
        QLineEdit:focus, QComboBox:focus { border-color:#8c52ff; }
        QComboBox::drop-down { border:none; width:22px; }
        QComboBox QAbstractItemView { background:#171525; color:#e4dff5; border:1px solid #352f52; selection-background-color:#3a2868; }
        QPushButton { background:#1d1b2d; color:#ded9f2; border:1px solid #322d4a; border-radius:5px; padding:5px 11px; font-weight:500; }
        QPushButton:hover { background:#292442; border-color:#7446cf; color:#ffffff; }
        QPushButton:disabled { color:#625c7d; background:#151422; border-color:#232033; }
        QPushButton#accentBtn { background:#4b2d96; border-color:#7d52e8; color:#ffffff; }
        QPushButton#accentBtn:hover { background:#5c38b8; }
        QListWidget, QTreeWidget, QTableWidget { background:#141320; color:#e2ddf2; border:1px solid #262338; border-radius:5px; outline:none; }
        QListWidget::item, QTreeWidget::item { padding:4px 6px; border-radius:3px; }
        QListWidget::item:selected, QTreeWidget::item:selected, QTableWidget::item:selected { background:#392668; color:#ffffff; }
        QListWidget::item:hover:!selected, QTreeWidget::item:hover:!selected { background:#1e1b30; }
        QHeaderView::section { background:#1a1829; color:#b3aad1; border:none; border-bottom:1px solid #2c2842; border-right:1px solid #252238; padding:5px 8px; font-weight:600; }
        QTextBrowser { background:#13121e; color:#e2ddf2; border:1px solid #262338; border-radius:5px; padding:8px; }
        QLabel#sectionHeader { color:#b9b0d9; font-weight:600; font-size:12px; padding:3px 2px; }
        QLabel#mutedLabel { color:#8881a8; font-size:12px; }
        QFrame#detailBar { background:#181627; border:1px solid #262338; border-radius:5px; }
        QSplitter::handle { background:#1e1c2e; }
        QSplitter::handle:hover { background:#6c3ee6; }
        QScrollBar:vertical { background:#12111c; width:10px; margin:0; }
        QScrollBar::handle:vertical { background:#2e2a45; border-radius:4px; min-height:24px; }
        QScrollBar::handle:vertical:hover { background:#56428c; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
        QScrollBar:horizontal { background:#12111c; height:10px; margin:0; }
        QScrollBar::handle:horizontal { background:#2e2a45; border-radius:4px; min-width:24px; }
        QScrollBar::handle:horizontal:hover { background:#56428c; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
    )");
}

void ReferenceBrowser::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName("referenceTabs");

    auto* objPage = new QWidget(tabs_);
    buildObjectBrowserTab(objPage);
    tabs_->addTab(objPage, svgIcon("object", "#bd83ef"), "Navegador de Objetos (F2)");

    auto* docPage = new QWidget(tabs_);
    buildDocumentationTab(docPage);
    tabs_->addTab(docPage, svgIcon("doc", "#64d2ff"), "Documentação (F1)");

    root->addWidget(tabs_, 1);
}

void ReferenceBrowser::buildObjectBrowserTab(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    // Row 1: Library combo + Back/Forward + Refresh (VB5 style)
    auto* topRow = new QHBoxLayout;
    topRow->setSpacing(6);

    auto* libLabel = new QLabel("Biblioteca:", page);
    libLabel->setObjectName("mutedLabel");
    topRow->addWidget(libLabel);

    libraryCombo_ = new QComboBox(page);
    libraryCombo_->setObjectName("objectBrowserLibraryCombo");
    libraryCombo_->setMinimumWidth(240);
    topRow->addWidget(libraryCombo_);

    objBackBtn_ = new QPushButton(svgIcon("back", "#dcd6f2"), "", page);
    objBackBtn_->setToolTip("Voltar");
    objBackBtn_->setFixedWidth(34);
    objBackBtn_->setEnabled(false);
    topRow->addWidget(objBackBtn_);

    objFwdBtn_ = new QPushButton(svgIcon("forward", "#dcd6f2"), "", page);
    objFwdBtn_->setToolTip("Avançar");
    objFwdBtn_->setFixedWidth(34);
    objFwdBtn_->setEnabled(false);
    topRow->addWidget(objFwdBtn_);

    topRow->addSpacing(8);

    objSearchEdit_ = new QLineEdit(page);
    objSearchEdit_->setObjectName("objectBrowserSearch");
    objSearchEdit_->setPlaceholderText("Pesquisar objeto, método, propriedade, constante ou descrição…");
    objSearchEdit_->setClearButtonEnabled(true);
    topRow->addWidget(objSearchEdit_, 1);

    objSearchCount_ = new QLabel("", page);
    objSearchCount_->setObjectName("mutedLabel");
    topRow->addWidget(objSearchCount_);

    objRefreshBtn_ = new QPushButton(svgIcon("refresh", "#dcd6f2"), "Atualizar", page);
    objRefreshBtn_->setToolTip("Recarregar objetos, bibliotecas .spx e declarações do projeto");
    topRow->addWidget(objRefreshBtn_);

    layout->addLayout(topRow);

    // Main vertical splitter: Search Results (hidden unless searching) | 2-column browser | Detail pane
    objVerticalSplit_ = new QSplitter(Qt::Vertical, page);
    objVerticalSplit_->setChildrenCollapsible(false);

    // Search results table (hidden when query is empty)
    searchResults_ = new QTableWidget(page);
    searchResults_->setObjectName("objectBrowserSearchResults");
    searchResults_->setColumnCount(4);
    searchResults_->setHorizontalHeaderLabels({"Biblioteca", "Objeto / Classe", "Membro", "Tipo"});
    searchResults_->verticalHeader()->hide();
    searchResults_->setSelectionBehavior(QAbstractItemView::SelectRows);
    searchResults_->setSelectionMode(QAbstractItemView::SingleSelection);
    searchResults_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    searchResults_->setShowGrid(false);
    searchResults_->verticalHeader()->setDefaultSectionSize(25);
    searchResults_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    searchResults_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    searchResults_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    searchResults_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    searchResults_->hide();
    objVerticalSplit_->addWidget(searchResults_);

    // 2-column browser (Classes | Members)
    objColumnsSplit_ = new QSplitter(Qt::Horizontal, page);
    objColumnsSplit_->setChildrenCollapsible(false);

    auto* leftCol = new QWidget(objColumnsSplit_);
    auto* leftLay = new QVBoxLayout(leftCol);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->setSpacing(4);
    auto* classesHeader = new QLabel("Objetos / Classes", leftCol);
    classesHeader->setObjectName("sectionHeader");
    leftLay->addWidget(classesHeader);
    classList_ = new QListWidget(leftCol);
    classList_->setObjectName("objectBrowserClasses");
    classList_->setIconSize(QSize(16, 16));
    leftLay->addWidget(classList_, 1);

    auto* rightCol = new QWidget(objColumnsSplit_);
    auto* rightLay = new QVBoxLayout(rightCol);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->setSpacing(4);
    membersHeader_ = new QLabel("Membros", rightCol);
    membersHeader_->setObjectName("sectionHeader");
    rightLay->addWidget(membersHeader_);
    memberList_ = new QListWidget(rightCol);
    memberList_->setObjectName("objectBrowserMembers");
    memberList_->setIconSize(QSize(16, 16));
    rightLay->addWidget(memberList_, 1);

    objColumnsSplit_->addWidget(leftCol);
    objColumnsSplit_->addWidget(rightCol);
    objColumnsSplit_->setSizes({320, 700});
    objVerticalSplit_->addWidget(objColumnsSplit_);

    // Bottom detail panel (VB5 footer enhanced with action bar)
    auto* detailContainer = new QWidget(objVerticalSplit_);
    auto* detailLay = new QVBoxLayout(detailContainer);
    detailLay->setContentsMargins(0, 4, 0, 0);
    detailLay->setSpacing(6);

    auto* detailBar = new QFrame(detailContainer);
    detailBar->setObjectName("detailBar");
    auto* barLay = new QHBoxLayout(detailBar);
    barLay->setContentsMargins(10, 5, 8, 5);
    barLay->setSpacing(6);

    detailHeaderLabel_ = new QLabel("Detalhes", detailBar);
    detailHeaderLabel_->setObjectName("sectionHeader");
    barLay->addWidget(detailHeaderLabel_, 1);

    btnInsertLib_ = new QPushButton("Inserir #Library", detailBar);
    btnInsertLib_->setObjectName("accentBtn");
    btnInsertLib_->hide();
    barLay->addWidget(btnInsertLib_);

    btnGoToDecl_ = new QPushButton("Ir para declaração", detailBar);
    btnGoToDecl_->hide();
    barLay->addWidget(btnGoToDecl_);

    btnOpenGuide_ = new QPushButton("Ver guia completo →", detailBar);
    btnOpenGuide_->hide();
    barLay->addWidget(btnOpenGuide_);

    btnInsert_ = new QPushButton("Inserir no editor", detailBar);
    barLay->addWidget(btnInsert_);

    btnCopy_ = new QPushButton("Copiar", detailBar);
    barLay->addWidget(btnCopy_);

    detailLay->addWidget(detailBar);

    detailView_ = new QTextBrowser(detailContainer);
    detailView_->setObjectName("objectBrowserDetail");
    detailView_->setOpenLinks(false);
    detailView_->setMinimumHeight(140);
    detailLay->addWidget(detailView_, 1);

    objVerticalSplit_->addWidget(detailContainer);
    objVerticalSplit_->setSizes({0, 400, 210});
    layout->addWidget(objVerticalSplit_, 1);

    // Signals
    connect(libraryCombo_, &QComboBox::currentIndexChanged, this, [this] {
        rebuildClassList();
        if (!objSearchEdit_->text().trimmed().isEmpty()) runObjectSearch();
    });
    connect(objRefreshBtn_, &QPushButton::clicked, this, &ReferenceBrowser::refreshAll);
    connect(objSearchEdit_, &QLineEdit::textChanged, this, &ReferenceBrowser::runObjectSearch);

    connect(classList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= visibleClassIndices_.size()) {
            currentClassIndex_ = -1;
            currentMemberIndex_ = -1;
            memberList_->clear();
            membersHeader_->setText("Membros");
            updateDetailPanel();
            return;
        }
        currentClassIndex_ = visibleClassIndices_[row];
        currentMemberIndex_ = -1;
        rebuildMemberList();
        updateDetailPanel();
        if (!navigatingHistory_ && currentClassIndex_ >= 0) {
            const auto& cls = classes_[currentClassIndex_];
            pushObjHistory({cls.library, cls.name, {}});
        }
    });

    connect(memberList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (currentClassIndex_ < 0 || currentClassIndex_ >= classes_.size()) {
            currentMemberIndex_ = -1;
            updateDetailPanel();
            return;
        }
        const auto& cls = classes_[currentClassIndex_];
        currentMemberIndex_ = (row >= 0 && row < cls.members.size()) ? row : -1;
        updateDetailPanel();
        if (!navigatingHistory_ && currentMemberIndex_ >= 0) {
            pushObjHistory({cls.library, cls.name, cls.members[currentMemberIndex_].name});
        }
    });

    connect(memberList_, &QListWidget::itemDoubleClicked, this, [this] {
        if (currentDeclDoc_ >= 0 && currentDeclLine_ > 0 && callbacks_.goToLocation) {
            callbacks_.goToLocation(currentDeclDoc_, currentDeclLine_);
        } else if (!currentInsertSnippet_.isEmpty() && callbacks_.insertText) {
            callbacks_.insertText(currentInsertSnippet_);
        }
    });

    connect(searchResults_, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (row < 0 || row >= searchResults_->rowCount()) return;
        const QString lib = searchResults_->item(row, 0)->data(Qt::UserRole).toString();
        const QString cls = searchResults_->item(row, 1)->data(Qt::UserRole).toString();
        const QString mem = searchResults_->item(row, 2)->data(Qt::UserRole).toString();
        navigateTo(lib, cls, mem, true);
    });

    connect(objBackBtn_, &QPushButton::clicked, this, [this] {
        if (objHistoryPos_ > 0) {
            --objHistoryPos_;
            const auto pt = objHistory_[objHistoryPos_];
            navigateTo(pt.library, pt.className, pt.memberName, false);
            updateObjHistoryButtons();
        }
    });
    connect(objFwdBtn_, &QPushButton::clicked, this, [this] {
        if (objHistoryPos_ >= 0 && objHistoryPos_ + 1 < objHistory_.size()) {
            ++objHistoryPos_;
            const auto pt = objHistory_[objHistoryPos_];
            navigateTo(pt.library, pt.className, pt.memberName, false);
            updateObjHistoryButtons();
        }
    });

    connect(btnInsert_, &QPushButton::clicked, this, [this] {
        if (!currentInsertSnippet_.isEmpty() && callbacks_.insertText) {
            callbacks_.insertText(currentInsertSnippet_);
        }
    });
    connect(btnCopy_, &QPushButton::clicked, this, [this] {
        if (!currentCopyText_.isEmpty()) {
            if (auto* cb = QGuiApplication::clipboard()) cb->setText(currentCopyText_);
        }
    });
    connect(btnGoToDecl_, &QPushButton::clicked, this, [this] {
        if (currentDeclDoc_ >= 0 && currentDeclLine_ > 0 && callbacks_.goToLocation) {
            callbacks_.goToLocation(currentDeclDoc_, currentDeclLine_);
        }
    });
    connect(btnInsertLib_, &QPushButton::clicked, this, [this] {
        if (!currentSpxFile_.isEmpty() && callbacks_.insertLibraryDirective) {
            callbacks_.insertLibraryDirective(currentSpxFile_);
            updateDetailPanel();
        }
    });
    connect(btnOpenGuide_, &QPushButton::clicked, this, [this] {
        if (!currentGuideFile_.isEmpty()) {
            tabs_->setCurrentIndex(1);
            openDocByFileName(currentGuideFile_);
        }
    });
    connect(detailView_, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        const QString s = url.toString();
        if (s.startsWith("doc:")) {
            tabs_->setCurrentIndex(1);
            openDocByFileName(s.mid(4));
        } else if (s.startsWith("obj:")) {
            const QString rest = s.mid(4);
            const int sep = rest.indexOf('|');
            if (sep > 0) navigateTo(rest.left(sep), rest.mid(sep + 1), {}, true);
        }
    });
}

void ReferenceBrowser::buildDocumentationTab(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    auto* topRow = new QHBoxLayout;
    topRow->setSpacing(6);

    docBackBtn_ = new QPushButton(svgIcon("back", "#dcd6f2"), "", page);
    docBackBtn_->setToolTip("Documento anterior");
    docBackBtn_->setFixedWidth(34);
    docBackBtn_->setEnabled(false);
    topRow->addWidget(docBackBtn_);

    docFwdBtn_ = new QPushButton(svgIcon("forward", "#dcd6f2"), "", page);
    docFwdBtn_->setToolTip("Próximo documento");
    docFwdBtn_->setFixedWidth(34);
    docFwdBtn_->setEnabled(false);
    topRow->addWidget(docFwdBtn_);

    docSearchEdit_ = new QLineEdit(page);
    docSearchEdit_->setObjectName("docsSearchEdit");
    docSearchEdit_->setPlaceholderText("Pesquisar em todos os guias da documentação (títulos e conteúdo)…");
    docSearchEdit_->setClearButtonEnabled(true);
    topRow->addWidget(docSearchEdit_, 1);

    docMatchLabel_ = new QLabel("", page);
    docMatchLabel_->setObjectName("mutedLabel");
    topRow->addWidget(docMatchLabel_);

    docOpenFolderBtn_ = new QPushButton("Abrir pasta docs/", page);
    topRow->addWidget(docOpenFolderBtn_);

    layout->addLayout(topRow);

    auto* split = new QSplitter(Qt::Horizontal, page);
    split->setChildrenCollapsible(false);

    docTree_ = new QTreeWidget(split);
    docTree_->setObjectName("docsTopicTree");
    docTree_->setHeaderLabel("Temas e Guias");
    docTree_->setIconSize(QSize(16, 16));
    docTree_->setIndentation(16);
    split->addWidget(docTree_);

    docView_ = new QTextBrowser(split);
    docView_->setObjectName("docsContentView");
    docView_->setOpenLinks(false);
    split->addWidget(docView_);

    split->setSizes({310, 710});
    layout->addWidget(split, 1);

    connect(docSearchEdit_, &QLineEdit::textChanged, this, [this](const QString& q) {
        rebuildDocTree(q);
        if (currentDocIndex_ >= 0) openDocByIndex(currentDocIndex_, q.trimmed(), false);
    });
    connect(docTree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
        if (!current) return;
        const QVariant data = current->data(0, Qt::UserRole);
        if (!data.isValid()) return;
        const int idx = data.toInt();
        if (idx >= 0 && idx < docs_.size()) {
            openDocByIndex(idx, docSearchEdit_->text().trimmed(), true);
        }
    });
    connect(docBackBtn_, &QPushButton::clicked, this, [this] {
        if (docHistoryPos_ > 0) {
            --docHistoryPos_;
            openDocByIndex(docHistory_[docHistoryPos_], docSearchEdit_->text().trimmed(), false);
            updateDocHistoryButtons();
        }
    });
    connect(docFwdBtn_, &QPushButton::clicked, this, [this] {
        if (docHistoryPos_ >= 0 && docHistoryPos_ + 1 < docHistory_.size()) {
            ++docHistoryPos_;
            openDocByIndex(docHistory_[docHistoryPos_], docSearchEdit_->text().trimmed(), false);
            updateDocHistoryButtons();
        }
    });
    connect(docOpenFolderBtn_, &QPushButton::clicked, this, [this] {
        if (callbacks_.openDocsFolder) callbacks_.openDocsFolder();
    });
    connect(docView_, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        const QString raw = url.toString();
        if (raw.startsWith("http://") || raw.startsWith("https://")) {
            QDesktopServices::openUrl(url);
            return;
        }
        const QString clean = raw.section('#', 0, 0);
        const QString file = QFileInfo(clean).fileName();
        if (file.endsWith(".md", Qt::CaseInsensitive)) {
            openDocByFileName(file);
        }
    });
}

void ReferenceBrowser::loadWindowGeometry() {
    if (geometryPath_.isEmpty() || qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")) return;
    QFile f(geometryPath_);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();
    const int x = obj.value("x").toInt(-1);
    const int y = obj.value("y").toInt(-1);
    const int w = obj.value("w").toInt(1080);
    const int h = obj.value("h").toInt(720);
    if (w >= minimumWidth() && h >= minimumHeight()) {
        QRect target(x, y, w, h);
        bool visibleOnAny = false;
        for (QScreen* s : QGuiApplication::screens()) {
            if (s->availableGeometry().intersects(target.adjusted(20, 20, -20, -20))) {
                visibleOnAny = true;
                break;
            }
        }
        if (visibleOnAny) setGeometry(target);
        else resize(w, h);
    }
    if (obj.value("maximized").toBool(false)) {
        setWindowState(windowState() | Qt::WindowMaximized);
    }
}

void ReferenceBrowser::saveWindowGeometry() const {
    if (geometryPath_.isEmpty() || qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")) return;
    const QRect r = isMaximized() ? normalGeometry() : geometry();
    if (!r.isValid() || r.width() < 200 || r.height() < 200) return;
    QJsonObject obj;
    obj["x"] = r.x();
    obj["y"] = r.y();
    obj["w"] = r.width();
    obj["h"] = r.height();
    obj["maximized"] = isMaximized();
    QSaveFile out(geometryPath_);
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    out.commit();
}

void ReferenceBrowser::presentWindow() {
    if (isMinimized()) showNormal();
    show();
    raise();
    activateWindow();
}

void ReferenceBrowser::refreshAll() {
    rebuildCatalog();
    rebuildDocs();
}

void ReferenceBrowser::showObjectBrowser(const QString& target) {
    rebuildCatalog();
    tabs_->setCurrentIndex(0);
    if (!target.trimmed().isEmpty()) {
        if (!selectSymbol(target.trimmed())) {
            objSearchEdit_->setText(target.trimmed());
        }
    }
    presentWindow();
}

void ReferenceBrowser::showDocumentation(const QString& docFileName) {
    if (docs_.isEmpty()) rebuildDocs();
    tabs_->setCurrentIndex(1);
    if (!docFileName.trimmed().isEmpty()) {
        openDocByFileName(docFileName.trimmed());
    } else if (currentDocIndex_ < 0 && !docs_.isEmpty()) {
        openDocByIndex(0, {}, true);
    }
    presentWindow();
}

void ReferenceBrowser::openContextHelp(const QString& expression) {
    rebuildCatalog();
    if (docs_.isEmpty()) rebuildDocs();
    const QString trimmed = expression.trimmed();
    if (!trimmed.isEmpty()) {
        if (selectSymbol(trimmed)) {
            tabs_->setCurrentIndex(0);
            presentWindow();
            return;
        }
        // Try search in Object Browser if anything matches
        tabs_->setCurrentIndex(0);
        objSearchEdit_->setText(trimmed);
        if (searchResults_->rowCount() > 0) {
            presentWindow();
            return;
        }
        objSearchEdit_->clear();
        // Fall back to searching Documentation
        tabs_->setCurrentIndex(1);
        docSearchEdit_->setText(trimmed);
        presentWindow();
        return;
    }
    showDocumentation();
}

void ReferenceBrowser::rebuildCatalog() {
    const QString prevLib = libraryCombo_ ? libraryCombo_->currentData().toString() : QString();
    const QString prevCls = (currentClassIndex_ >= 0 && currentClassIndex_ < classes_.size()) ? classes_[currentClassIndex_].name : QString();
    const QString prevClsLib = (currentClassIndex_ >= 0 && currentClassIndex_ < classes_.size()) ? classes_[currentClassIndex_].library : QString();
    const QString prevMem = (currentClassIndex_ >= 0 && currentClassIndex_ < classes_.size()
        && currentMemberIndex_ >= 0 && currentMemberIndex_ < classes_[currentClassIndex_].members.size())
        ? classes_[currentClassIndex_].members[currentMemberIndex_].name : QString();

    libraryNames_.clear();
    classes_.clear();

    populateCoreLibrary();
    populateSpxLibraries();
    populateProjectLibrary();

    rebuildLibraryCombo(prevLib);
    rebuildClassList();

    if (!prevCls.isEmpty()) {
        navigateTo(prevClsLib, prevCls, prevMem, false);
    } else if (!visibleClassIndices_.isEmpty()) {
        classList_->setCurrentRow(0);
    }
    if (objSearchEdit_ && !objSearchEdit_->text().trimmed().isEmpty()) {
        runObjectSearch();
    }
}

void ReferenceBrowser::populateCoreLibrary() {
    const QString libName = "ScriptPIE";
    libraryNames_ << libName;

    // Build lookup from helpCatalog() for descriptions and examples
    QMap<QString, basic::HelpEntry> catalogMap;
    for (const auto& e : basic::helpCatalog()) {
        catalogMap.insert(e.name.toCaseFolded(), e);
    }

    struct BuiltinSpec {
        const char* name;
        const char* display;
        SymbolKind kind;
        const char* fallbackDesc;
    };
    const QVector<BuiltinSpec> specs{
        {"Audio", "Audio", SymbolKind::Object, "Controle de volume WASAPI e reprodução polifônica de áudio."},
        {"AudioWave", "AudioWave", SymbolKind::Enum, "Formas de onda sintetizadas para Audio.Beep."},
        {"Bluetooth", "Bluetooth", SymbolKind::Object, "Descoberta, pareamento e gestão Bluetooth nativo do Windows."},
        {"Clipboard", "Clipboard", SymbolKind::Object, "Área de transferência do Windows (texto, imagem e formatos)."},
        {"Controls", "Controls", SymbolKind::Object, "Automação de controles Win32 de outras janelas."},
        {"Debug", "Debug", SymbolKind::Object, "Saída de diagnóstico no painel Log da IDE."},
        {"Dialog", "Dialog", SymbolKind::Object, "Diálogos Win32 (Message, OpenFile, SaveFile, Color, InputBox)."},
        {"DialogButtons", "DialogButtons", SymbolKind::Enum, "Botões exibidos em Dialog.Message."},
        {"DialogIcon", "DialogIcon", SymbolKind::Enum, "Ícones exibidos em Dialog.Message."},
        {"DialogInputMode", "DialogInputMode", SymbolKind::Enum, "Modo de entrada da InputBox em Dialog."},
        {"DialogResult", "DialogResult", SymbolKind::Enum, "Códigos de retorno de Dialog.Message / Dialog.Result."},
        {"DialogValidation", "DialogValidation", SymbolKind::Enum, "Validações da InputBox em Dialog."},
        {"DualShock", "DualShock", SymbolKind::Object, "Controles PlayStation (PS3, PS4 e PS5) via SDL3 HIDAPI (slots 1..4, sensores, touchpad, vibração e LED)."},
        {"DualShockModel", "DualShockModel", SymbolKind::Enum, "Modelo do controle PlayStation conectado em DualShock.Model."},
        {"Err", "Err", SymbolKind::Object, "Metadados do erro recuperável ativo e Err.LastDllError."},
        {"FfbAxis", "FfbAxis", SymbolKind::Enum, "Eixos de Force Feedback (X, Y)."},
        {"FfbEffectKind", "FfbEffectKind", SymbolKind::Enum, "Tipos de efeito de Force Feedback."},
        {"FfbOutput", "FfbOutput", SymbolKind::SubObject, "Controle de Force Feedback físico em Joystick.FFB."},
        {"FfbOutputCondition", "FfbOutputCondition", SymbolKind::SubObject, "Parâmetros de condição FFB físico (Spring, Damper, Friction)."},
        {"FfbOutputEffect", "FfbOutputEffect", SymbolKind::SubObject, "Efeito manual de Force Feedback físico (Joystick.FFB.Effect)."},
        {"Files", "Files", SymbolKind::Object, "Operações de sistema de arquivos, leitura/escrita texto e binária."},
        {"Gui", "Gui", SymbolKind::Object, "Janelas Win32 leves, overlays transparentes e controles tipados."},
        {"Gui.Create", "Gui.Create", SymbolKind::SubObject, "Fábrica de controles da janela Gui (Label, Button, Canvas, etc.)."},
        {"GuiAlign", "GuiAlign", SymbolKind::Enum, "Alinhamento horizontal de texto em GuiLabel."},
        {"GuiAnchor", "GuiAnchor", SymbolKind::Enum, "Quadrantes de ancoragem para Gui.Anchor."},
        {"GuiButton", "GuiButton", SymbolKind::SubObject, "Controle botão em janela Gui."},
        {"GuiCanvas", "GuiCanvas", SymbolKind::SubObject, "Área de desenho 2D double-buffered sem flicker em Gui."},
        {"GuiCheckBox", "GuiCheckBox", SymbolKind::SubObject, "Caixa de seleção em janela Gui."},
        {"GuiComboBox", "GuiComboBox", SymbolKind::SubObject, "Lista suspensa em janela Gui."},
        {"GuiFrame", "GuiFrame", SymbolKind::SubObject, "Moldura agrupadora em janela Gui."},
        {"GuiLabel", "GuiLabel", SymbolKind::SubObject, "Rótulo de texto em janela Gui."},
        {"GuiListBox", "GuiListBox", SymbolKind::SubObject, "Lista rolável de itens em janela Gui."},
        {"GuiProgress", "GuiProgress", SymbolKind::SubObject, "Barra de progresso em janela Gui."},
        {"GuiRadio", "GuiRadio", SymbolKind::SubObject, "Botão de opção exclusivo por grupo em janela Gui."},
        {"GuiSlider", "GuiSlider", SymbolKind::SubObject, "Controle deslizante numérico em janela Gui."},
        {"GuiTextBox", "GuiTextBox", SymbolKind::SubObject, "Caixa de edição de texto em janela Gui."},
        {"HID", "HID", SymbolKind::Object, "Enumeração e leitura/escrita de dispositivos USB HID."},
        {"Joystick", "Joystick", SymbolKind::Object, "Controles físicos via SDL3 e Force Feedback DirectInput."},
        {"Json", "Json", SymbolKind::Object, "Leitura, navegação por caminho e escrita de documentos JSON."},
        {"Keyboard", "Keyboard", SymbolKind::Object, "Leitura física (Raw Input), bloqueio seletivo e saída virtual de teclado."},
        {"MemoryKind", "MemoryKind", SymbolKind::Enum, "Categorias de memória retornadas por Processes.Memory."},
        {"Mouse", "Mouse", SymbolKind::Object, "Leitura física e controle virtual absoluto/relativo do mouse."},
        {"Process", "Process", SymbolKind::Object, "Lançamento e acompanhamento de processos Win32."},
        {"Process.Memory", "Process.Memory", SymbolKind::SubObject, "Leitura e escrita tipada de memória em processo aberto."},
        {"ProcessAccess", "ProcessAccess", SymbolKind::Enum, "Permissões de abertura em Process.Open / LaunchAccess."},
        {"Processes", "Processes", SymbolKind::Object, "Inventário e consulta de processos do Windows."},
        {"Registry", "Registry", SymbolKind::Object, "Leitura e escrita segura de chaves e valores no Registro do Windows."},
        {"Serial", "Serial", SymbolKind::Object, "Comunicação serial assíncrona em portas COM."},
        {"Sound", "Sound", SymbolKind::Object, "Instância controlável de som (WAV, MP3 ou PCM16)."},
        {"Split", "Split", SymbolKind::Object, "Fatiador de texto por delimitador com acesso direto e cursor."},
        {"Stream", "Stream", SymbolKind::Object, "Leitura e gravação sequencial de arquivos texto."},
        {"System", "System", SymbolKind::Object, "Relógios monotônicos, FPS, versão, ciclo e PID do ScriptPIE."},
        {"Thread", "Thread", SymbolKind::Object, "Execução concorrente com filas de mensagens seguras."},
        {"Timer", "Timer", SymbolKind::Object, "Cronômetro e disparo periódico de callbacks."},
        {"UDP", "UDP", SymbolKind::Object, "Envio e recepção assíncrona de datagramas IPv4."},
        {"VirtualJoy", "VirtualJoy", SymbolKind::Object, "Joystick virtual vJoy (eixos, botões, POV e leitura de FFB)."},
        {"VirtualJoyAxis", "VirtualJoyAxis", SymbolKind::Enum, "Eixos suportados pelo driver vJoy."},
        {"VirtualJoyCondition", "VirtualJoyCondition", SymbolKind::SubObject, "Condição de efeito FFB recebida no vJoy."},
        {"VirtualJoyEffect", "VirtualJoyEffect", SymbolKind::SubObject, "Efeito FFB recebido no vJoy."},
        {"VirtualJoyFfb", "VirtualJoyFfb", SymbolKind::SubObject, "Snapshot de Force Feedback recebido por VirtualJoy.FFB."},
        {"VirtualJoyPovType", "VirtualJoyPovType", SymbolKind::Enum, "Tipos de POV em VirtualJoy."},
        {"Wiimote", "Wiimote", SymbolKind::Object, "Wii Remote via HID; vincule instâncias aos slots 1..4 com Attach."},
        {"Wiimote.MotionPlus", "Wiimote.MotionPlus", SymbolKind::SubObject, "Giroscópio MotionPlus (Yaw, Roll, Pitch e flags Slow)."},
        {"Wiimote.Nunchuk", "Wiimote.Nunchuk", SymbolKind::SubObject, "Extensão Nunchuk (JoyX, JoyY, AccelX/Y/Z, C, Z)."},
        {"Windows", "Windows", SymbolKind::Object, "Enumeração, foco, geometria, opacidade e controle de janelas."},
        {"WindowState", "WindowState", SymbolKind::Enum, "Estados de exibição de janela em Windows.SetState."},
        {"Worker", "Worker", SymbolKind::Object, "Contexto interno da rotina executada em Thread.Execute."},
        {"XInput", "XInput", SymbolKind::Object, "Controles XInput nativos do Windows (slots 1..4, gatilhos e vibração)."},
        {"XInputBatteryLevel", "XInputBatteryLevel", SymbolKind::Enum, "Nível de carga da bateria em XInput."},
        {"XInputBatteryType", "XInputBatteryType", SymbolKind::Enum, "Tipo de bateria/alimentação em XInput."},
        {"XInputSubType", "XInputSubType", SymbolKind::Enum, "Subtipo de controle XInput (Gamepad, Wheel, etc.)."}
    };

    QSet<QString> objectNames;
    for (const auto& s : specs) objectNames.insert(QString::fromUtf8(s.name).toCaseFolded());

    // 1) <globais>
    ClassItem globals;
    globals.library = libName;
    globals.name = "<globais>";
    globals.displayName = "<globais>";
    globals.kind = SymbolKind::Globals;
    globals.description = "Funções globais da linguagem ScriptPIE (matemática, strings, tempo/bordas, ordenação, conversão), constantes predefinidas e palavras-chave.";
    for (const auto& e : basic::helpCatalog()) {
        if (objectNames.contains(e.name.toCaseFolded())) continue;
        MemberItem m;
        m.name = e.name;
        m.signature = e.signature.isEmpty() ? e.name : e.signature;
        m.returnType = e.type;
        m.description = e.description;
        m.example = e.example;
        if (e.predefined) m.kind = MemberKind::Constant;
        else if (e.signature.contains('(')) m.kind = MemberKind::Method;
        else m.kind = MemberKind::Keyword;
        globals.members.push_back(std::move(m));
    }
    std::sort(globals.members.begin(), globals.members.end(), [](const MemberItem& a, const MemberItem& b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    classes_.push_back(std::move(globals));

    // 2) Built-in objects, subobjects, and enums
    for (const auto& spec : specs) {
        const QString name = QString::fromUtf8(spec.name);
        const auto members = basic::objectMembers(name);
        if (members.isEmpty()) continue;

        ClassItem cls;
        cls.library = libName;
        cls.name = name;
        cls.displayName = QString::fromUtf8(spec.display);
        cls.kind = spec.kind;
        cls.docFile = docFileForObject(name);
        if (const auto it = catalogMap.find(name.toCaseFolded()); it != catalogMap.end()) {
            cls.description = it->description;
            cls.example = it->example;
        } else {
            cls.description = QString::fromUtf8(spec.fallbackDesc);
        }

        for (const auto& entry : members) {
            MemberItem m;
            m.name = entry.name;
            m.signature = entry.signature.isEmpty() ? (name + "." + entry.name) : entry.signature;
            m.returnType = entry.type;
            m.description = entry.description;
            m.example = entry.example;
            if (spec.kind == SymbolKind::Enum || entry.predefined) {
                m.kind = MemberKind::Constant;
            } else if (entry.signature.contains('(')) {
                m.kind = MemberKind::Method;
            } else {
                m.kind = MemberKind::Property;
            }
            if (m.description.contains("Somente leitura", Qt::CaseInsensitive) || m.description.contains("Só leitura", Qt::CaseInsensitive)) {
                m.accessNote = "Somente leitura";
            }
            cls.members.push_back(std::move(m));
        }
        std::sort(cls.members.begin(), cls.members.end(), [](const MemberItem& a, const MemberItem& b) {
            return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
        });
        classes_.push_back(std::move(cls));
    }
}

void ReferenceBrowser::populateSpxLibraries() {
    if (!callbacks_.projectPaths) return;
    const pie::ProjectPaths paths = callbacks_.projectPaths();
    const auto available = pie::listAvailableLibraries(paths);

    static const QRegularExpression rxBinary(R"rx(^\s*Binary\s+"([^"]+)")rx", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxObject(R"(^\s*Object\s+([A-Za-z_][A-Za-z0-9_]*)\b(.*)$)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxModule(R"(^\s*Module\s+([A-Za-z_][A-Za-z0-9_]*)\b(.*)$)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxProp(R"(^\s*Property\s+(Get|Let|Set)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)(?:\s+As\s+([A-Za-z0-9_()]+))?)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxFunc(R"(^\s*(Function|Sub)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)(?:\s+As\s+([A-Za-z0-9_()]+))?)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxConst(R"(^\s*Const\s+([A-Za-z_][A-Za-z0-9_]*)\b(.*)$)", QRegularExpression::CaseInsensitiveOption);

    for (const auto& res : available) {
        const QString spxName = QString::fromUtf8(res.name);
        const QString spxPath = QString::fromUtf8(res.path);
        QFile file(spxPath);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QString text = QString::fromUtf8(file.readAll());

        libraryNames_ << spxName;
        QString binaryName;
        bool binaryOk = false;
        const QString origin = QString::fromUtf8(pie::resourceOriginLabel(res.origin, true));

        QVector<ClassItem> spxClasses;
        ClassItem spxGlobals;
        spxGlobals.library = spxName;
        spxGlobals.name = "<globais>";
        spxGlobals.displayName = "<globais>";
        spxGlobals.kind = SymbolKind::Globals;
        spxGlobals.spxFileName = spxName;

        int activeIdx = -1;
        QStringList pendingDoc;

        auto consumeDoc = [&]() -> QString {
            const QString joined = pendingDoc.join(' ').trimmed();
            pendingDoc.clear();
            return joined;
        };

        for (QString rawLine : text.split('\n')) {
            if (rawLine.endsWith('\r')) rawLine.chop(1);
            const QString line = rawLine.trimmed();
            if (line.isEmpty()) {
                pendingDoc.clear();
                continue;
            }
            if (line.startsWith("//")) {
                pendingDoc << line.mid(2).trimmed();
                continue;
            }
            if (line.startsWith('\'')) {
                pendingDoc << line.mid(1).trimmed();
                continue;
            }

            if (const auto m = rxBinary.match(line); m.hasMatch()) {
                binaryName = m.captured(1).trimmed();
                binaryOk = pie::resolveLibraryBinary(binaryName.toUtf8().toStdString(), paths).has_value();
                pendingDoc.clear();
                continue;
            }

            if (line.compare("End Object", Qt::CaseInsensitive) == 0 || line.compare("End Module", Qt::CaseInsensitive) == 0) {
                activeIdx = -1;
                pendingDoc.clear();
                continue;
            }

            if (const auto m = rxObject.match(line); m.hasMatch()) {
                ClassItem cls;
                cls.library = spxName;
                cls.name = m.captured(1);
                cls.displayName = cls.name;
                cls.kind = SymbolKind::SpxObject;
                cls.spxFileName = spxName;
                cls.docFile = docFileForObject(cls.name);
                cls.description = consumeDoc();
                const QString tail = m.captured(2);
                if (cls.description.isEmpty()) {
                    cls.description = tail.contains("Singleton", Qt::CaseInsensitive)
                        ? QString("Objeto singleton da extensão %1.").arg(spxName)
                        : QString("Objeto instanciável da extensão %1 (use Dim X As New %2).").arg(spxName, cls.name);
                }
                spxClasses.push_back(std::move(cls));
                activeIdx = spxClasses.size() - 1;
                continue;
            }

            if (const auto m = rxModule.match(line); m.hasMatch()) {
                ClassItem cls;
                cls.library = spxName;
                cls.name = m.captured(1);
                cls.displayName = cls.name;
                cls.kind = SymbolKind::SpxModule;
                cls.spxFileName = spxName;
                cls.docFile = docFileForObject(cls.name);
                cls.description = consumeDoc();
                if (cls.description.isEmpty()) cls.description = QString("Módulo da extensão %1.").arg(spxName);
                spxClasses.push_back(std::move(cls));
                activeIdx = spxClasses.size() - 1;
                continue;
            }

            if (const auto m = rxProp.match(line); m.hasMatch()) {
                const QString accessor = m.captured(1).toCaseFolded();
                const QString propName = m.captured(2);
                const QString params = m.captured(3).trimmed();
                const QString retType = m.captured(4).trimmed();
                const QString doc = consumeDoc();

                ClassItem& target = (activeIdx >= 0) ? spxClasses[activeIdx] : spxGlobals;
                int existing = -1;
                for (int i = 0; i < target.members.size(); ++i) {
                    if (target.members[i].kind == MemberKind::Property
                        && target.members[i].name.compare(propName, Qt::CaseInsensitive) == 0) {
                        existing = i;
                        break;
                    }
                }
                if (existing >= 0) {
                    auto& prev = target.members[existing];
                    prev.accessNote = "Leitura e escrita";
                    if (prev.returnType.isEmpty() && !retType.isEmpty()) prev.returnType = retType;
                    if (prev.description.isEmpty() && !doc.isEmpty()) prev.description = doc;
                } else {
                    MemberItem item;
                    item.name = propName;
                    item.kind = MemberKind::Property;
                    item.returnType = retType;
                    if (item.returnType.isEmpty() && !params.isEmpty()) {
                        // Extract type from "ByVal Valor As Double"
                        static const QRegularExpression asRx(R"(\bAs\s+([A-Za-z0-9_()]+))", QRegularExpression::CaseInsensitiveOption);
                        if (const auto am = asRx.match(params); am.hasMatch()) item.returnType = am.captured(1);
                    }
                    item.signature = QString("Property %1.%2%3")
                        .arg(target.name == "<globais>" ? spxName : target.name,
                             propName,
                             item.returnType.isEmpty() ? QString() : (" As " + item.returnType));
                    item.description = doc;
                    item.accessNote = (accessor == "get") ? "Somente leitura" : "Somente escrita";
                    target.members.push_back(std::move(item));
                }
                continue;
            }

            if (const auto m = rxFunc.match(line); m.hasMatch()) {
                const QString fnKind = m.captured(1);
                const QString fnName = m.captured(2);
                const QString retType = m.captured(4).trimmed();
                const QString doc = consumeDoc();

                ClassItem& target = (activeIdx >= 0) ? spxClasses[activeIdx] : spxGlobals;
                MemberItem item;
                item.name = fnName;
                item.kind = MemberKind::Method;
                item.returnType = retType;
                item.signature = stripSpxAlias(line);
                if (item.signature.isEmpty()) item.signature = fnKind + " " + fnName + "()";
                item.description = doc;
                target.members.push_back(std::move(item));
                continue;
            }

            if (const auto m = rxConst.match(line); m.hasMatch()) {
                const QString cName = m.captured(1);
                const QString doc = consumeDoc();
                ClassItem& target = (activeIdx >= 0) ? spxClasses[activeIdx] : spxGlobals;
                MemberItem item;
                item.name = cName;
                item.kind = MemberKind::Constant;
                item.signature = line;
                item.description = doc;
                target.members.push_back(std::move(item));
                continue;
            }

            pendingDoc.clear();
        }

        const QString statusNote = binaryName.isEmpty()
            ? origin
            : QString("%1 • %2 (%3)").arg(origin, binaryName, binaryOk ? "DLL OK" : "DLL ausente");

        if (!spxGlobals.members.isEmpty()) {
            spxGlobals.originNote = statusNote;
            spxGlobals.description = QString("Funções e constantes globais exportadas por %1.").arg(spxName);
            std::sort(spxGlobals.members.begin(), spxGlobals.members.end(), [](const MemberItem& a, const MemberItem& b) {
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            classes_.push_back(std::move(spxGlobals));
        }

        for (auto& cls : spxClasses) {
            cls.originNote = statusNote;
            std::sort(cls.members.begin(), cls.members.end(), [](const MemberItem& a, const MemberItem& b) {
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            classes_.push_back(std::move(cls));
        }
    }
}

void ReferenceBrowser::populateProjectLibrary() {
    if (!callbacks_.sources) return;
    const QStringList srcList = callbacks_.sources();
    if (srcList.isEmpty()) return;

    const QString libName = "Projeto Atual";
    const auto decls = basic::declarationList(srcList);

    QMap<QString, ClassItem> containers;
    ClassItem projGlobals;
    projGlobals.library = libName;
    projGlobals.name = "<Projeto (Globais)>";
    projGlobals.displayName = "<Projeto (Globais)>";
    projGlobals.kind = SymbolKind::ProjectGlobals;
    projGlobals.description = "Rotinas (Sub/Function), constantes e variáveis públicas declaradas no projeto atual e nos arquivos #Include.";

    auto docLabel = [](int doc) -> QString {
        if (doc == 0) return "Loop Principal";
        if (doc == 1) return "Funções e Procedimentos";
        if (doc == 2) return "Inicialização";
        return QString("Include #%1").arg(doc - 2);
    };

    auto sourceLineAt = [&](int doc, int line1) -> QString {
        if (doc < 0 || doc >= srcList.size() || line1 <= 0) return {};
        const QStringList lines = srcList[doc].split('\n');
        if (line1 - 1 >= lines.size()) return {};
        return lines[line1 - 1].trimmed();
    };

    for (const auto& d : decls) {
        if (d.spxDefault || d.spxSingleton) continue;
        if (d.kind == "class" || d.kind == "module" || d.kind == "type" || d.kind == "enum") {
            const QString key = d.name.toCaseFolded();
            ClassItem cls;
            cls.library = libName;
            cls.name = d.name;
            cls.displayName = d.name;
            cls.document = d.document;
            cls.line = d.line;
            cls.originNote = QString("%1 • linha %2").arg(docLabel(d.document)).arg(d.line);
            if (d.kind == "class") {
                cls.kind = SymbolKind::ProjectClass;
                cls.description = QString("Classe definida pelo usuário em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
            } else if (d.kind == "type") {
                cls.kind = SymbolKind::ProjectType;
                cls.description = QString("Estrutura binária Type definida em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
            } else if (d.kind == "enum") {
                cls.kind = SymbolKind::ProjectEnum;
                cls.description = QString("Enumeração definida em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
            } else {
                cls.kind = SymbolKind::ProjectClass;
                cls.description = QString("Módulo definido em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
            }
            containers.insert(key, std::move(cls));
        }
    }

    for (const auto& d : decls) {
        if (d.spxDefault || d.spxSingleton) continue;
        if (d.kind == "class" || d.kind == "module" || d.kind == "type" || d.kind == "enum"
            || d.kind == "label" || d.kind == "classEnd" || d.kind == "moduleEnd") {
            continue;
        }
        const QString lineText = sourceLineAt(d.document, d.line);

        if (!d.owner.isEmpty()) {
            const QString ownerKey = d.owner.toCaseFolded();
            if (auto it = containers.find(ownerKey); it != containers.end()) {
                MemberItem m;
                m.name = d.name;
                m.returnType = d.type;
                m.document = d.document;
                m.line = d.line;
                m.signature = lineText.isEmpty() ? d.name : lineText;
                m.description = QString("Declarado em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
                if (d.kind == "enumMember" || d.constant) m.kind = MemberKind::Constant;
                else if (d.kind == "method" || d.kind == "routine") m.kind = MemberKind::Method;
                else m.kind = MemberKind::Property;
                it->members.push_back(std::move(m));
                continue;
            }
        }

        // Top-level routines, constants, and shared/module variables
        if (d.kind == "routine" || (d.kind == "variable" && d.scope.isEmpty() && (d.constant || d.shared || d.moduleVariable))) {
            MemberItem m;
            m.name = d.name;
            m.returnType = d.type;
            m.document = d.document;
            m.line = d.line;
            m.signature = lineText.isEmpty() ? d.name : lineText;
            m.description = QString("Declarado em %1 (linha %2).").arg(docLabel(d.document)).arg(d.line);
            if (d.kind == "routine") m.kind = MemberKind::Method;
            else if (d.constant) m.kind = MemberKind::Constant;
            else m.kind = MemberKind::Property;
            projGlobals.members.push_back(std::move(m));
        }
    }

    if (!projGlobals.members.isEmpty() || !containers.isEmpty()) {
        libraryNames_ << libName;
        if (!projGlobals.members.isEmpty()) {
            std::sort(projGlobals.members.begin(), projGlobals.members.end(), [](const MemberItem& a, const MemberItem& b) {
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            classes_.push_back(std::move(projGlobals));
        }
        for (auto it = containers.begin(); it != containers.end(); ++it) {
            std::sort(it->members.begin(), it->members.end(), [](const MemberItem& a, const MemberItem& b) {
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            classes_.push_back(std::move(*it));
        }
    }
}

void ReferenceBrowser::rebuildLibraryCombo(const QString& keepSelection) {
    libraryCombo_->blockSignals(true);
    libraryCombo_->clear();
    libraryCombo_->addItem("<Todas as Bibliotecas>", QString());
    for (const QString& lib : libraryNames_) {
        const QString label = (lib == "ScriptPIE") ? "ScriptPIE (Núcleo)" : lib;
        libraryCombo_->addItem(label, lib);
    }
    const int idx = keepSelection.isEmpty() ? 0 : libraryCombo_->findData(keepSelection);
    libraryCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    libraryCombo_->blockSignals(false);
}

void ReferenceBrowser::rebuildClassList() {
    const QString filterLib = libraryCombo_->currentData().toString();
    visibleClassIndices_.clear();

    for (int i = 0; i < classes_.size(); ++i) {
        if (!filterLib.isEmpty() && classes_[i].library != filterLib) continue;
        visibleClassIndices_.push_back(i);
    }

    std::sort(visibleClassIndices_.begin(), visibleClassIndices_.end(), [this](int a, int b) {
        const auto& ca = classes_[a];
        const auto& cb = classes_[b];
        const bool aGlob = ca.kind == SymbolKind::Globals || ca.kind == SymbolKind::ProjectGlobals;
        const bool bGlob = cb.kind == SymbolKind::Globals || cb.kind == SymbolKind::ProjectGlobals;
        if (aGlob != bGlob) return aGlob;
        return ca.displayName.compare(cb.displayName, Qt::CaseInsensitive) < 0;
    });

    classList_->blockSignals(true);
    classList_->clear();
    for (int idx : visibleClassIndices_) {
        const auto& cls = classes_[idx];
        QIcon ic;
        switch (cls.kind) {
            case SymbolKind::Globals:
            case SymbolKind::ProjectGlobals: ic = svgIcon("globals", "#58a6ff"); break;
            case SymbolKind::Enum:
            case SymbolKind::ProjectEnum:    ic = svgIcon("enum", "#f0b85b"); break;
            case SymbolKind::SpxObject:
            case SymbolKind::SpxModule:      ic = svgIcon("spx", "#4fd1c5"); break;
            case SymbolKind::SubObject:      ic = svgIcon("subobject", "#8e9bff"); break;
            case SymbolKind::ProjectClass:
            case SymbolKind::ProjectType:    ic = svgIcon("project", "#52d18c"); break;
            default:                         ic = svgIcon("object", "#bd83ef"); break;
        }
        QString label = cls.displayName;
        if (filterLib.isEmpty() && cls.library != "ScriptPIE") {
            label += QString("  [%1]").arg(cls.library);
        }
        auto* item = new QListWidgetItem(ic, label);
        item->setToolTip(QString("%1 — %2").arg(cls.library, cls.description));
        classList_->addItem(item);
    }
    classList_->blockSignals(false);
}

void ReferenceBrowser::rebuildMemberList() {
    memberList_->blockSignals(true);
    memberList_->clear();
    if (currentClassIndex_ < 0 || currentClassIndex_ >= classes_.size()) {
        membersHeader_->setText("Membros");
        memberList_->blockSignals(false);
        return;
    }

    const auto& cls = classes_[currentClassIndex_];
    membersHeader_->setText(QString("Membros de '%1' (%2)").arg(cls.displayName).arg(cls.members.size()));

    for (const auto& m : cls.members) {
        QIcon ic;
        switch (m.kind) {
            case MemberKind::Method:   ic = svgIcon("method", "#56d388"); break;
            case MemberKind::Constant: ic = svgIcon("constant", "#f4c15d"); break;
            case MemberKind::Keyword:  ic = svgIcon("keyword", "#c299ff"); break;
            default:                   ic = svgIcon("property", "#64d2ff"); break;
        }
        auto* item = new QListWidgetItem(ic, m.name);
        if (!m.signature.isEmpty()) item->setToolTip(m.signature);
        memberList_->addItem(item);
    }
    memberList_->blockSignals(false);
}

bool ReferenceBrowser::projectAlreadyIncludesLibrary(const QString& spxFileName) const {
    if (spxFileName.isEmpty() || !callbacks_.sources) return false;
    const QStringList srcs = callbacks_.sources();
    if (srcs.size() < 3) return false;
    const QString initText = srcs[2];
    const QRegularExpression rx(
        QString(R"(#Library\s+"%1")").arg(QRegularExpression::escape(spxFileName)),
        QRegularExpression::CaseInsensitiveOption);
    return rx.match(initText).hasMatch();
}

void ReferenceBrowser::updateDetailPanel() {
    currentInsertSnippet_.clear();
    currentCopyText_.clear();
    currentGuideFile_.clear();
    currentSpxFile_.clear();
    currentDeclDoc_ = -1;
    currentDeclLine_ = 0;

    btnInsertLib_->hide();
    btnGoToDecl_->hide();
    btnOpenGuide_->hide();
    btnInsert_->setEnabled(false);
    btnCopy_->setEnabled(false);

    if (currentClassIndex_ < 0 || currentClassIndex_ >= classes_.size()) {
        detailHeaderLabel_->setText("Detalhes");
        detailView_->setHtml("<div style='color:#8881a8;'>Selecione um objeto ou membro acima para inspecionar sua assinatura, descrição e exemplos.</div>");
        return;
    }

    const auto& cls = classes_[currentClassIndex_];
    currentGuideFile_ = cls.docFile;
    if (!currentGuideFile_.isEmpty()) {
        bool docExists = false;
        for (const auto& d : docs_) {
            if (d.fileName.compare(currentGuideFile_, Qt::CaseInsensitive) == 0) { docExists = true; break; }
        }
        if (docExists) btnOpenGuide_->show();
        else currentGuideFile_.clear();
    }

    if (!cls.spxFileName.isEmpty() && !projectAlreadyIncludesLibrary(cls.spxFileName)) {
        currentSpxFile_ = cls.spxFileName;
        btnInsertLib_->setText(QString("Inserir #Library \"%1\"").arg(cls.spxFileName));
        btnInsertLib_->show();
    }

    QString html;
    html += "<div style='font-family:\"Segoe UI\",sans-serif;font-size:13px;color:#ded9f2;line-height:1.5;'>";

    if (currentMemberIndex_ >= 0 && currentMemberIndex_ < cls.members.size()) {
        const auto& mem = cls.members[currentMemberIndex_];
        detailHeaderLabel_->setText(QString("%1 — %2").arg(cls.displayName, mem.name));

        const bool isGlobal = (cls.kind == SymbolKind::Globals || cls.kind == SymbolKind::ProjectGlobals);
        currentInsertSnippet_ = isGlobal ? mem.name : (cls.name + "." + mem.name);
        if (mem.kind == MemberKind::Method && !currentInsertSnippet_.endsWith(')')) {
            currentInsertSnippet_ += "()";
        }
        currentCopyText_ = mem.signature.isEmpty() ? currentInsertSnippet_ : mem.signature;
        btnInsert_->setEnabled(true);
        btnCopy_->setEnabled(true);

        if (mem.document >= 0 && mem.line > 0) {
            currentDeclDoc_ = mem.document;
            currentDeclLine_ = mem.line;
            btnGoToDecl_->show();
        }

        // Signature banner
        html += "<div style='font-family:Consolas,monospace;font-size:13.5px;color:#ffffff;background:#1a172c;"
                "border:1px solid #352e59;border-radius:4px;padding:7px 10px;margin-bottom:8px;'>"
            + htmlEsc(mem.signature).replace('\n', "<br/>") + "</div>";

        // Origin line (like VB5 "Member of VB.Clipboard")
        QString badges;
        if (!mem.accessNote.isEmpty()) {
            badges += QString(" <span style='background:#232038;color:#93c5fd;padding:1px 6px;border-radius:3px;font-size:11px;'>%1</span>")
                .arg(htmlEsc(mem.accessNote));
        }
        if (!cls.originNote.isEmpty()) {
            badges += QString(" <span style='background:#1c2d30;color:#6ee7d8;padding:1px 6px;border-radius:3px;font-size:11px;'>%1</span>")
                .arg(htmlEsc(cls.originNote));
        }

        html += QString("<div style='color:#9c94be;font-size:12px;margin-bottom:6px;'>Membro de "
                        "<a href='obj:%1|%2' style='color:#bd83ef;text-decoration:none;font-weight:600;'>%3.%4</a>%5</div>")
            .arg(htmlEsc(cls.library), htmlEsc(cls.name), htmlEsc(cls.library), htmlEsc(cls.displayName), badges);

        if (!mem.description.isEmpty()) {
            html += "<p style='margin:4px 0 8px 0;'>" + htmlEsc(mem.description) + "</p>";
        } else {
            html += "<p style='margin:4px 0 8px 0;color:#8a83a8;'>Sem descrição adicional no manifesto.</p>";
        }

        if (!mem.example.isEmpty()) {
            html += "<div style='color:#a99fd1;font-size:11px;font-weight:600;margin-top:6px;'>Exemplo:</div>"
                    "<pre style='margin:3px 0 0 0;background:#0e0d18;border:1px solid #28243d;padding:7px 10px;"
                    "font-family:Consolas,monospace;font-size:12px;color:#c7e0ff;white-space:pre-wrap;'>"
                + htmlEsc(mem.example) + "</pre>";
        }
    } else {
        // Class / Object overview
        detailHeaderLabel_->setText(QString("%1 (%2)").arg(cls.displayName, cls.library));
        currentInsertSnippet_ = (cls.kind == SymbolKind::Globals || cls.kind == SymbolKind::ProjectGlobals) ? QString() : cls.name;
        currentCopyText_ = cls.name;
        btnInsert_->setEnabled(!currentInsertSnippet_.isEmpty());
        btnCopy_->setEnabled(true);

        if (cls.document >= 0 && cls.line > 0) {
            currentDeclDoc_ = cls.document;
            currentDeclLine_ = cls.line;
            btnGoToDecl_->show();
        }

        QString kindBadge = "Objeto";
        if (cls.kind == SymbolKind::Globals || cls.kind == SymbolKind::ProjectGlobals) kindBadge = "Globais";
        else if (cls.kind == SymbolKind::Enum || cls.kind == SymbolKind::ProjectEnum) kindBadge = "Enum";
        else if (cls.kind == SymbolKind::SpxObject) kindBadge = "Objeto SPX";
        else if (cls.kind == SymbolKind::SpxModule) kindBadge = "Módulo SPX";
        else if (cls.kind == SymbolKind::SubObject) kindBadge = "Subobjeto";
        else if (cls.kind == SymbolKind::ProjectClass) kindBadge = "Classe do Projeto";
        else if (cls.kind == SymbolKind::ProjectType) kindBadge = "Type do Projeto";

        html += QString("<div style='font-family:Consolas,monospace;font-size:14px;color:#ffffff;background:#1a172c;"
                        "border:1px solid #352e59;border-radius:4px;padding:7px 10px;margin-bottom:8px;'>%1"
                        " <span style='color:#9c94be;font-size:12px;'>— %2 (%3 membros)</span></div>")
            .arg(htmlEsc(cls.displayName), htmlEsc(kindBadge)).arg(cls.members.size());

        if (!cls.originNote.isEmpty()) {
            html += QString("<div style='color:#6ee7d8;font-size:12px;margin-bottom:6px;'>Origem: %1</div>").arg(htmlEsc(cls.originNote));
        }
        if (!cls.description.isEmpty()) {
            html += "<p style='margin:4px 0 8px 0;'>" + htmlEsc(cls.description) + "</p>";
        }
        if (!cls.example.isEmpty()) {
            html += "<div style='color:#a99fd1;font-size:11px;font-weight:600;margin-top:6px;'>Exemplo:</div>"
                    "<pre style='margin:3px 0 0 0;background:#0e0d18;border:1px solid #28243d;padding:7px 10px;"
                    "font-family:Consolas,monospace;font-size:12px;color:#c7e0ff;white-space:pre-wrap;'>"
                + htmlEsc(cls.example) + "</pre>";
        }
        if (!currentGuideFile_.isEmpty()) {
            html += QString("<div style='margin-top:8px;'><a href='doc:%1' style='color:#bd83ef;text-decoration:none;font-weight:600;'>"
                            "Abrir guia completo: %1 →</a></div>").arg(htmlEsc(currentGuideFile_));
        }
    }

    html += "</div>";
    detailView_->setHtml(html);
}

void ReferenceBrowser::runObjectSearch() {
    const QString query = objSearchEdit_->text().trimmed();
    if (query.isEmpty()) {
        searchResults_->setRowCount(0);
        searchResults_->hide();
        objSearchCount_->setText("");
        objVerticalSplit_->setSizes({0, 410, 210});
        return;
    }

    const QString filterLib = libraryCombo_->currentData().toString();
    const QString needle = query.toCaseFolded();

    struct Hit {
        int score = 0;
        QString library;
        QString className;
        QString classDisplay;
        QString memberName;
        QString kindLabel;
    };
    QVector<Hit> hits;

    auto matchScore = [&](const QString& text, int exactPts, int prefixPts, int substrPts) -> int {
        const QString folded = text.toCaseFolded();
        if (folded == needle) return exactPts;
        if (folded.startsWith(needle)) return prefixPts;
        if (folded.contains(needle)) return substrPts;
        return 0;
    };

    for (const auto& cls : classes_) {
        if (!filterLib.isEmpty() && cls.library != filterLib) continue;

        int clsScore = matchScore(cls.name, 100, 80, 55);
        if (clsScore == 0) clsScore = matchScore(cls.description, 20, 20, 15);
        if (clsScore > 0) {
            hits.push_back({clsScore, cls.library, cls.name, cls.displayName, {}, "Objeto / Classe"});
        }

        for (const auto& mem : cls.members) {
            int s = matchScore(mem.name, 110, 85, 60);
            if (s == 0 && needle.contains('.')) {
                s = matchScore(cls.name + "." + mem.name, 120, 95, 70);
            }
            if (s == 0) s = matchScore(mem.signature, 45, 45, 35);
            if (s == 0) s = matchScore(mem.description, 20, 20, 12);
            if (s > 0) {
                QString kindLbl = "Propriedade";
                if (mem.kind == MemberKind::Method) kindLbl = "Método / Função";
                else if (mem.kind == MemberKind::Constant) kindLbl = "Constante";
                else if (mem.kind == MemberKind::Keyword) kindLbl = "Palavra-chave";
                hits.push_back({s, cls.library, cls.name, cls.displayName, mem.name, kindLbl});
            }
        }
    }

    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        if (a.score != b.score) return a.score > b.score;
        const int c = a.classDisplay.compare(b.classDisplay, Qt::CaseInsensitive);
        if (c != 0) return c < 0;
        return a.memberName.compare(b.memberName, Qt::CaseInsensitive) < 0;
    });

    const int total = hits.size();
    const int shown = qMin(total, 300);

    searchResults_->setRowCount(shown);
    for (int i = 0; i < shown; ++i) {
        const auto& h = hits[i];
        auto* c0 = new QTableWidgetItem(h.library);
        c0->setData(Qt::UserRole, h.library);
        auto* c1 = new QTableWidgetItem(h.classDisplay);
        c1->setData(Qt::UserRole, h.className);
        auto* c2 = new QTableWidgetItem(h.memberName.isEmpty() ? "—" : h.memberName);
        c2->setData(Qt::UserRole, h.memberName);
        auto* c3 = new QTableWidgetItem(h.kindLabel);
        searchResults_->setItem(i, 0, c0);
        searchResults_->setItem(i, 1, c1);
        searchResults_->setItem(i, 2, c2);
        searchResults_->setItem(i, 3, c3);
    }

    objSearchCount_->setText(total == shown
        ? QString("%1 resultado(s)").arg(total)
        : QString("%1 de %2 resultados").arg(shown).arg(total));

    if (searchResults_->isHidden()) {
        searchResults_->show();
        objVerticalSplit_->setSizes({170, 280, 190});
    }
}

void ReferenceBrowser::navigateTo(const QString& library, const QString& className, const QString& memberName, bool recordHistory) {
    navigatingHistory_ = true;

    // Ensure library filter allows viewing this library
    const QString currentFilter = libraryCombo_->currentData().toString();
    if (!currentFilter.isEmpty() && currentFilter.compare(library, Qt::CaseInsensitive) != 0) {
        libraryCombo_->blockSignals(true);
        libraryCombo_->setCurrentIndex(0); // <Todas as Bibliotecas>
        libraryCombo_->blockSignals(false);
        rebuildClassList();
    }

    int targetRow = -1;
    for (int r = 0; r < visibleClassIndices_.size(); ++r) {
        const auto& cls = classes_[visibleClassIndices_[r]];
        if ((library.isEmpty() || cls.library.compare(library, Qt::CaseInsensitive) == 0)
            && cls.name.compare(className, Qt::CaseInsensitive) == 0) {
            targetRow = r;
            break;
        }
    }

    if (targetRow >= 0) {
        classList_->blockSignals(true);
        classList_->setCurrentRow(targetRow);
        classList_->scrollToItem(classList_->item(targetRow));
        classList_->blockSignals(false);

        currentClassIndex_ = visibleClassIndices_[targetRow];
        currentMemberIndex_ = -1;
        rebuildMemberList();

        if (!memberName.isEmpty()) {
            const auto& cls = classes_[currentClassIndex_];
            for (int m = 0; m < cls.members.size(); ++m) {
                if (cls.members[m].name.compare(memberName, Qt::CaseInsensitive) == 0) {
                    memberList_->blockSignals(true);
                    memberList_->setCurrentRow(m);
                    memberList_->scrollToItem(memberList_->item(m));
                    memberList_->blockSignals(false);
                    currentMemberIndex_ = m;
                    break;
                }
            }
        }
        updateDetailPanel();

        if (recordHistory) {
            const auto& cls = classes_[currentClassIndex_];
            const QString mem = (currentMemberIndex_ >= 0) ? cls.members[currentMemberIndex_].name : QString();
            pushObjHistory({cls.library, cls.name, mem});
        }
    }

    navigatingHistory_ = false;
}

void ReferenceBrowser::pushObjHistory(const NavPoint& pt) {
    if (objHistoryPos_ >= 0 && objHistoryPos_ < objHistory_.size()) {
        const auto& cur = objHistory_[objHistoryPos_];
        if (cur.library == pt.library && cur.className == pt.className && cur.memberName == pt.memberName) return;
        objHistory_.resize(objHistoryPos_ + 1);
    }
    objHistory_.push_back(pt);
    objHistoryPos_ = objHistory_.size() - 1;
    updateObjHistoryButtons();
}

void ReferenceBrowser::updateObjHistoryButtons() {
    objBackBtn_->setEnabled(objHistoryPos_ > 0);
    objFwdBtn_->setEnabled(objHistoryPos_ >= 0 && objHistoryPos_ + 1 < objHistory_.size());
}

bool ReferenceBrowser::selectSymbol(const QString& expression) {
    QString expr = expression.trimmed();
    if (expr.isEmpty()) return false;

    // Exact Object.Member match, including nested properties such as Wiimote.Nunchuk.JoyX.
    const int lastDot = expr.lastIndexOf('.');
    if (lastDot > 0) {
        const QString owner = expr.left(lastDot).trimmed();
        const QString member = expr.mid(lastDot + 1).trimmed();
        for (const auto& cls : classes_) {
            if (cls.name.compare(owner, Qt::CaseInsensitive) == 0) {
                for (const auto& m : cls.members) {
                    if (m.name.compare(member, Qt::CaseInsensitive) == 0) {
                        navigateTo(cls.library, cls.name, m.name, true);
                        return true;
                    }
                }
                navigateTo(cls.library, cls.name, {}, true);
                return true;
            }
        }
    }

    // 2) Exact Object / Class / Enum match
    for (const auto& cls : classes_) {
        if (cls.name.compare(expr, Qt::CaseInsensitive) == 0) {
            navigateTo(cls.library, cls.name, {}, true);
            return true;
        }
    }

    // 3) Global function / constant / keyword / project routine match
    for (const auto& cls : classes_) {
        if (cls.kind != SymbolKind::Globals && cls.kind != SymbolKind::ProjectGlobals) continue;
        for (const auto& m : cls.members) {
            if (m.name.compare(expr, Qt::CaseInsensitive) == 0) {
                navigateTo(cls.library, cls.name, m.name, true);
                return true;
            }
        }
    }

    return false;
}

// ============================================================================
// Tab 1: Interactive Documentation
// ============================================================================

void ReferenceBrowser::rebuildDocs() {
    docs_.clear();
    const QString docsDirPath = callbacks_.docsDirectory ? callbacks_.docsDirectory() : QString();
    QDir docsDir(docsDirPath);

    auto addDocFile = [&](const QFileInfo& fi) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) return;
        const QString md = QString::fromUtf8(f.readAll());
        DocEntry entry;
        entry.fileName = fi.fileName();
        entry.fullPath = fi.absoluteFilePath();
        entry.title = extractMarkdownTitle(md, fi.fileName());
        entry.category = categoryForDocFile(fi.fileName());
        entry.markdown = md;
        entry.searchBlob = (entry.title + "\n" + entry.fileName + "\n" + md).toCaseFolded();
        docs_.push_back(std::move(entry));
    };

    // Include top-level README.md if alongside docs/
    if (!docsDirPath.isEmpty()) {
        const QFileInfo readme(QDir(docsDirPath).filePath("../README.md"));
        if (readme.exists() && readme.isFile()) addDocFile(readme);
    }

    if (docsDir.exists()) {
        const QFileInfoList files = docsDir.entryInfoList(QStringList{"*.md"}, QDir::Files, QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : files) addDocFile(fi);
    }

    std::sort(docs_.begin(), docs_.end(), [](const DocEntry& a, const DocEntry& b) {
        if (a.category != b.category) return a.category < b.category;
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });

    rebuildDocTree(docSearchEdit_ ? docSearchEdit_->text() : QString());
    if (currentDocIndex_ < 0 && !docs_.isEmpty()) {
        openDocByIndex(0, {}, false);
    }
}

void ReferenceBrowser::rebuildDocTree(const QString& filter) {
    const QString needle = filter.trimmed().toCaseFolded();
    docTree_->blockSignals(true);
    docTree_->clear();

    QMap<QString, QTreeWidgetItem*> categories;
    int matched = 0;

    for (int i = 0; i < docs_.size(); ++i) {
        const auto& d = docs_[i];
        if (!needle.isEmpty() && !d.searchBlob.contains(needle)) continue;
        ++matched;

        QTreeWidgetItem* catItem = categories.value(d.category, nullptr);
        if (!catItem) {
            catItem = new QTreeWidgetItem(docTree_, {d.category});
            catItem->setIcon(0, svgIcon("folder", "#bd83ef"));
            QFont f = catItem->font(0);
            f.setBold(true);
            catItem->setFont(0, f);
            catItem->setFlags(catItem->flags() & ~Qt::ItemIsSelectable);
            categories.insert(d.category, catItem);
        }
        auto* docItem = new QTreeWidgetItem(catItem, {d.title});
        docItem->setIcon(0, svgIcon("doc", "#64d2ff"));
        docItem->setData(0, Qt::UserRole, i);
        docItem->setToolTip(0, d.fileName);

        if (i == currentDocIndex_) {
            docTree_->setCurrentItem(docItem);
        }
    }

    if (needle.isEmpty()) {
        // Expand first two categories by default for a tidy overview
        for (int i = 0; i < docTree_->topLevelItemCount(); ++i) {
            docTree_->topLevelItem(i)->setExpanded(i < 2);
        }
        docMatchLabel_->setText(QString("%1 guias").arg(docs_.size()));
    } else {
        docTree_->expandAll();
        docMatchLabel_->setText(QString("%1 de %2 guias").arg(matched).arg(docs_.size()));
    }
    docTree_->blockSignals(false);
}

void ReferenceBrowser::openDocByIndex(int index, const QString& highlightQuery, bool recordHistory) {
    if (index < 0 || index >= docs_.size()) return;
    currentDocIndex_ = index;
    const auto& d = docs_[index];
    docView_->setHtml(markdownToDarkHtml(d.markdown, d.fileName, highlightQuery));

    // Sync selection in tree
    docTree_->blockSignals(true);
    for (int c = 0; c < docTree_->topLevelItemCount(); ++c) {
        QTreeWidgetItem* cat = docTree_->topLevelItem(c);
        for (int k = 0; k < cat->childCount(); ++k) {
            QTreeWidgetItem* child = cat->child(k);
            if (child->data(0, Qt::UserRole).toInt() == index) {
                cat->setExpanded(true);
                docTree_->setCurrentItem(child);
                docTree_->scrollToItem(child);
                break;
            }
        }
    }
    docTree_->blockSignals(false);

    if (recordHistory && !navigatingDocHistory_) {
        if (docHistoryPos_ >= 0 && docHistoryPos_ < docHistory_.size()) {
            if (docHistory_[docHistoryPos_] == index) {
                updateDocHistoryButtons();
                return;
            }
            docHistory_.resize(docHistoryPos_ + 1);
        }
        docHistory_.push_back(index);
        docHistoryPos_ = docHistory_.size() - 1;
        updateDocHistoryButtons();
    }
}

bool ReferenceBrowser::openDocByFileName(const QString& fileName, const QString& highlightQuery) {
    for (int i = 0; i < docs_.size(); ++i) {
        if (docs_[i].fileName.compare(fileName, Qt::CaseInsensitive) == 0) {
            openDocByIndex(i, highlightQuery, true);
            return true;
        }
    }
    return false;
}

void ReferenceBrowser::updateDocHistoryButtons() {
    docBackBtn_->setEnabled(docHistoryPos_ > 0);
    docFwdBtn_->setEnabled(docHistoryPos_ >= 0 && docHistoryPos_ + 1 < docHistory_.size());
}

// ============================================================================
// Smoke-test accessors
// ============================================================================

int ReferenceBrowser::libraryCount() const { return libraryNames_.size(); }
int ReferenceBrowser::classCount() const { return classes_.size(); }
int ReferenceBrowser::docCount() const { return docs_.size(); }
QString ReferenceBrowser::currentDetailPlainText() const { return detailView_ ? detailView_->toPlainText() : QString(); }
QString ReferenceBrowser::currentDocTitle() const {
    return (currentDocIndex_ >= 0 && currentDocIndex_ < docs_.size()) ? docs_[currentDocIndex_].title : QString();
}
