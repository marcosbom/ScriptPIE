#include "MainWindow.h"
#include "Platform.Windows/WindowsProjectHash.h"
#include "ReferenceBrowser.h"
#include "ComboBox.h"
#include "EditorAssistance.h"
#include "ReleaseKeys.h"
#include "WindowPlacement.h"
#include "SnippetTemplate.h"
#include "SourcePosition.h"
#include "ProjectFile.h"
#include <QStyle>
#include <QKeyEvent>
#include <QToolTip>
#include "Core/Debug.h"
#include "Core/StringEncoding.h"
#include "Core/BinaryStorage.h"
#include "Core/Version.h"
#include <cmath>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTreeWidgetItemIterator>
#include <QPainter>
#include <QSaveFile>
#include <QScreen>
#include <QShortcut>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QWindow>

namespace {
QIcon icon(const QString& name,const QString& color="#bd83ef") {
    static const QMap<QString,QString> paths{
        {"code","<path d='m8 6-6 6 6 6m8-12 6 6-6 6m-3-15-2 18'/ >"},
        {"keyboard","<rect x='2' y='5' width='20' height='14' rx='2'/><path d='M5 9h1m3 0h1m3 0h1m3 0h1M5 12h1m3 0h1m3 0h1m3 0h1M6 16h12'/ >"},
        {"mouse","<rect x='6' y='2' width='12' height='20' rx='6'/><path d='M12 2v7M6 9h12'/ >"},
        {"gamepad","<path d='M7 7h10c3 0 5 9 4 12s-4 0-6-2H9c-2 2-5 5-6 2S4 7 7 7Z'/><path d='M7 10v6m-3-3h6m6-2h1m1 3h1'/ >"},
        {"watch","<path d='M3 3v18h18M5 15l5-6 4 5 7-9'/ >"},
        {"loop","<path d='M19 7a8 8 0 0 0-13-1L3 9m0-6v6h6m-4 8a8 8 0 0 0 13 1l3-3m0 6v-6h-6'/ >"},
        {"function","<path d='M5 20h2l5-16h5M6 10h10m1 4 5 6m0-6-5 6'/ >"},
        {"error","<path d='M12 3 2 21h20L12 3Z'/><path d='M12 9v5m0 3v1'/ >"},
        {"log","<rect x='2' y='4' width='20' height='16' rx='2'/><path d='m6 8 4 4-4 4m7 0h5'/ >"},
        {"book","<path d='M12 5v16M2 3c4-1 7 0 10 2 3-2 6-3 10-2v16c-4-1-7 0-10 2-3-2-6-3-10-2V3Z'/ >"},
        {"file","<path d='M5 2h9l5 5v15H5V2Zm9 0v6h5'/ >"},
        {"new","<path d='M5 2h9l5 5v15H5V2Zm9 0v6h5M9 15h6m-3-3v6'/ >"},
        {"open","<path d='M3 19V5h6l3 3h7v3M3 19l4-8h15l-4 10H3v-2Z'/ >"},
        {"save","<path d='M5 3h12l4 4v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2ZM7 3v5h8V3M7 21v-8h10v8'/ >"},
        {"list","<path d='M7 5h15M7 12h15M7 19h15M2 5h1m-1 7h1m-1 7h1'/ >"},
        {"play","<path d='m7 3 14 9-14 9V3Z'/ >"},
        {"stop","<rect x='4' y='4' width='16' height='16' rx='2'/ >"},
        {"pause","<path d='M8 4v16M16 4v16'/ >"},
        {"step","<path d='m5 4 10 8-10 8V4ZM19 4v16'/ >"},
        {"logo","<path d='M19 3A10 10 0 1 0 22 10H12V2c3 0 5 0 7 1ZM12 12l7 2-2 8-5-10Z'/ >"}
    };
    QString body=paths.value(name,paths.value("code"));body.replace("/ >","/>");
    QByteArray svg=("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='"+color+"' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>"+body+"</svg>").toUtf8();
    QSvgRenderer renderer(svg);QPixmap pixmap(64,64);pixmap.fill(Qt::transparent);QPainter p(&pixmap);renderer.render(&p);return QIcon(pixmap);
}
QWidget* panel(const QString& title,const QIcon& image,QWidget* content,QPushButton* extra=nullptr) {
    auto frame=new QFrame;frame->setObjectName("panel");auto layout=new QVBoxLayout(frame);layout->setContentsMargins(1,1,1,1);layout->setSpacing(0);
    auto header=new QFrame;header->setObjectName("panelHeader");header->setFixedHeight(38);auto row=new QHBoxLayout(header);row->setContentsMargins(12,0,10,0);row->setSpacing(9);
    auto symbol=new QLabel;symbol->setPixmap(image.pixmap(21,21));row->addWidget(symbol);auto label=new QLabel(title);label->setObjectName("panelTitle");row->addWidget(label,1);if(extra)row->addWidget(extra);
    layout->addWidget(header);layout->addWidget(content,1);return frame;
}
class WatchValueDelegate:public QStyledItemDelegate {
public:using QStyledItemDelegate::QStyledItemDelegate;
protected:
    void initStyleOption(QStyleOptionViewItem* option,const QModelIndex& index)const override{
        QStyledItemDelegate::initStyleOption(option,index);
        option->textElideMode=Qt::ElideLeft;
    }
};
void setupTable(QTableWidget* table,const QStringList& headers,bool hideHeader=false) {
    table->setColumnCount(headers.size());table->setHorizontalHeaderLabels(headers);table->verticalHeader()->hide();table->horizontalHeader()->setVisible(!hideHeader);table->setShowGrid(false);table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setAlternatingRowColors(false);table->setFrameStyle(QFrame::NoFrame);table->verticalHeader()->setDefaultSectionSize(29);table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setMinimumSectionSize(45);
    if(hideHeader){table->horizontalHeader()->setStretchLastSection(false);table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);}
}
QString text(const pie::Value& value) {
    if(auto p=std::get_if<bool>(&value))return *p ? "ON (1)" : "OFF (0)";
    return QString::fromUtf8(pie::display(value));
}
std::optional<pie::Value> snapshotWatchValue(const QString& expression,const Engine::Monitor& monitor,QString& error){
    auto key=expression.toStdString();
    if(!monitor.arrays.count(key))if(auto found=monitor.variables.find(key);found!=monitor.variables.end())return found->second;
    static const QRegularExpression indexed("^([a-z_][a-z0-9_.]*)\\s*\\(\\s*([+-]?[0-9]+|[a-z_][a-z0-9_]*)\\s*\\)(?:\\.([a-z_][a-z0-9_.]*))?$");
    auto match=indexed.match(expression);if(!match.hasMatch())return {};
    bool valid=false;int64_t index=match.captured(2).toLongLong(&valid);
    if(!valid){auto variable=monitor.variables.find(match.captured(2).toStdString());if(variable!=monitor.variables.end())if(auto value=std::get_if<int64_t>(&variable->second)){index=*value;valid=true;}}
    if(!valid){error="Índice inválido";return {};}
    auto name=match.captured(1).toStdString();auto found=monitor.arrays.find(name);
    if(found==monitor.arrays.end()){
        auto scalar=monitor.variables.find(name);if(scalar==monitor.variables.end())return {};
        auto string=std::get_if<pie::StringValue>(&scalar->second);if(!string)return {};
        if(!match.captured(3).isEmpty()){error="Use Len/LenB";return {};}
        if(index<1||uint64_t(index)>string->length()){error="Fora dos limites";return {};}
        return string->substr(size_t(index-1)*string->unitWidth(),string->unitWidth());
    }
    const auto& array=found->second;if(index<array.lower||index>array.upper){error="Fora dos limites";return {};}
    const auto& value=array.elements.at(size_t(uint64_t(index)-uint64_t(array.lower)));
    if(!match.captured(3).isEmpty()){
        if(auto record=std::get_if<pie::RecordValue>(&value)){
            pie::Program layout;layout.types=monitor.layouts;pie::FieldPath field;
            if(pie::binaryField(layout,record->type,match.captured(3).toStdString(),field)&&!field.array)return pie::readBinary(record->bytes.data()+field.offset,field.type,layout);
            error="Campo inválido";
        }else error=std::holds_alternative<pie::StringValue>(value)?"Use Len/LenB":"Requer Type";
        return {};
    }
    return value;
}
QString arrayWatch(const QString& expression,const Engine::Monitor& monitor){
    static const QRegularExpression bounds("^(lbound|ubound)\\(\\s*([a-z_][a-z0-9_]*)(?:\\(\\))?\\s*\\)$");
    auto bound=bounds.match(expression);
    if(bound.hasMatch()){
        auto found=monitor.arrays.find(bound.captured(2).toStdString());if(found==monitor.arrays.end())return {};
        if(found->second.upper<found->second.lower)return "Sem dimensoes";
        return text(pie::Value(bound.captured(1)=="lbound"?found->second.lower:found->second.upper));
    }
    static const QRegularExpression length("^(len|lenb)\\(\\s*(.+?)\\s*\\)$");auto match=length.match(expression);QString error;
    if(match.hasMatch()){
        auto value=snapshotWatchValue(match.captured(2),monitor,error);if(!value)return error;
        auto string=std::get_if<pie::StringValue>(&*value);if(!string)return "Requer String";
        return QString::number(qulonglong(match.captured(1)=="len"?string->length():string->size()));
    }
    auto value=snapshotWatchValue(expression,monitor,error);return value?text(*value):error;
}
QString temporalWatch(const QString& expression,const Engine::Monitor& monitor){
    static const QRegularExpression query("^(pressed|released|presscount|releasecount|heldtime|helddown)\\(\\s*([a-z_][a-z0-9_.]*)\\s*(?:,\\s*([^)]*))?\\)$");
    auto match=query.match(expression);if(!match.hasMatch())return {};
    auto found=monitor.buttons.find(match.captured(2).toStdString());if(found==monitor.buttons.end())return {};
    const auto& value=found->second;const auto function=match.captured(1);
    if(function=="helddown"){
        bool valid=false;double threshold=match.captured(3).trimmed().toDouble(&valid);
        if(!valid){auto variable=monitor.variables.find(match.captured(3).trimmed().toStdString());if(variable!=monitor.variables.end()){if(auto n=std::get_if<int64_t>(&variable->second)){threshold=double(*n);valid=true;}else if(auto n=std::get_if<double>(&variable->second)){threshold=*n;valid=true;}}}
        if(!valid||!std::isfinite(threshold)||threshold<0)return "Duração inválida";
        return text(pie::Value(value.down&&value.held>=threshold));
    }
    if(!match.captured(3).isNull())return "Argumento inválido";
    if(function=="pressed")return text(pie::Value(value.presses>0));
    if(function=="released")return text(pie::Value(value.releases>0));
    if(function=="presscount")return text(pie::Value(value.presses));
    if(function=="releasecount")return text(pie::Value(value.releases));
    return text(pie::Value(value.held));
}
class TitleBar:public QWidget {
public:using QWidget::QWidget;
protected:void mousePressEvent(QMouseEvent* event)override{if(event->button()==Qt::LeftButton && window()->windowHandle())window()->windowHandle()->startSystemMove();}
    void mouseDoubleClickEvent(QMouseEvent* event)override{if(event->button()==Qt::LeftButton){if(window()->isMaximized())window()->showNormal();else window()->showMaximized();}}
};
const char* starter=R"(// Entradas fisicas -> saidas de teclado/mouse por software.
// Segure A para gerar B em outro aplicativo.
static ciclos as long
ciclos = ciclos + 1

Keyboard.B = Keyboard.A

if Joystick.Connected then
    Keyboard.Space = Joystick.Button1
    Mouse.DeltaX = DeadZone(Joystick.X, 0.15) * 5
    Mouse.DeltaY = DeadZone(Joystick.Y, 0.15) * 5
endif
)";
}
MainWindow::MainWindow() : subtitle_(nullptr) {
    setWindowTitle(QString("ScriptPIE v%1 — IDE de Automação por Scripts").arg(QString::fromUtf8(pie::appVersion())));setWindowIcon(icon("logo"));setWindowFlags(Qt::Window | Qt::FramelessWindowHint);setMinimumSize(1080,700);resize(1400,850);
    backend_=std::make_unique<pie::WindowsBackend>();engine_=new Engine(*backend_,this);buildUi();
    setupAssistance();
    QString data=QCoreApplication::applicationDirPath()+"/data";QDir().mkpath(data);
    sessionPath_=qEnvironmentVariable("SCRIPTPIE_TEST_SESSION");if(sessionPath_.isEmpty())sessionPath_=data+"/session.spie";
    recentPath_=data+"/recent.json";loadRecentFiles();rebuildRecentMenu();
    loading_=true;loop_->setPlainText(QString::fromUtf8(starter));functions_->setPlainText("// Declare Sub e Function nesta aba.\n// ByRef é padrão; Optional exige um valor padrão.\n");
    for(const auto& e:{"Keyboard.A","Output.Keyboard.B","Joystick.Button1","Joystick.X","Joystick.Y","Mouse.X","Mouse.Y","ciclos"})addWatch(e);
    if(QFile::exists(sessionPath_)&&!loadProject(sessionPath_)){QString original=sessionPath_;sessionPath_=QFileInfo(original).absolutePath()+"/session-recovery-"+QDateTime::currentDateTime().toString("yyyyMMdd-hhmmsszzz")+".spie";appendLog("Sessão original preservada; recuperação automática em "+sessionPath_);}
    projectPath_.clear();refreshLibraries();filename_->setText("Projeto sem título • sessão portátil");loading_=false;
    updateTitleSubtitle();
    connect(engine_,&Engine::message,this,&MainWindow::appendLog,Qt::QueuedConnection);
    connect(engine_,&Engine::failed,this,[this](int l,int c,const QString& message,int document,int number){showError(l,c,message,document,number);},Qt::QueuedConnection);
    connect(engine_,&Engine::finished,this,[this]{if(!engine_->running()){setStopped();auto m=engine_->monitor();const auto& p=m.performance;if(p.samples)appendLog(QString("Resumo: %1 ciclos; trabalho médio %2 ms, máximo %3 ms, P95 %4 ms; %5 ciclos sem folga para o alvo.").arg(p.samples).arg(p.meanMs,0,'f',3).arg(p.maxMs,0,'f',3).arg(p.p95Ms,0,'f',3).arg(p.noSlack));if(!m.failureStage.isEmpty())appendLog("Falha na fase "+m.failureStage+": "+m.failureMessage);}},Qt::QueuedConnection);
    connect(&deviceTimer_,&QTimer::timeout,this,[this]{
        backend_->updateControllers();
        const auto joysticks=backend_->joystickDisconnectGeneration();
        if(joysticks!=joystickDisconnectGeneration_){
            joystickDisconnectGeneration_=joysticks;
            if(engine_->running())appendLog("Dispositivo de entrada desconectado: o Loop continua.");
        }
        const auto wiimotes=backend_->wiimoteDisconnectGeneration();
        if(wiimotes!=wiimoteDisconnectGeneration_){
            wiimoteDisconnectGeneration_=wiimotes;
            if(engine_->running())appendLog("Wii Remote desconectado: o Loop continua e aguarda a reconexão do controle.");
        }
    });deviceTimer_.start(8);
    connect(&monitorTimer_,&QTimer::timeout,this,&MainWindow::refresh);monitorTimer_.start(66);
    connect(&saveTimer_,&QTimer::timeout,this,[this]{saveProject(sessionPath_,false);});saveTimer_.setSingleShot(true);
    auto changed=[this]{if(!loading_)saveTimer_.start(800);};connect(loop_,&QPlainTextEdit::textChanged,this,changed);connect(functions_,&QPlainTextEdit::textChanged,this,changed);
    connect(initialization_,&QPlainTextEdit::textChanged,this,changed);
    RegisterHotKey(reinterpret_cast<HWND>(winId()),1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F12);
    backend_->setEmergencyStopTarget(reinterpret_cast<HWND>(winId()));
    appendLog(QString("ScriptPIE v%1 iniciado. Entrada física por Raw Input; controles por SDL3.").arg(QString::fromUtf8(pie::appVersion())));appendLog("F5: executar/pausar/continuar • F8: passo • F12: parar (ao soltar) • F9: breakpoint • Ctrl+Alt+F12: parada global.");
    refresh();
    new WindowPlacement(this,qEnvironmentVariableIsSet("SCRIPTPIE_TEST_SESSION")?sessionPath_+".window.json":data+"/window.json");
}
MainWindow::~MainWindow(){
    // Focus loss can format the current line using the project's source context.
    hide();
    deviceTimer_.stop();monitorTimer_.stop();saveTimer_.stop();outlineTimer_.stop();
    if(referenceBrowser_){referenceBrowser_->close();delete referenceBrowser_;referenceBrowser_=nullptr;}
    if(backend_)backend_->setEmergencyStopTarget(nullptr);
    const auto ownedChildren=children();
    for(auto child:ownedChildren)if(auto keys=dynamic_cast<ReleaseKeys*>(child))delete keys;
    engine_->stop();delete engine_;backend_.reset();
}
void MainWindow::buildUi(){
    setStyleSheet(R"(
        QMainWindow,QWidget{background:#10131c;color:#eef0f6;font-family:'Segoe UI';font-size:13px;}
        QFrame#panel{border:1px solid #535b70;border-radius:7px;background:#10131c;}
        QFrame#panelHeader{border:0;border-bottom:1px solid #454b5e;border-top-left-radius:6px;border-top-right-radius:6px;background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #262b39,stop:1 #1c202c);}
        QLabel#panelTitle{font-size:15px;font-weight:600;background:transparent;}
        QLabel{background:transparent;}
        QPushButton{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #282d3b,stop:1 #1c202b);border:1px solid #5a6279;border-radius:6px;padding:8px 12px;text-align:left;}
        QPushButton:hover{border:1px solid #bd83ef;background:#352b4c;}
        QPushButton:pressed{background:#4b3567;}
        QPushButton:disabled{color:#6b7080;border-color:#343947;background:#191d28;}
        QPushButton[toolbarCommand="true"]{background:#25324b;border-color:#6886b2;}
        QPushButton[toolbarCommand="true"]:hover{background:#3c557d;border-color:#a6d0ff;}
        QPushButton[toolbarCommand="true"]:pressed{background:#182b48;border-color:#d0e6ff;}
        QPushButton[toolbarCommand="true"]:disabled{color:#6b7080;border-color:#343947;background:#191d28;}
        QPushButton#run{border-color:#49ad6f;background:#173e2a;font-weight:600;}
        QPushButton#run:hover{border-color:#91ffb5;background:#286746;}
        QPushButton#run:pressed{border-color:#b6ffcf;background:#104b2a;}
        QPushButton#run:disabled{border-color:#34483b;color:#77877c;background:#1b2920;}
        QPushButton#run[executionAction="pause"]{border-color:#c69e45;background:#493a1d;}
        QPushButton#run[executionAction="pause"]:hover{border-color:#ffe197;background:#79602d;}
        QPushButton#run[executionAction="pause"]:pressed{border-color:#fff0ba;background:#5c4519;}
        QPushButton#run[executionAction="pause"]:disabled{border-color:#615645;color:#a89b7b;background:#3b3424;}
        QPushButton#stop{border-color:#b84d5b;background:#43212a;font-weight:600;}
        QPushButton#stop:hover{border-color:#ff9ba9;background:#813545;}
        QPushButton#stop:pressed{border-color:#ffc0c9;background:#601a2a;}
        QPushButton#stop:disabled{border-color:#49313a;color:#827078;background:#281e24;}
        QPushButton#small{border:0;padding:2px 5px;background:transparent;text-align:center;}
        QPushButton[windowControl="true"]{background:transparent;border:1px solid transparent;padding:0;text-align:center;font-size:23px;}
        QPushButton[windowControl="true"]:hover{background:#374257;border-color:#8796b3;color:#ffffff;}
        QPushButton[windowControl="true"]:pressed{background:#53617a;border-color:#b6c3dc;}
        QPushButton#windowClose:hover{background:#c42b3a;border-color:#ff6875;color:#ffffff;}
        QPushButton#windowClose:pressed{background:#8c1d2a;border-color:#ff9aa4;}
        QMenuBar#mainMenuBar{background:transparent;border:0;spacing:2px;font-size:13px;}
        QMenuBar#mainMenuBar::item{background:transparent;color:#dde2f0;padding:5px 10px;border-radius:5px;}
        QMenuBar#mainMenuBar::item:selected{background:#2d3448;color:#ffffff;}
        QMenuBar#mainMenuBar::item:pressed{background:#44305f;color:#ffffff;}
        QMenu{background:#181c28;color:#eef0f6;border:1px solid #535b70;border-radius:6px;padding:5px 0;}
        QMenu::item{padding:6px 26px 6px 14px;background:transparent;}
        QMenu::item:selected{background:#44305f;color:#ffffff;}
        QMenu::item:disabled{color:#6e7589;}
        QMenu::separator{height:1px;background:#353c50;margin:4px 10px;}
        QFrame#execBar{background:#151925;border:1px solid #353c50;border-radius:7px;}
        QComboBox{background:#171b26;border:1px solid #5a6279;border-radius:5px;padding:7px 10px;min-width:82px;}
        QComboBox QAbstractItemView{background:#202534;selection-background-color:#513969;}
        QSplitter::handle{background:#0c0f17;}
        QSplitter::handle:hover{background:#77519d;}
        QTabWidget::pane{border:1px solid #535b70;border-radius:5px;background:#10131c;}
        QTabWidget#editors::pane{border-bottom:0;border-bottom-left-radius:0;border-bottom-right-radius:0;}
        QTabBar::tab{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #252a38,stop:1 #181c28);border:1px solid #495267;border-top-left-radius:6px;border-top-right-radius:6px;padding:11px 17px;margin-right:6px;color:#d9dce7;}
        QTabBar::tab:selected{background:#44305f;border-bottom:3px solid #b872ed;color:#ffffff;}
        QPlainTextEdit{border:0;background:#11141e;selection-background-color:#674787;font-family:Consolas;}
        QPlainTextEdit#loopEditor,QPlainTextEdit#functionsEditor,QPlainTextEdit#initializationEditor{font-size:19px;font-family:Consolas;}
        QTreeWidget,QTableWidget,QTextBrowser{border:0;background:#11151e;selection-background-color:#49335f;outline:0;}
        QTreeWidget::item{padding:5px 3px;min-height:21px;}
        QTreeWidget::item:selected{background:#49335f;border-radius:4px;}
        QTableWidget::item{padding:4px 9px;border-bottom:1px solid #2a3040;}
        QHeaderView::section{background:#222735;color:#e3e5ed;border:0;border-bottom:1px solid #5a6279;border-right:1px solid #41485b;padding:7px;text-align:left;}
        QScrollBar:vertical{background:#11151e;width:10px;margin:0;}QScrollBar::handle:vertical{background:#44465d;min-height:25px;border-radius:4px;}
        QScrollBar:horizontal{background:#11151e;height:10px;margin:0;}QScrollBar::handle:horizontal{background:#44465d;min-width:25px;border-radius:4px;}
        QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}QToolTip{background:#282136;color:#eee;border:1px solid #9661bc;padding:5px;}
    )");
    auto central=new QWidget;auto layout=new QVBoxLayout(central);layout->setContentsMargins(8,4,8,8);layout->setSpacing(6);setCentralWidget(central);
    auto title=new TitleBar;title->setObjectName("titleBar");title->setFixedHeight(36);auto bar=new QHBoxLayout(title);bar->setContentsMargins(6,0,0,0);bar->setSpacing(8);
    auto mark=new QLabel;mark->setPixmap(icon("logo").pixmap(24,24));mark->setAttribute(Qt::WA_TransparentForMouseEvents);bar->addWidget(mark);
    auto brand=new QLabel("Script<span style='color:#b67be9'>PIE</span>");brand->setStyleSheet("font-size:18px;font-weight:700;");brand->setAttribute(Qt::WA_TransparentForMouseEvents);bar->addWidget(brand);
    buildMenus(bar);
    bar->addStretch(1);
    subtitle_=new QLabel(QString("v%1  │  Projeto sem título").arg(QString::fromUtf8(pie::appVersion())));subtitle_->setStyleSheet("color:#9fa7be;font-size:12px;");subtitle_->setAttribute(Qt::WA_TransparentForMouseEvents);bar->addWidget(subtitle_);
    bar->addSpacing(8);
    for(auto pair:{qMakePair(QString("—"),0),qMakePair(QString("□"),1),qMakePair(QString("×"),2)}){
        auto b=new QPushButton(pair.first);QString name=pair.second==0?"Minimizar":pair.second==1?"Maximizar / Restaurar":"Fechar";b->setObjectName(pair.second==0?"windowMinimize":pair.second==1?"windowMaximize":"windowClose");b->setProperty("windowControl",true);b->setToolTip(name);b->setAccessibleName(name);b->setCursor(Qt::PointingHandCursor);b->setFixedSize(32,30);bar->addWidget(b);connect(b,&QPushButton::clicked,this,[this,action=pair.second]{if(action==0)showMinimized();else if(action==1){if(isMaximized())showNormal();else showMaximized();}else close();});
    }
    layout->addWidget(title);
    auto execFrame=new QFrame;execFrame->setObjectName("execBar");execFrame->setFixedHeight(46);
    auto execBar=new QHBoxLayout(execFrame);execBar->setContentsMargins(8,4,10,4);execBar->setSpacing(8);
    run_=new QPushButton(icon("play","#75ef9c"),"Executar (F5)");run_->setObjectName("run");run_->setToolTip("Executar ao soltar F5");execBar->addWidget(run_);
    step_=new QPushButton(icon("step","#e0b5ff"),"Passo (F8)");step_->setObjectName("debugStep");step_->setProperty("toolbarCommand",true);step_->setToolTip("F8 ao soltar: iniciar antes da primeira instrução ou avançar um passo. Shift+F8: passar por cima. Ctrl+F8: sair da rotina. F5 pausa a execução.");execBar->addWidget(step_);
    stop_=new QPushButton(icon("stop","#ff6a7e"),"Parar (F12)");stop_->setObjectName("stop");stop_->setEnabled(false);stop_->setToolTip("Parar ao soltar F12 / Ctrl+Alt+F12: parada global");execBar->addWidget(stop_);
    for(auto button:{run_,step_,stop_}){button->setFixedHeight(36);button->setIconSize({20,20});button->setCursor(Qt::PointingHandCursor);}
    auto sep=new QFrame;sep->setFrameShape(QFrame::VLine);sep->setStyleSheet("color:#3b4257;");sep->setFixedHeight(24);execBar->addWidget(sep);
    execBar->addWidget(new QLabel("FPS:"));fps_=new DropDownComboBox;for(int rate:{30,60,90,120})fps_->addItem(QString::number(rate)+" FPS",rate);fps_->addItem("Máximo",0);fps_->setCurrentIndex(1);fps_->setObjectName("fps");fps_->setToolTip("Todos os modos respeitam pausa mínima de 1 ms depois do trabalho de cada ciclo.");execBar->addWidget(fps_);
    state_=new QLabel("●  Parado");state_->setStyleSheet("color:#aab0c2;font-weight:600;");state_->setMinimumWidth(115);execBar->addWidget(state_);
    execBar->addStretch(1);
    auto hint=new QLabel("Ctrl+Alt+F12: parada global");hint->setStyleSheet("color:#7f88a0;font-size:11px;");execBar->addWidget(hint);
    layout->addWidget(execFrame);
    horizontal_=new QSplitter(Qt::Horizontal);horizontal_->setHandleWidth(9);horizontal_->setChildrenCollapsible(false);layout->addWidget(horizontal_,1);
    left_=new QSplitter(Qt::Vertical);left_->setHandleWidth(8);left_->setChildrenCollapsible(false);left_->setMinimumWidth(235);horizontal_->addWidget(left_);
    devices_=new QTreeWidget;devices_->setObjectName("devices");devices_->setColumnCount(2);devices_->setHeaderHidden(true);devices_->setIndentation(17);devices_->setColumnWidth(0,165);left_->addWidget(panel("Dispositivos e Monitor",icon("gamepad"),devices_));
    devices_->header()->setMinimumSectionSize(45);devices_->header()->setStretchLastSection(false);devices_->header()->setSectionResizeMode(0,QHeaderView::Stretch);devices_->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    auto plus=new QPushButton("+");plus->setObjectName("small");plus->setFixedSize(25,25);plus->setToolTip("Adicionar expressão ao Watch");
    watch_=new QTableWidget;watch_->setObjectName("watch");setupTable(watch_,{"Expressão","Valor"},true);watch_->setMinimumHeight(140);left_->addWidget(panel("Monitor (Watch)",icon("watch"),watch_,plus));left_->setSizes({260,490});left_->setStretchFactor(0,0);left_->setStretchFactor(1,1);
    watch_->setWordWrap(false);watch_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);watch_->setItemDelegateForColumn(1,new WatchValueDelegate(watch_));
    vertical_=new QSplitter(Qt::Vertical);vertical_->setObjectName("codeSplit");vertical_->setHandleWidth(8);vertical_->setChildrenCollapsible(false);vertical_->setMinimumWidth(420);horizontal_->addWidget(vertical_);
    auto center=new QWidget;auto centerLayout=new QVBoxLayout(center);centerLayout->setContentsMargins(0,0,0,0);centerLayout->setSpacing(0);center->setMinimumWidth(420);vertical_->addWidget(center);
    centerLayout->addWidget(createFindBar());
    editors_=new QTabWidget;editors_->setObjectName("editors");editors_->setDocumentMode(false);loop_=new CodeEditor;loop_->setObjectName("loopEditor");functions_=new CodeEditor;functions_->setObjectName("functionsEditor");editors_->addTab(loop_,icon("code"),"Loop Principal");editors_->addTab(functions_,icon("function"),"Funções e Procedimentos");centerLayout->addWidget(editors_,1);
    initialization_=new CodeEditor;initialization_->setObjectName("initializationEditor");
    const int initTab=editors_->insertTab(0,initialization_,icon("play"),"Inicialização");
    editors_->setTabToolTip(initTab,"Executa uma vez antes do Loop. Public e Public Const são visíveis nas outras abas.");
    auto formatSources=[this]{return sources();};
    loop_->setFormattingContext(formatSources,0);functions_->setFormattingContext(formatSources,1);initialization_->setFormattingContext(formatSources,2);
    auto footer=new QWidget;footer->setObjectName("editorFooter");footer->setStyleSheet("QWidget#editorFooter{background:#1a1e2b;border:1px solid #535b70;border-top:0;border-bottom-left-radius:5px;border-bottom-right-radius:5px;} QLabel{border:0;background:transparent;font-size:11px;}");auto foot=new QHBoxLayout(footer);foot->setContentsMargins(9,5,9,5);
    filename_=new QLabel("Projeto sem título");filename_->setMinimumWidth(80);foot->addWidget(filename_,1);setupDebugUi(foot);
    position_=new QLabel("Ln 1, Col 1  │ Fonte UTF-8");foot->addWidget(position_);centerLayout->addWidget(footer);
    auto right=new QWidget;right->setMinimumWidth(270);auto rightLayout=new QVBoxLayout(right);rightLayout->setContentsMargins(0,0,0,0);rightLayout->setSpacing(8);horizontal_->addWidget(right);
    auto snippets=new QWidget;auto grid=new QGridLayout(snippets);grid->setContentsMargins(10,12,10,12);grid->setSpacing(8);
    struct Item{QString name,label,image;bool ready;};
    const std::vector<Item> items{{"if","If","code",true},{"for","For","loop",true},{"select","Select Case","list",true},{"while","While / Wend","loop",true},{"do","Do / Loop","loop",true},{"function","Function","function",true},{"sub","Sub","list",true},{"const","Const","list",true},{"array","Array","list",true},{"onerror","On Error","error",true}};
    int index=0;for(auto& item:items){auto b=new QPushButton(icon(item.image),item.label);b->setMinimumHeight(40);b->setIconSize({22,22});b->setObjectName("snippet_"+item.name);b->setEnabled(item.ready);if(!item.ready)b->setToolTip("Previsto para uma próxima entrega da linguagem.");grid->addWidget(b,index/2,index%2);connect(b,&QPushButton::clicked,this,[this,name=item.name]{insertSnippet(name);});++index;}
    rightLayout->addWidget(panel("Blocos de Código (Snippets)",icon("code"),snippets));
    help_=new QTextBrowser;help_->setOpenExternalLinks(false);help_->setMinimumHeight(150);help_->setStyleSheet("QTextBrowser{padding:12px;background:#11151e;font-size:13px;}");rightLayout->addWidget(panel("Ajuda Contextual",icon("book"),help_),1);
    help_->setHtml("<h3 style='color:#c68eec'>Seu primeiro mapeamento</h3><p>Leia entradas físicas e atribua saídas de teclado/mouse.</p><pre style='color:#62d1f5'>Keyboard.B = Keyboard.A</pre><p>Executar/pausar/continuar: <b>F5</b> (ao soltar)<br>Parar: <b>F12</b><br>Parada global: <b>Ctrl+Alt+F12</b></p><p>As saídas são reconstruídas a cada ciclo. A última atribuição vence.</p><p><b>Mouse.X / Y:</b> posição absoluta (−1 a +1); <b>Mouse.DeltaX / DeltaY:</b> movimento relativo por ciclo. Eixos de joystick: −1 a +1.</p><h3 style='color:#c68eec'>Incremento e decremento</h3><pre style='color:#e88df4'>x++    // ou Inc x<br>x--    // ou Dec x</pre><p>Somam/subtraem 1 de uma variável numérica. Também funcionam após IF ... THEN. O estado da variável persiste entre ciclos.</p>");
    horizontal_->setSizes({270,750,345});horizontal_->setStretchFactor(0,0);horizontal_->setStretchFactor(1,1);horizontal_->setStretchFactor(2,0);
    help_->append("<h3 style='color:#c68eec'>String — funções BASIC</h3><p>Left, Right, Mid, Trim/LTrim/RTrim, LCase/UCase, Len/LenB, Chr/Asc, InStr/InStrRev, StrComp, Replace, Space, String e StrReverse são funções globais. As posições começam em 1 e o argumento original é preservado.</p><pre>Left(texto, 3)<br>Mid(texto, 2, 4)<br>InStr(1, texto, &quot;sensor&quot;, vbTextCompare)<br>vbCrLf &amp; vbTab</pre>");
    help_->append("<h3 style='color:#c68eec'>Tempo e bordas</h3><p>Pressed/Released e PressCount/ReleaseCount consultam transições físicas do snapshot. HeldTime e HeldDown usam segundos. Every(0.25) gera pulso periódico sem bloquear; cada ponto do código tem seu temporizador.</p><pre>If Pressed(Keyboard.A) Then contador++<br>If Every(0.25) Then pulsos++</pre><p>System.Elapsed/Interval: segundos monotônicos. Todos os modos, inclusive Máximo, aguardam pelo menos 1 ms após o trabalho do ciclo.</p>");
    help_->append("<h3 style='color:#c68eec'>Matemática e transformações</h3><p>PI, HALF_PI, TWO_PI, DEG_TO_RAD, RAD_TO_DEG e EULER são constantes Double. Sin/Cos/Tan e Asin/Acos/Atan/Atan2 usam radianos; Atan2 recebe (y, x). Radians/Degrees convertem unidades.</p><pre>Sin(30 * DEG_TO_RAD)<br>Degrees(Atan2(y, x))<br>Round(-2.5) // -3</pre><p>Sqrt, Pow, Sq, Exp, Log (natural), Log10, Hypot, Floor, Ceil e Trunc completam a base. Round arredonda metades para longe de zero.</p><p>Map(x, inMin, inMax, outMin, outMax) limita por padrão; o sexto argumento False permite extrapolar. Lerp(a, b, t) interpola sem limitar t. Wrap(x, min, max) usa [min, max). WrapAngle usa [-PI, PI); AngleDelta(origem, destino) retorna o menor deslocamento angular com sinal.</p><p>Exemplo: examples/Matematica.spie. Domínio inválido: erro 5; overflow: 6; tipo incompatível: 13.</p>");
    help_->append("<h3 style='color:#c68eec'>Filter (.spx), FPS e DeltaTimer</h3><pre>// Inicialização<br>#Library &quot;Filter.spx&quot;<br>Public Eixo As New Filter<br>Eixo.Mode = FilterMode.Smooth<br>Eixo.Factor = 0.2<br>System.FPS = 100<br>// Loop Principal<br>Eixo.Update(Joystick.X)</pre><p>Filter é carregado via #Library &quot;Filter.spx&quot;. Cada Update processa uma amostra e Value consulta a última saída. Nos modos Derivative e Integrate, informe o intervalo em ms, por exemplo System.DeltaTimer.</p><p>System.FPS aceita inteiros 0..1000; zero é modo Máximo. DeltaTimer é o intervalo real congelado em ms, zero no primeiro ciclo. Veja examples/Filtros.spie.</p>");
    help_->append("<h3 style='color:#c68eec'>Tipos e layout binário</h3><p>Byte: 8 bits sem sinal; Short: 16, Integer: 32 e Long: 64 bits com sinal. Arrays numéricos são contíguos. Type usa Pack 1 por padrão, sem padding interno/final; Pack 2/4/8 pode ser explícito para acompanhar uma ABI.</p><pre>Type Pacote<br>    Tag As Byte<br>    Valor As Integer<br>End Type<br>Dim p As Pacote<br>Dim wire(4) As Byte<br>WriteBytes(p, wire)</pre><p>SizeOf(Pacote)=5; OffsetOf(Pacote, &quot;Valor&quot;)=1. WriteBytes/ReadBytes recebem Optional BigEndian=False. Campos fixos, tipos aninhados e arrays fixos são aceitos; String dinâmica não é campo binário. ByRef exige o tipo exato. Veja examples/TiposBinarios.spie e docs/BINARY_LAYOUT.md.</p>");
    help_->append("<h3 style='color:#c68eec'>Declare / DLL</h3><p>Declare Function/Sub ficam na aba Funções e Procedimentos. Lib identifica a DLL; Alias preserva o nome exportado exato. ANSI do Windows é padrão; Ansi pode ser explícito e Unicode seleciona UTF-16.</p><pre>Declare Unicode Function Nome Lib &quot;Minha.dll&quot; _<br>    Alias &quot;NomeW&quot; (texto As String) As String</pre><p>Prepare String com Space(n) antes da chamada. Há terminador NUL adicional; em Unicode são 2 bytes por unidade UTF-16. ByRef copia alterações; ByVal usa temporário. Cada parâmetro String tem seu buffer: se repetir a variável, a última cópia vence. Retorno As String é ponteiro copiado imediatamente, sem liberar a memória da DLL.</p><p>Any só aceita ByRef e armazenamento fixo. DWORD usa Integer e ponteiros usam Long, preservando bits negativos. Err.LastDllError captura o erro antes das conversões. AnsiPtrToString e UnicodePtrToString também estão disponíveis. Tempo de DLL é excluído do orçamento; o ciclo conserva a pausa mínima de 1 ms após todo o trabalho. Veja examples/Declare_DLL.spie.</p>");
    help_->append("<h3 style='color:#c68eec'>Inicialização e depuração</h3><p>A aba Inicialização roda uma vez. Use <b>Public</b> para compartilhar variáveis e <b>Public Const</b> para constantes do projeto.</p><p><b>F8:</b> ao iniciar, pausa antes da primeira instrução da Inicialização ou do ciclo 0. Depois, avança uma instrução por vez. <b>F9:</b> breakpoint, também pela margem. <b>1 ciclo:</b> avança até o próximo início, respeitando breakpoints.</p><p>A linha amarela indica a próxima instrução e o Watch mostra o escopo ativo. A pausa conserva as últimas saídas publicadas; F12 as libera.</p><p><b>Shift+F2:</b> declaração. <b>Ctrl+T:</b> formatar/indentar. <b>Ctrl+F / F3:</b> buscar/próximo; Shift+F3 anterior. Veja examples/Inicializacao.spie e docs/IDE_DEBUG.md.</p>");
    bottomTabs_=new QTabWidget;bottomTabs_->setObjectName("bottomTabs");bottomTabs_->setDocumentMode(false);bottomTabs_->setMinimumHeight(110);vertical_->addWidget(bottomTabs_);
    log_=new QPlainTextEdit;log_->setObjectName("log");log_->setReadOnly(true);log_->setFont(QFont("Consolas",10));log_->setMaximumBlockCount(2000);bottomTabs_->addTab(log_,icon("log"),"Saída (Log)");
    errors_=new QTableWidget;errors_->setObjectName("errors");setupTable(errors_,{"Aba","Linha","Coluna","Erro","Descrição"});errors_->setEditTriggers(QAbstractItemView::NoEditTriggers);errors_->setColumnWidth(0,85);errors_->setColumnWidth(1,55);errors_->setColumnWidth(2,60);errors_->setColumnWidth(3,60);
    noErrors_=new QLabel("✓  Nenhum erro encontrado.",errors_->viewport());noErrors_->setAlignment(Qt::AlignCenter);noErrors_->setAttribute(Qt::WA_TransparentForMouseEvents);noErrors_->setStyleSheet("color:#83df9b;background:transparent;font-size:14px;");
    bottomTabs_->addTab(errors_,icon("error"),"Erros");
    variables_=new QTableWidget;setupTable(variables_,{"Variável","Valor"});variables_->setColumnWidth(0,220);variables_->setEditTriggers(QAbstractItemView::NoEditTriggers);bottomTabs_->addTab(variables_,icon("watch"),"Depuração (Debug)");
    performance_=new QTableWidget;performance_->setObjectName("performance");setupTable(performance_,{"Métrica","Valor"});performance_->setColumnWidth(0,240);performance_->setEditTriggers(QAbstractItemView::NoEditTriggers);performance_->setWordWrap(false);bottomTabs_->addTab(performance_,icon("watch"),"Desempenho");
    status_=new QLabel("Parado  │  Windows x64  │  Backend de software");status_->setStyleSheet("color:#929aaf;font-size:11px;");layout->addWidget(status_);
    vertical_->setSizes({610,135});vertical_->setStretchFactor(0,1);vertical_->setStretchFactor(1,0);
    connect(run_,&QPushButton::clicked,this,&MainWindow::toggleExecution);connect(stop_,&QPushButton::clicked,this,&MainWindow::stop);
    connect(fps_,&QComboBox::currentIndexChanged,this,[this](int){engine_->setFps(fps_->currentData().toInt());});
    connect(plus,&QPushButton::clicked,this,[this]{addWatch();});
    connect(devices_,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item,int){auto path=item->data(0,Qt::UserRole).toString();if(!path.isEmpty())addWatch(path);});
    connect(errors_,&QTableWidget::cellClicked,this,[this](int row,int){auto cell=errors_->item(row,1);if(!cell)return;auto editor=editorForDocument(cell->data(Qt::UserRole+1).toInt());if(!editor)return;selectEditor(editor);editor->showError(cell->data(Qt::UserRole).toInt(),cell->data(Qt::UserRole+2).toInt());});
    auto cursorChanged=[this]{auto c=currentEditor()->textCursor();position_->setText(QString("Ln %1, Col %2  │ Fonte UTF-8").arg(c.blockNumber()+1).arg(basic::displayColumn(c.block().text(),c.positionInBlock())));};
    connect(loop_,&QPlainTextEdit::cursorPositionChanged,this,cursorChanged);connect(functions_,&QPlainTextEdit::cursorPositionChanged,this,cursorChanged);connect(editors_,&QTabWidget::currentChanged,this,cursorChanged);
    connect(initialization_,&QPlainTextEdit::cursorPositionChanged,this,cursorChanged);
    auto executionKeys=new ReleaseKeys(this,{Qt::Key_F5,Qt::Key_F8,Qt::Key_F12},[this]{return executionGeneration_*4+(pauseRequested_?3:!engine_->running()?0:engine_->paused()?2:1);},[this](int key){if(key==Qt::Key_F5)toggleExecution();else if(key==Qt::Key_F8)stepLine();else if(key==(int(Qt::Key_F8)|int(Qt::ShiftModifier)))stepOver();else if(key==(int(Qt::Key_F8)|int(Qt::ControlModifier)))stepOut();else if(key==Qt::Key_F12)stop();});
    executionKeys->bind(Qt::Key_F8,Qt::ShiftModifier);executionKeys->bind(Qt::Key_F8,Qt::ControlModifier);
}
void MainWindow::setupAssistance(){
    int index=0;for(auto editor:{loop_,functions_,initialization_}){
        new EditorAssistance(editor,index++,[this]{return sources();},[this](const basic::HelpTopic& topic,bool detailed){return assistanceHelp(topic,detailed);},[this](const basic::HelpTopic& topic){contextualTopic_=topic;updateContextHelp();},[this]{return directiveContext();});
    }
}
QString MainWindow::assistanceHelp(const basic::HelpTopic& topic,bool detailed)const{
    int longest=0;for(const auto& line:topic.signature.split('\n'))longest=std::max(longest,int(line.size()));
    int tooltipWidth=qBound(180,longest*8+24,600);
    QString html=detailed?topic.html():"<table width='"+QString::number(tooltipWidth)+"'><tr><td><pre style='white-space:pre-wrap;font-size:13px'>"+topic.signature.toHtmlEscaped()+"</pre></td></tr></table>";
    if(!detailed&&!topic.notes.isEmpty()){
        auto preview=topic.notes.left(600).split('\n');if(preview.size()>4){preview=preview.mid(0,4);preview.last()+="…";}
        if(topic.notes.size()>600&&!preview.last().endsWith("…"))preview.last()+="…";
        html.insert(html.lastIndexOf("</td>"),"<p style='white-space:pre-wrap'>"+preview.join('\n').toHtmlEscaped().replace('\n',"<br>")+"</p>");
    }
    if(!engine_->running()||!engine_->paused()||topic.declaration.kind=="routine"||topic.declaration.kind=="class"||topic.declaration.kind=="method"||topic.declaration.kind=="type"||topic.declaration.kind=="label")return html;
    auto monitor=engine_->monitor();if(!monitor.paused)return html;
    auto all=sources();auto reference=basic::referenceAt(all.value(topic.document),topic.position);
    if(reference.start<0||reference.expression!=topic.expression)return html;
    int rootPosition=reference.start+reference.length-reference.expression.size();auto root=basic::findDeclaration(all,topic.document,rootPosition);
    QString activeScope=QString::number(monitor.point.at.document)+":"+QString::fromUtf8(monitor.point.routine).toCaseFolded();
    if(root.position>=0){
        if(root.kind=="variable"&&!root.shared&&root.document!=(monitor.point.initializing&&monitor.point.depth==0?2:monitor.point.depth==0?0:1))return html;
        if(!root.scope.isEmpty()&&root.scope!=activeScope)return html;
        if(root.scope.isEmpty())for(const auto& d:basic::declarationList(all))if(d.scope==activeScope&&d.name.compare(root.name,Qt::CaseInsensitive)==0)return html;
    }
    auto expression=topic.expression;expression.remove(QRegularExpression("\\s+"));auto key=expression.toLower().toStdString();QString value;
    if(auto found=monitor.variables.find(key);found!=monitor.variables.end())value=text(found->second);
    else if(auto found=monitor.inputs.find(key);found!=monitor.inputs.end())value=text(found->second);
    else if(auto array=monitor.arrays.find(key);array!=monitor.arrays.end())value=QString("Array(%1 To %2), %3 elementos").arg(array->second.lower).arg(array->second.upper).arg(array->second.elements.size());
    else value=arrayWatch(QString::fromStdString(key),monitor);
    if(value.isNull()){
        auto dot=key.rfind('.');if(dot!=std::string::npos){auto parent=key.substr(0,dot),member=key.substr(dot+1);
            auto array=monitor.arrays.find(parent);
            if(array!=monitor.arrays.end()){
                if(member=="length")value=QString::number(array->second.elements.size());else if(member=="lowerbound")value=QString::number(array->second.lower);else if(member=="upperbound")value=QString::number(array->second.upper);
            }
        }
    }
    if(!value.isNull())html+="<p style='color:#83df9b'><b>Valor na pausa:</b> "+value.toHtmlEscaped().replace('\n',"<br>")+"</p>";
    return html;
}
void MainWindow::updateContextHelp(){QToolTip::hideText();if(contextualTopic_.valid())help_->setHtml(assistanceHelp(contextualTopic_,true));}
pie::Program MainWindow::compileProject(std::vector<std::string>* notices,pie::ProjectResources* resolved)const{
    auto main=loop_->toPlainText().toUtf8().toStdString(),routines=functions_->toPlainText().toUtf8().toStdString();
    auto resolver=[this](const std::string& name,pie::PropertyInfo& info){return backend_->resolve(name,info);};
    const auto dependencies=projectDependencies();
    const auto plan=projectIncludePlan(dependencies);
    auto resources=pie::resolveProjectResources(plan,projectPaths(),main,routines);
    std::vector<pie::SourceUnit> sources;
    auto window=const_cast<MainWindow*>(this);
    if(!engine_->running())window->refreshLibraries();
    for(const auto& include:resources.includes){
        auto filename=QString::fromUtf8(include.name);int index=0;
        while(index<libraries_.size()&&libraries_[index].name.compare(filename,Qt::CaseInsensitive)!=0)++index;
        if(index==libraries_.size()){
            window->libraries_.push_back({filename,QString::fromUtf8(include.resource.path),include.resource.origin,nullptr,{}});
        }else{
            window->libraries_[index].path=QString::fromUtf8(include.resource.path);
            window->libraries_[index].origin=include.resource.origin;
        }
        auto editor=window->openCodeFile(index+3,include.at,&include.text);
        sources.push_back({include.name,editor->toPlainText().toUtf8().toStdString(),index+3});
    }
    auto program=pie::compileSources(main,routines,&plan.initialization,sources,resolver,resources.libraries);
    if(notices)*notices=pie::projectDependencyNotices(dependencies,resources);
    if(resolved)*resolved=std::move(resources);
    auto path=[](QString directory){
        directory=QDir::toNativeSeparators(directory);
        if(!directory.isEmpty()&&!directory.endsWith(QDir::separator()))directory+=QDir::separator();
        return directory.toUtf8().toStdString();
    };
    program.filesAppPath=projectPath_.isEmpty()?std::string():path(QFileInfo(projectPath_).absolutePath());
    program.filesLocalPath=path(QCoreApplication::applicationDirPath());
    return program;
}
void MainWindow::appendLog(const QString& message){log_->appendPlainText(QDateTime::currentDateTime().toString("[HH:mm:ss] ")+message);}
void MainWindow::updateExecutionButtons(){
    bool running=engine_->running(),paused=running&&engine_->paused(),pause=running&&!paused;
    run_->setText(pauseRequested_?"Pausando (F5)":!running?"Executar (F5)":paused?"Continuar (F5)":"Pausar (F5)");
    run_->setIcon(icon(pause?"pause":"play",pause?"#ffe197":"#75ef9c"));
    run_->setToolTip(pause?"Pausar na próxima instrução ao soltar F5":"Executar/continuar ao soltar F5");
    QString action=pause?"pause":"run";
    if(run_->property("executionAction").toString()!=action){run_->setProperty("executionAction",action);run_->style()->unpolish(run_);run_->style()->polish(run_);}
    run_->setEnabled(!pauseRequested_);step_->setEnabled(!running||paused);stop_->setEnabled(running);
    if(runAction_){runAction_->setText((!running?"Executar":paused?"Continuar":"Pausar")+QString("\tF5"));runAction_->setEnabled(!pauseRequested_);}
    if(stopAction_)stopAction_->setEnabled(running);
}
void MainWindow::toggleExecution(){
    if(pauseRequested_)return;
    if(!engine_->running()){start();return;}
    if(engine_->paused()){engine_->debugRun();resumeUi();return;}
    pauseRequested_=true;++executionGeneration_;engine_->debugLine();updateExecutionButtons();updateContextHelp();
}
void MainWindow::start(pie::DebugControl::Mode mode){
    if(engine_->running()){engine_->debugRun();resumeUi();return;}
    for(auto editor:allEditors()){editor->formatCurrentLine();editor->clearError();}
    errors_->setRowCount(0);errorState_=false;
    try{
        std::vector<std::string> notices;
        auto program=compileProject(&notices);
        for(const auto& notice:notices)appendLog("Aviso: "+QString::fromUtf8(notice));
        debugSites_.clear();for(auto at:pie::debugLocations(program))debugSites_.emplace(at.document,at.line);syncBreakpoints();
        QString code=QString::fromLatin1(pie::stringCodeName(program.stringCode));
        engine_->setFps(fps_->currentData().toInt());
        backend_->snapshot(true);
        joystickDisconnectGeneration_=backend_->joystickDisconnectGeneration();
        wiimoteDisconnectGeneration_=backend_->wiimoteDisconnectGeneration();
        engine_->start(std::move(program),mode);for(auto editor:allEditors())editor->setReadOnly(true);resumeUi();appendLog("Execução iniciada ("+fps_->currentText()+", String Code "+code+").");
    }catch(const pie::Error& e){showError(e.where.line,e.where.column,QString::fromUtf8(e.what()),e.where.document,int(e.code));}
}
void MainWindow::stop(){bool was=engine_->running();engine_->stop();setStopped();if(was)appendLog("Execução interrompida; saídas virtuais liberadas.");}
void MainWindow::setStopped(){pauseRequested_=false;++executionGeneration_;updateExecutionButtons();for(auto editor:allEditors()){editor->setReadOnly(documentForEditor(editor)>=3);editor->clearExecution();}if(!errorState_){state_->setText("●  Parado");state_->setStyleSheet("color:#aab0c2;font-weight:600;");}updateContextHelp();}
void MainWindow::showError(int line,int column,const QString& description,int tab,int number){
    errorState_=true;state_->setText("●  Erro");state_->setStyleSheet("color:#ff7383;font-weight:600;");int row=errors_->rowCount();errors_->insertRow(row);
    const QString name=documentName(tab);
    auto source=editorForDocument(tab);auto block=source?source->document()->findBlockByNumber(line-1):QTextBlock();
    int visibleColumn=block.isValid()?basic::displayColumn(block.text(),basic::utf16Offset(block.text(),column)):0;
    auto location=new QTableWidgetItem(line>0?QString::number(line):"—");location->setData(Qt::UserRole,line);location->setData(Qt::UserRole+1,tab);location->setData(Qt::UserRole+2,column);
    errors_->setItem(row,0,new QTableWidgetItem(name));errors_->setItem(row,1,location);errors_->setItem(row,2,new QTableWidgetItem(visibleColumn?QString::number(visibleColumn):"—"));errors_->setItem(row,3,new QTableWidgetItem(number?QString::number(number):"Script"));
    auto detail=new QTableWidgetItem(description);detail->setToolTip(description);errors_->setItem(row,4,detail);
    location->setToolTip(QString("Coluna visual: %1; coluna UTF-8 do Core: %2").arg(visibleColumn).arg(column));
    bottomTabs_->setCurrentIndex(1);if(source){selectEditor(source);if(line>0)source->showError(line,column);}
    if(tab==pie::ProjectDependencyDocument)appendLog(QString("Erro %1 — %2: %3").arg(number).arg(name,description));
    else appendLog(QString("Erro %1 — %2, linha %3, coluna %4: %5").arg(number).arg(name).arg(line).arg(visibleColumn).arg(description));
}
void MainWindow::addWatch(const QString& expression){QString name=expression;if(name.isEmpty()){bool ok=false;name=QInputDialog::getText(this,"Adicionar Watch","Propriedade, variável ou Output.Keyboard.B:",QLineEdit::Normal,QString(),&ok);if(!ok||name.trimmed().isEmpty())return;}int row=watch_->rowCount();watch_->insertRow(row);watch_->setItem(row,0,new QTableWidgetItem(name.trimmed()));auto value=new QTableWidgetItem("—");value->setFlags(value->flags()&~Qt::ItemIsEditable);value->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);value->setForeground(QColor("#82e99a"));watch_->setItem(row,1,value);}
void MainWindow::refreshDevices(const std::vector<pie::Device>& devices){
    QString signature;for(auto& d:devices)signature+=QString::fromUtf8(d.object+":"+d.name)+(d.connected?"1":"0");if(signature==deviceSignature_)return;deviceSignature_=signature;devices_->clear();
    for(auto& d:devices){
        QString name=QString::fromUtf8(d.name);
        if(d.object=="joystick")name="Joystick (#1) — "+name;
        else if(d.object.rfind("joystick#",0)==0)name="Controle #"+QString::fromUtf8(d.object.substr(9))+" (Attach("+QString::fromUtf8(d.object.substr(9))+")) — "+name;
        else if(d.object=="xinput")name="XInput (#1) — "+name;
        else if(d.object.rfind("xinput#",0)==0)name="XInput #"+QString::fromUtf8(d.object.substr(7))+" (Attach("+QString::fromUtf8(d.object.substr(7))+")) — "+name;
        else if(d.object=="dualshock")name="DualShock (#1) — "+name;
        else if(d.object.rfind("dualshock#",0)==0)name="DualShock #"+QString::fromUtf8(d.object.substr(10))+" (Attach("+QString::fromUtf8(d.object.substr(10))+")) — "+name;
        auto root=new QTreeWidgetItem(devices_,{name,d.connected?"":"Offline"});root->setIcon(0,icon(d.object=="keyboard"?"keyboard":d.object=="mouse"?"mouse":"gamepad"));root->setToolTip(0,name);
        const bool canWatch=d.object.rfind("joystick#",0)!=0&&d.object.rfind("xinput#",0)!=0&&d.object.rfind("dualshock#",0)!=0&&d.object.rfind("wiimote#",0)!=0;
        for(auto& prop:d.properties){
            auto child=new QTreeWidgetItem(root,{QString::fromUtf8(prop),""});
            const auto liveKey=QString::fromUtf8(d.object+"."+prop);
            child->setData(0,Qt::UserRole+1,liveKey);
            if(canWatch)child->setData(0,Qt::UserRole,liveKey);
            child->setTextAlignment(1,Qt::AlignRight);
        }
        root->setExpanded(d.object.rfind("joystick",0)==0||d.object.rfind("xinput",0)==0||d.object.rfind("dualshock",0)==0||d.object.rfind("wiimote#",0)==0);
    }
    if(devices.size()==2){auto empty=new QTreeWidgetItem(devices_,{"Nenhum controle conectado",""});empty->setForeground(0,QColor("#8d94a8"));empty->setIcon(0,icon("gamepad","#7b8194"));}
    appendLog("Lista de dispositivos atualizada.");
}
void MainWindow::refresh(){
    noErrors_->setGeometry(errors_->viewport()->rect());noErrors_->setVisible(errors_->rowCount()==0);
    auto monitor=engine_->monitor();auto input=engine_->running()?monitor.inputs:backend_->snapshot(true);auto devices=backend_->devices();refreshDevices(devices);
    pie::Properties liveJoysticks;
    const auto joySnap=backend_->joystickSnapshot(false);
    liveJoysticks["joystick.count"]=int64_t(joySnap.devices.size());
    liveJoysticks["joystick.attached"]=true;
    liveJoysticks["joystick.connected"]=!joySnap.devices.empty();
    for(size_t i=0;i<joySnap.devices.size();++i){
        const auto& dev=joySnap.devices[i];
        const std::string p=i==0?"joystick.":"joystick#"+std::to_string(i+1)+".";
        liveJoysticks[p+"connected"]=true;liveJoysticks[p+"hasffb"]=dev.hasFfb;liveJoysticks[p+"index"]=int64_t(i+1);
        liveJoysticks[p+"name"]=pie::StringValue(dev.name);liveJoysticks[p+"vid"]=dev.vid;liveJoysticks[p+"pid"]=dev.pid;
        liveJoysticks[p+"path"]=pie::StringValue(dev.path);liveJoysticks[p+"serialnumber"]=pie::StringValue(dev.serialNumber);
        liveJoysticks[p+"axiscount"]=int64_t(dev.axisCount);liveJoysticks[p+"buttoncount"]=int64_t(dev.buttonCount);
        const char* axes[]={"x","y","z","rx","ry","rz"};
        for(size_t a=0;a<6;++a)liveJoysticks[p+axes[a]]=dev.standardAxes[a];
        for(size_t a=0;a<dev.axes.size();++a)liveJoysticks[p+"axis"+std::to_string(a+1)]=dev.axes[a];
        for(size_t b=0;b<dev.buttons.size();++b)liveJoysticks[p+"button"+std::to_string(b+1)]=bool(dev.buttons[b]);
        liveJoysticks[p+"pov"]=dev.pov;
    }
    const auto xiSnap=backend_->xinputSnapshot(false);
    int xiCount=0;for(const auto& c:xiSnap.controllers)if(c.connected)++xiCount;
    liveJoysticks["xinput.count"]=int64_t(xiCount);
    liveJoysticks["xinput.attached"]=true;
    liveJoysticks["xinput.connected"]=xiSnap.controllers[0].connected;
    liveJoysticks["xinput.index"]=int64_t(1);
    liveJoysticks["xinput.leftmotor"]=0.0;
    liveJoysticks["xinput.rightmotor"]=0.0;
    liveJoysticks["xinput.lasterror"]=pie::StringValue(xiSnap.controllers[0].connected?"":"Controle XInput 1 nao conectado.");
    for(int s=0;s<pie::XInputMaxSlots;++s){
        const auto& c=xiSnap.controllers[size_t(s)];
        if(s&&!c.connected)continue;
        const std::string p=s==0?"xinput.":"xinput#"+std::to_string(s+1)+".";
        liveJoysticks[p+"connected"]=c.connected;
        liveJoysticks[p+"index"]=int64_t(s+1);
        liveJoysticks[p+"subtype"]=c.subType;
        liveJoysticks[p+"batterytype"]=c.batteryType;
        liveJoysticks[p+"batterylevel"]=c.batteryLevel;
        liveJoysticks[p+"wireless"]=c.wireless;
        liveJoysticks[p+"leftstickx"]=c.leftStickX;
        liveJoysticks[p+"leftsticky"]=c.leftStickY;
        liveJoysticks[p+"rightstickx"]=c.rightStickX;
        liveJoysticks[p+"rightsticky"]=c.rightStickY;
        liveJoysticks[p+"lefttrigger"]=c.leftTrigger;
        liveJoysticks[p+"righttrigger"]=c.rightTrigger;
        for(int b=0;b<pie::XInputButtonCount;++b)liveJoysticks[p+pie::XInputButtonNames[size_t(b)]]=c.buttons[size_t(b)];
    }
    const auto dsSnap=backend_->dualShockSnapshot(false);
    int dsCount=0;for(const auto& c:dsSnap.controllers)if(c.connected)++dsCount;
    liveJoysticks["dualshock.count"]=int64_t(dsCount);
    liveJoysticks["dualshock.attached"]=true;
    liveJoysticks["dualshock.connected"]=dsSnap.controllers[0].connected;
    liveJoysticks["dualshock.index"]=int64_t(1);
    liveJoysticks["dualshock.leftmotor"]=0.0;
    liveJoysticks["dualshock.rightmotor"]=0.0;
    for(const char* channel:{"ledr","ledg","ledb"})liveJoysticks[std::string("dualshock.")+channel]=int64_t(0);
    for(int s=0;s<pie::DualShockMaxSlots;++s){
        const auto& c=dsSnap.controllers[size_t(s)];
        if(s&&!c.connected)continue;
        const std::string p=s==0?"dualshock.":"dualshock#"+std::to_string(s+1)+".";
        liveJoysticks[p+"connected"]=c.connected;
        liveJoysticks[p+"index"]=int64_t(s+1);
        liveJoysticks[p+"model"]=c.model;
        liveJoysticks[p+"modelname"]=pie::StringValue(pie::dualShockModelLabel(c.model));
        liveJoysticks[p+"name"]=pie::StringValue(c.name);
        liveJoysticks[p+"vid"]=c.vid;
        liveJoysticks[p+"pid"]=c.pid;
        liveJoysticks[p+"wireless"]=c.wireless;
        liveJoysticks[p+"charging"]=c.charging;
        liveJoysticks[p+"battery"]=c.battery;
        liveJoysticks[p+"hassensors"]=c.hasSensors;
        liveJoysticks[p+"hastouchpad"]=c.hasTouchpad;
        liveJoysticks[p+"needsdriver"]=c.needsDriver;
        liveJoysticks[p+"lasterror"]=pie::StringValue(c.connected?c.driverNotice:"Controle DualShock 1 nao conectado.");
        liveJoysticks[p+"leftstickx"]=c.leftStickX;
        liveJoysticks[p+"leftsticky"]=c.leftStickY;
        liveJoysticks[p+"rightstickx"]=c.rightStickX;
        liveJoysticks[p+"rightsticky"]=c.rightStickY;
        liveJoysticks[p+"l2"]=c.l2;
        liveJoysticks[p+"r2"]=c.r2;
        liveJoysticks[p+"accelx"]=c.accelX;
        liveJoysticks[p+"accely"]=c.accelY;
        liveJoysticks[p+"accelz"]=c.accelZ;
        liveJoysticks[p+"gyrox"]=c.gyroX;
        liveJoysticks[p+"gyroy"]=c.gyroY;
        liveJoysticks[p+"gyroz"]=c.gyroZ;
        liveJoysticks[p+"touch1active"]=c.touch1Active;
        liveJoysticks[p+"touch1x"]=c.touch1X;
        liveJoysticks[p+"touch1y"]=c.touch1Y;
        liveJoysticks[p+"touch2active"]=c.touch2Active;
        liveJoysticks[p+"touch2x"]=c.touch2X;
        liveJoysticks[p+"touch2y"]=c.touch2Y;
        for(int b=0;b<pie::DualShockButtonCount;++b)liveJoysticks[p+pie::DualShockButtonNames[size_t(b)]]=c.buttons[size_t(b)];
        liveJoysticks[p+"select"]=c.buttons[size_t(pie::DualShockButton::Share)];
        liveJoysticks[p+"start"]=c.buttons[size_t(pie::DualShockButton::Options)];
    }
    for(QTreeWidgetItemIterator it(devices_);*it;++it){
        auto name=(*it)->data(0,Qt::UserRole+1).toString().toStdString();
        if(auto value=input.find(name);value!=input.end()){(*it)->setText(1,text(value->second));(*it)->setForeground(1,QColor("#82e99a"));}
        else if(auto live=liveJoysticks.find(name);live!=liveJoysticks.end()){(*it)->setText(1,text(live->second));(*it)->setForeground(1,QColor("#82e99a"));}
    }
    for(int row=0;row<watch_->rowCount();++row){auto name=pie::lower(watch_->item(row,0)->text().trimmed().toStdString());QString value="—";
        if(name.rfind("output.",0)==0){auto key=name.substr(7);auto found=monitor.outputs.find(key);value=engine_->running()&&found!=monitor.outputs.end()?text(found->second):"OFF (0)";}
        else if(auto found=monitor.variables.find(name);found!=monitor.variables.end())value=text(found->second);
        else if(auto arrayValue=arrayWatch(QString::fromStdString(name),monitor);!arrayValue.isNull())value=arrayValue;
        else if(auto temporalValue=temporalWatch(QString::fromStdString(name),monitor);!temporalValue.isNull())value=temporalValue;
        else if(auto found=input.find(name);found!=input.end())value=text(found->second);
        else if(auto found=liveJoysticks.find(name);found!=liveJoysticks.end())value=text(found->second);
        watch_->item(row,1)->setText(value);
        watch_->item(row,1)->setToolTip(value);watch_->item(row,0)->setToolTip(watch_->item(row,0)->text());
    }
    variables_->setRowCount(int(monitor.variables.size()));int row=0;for(auto& [name,value]:monitor.variables){variables_->setItem(row,0,new QTableWidgetItem(QString::fromUtf8(name)));variables_->setItem(row,1,new QTableWidgetItem(text(value)));++row;}
    auto configured=monitor.inputs.find("system.fps");int target=configured==monitor.inputs.end()?0:int(pie::number(configured->second));
    const auto& p=monitor.performance;auto ms=[](double value){return QString::number(value,'f',3)+" ms";};
    const QVector<QPair<QString,QString>> metrics{{"Trabalho do último ciclo",ms(p.workMs)},{"Média desde Executar",ms(p.meanMs)},{"Máximo desde Executar",ms(p.maxMs)},{"P95 (até 256 ciclos recentes)",ms(p.p95Ms)},{"Captura de entradas",ms(p.inputMs)},{"Script + DLL",ms(p.scriptMs)},{"Publicação de saídas",ms(p.outputMs)},{"Monitor e Log",ms(p.monitorMs)},{"Última espera real",ms(p.waitMs)},{"Pausa/inspeção acumulada",ms(p.pauseMs)},{"Ciclos concluídos",QString::number(p.samples)},{"Ciclos sem folga para o alvo",QString::number(p.noSlack)},{"Alvo usado na medição",p.samples?(p.targetFps?QString::number(p.targetFps)+" FPS":"Máximo"):"—"},{"Fase da última falha",monitor.failureStage.isEmpty()?"—":monitor.failureStage},{"Última falha",monitor.failureMessage.isEmpty()?"—":monitor.failureMessage}};
    performance_->setRowCount(metrics.size());for(int i=0;i<metrics.size();++i){performance_->setItem(i,0,new QTableWidgetItem(metrics[i].first));auto value=new QTableWidgetItem(metrics[i].second);value->setToolTip(metrics[i].second);performance_->setItem(i,1,value);}
    performance_->setToolTip("Trabalho exclui pausa/inspeção e espera; Script + DLL inclui chamadas nativas. Sem folga significa trabalho + descanso mínimo de 1 ms maior que o período do FPS alvo. P95 usa até 256 ciclos e é atualizado periodicamente/fim da execução.");
    status_->setToolTip(QString("Trabalho médio: %1; máximo: %2; P95: %3. Detalhes na aba Desempenho.").arg(ms(p.meanMs),ms(p.maxMs),ms(p.p95Ms)));
    status_->setText(QString("%1  │  Trabalho: %2 ms  │  FPS: %3  │  Alvo: %5  │  Ciclos: %4  │  Raw Input → SendInput").arg(engine_->running()?(monitor.paused?"Pausado":"Executando"):"Parado").arg(p.workMs,0,'f',3).arg(monitor.fps,0,'f',1).arg(monitor.cycles).arg(target));
}
void MainWindow::insertSnippet(const QString& kind){
    contextualTopic_={};
    if(engine_->running())return;
    QString code,description,title;
    auto target=currentEditor();
    if(kind=="function"||kind=="sub"){
        bool function=kind=="function";QString base=function?"MinhaFuncao":"MeuProcedimento",name=base;int suffix=1;
        QString all=loop_->toPlainText()+"\n"+functions_->toPlainText();
        while(QRegularExpression("\\b(?:Function|Sub|Dim|Static)\\s+"+name+"\\b",QRegularExpression::CaseInsensitiveOption).match(all).hasMatch())name=base+QString::number(++suffix);
        if(function){title="FUNCTION … END FUNCTION";description="Retorne com Return valor ou atribua ao nome da função e use Exit Function. ByVal copia; o modo padrão é ByRef. Optional exige valor padrão.";code="Function ${1:"+name+"}(ByVal ${2:valor} As ${3:Double}, Optional ByVal ${4:fator} As ${3} = ${5:1}) As ${3}\n    Return ${2} * ${4}\nEnd Function\n${0}";}
        else{title="SUB … END SUB";description="O parâmetro valor é ByRef por padrão e altera a variável do chamador. Optional exige valor padrão. Exit Sub encerra o procedimento.";code="Sub ${1:"+name+"}(${2:valor} As ${3:Long}, Optional ByVal ${4:passo} As ${3} = ${5:1})\n    ${2} = ${2} + ${4}\nEnd Sub\n${0}";}
        target=currentEditor()==loop_||currentEditor()==initialization_?functions_:currentEditor();selectEditor(target);target->moveCursor(QTextCursor::End);
        if(!target->toPlainText().isEmpty())code=(target->toPlainText().endsWith('\n')?"\n":"\n\n")+code;
    }
    else if(kind=="if"){title="IF … THEN … ENDIF";description="Executa o bloco quando a condição é verdadeira. Uma saída não atribuída neste ciclo será liberada.";code="if ${1:Keyboard.LeftShift} then\n    ${2:Keyboard.Space = true}\nendif\n${0}";}
    else if(kind=="while"){title="WHILE … WEND";description="Repete enquanto a condição for verdadeira. O limite de instruções/tempo interrompe laços infinitos.";code="while ${1:false}\n    ${2:// Instruções}\nwend\n${0}";}
    else if(kind=="select"){title="SELECT CASE … END SELECT";description="Avalia o seletor uma vez e executa somente o primeiro Case correspondente. Aceita valores separados por vírgula, intervalos To, Case Is com comparação e Case Else.";code="Select Case ${1:Keyboard.A}\n    Case ${2:True}\n        ${3:Keyboard.Space = True}\n    Case Else\n        ${4:// Sem saída neste ramo}\nEnd Select\n${0}";}
    else if(kind=="do"){title="DO … LOOP";description="Repete até Exit Do. Use Do While/Until para testar antes, ou Loop While/Until para testar depois. Exit Do sai do Do mais próximo. Todo laço respeita cancelamento e orçamento do ciclo.";code="Do\n    ${1:// Instruções}\n    Exit Do\nLoop\n${0}";}
    else if(kind=="onerror"){
        QString all=loop_->toPlainText()+"\n"+functions_->toPlainText();
        auto freeName=[&](const QString& base){QString name=base;int suffix=1;while(QRegularExpression("\\b"+name+"\\b",QRegularExpression::CaseInsensitiveOption).match(all).hasMatch())name=base+QString::number(++suffix);return name;};
        auto handler=freeName("TratarErro"),done=freeName("FimTratamento");
        title="ON ERROR / RESUME";description="Insira no nível principal do Loop ou da rotina. O tratador lê Err.Number/Description/Line/Document. Resume repete; Resume Next avança; Resume rótulo escolhe a continuação. Cancelamento e orçamento sempre interrompem.";
        code="On Error GoTo ${1:"+handler+"}\n${3:// Instruções protegidas}\nGoTo ${2:"+done+"}\n${1}:\n    Debug.Print(Err.Description)\n    Resume ${2}\n${2}:\n${0}";
        if(target->textCursor().positionInBlock()>0)code="\n"+code;
    }
    else if(kind=="const"||kind=="array"){
        QString name=kind=="const"?"Limite":"Valores",base=name;int suffix=1;
        QString all=loop_->toPlainText()+"\n"+functions_->toPlainText();
        while(QRegularExpression("\\b"+name+"\\b",QRegularExpression::CaseInsensitiveOption).match(all).hasMatch())name=base+QString::number(++suffix);
        if(kind=="const"){title="CONST";description="Constante de compilação: aceita tipo explícito ou inferido, outras constantes e operadores. Não pode ser alterada. Dentro de rotina, possui escopo local.";code="Const ${1:"+name+"} As ${2:Long} = ${3:15}\n${0}";}
        else{title="ARRAY UNIDIMENSIONAL";description="Limites inclusivos e constantes. Dim a(15) usa 0 To 15. Consulte LBound, UBound e Length. Arrays de rotinas são ByRef por padrão; ByVal copia preservando limites.";code="Dim ${1:"+name+"}(${2:0} To ${3:15}) As ${4:Long}\n${1}(LBound(${1})) = ${5:1}\n${0}";}
    }
    else{title="FOR … NEXT";description="Repete um bloco com limites inclusivos. De 0 até 15 são 16 iterações.";QString name="i";int n=1;while(QRegularExpression("\\bdim\\s+"+name+"\\s+as\\b",QRegularExpression::CaseInsensitiveOption).match(target->toPlainText()).hasMatch())name="i"+QString::number(++n);code="dim ${1:"+name+"} as long\nfor ${1} = ${2:0} to ${3:15}\n    ${4:// Repete 16 vezes}\nnext ${1}\n${0}";}
    target->insertSnippet(code);help_->setHtml("<h3 style='color:#c68eec'>"+title+"</h3><p>"+description+"</p><b>Sintaxe:</b><pre style='color:#d8a0ef'>"+basic::expandSnippet(code).text.toHtmlEscaped()+"</pre><p><b>Campos:</b> Tab avança, Shift+Tab retorna e Esc encerra. Nomes repetidos acompanham a edição.</p>");
}
bool MainWindow::saveProject(const QString& path,bool reportError){
    basic::ProjectData data;data.loop=loop_->toPlainText();data.functions=functions_->toPlainText();data.fps=fps_->currentData().toInt();data.layoutVersion=2;data.hasWatch=true;data.extensions=projectExtensions_;
    data.initialization=initialization_->toPlainText();data.properties=projectProperties_;
    auto external=projectExtensions_["codeBreakpoints"].toObject();
    for(const auto& file:libraries_)if(file.editor){
        QJsonArray lines;for(auto line:file.editor->breakpoints())lines.append(line);
        if(lines.isEmpty())external.remove(file.name.toCaseFolded());else external[file.name.toCaseFolded()]=lines;
    }
    if(external.isEmpty())data.extensions.remove("codeBreakpoints");else data.extensions["codeBreakpoints"]=external;
    for(int row=0;row<watch_->rowCount();++row)data.watch<<watch_->item(row,0)->text();
    data.splitters={{"horizontal",horizontal_->saveState()},{"vertical",vertical_->saveState()},{"left",left_->saveState()}};
    for(int line:loop_->breakpoints())data.breakpoints.push_back({0,line});
    for(int line:functions_->breakpoints())data.breakpoints.push_back({1,line});
    for(int line:initialization_->breakpoints())data.breakpoints.push_back({2,line});
    QString error;bool ok=basic::ProjectFile::write(path,data,error);
    if(!ok&&reportError)QMessageBox::warning(this,"Salvar projeto","Não foi possível salvar: "+error);
    return ok;
}
bool MainWindow::loadProject(const QString& path){
    basic::ProjectData data;QString error;if(!basic::ProjectFile::read(path,data,error)){appendLog("Não foi possível carregar "+path+": "+error);return false;}
    loading_=true;stop();loop_->setPlainText(data.loop);functions_->setPlainText(data.functions);initialization_->setPlainText(data.initialization);fps_->setCurrentIndex(fps_->findData(data.fps));
    if(data.hasWatch){watch_->setRowCount(0);for(const auto& expression:data.watch)addWatch(expression);}
    QList<int> points[3];for(auto pair:data.breakpoints)points[pair.first].push_back(pair.second);for(int i=0;i<3;++i)editorForDocument(i)->setBreakpoints(points[i]);
    auto restore=[&](QSplitter* splitter,const char* key){auto state=data.splitters.value(key);if(!state.isEmpty())splitter->restoreState(state);};restore(horizontal_,"horizontal");
    if(data.layoutVersion==2){restore(vertical_,"vertical");restore(left_,"left");}else{vertical_->setSizes({610,135});left_->setSizes({260,490});}
    projectExtensions_=data.extensions;projectProperties_=data.properties;propertiesModified_=false;loading_=false;projectPath_=path;refreshLibraries(true);filename_->setText(QFileInfo(path).fileName());updateTitleSubtitle();recordRecentFile(path);appendLog("Projeto carregado: "+path);return true;
}
void MainWindow::openProject(){if(engine_->running())stop();QString path=QFileDialog::getOpenFileName(this,"Abrir projeto",QCoreApplication::applicationDirPath(),"ScriptPIE (*.spie)");if(path.isEmpty())return;if(!saveProject(sessionPath_,false)){appendLog("A sessão atual não pôde ser preservada.");return;}if(!loadProject(path))QMessageBox::warning(this,"Abrir projeto","Arquivo inválido. Veja o log.");}
bool MainWindow::saveAs(){
    const QString initial=projectPath_.isEmpty()?QCoreApplication::applicationDirPath()+"/Projeto.spie":projectPath_;
    QString path=QFileDialog::getSaveFileName(this,"Salvar projeto como",initial,"ScriptPIE (*.spie)");
    if(path.isEmpty())return false;
    if(!path.endsWith(".spie",Qt::CaseInsensitive))path+=".spie";
    if(!saveProject(path))return false;
    projectPath_=path;refreshLibraries();filename_->setText(QFileInfo(path).fileName());updateTitleSubtitle();
    for(auto editor:{loop_,functions_,initialization_})editor->document()->setModified(false);
    propertiesModified_=false;
    recordRecentFile(path);
    appendLog("Projeto salvo: "+path);return true;
}
void MainWindow::newProject(){
    if(propertiesModified_||loop_->document()->isModified()||functions_->document()->isModified()||initialization_->document()->isModified()){
        const auto choice=QMessageBox::question(this,"Novo projeto","Salvar o projeto atual antes de criar outro?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
        if(choice==QMessageBox::Cancel||(choice==QMessageBox::Save&&!saveCurrent()))return;
    }
    resetProject();appendLog("Novo projeto.");
}
void MainWindow::resetProject(){
    saveTimer_.stop();loading_=true;errorState_=false;stop();
    projectPath_.clear();projectExtensions_={};projectProperties_={};propertiesModified_=false;debugSites_.clear();
    refreshLibraries(true);
    for(auto editor:{loop_,functions_,initialization_}){editor->setPlainText({});editor->setBreakpoints({});editor->clearError();}
    errors_->setRowCount(0);watch_->setRowCount(0);variables_->setRowCount(0);
    fps_->setCurrentIndex(fps_->findData(60));findBar_->hide();contextualTopic_={};
    filename_->setText("Projeto sem título");updateTitleSubtitle();selectEditor(loop_);loop_->setFocus();
    loading_=false;saveTimer_.start(800);
}
bool MainWindow::writeInclude(const QString& path,QString& error) const{
    const auto bytes=functions_->toPlainText().toUtf8();
    if(bytes.size()>1024*1024){error="O arquivo .spi excede 1 MiB.";return false;}
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit()){error=out.errorString();return false;}
    return true;
}
void MainWindow::exportFunctions(){
    const auto directory=includeDirectory();
    if(!QDir().mkpath(directory)){QMessageBox::warning(this,"Exportar .spi","Não foi possível criar a pasta Include.");return;}
    auto path=QFileDialog::getSaveFileName(this,"Salvar Funções e Procedimentos",QDir(directory).filePath("Funcoes.spi"),"Include ScriptPIE (*.spi)",nullptr,QFileDialog::DontConfirmOverwrite);
    if(path.isEmpty())return;
    if(!path.endsWith(".spi",Qt::CaseInsensitive))path+=".spi";
    if(QFileInfo::exists(path)&&QMessageBox::question(this,"Exportar .spi","Substituir o arquivo existente?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
    QString error;if(!writeInclude(path,error)){QMessageBox::warning(this,"Exportar .spi",error);return;}
    refreshLibraries();appendLog("Include exportado: "+path);
}
void MainWindow::closeEvent(QCloseEvent* event){if(referenceBrowser_)referenceBrowser_->close();stop();saveProject(sessionPath_,false);UnregisterHotKey(reinterpret_cast<HWND>(winId()),1);event->accept();}
void MainWindow::resizeEvent(QResizeEvent* event){QMainWindow::resizeEvent(event);if(subtitle_)subtitle_->setVisible(width()>=1150);}
bool MainWindow::nativeEvent(const QByteArray& type,void* message,qintptr* result){
    auto msg=static_cast<MSG*>(message);
    if(msg->message==WM_HOTKEY&&msg->wParam==1){stop();*result=0;return true;}
    if(msg->message==WM_NCHITTEST&&!isMaximized()){
        POINT p{SHORT(LOWORD(msg->lParam)),SHORT(HIWORD(msg->lParam))};RECT rect;GetWindowRect(msg->hwnd,&rect);int b=6;bool left=p.x<rect.left+b,right=p.x>=rect.right-b,top=p.y<rect.top+b,bottom=p.y>=rect.bottom-b;
        if(left||right||top||bottom){*result=top?(left?HTTOPLEFT:right?HTTOPRIGHT:HTTOP):bottom?(left?HTBOTTOMLEFT:right?HTBOTTOMRIGHT:HTBOTTOM):left?HTLEFT:HTRIGHT;return true;}
    }
    return QMainWindow::nativeEvent(type,message,result);
}
bool MainWindow::smokeTest(QString* detail){
    {auto paths=compileProject();if(!paths.filesAppPath.empty()||paths.filesLocalPath.empty()){*detail="Files unsaved/AppPath and executable LocalPath";return false;}}
    QTemporaryDir temp;if(!temp.isValid()){*detail="temp";return false;}
    if(editors_->widget(0)!=initialization_||editors_->widget(1)!=loop_||editors_->widget(2)!=functions_||editors_->tabText(2)!="Funções e Procedimentos"){*detail="Initialization, Loop and Code tabs";return false;}
    if(findChild<QComboBox*>("routineList")||findChild<QComboBox*>("codeFileList")){*detail="functions tab has no file or routine selectors";return false;}
    if(step_->parentWidget()!=run_->parentWidget()||step_->x()<=run_->x()||step_->x()>=stop_->x()||step_->text()!="Passo (F8)"||stop_->text()!="Parar (F12)"){*detail="separate Step F8 and Stop F12 toolbar";return false;}
    if(!menuBar_||!recentMenu_||!examplesMenu_||!findChild<QAction*>("libraryManagerAction")||!findChild<QAction*>("aboutAction")){*detail="integrated menu bar, Recents, Examples, Library Manager and About actions";return false;}
    rebuildExamplesMenu();
    bool hasExampleSubmenu=false;
    for(QAction* a:examplesMenu_->actions())if(a->menu())hasExampleSubmenu=true;
    if(examplesMenu_->actions().isEmpty()||!hasExampleSubmenu){*detail="examples menu populated with categorized submenus";return false;}
    auto findExample=[this](const QString& name)->QString{
        QDirIterator it(examplesDirectory(),QStringList{name},QDir::Files,QDirIterator::Subdirectories);
        return it.hasNext()?it.next():(QCoreApplication::applicationDirPath()+"/examples/"+name);
    };
    QCoreApplication::processEvents();
    if(horizontal_->count()!=3||horizontal_->widget(1)!=vertical_||vertical_->widget(1)!=bottomTabs_||bottomTabs_->count()!=4||bottomTabs_->widget(0)!=log_||bottomTabs_->widget(1)!=errors_||bottomTabs_->widget(3)!=performance_||bottomTabs_->height()>210){*detail="code-only compact Log/Errors/Debug/Performance layout";return false;}
    if(std::abs(help_->mapToGlobal(QPoint(0,help_->height())).y()-vertical_->mapToGlobal(QPoint(0,vertical_->height())).y())>3){*detail="7B contextual help full height";return false;}
    auto checkPopup=[&](QComboBox* combo){
        for(int index:{0,combo->count()-1}){
            combo->setCurrentIndex(index);combo->showPopup();QCoreApplication::processEvents();
            auto popup=combo->view()->window();auto expected=combo->mapToGlobal(QPoint(0,combo->height()));
            auto top=combo->view()->mapTo(popup,QPoint(0,0));
            bool valid=popup->pos()==expected&&popup->width()==combo->width()&&top.y()<=2&&popup->height()-top.y()-combo->view()->height()<=2;
            combo->hidePopup();if(!valid)return false;
        }
        return true;
    };
    if(!checkPopup(fps_)){*detail="7B FPS popup position/width/blank margins";return false;}
    functions_->clear();fps_->setCurrentIndex(fps_->findData(60));
    showFind();auto findClose=findChild<QPushButton*>("findClose");
    if(!findClose||findClose->text()!="X"||findClose->width()<28||findClose->height()<28){*detail="7B readable find close button";return false;}
    findClose->click();if(!findBar_->isHidden()){*detail="7B close find bar";return false;}
    loop_->setPlainText("dim contador as long\ncontador = contador + 1\n");functions_->setPlainText("// anotações UTF-8: ação\n");
    QString project=temp.path()+"/roundtrip.spie";if(!saveProject(project)){*detail="save";return false;}loop_->clear();if(!loadProject(project)||!loop_->toPlainText().contains("contador + 1")||!functions_->toPlainText().contains("ação")){*detail="roundtrip";return false;}
    {auto paths=compileProject();auto directory=QDir::toNativeSeparators(temp.path())+QDir::separator();
        if(paths.filesAppPath!=directory.toUtf8().toStdString()){*detail="Files.AppPath points to the loaded project directory";return false;}}
    for(int rate:{90,0}){
        fps_->setCurrentIndex(fps_->findData(rate));if(!saveProject(project,false)){*detail="7B save FPS";return false;}
        fps_->setCurrentIndex(fps_->findData(30));
        if(!loadProject(project)||fps_->currentData().toInt()!=rate){*detail="7B 90/maximum FPS persistence";return false;}
    }
    fps_->setCurrentIndex(fps_->findData(60));
    editors_->setCurrentWidget(loop_);loop_->moveCursor(QTextCursor::End);findChild<QPushButton*>("snippet_for")->click();
    if(!loop_->snippetActive()||loop_->textCursor().selectedText()!="i"){*detail="For button starts editable snippet fields";return false;}
    auto program=pie::compile(loop_->toPlainText().toStdString(),[this](auto& n,auto& i){return backend_->resolve(n,i);});pie::Runtime runtime(program);runtime.cycle({});if(std::get<int64_t>(runtime.variables().at("i"))!=16){*detail="snippet";return false;}
    for(const auto& name:{"snippet_select","snippet_do"}){
        auto button=findChild<QPushButton*>(name);
        if(!button||!button->isEnabled()){*detail="control-flow snippet disabled";return false;}
        loop_->moveCursor(QTextCursor::End);button->click();
    }
    auto blocks=pie::compile(loop_->toPlainText().toStdString(),[this](auto& n,auto& i){return backend_->resolve(n,i);});
    pie::Runtime controlFlow(blocks);auto blockResult=controlFlow.cycle({{"keyboard.a",true}});
    if(std::get<int64_t>(controlFlow.variables().at("i"))!=16||!pie::truth(blockResult.outputs.at("keyboard.space"))){*detail="Select/Do snippets execution";return false;}
    if(!controlFlow.cycle({{"keyboard.a",false}}).outputs.empty()){*detail="Select snippet release";return false;}
    for(const auto& name:{"snippet_const","snippet_array"}){
        auto button=findChild<QPushButton*>(name);if(!button||!button->isEnabled()){*detail="Const/array snippet disabled";return false;}
        loop_->moveCursor(QTextCursor::End);button->click();
    }
    auto declarations=pie::compile(loop_->toPlainText().toStdString(),[this](auto& n,auto& i){return backend_->resolve(n,i);});
    pie::Runtime declared(declarations);declared.cycle({{"keyboard.a",false}});
    if(std::get<int64_t>(declared.variables().at("limite"))!=15||std::get<int64_t>(declared.arraySnapshots().at("valores").elements[0])!=1){*detail="Const/array snippets execution";return false;}
    auto errorSnippet=findChild<QPushButton*>("snippet_onerror");
    if(!errorSnippet||!errorSnippet->isEnabled()){*detail="On Error snippet disabled";return false;}
    for(int i=0;i<2;++i){loop_->moveCursor(QTextCursor::End);errorSnippet->click();}
    auto protectedCode=pie::compile(loop_->toPlainText().toStdString(),[this](auto& n,auto& i){return backend_->resolve(n,i);});
    pie::Runtime protectedRuntime(protectedCode);protectedRuntime.cycle({{"keyboard.a",false}});
    if(protectedCode.code.labels.size()!=4){*detail="On Error snippets unique labels";return false;}
    loop_->setPlainText("Dim counter As Long = 10\nMeuProcedimento(counter)\nDim result As Double = MinhaFuncao(3)\n");functions_->setPlainText("// Declarações\n");
    findChild<QPushButton*>("snippet_function")->click();findChild<QPushButton*>("snippet_sub")->click();
    auto routines=pie::compile(loop_->toPlainText().toStdString(),functions_->toPlainText().toStdString(),[this](auto& n,auto& i){return backend_->resolve(n,i);});
    pie::Runtime calls(routines);calls.cycle({});
    if(std::get<int64_t>(calls.variables().at("counter"))!=11||pie::number(calls.variables().at("result"))!=3){*detail="Sub/Function snippets";return false;}
    functions_->setPlainText("Function Counter() As Long\n    Static ticks As Long\n    ticks++\n    Counter = ticks\n    Exit Function\nEnd Function\n");
    loop_->setPlainText("Dim contador As Long\ncontador = Counter()\n");
    QStringList frequencies;
    for(int target:{30,60,90,120}){
        fps_->setCurrentIndex(fps_->findData(target));start();
        QEventLoop wait;QTimer::singleShot(650,&wait,&QEventLoop::quit);wait.exec();auto monitor=engine_->monitor();stop();
        if(monitor.cycles<2||std::get<int64_t>(monitor.variables.at("contador"))!=int64_t(monitor.cycles)){*detail="cyclic runtime";return false;}
        if(monitor.fps<target*0.7||monitor.fps>target*1.3){*detail=QString("FPS target %1; measured %2").arg(target).arg(monitor.fps);return false;}
        frequencies<<QString::number(monitor.fps,'f',1);
    }
    functions_->setPlainText("// minimum rest\n");loop_->setPlainText("Static cycles As Long\nStatic minimum As Double = 1\ncycles++\nIf System.Interval > 0 And System.Interval < minimum Then minimum = System.Interval\n");fps_->setCurrentIndex(fps_->findData(0));start();QEventLoop floorWait;QTimer::singleShot(220,&floorWait,&QEventLoop::quit);floorWait.exec();auto floor=engine_->monitor();stop();
    if(!floor.variables.count("cycles")||floor.cycles<2||floor.cycles>230||pie::number(floor.variables.at("minimum"))<0.001){*detail="unlimited minimum 1 ms start spacing";return false;}
    fps_->setCurrentIndex(1);
    loop_->setPlainText("dim n as double\nn = 1 / 0\n");start();QEventLoop errorWait;QTimer::singleShot(120,&errorWait,&QEventLoop::quit);errorWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->text()!="2"||bottomTabs_->currentIndex()!=1){*detail="error line and dedicated Errors tab";return false;}
    functions_->setPlainText("Function Broken() As Double\n    Return 1 / 0\nEnd Function\n");loop_->setPlainText("Dim value As Double = Broken()\n");
    start();QEventLoop routineErrorWait;QTimer::singleShot(120,&routineErrorWait,&QEventLoop::quit);routineErrorWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->text()!="2"||errors_->item(0,1)->data(Qt::UserRole+1).toInt()!=1||currentEditor()!=functions_){*detail="routine error source tab/line";return false;}
    errors_->cellClicked(0,0);
    if(functions_->textCursor().blockNumber()!=1){*detail="routine diagnostic navigation";return false;}
    functions_->setPlainText("Sub F()\nDo : Debug.Print(1 / 0) : Loop\nEnd Sub\n");loop_->setPlainText("F()\n");
    start();QEventLoop columnWait;QTimer::singleShot(120,&columnWait,&QEventLoop::quit);columnWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->data(Qt::UserRole+1).toInt()!=1||errors_->item(0,1)->data(Qt::UserRole+2).toInt()!=20||functions_->textCursor().positionInBlock()!=19){*detail="colon diagnostic column/navigation";return false;}
    QString example=findExample("EstruturasControle.spie");
    if(!loadProject(example)){*detail="control-flow example load";return false;}
    start();QEventLoop exampleWait;QTimer::singleShot(120,&exampleWait,&QEventLoop::quit);exampleWait.exec();auto exampleValues=engine_->monitor();stop();
    const auto& values=exampleValues.variables;
    if(!values.count("categoria")||pie::display(values.at("categoria"))!="entre dois e cinco"||std::get<int64_t>(values.at("totalfor"))!=10||std::get<int64_t>(values.at("indice"))!=5||std::get<int64_t>(values.at("iteracoesdo"))!=3||std::get<int64_t>(values.at("zeroiteracoes"))!=0||std::get<int64_t>(values.at("umaiteracao"))!=1){*detail="control-flow example runtime/Watch values";return false;}
    functions_->setPlainText("// String Code\n");loop_->setPlainText("Option String Code ANSI\nDim texto As String = \"ação€\"\nDim chars As Long = Len(texto)\nDim bytes As Long = LenB(texto)\nDebug.Print(texto)\n");
    start();QEventLoop encodingWait;QTimer::singleShot(120,&encodingWait,&QEventLoop::quit);encodingWait.exec();auto encoded=engine_->monitor();stop();
    if(encoded.variables.find("texto")==encoded.variables.end()||pie::display(encoded.variables.at("texto"))!="ação€"||std::get<int64_t>(encoded.variables.at("chars"))!=5||std::get<int64_t>(encoded.variables.at("bytes"))!=5||!log_->toPlainText().contains("ação€")){*detail="ANSI monitor/log and lengths";return false;}
    QString stringIndexExample=findExample("String_Indice.spie");
    if(!loadProject(stringIndexExample)){*detail="String index example load";return false;}
    start();auto indexUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<indexUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto indexedString=engine_->monitor();stop();
    if(!indexedString.variables.count("newsize")||pie::number(indexedString.variables.at("newsize"))!=2||pie::display(indexedString.variables.at("copia"))!="AB"||arrayWatch("x(1)",indexedString)!="A"||arrayWatch("x(i)",indexedString)!=QString(QChar(0))||arrayWatch("len(x)",indexedString)!="5"||arrayWatch("lenb(x)",indexedString)!="10"||arrayWatch("lenb(x(i))",indexedString)!="2"||arrayWatch("x(0)",indexedString)!="Fora dos limites"||!arrayWatch("x.length",indexedString).isNull()){*detail="String indexed NUL loop, Len/LenB Watch, one-unit value, bounds and removed dot property";return false;}
    loop_->setPlainText("Option String Code ANSI\nDim texto As String = \"😀\"\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->text()!="2"){*detail="ANSI unrepresentable literal compile diagnostic";return false;}
    QString arraysExample=findExample("ConstantesArrays.spie");
    if(!loadProject(arraysExample)){*detail="Const/array example load";return false;}
    start();QEventLoop arraysWait;QTimer::singleShot(180,&arraysWait,&QEventLoop::quit);arraysWait.exec();refresh();auto arrayMonitor=engine_->monitor();stop();
    if(!arrayMonitor.variables.count("soma")||std::get<int64_t>(arrayMonitor.variables.at("soma"))!=11||std::get<int64_t>(arrayMonitor.variables.at("original"))!=2||std::get<int64_t>(arrayMonitor.variables.at("valorcopia"))!=99||std::get<int64_t>(arrayMonitor.variables.at("chamadas"))!=int64_t(arrayMonitor.cycles)){*detail="Const/array example ByRef/ByVal/Static";return false;}
    if(arrayWatch("valores(ultimo)",arrayMonitor)!="4"||arrayWatch("lbound(valores)",arrayMonitor)!="0"||arrayWatch("ubound(valores)",arrayMonitor)!="3"||arrayWatch("valores(99)",arrayMonitor)!="Fora dos limites"||arrayWatch("nomes(0)",arrayMonitor)!="ação€"||arrayWatch("len(nomes(0))",arrayMonitor)!="5"||arrayWatch("lenb(nomes(0))",arrayMonitor)!="5"){*detail="array Watch indexing/metadata/ANSI";return false;}
    for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="Nomes(0)"&&watch_->item(row,1)->text()!="ação€"){*detail="array Watch display";return false;}
    functions_->setPlainText("// Const/array diagnostics\n");loop_->setPlainText("Const N = 1\nN = 2\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->text()!="2"||!errors_->item(0,4)->text().contains("Const")){*detail="immutable Const IDE diagnostic";return false;}
    loop_->setPlainText("Dim A(0) As Long\nA(1) = 9\n");start();QEventLoop boundsWait;QTimer::singleShot(120,&boundsWait,&QEventLoop::quit);boundsWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,1)->text()!="2"||!errors_->item(0,4)->text().contains("fora dos limites")){*detail="array bounds IDE diagnostic";return false;}
    QString errorsExample=findExample("ErrosRotulos.spie");
    if(!loadProject(errorsExample)){*detail="errors/labels example load";return false;}
    start();QEventLoop handledWait;QTimer::singleShot(180,&handledWait,&QEventLoop::quit);handledWait.exec();refresh();auto handled=engine_->monitor();
    if(!engine_->running()||errors_->rowCount()!=0||!handled.variables.count("codigo")||std::get<int64_t>(handled.variables.at("codigo"))!=11||std::get<int64_t>(handled.variables.at("linhaerro"))!=2||std::get<int64_t>(handled.variables.at("abaerro"))!=1||pie::display(handled.variables.at("origem"))!="dividir"||pie::number(handled.variables.at("resultado"))!=5||std::get<int64_t>(handled.variables.at("recuperados"))!=int64_t(handled.cycles)||std::get<int64_t>(handled.variables.at("err.number"))!=0){*detail="handled errors, propagation, Resume and Err Watch";stop();return false;}
    for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="Err.Number"&&watch_->item(row,1)->text()!="0"){*detail="Err Watch display";stop();return false;}
    stop();QString operatorsExample=findExample("Operadores.spie");
    if(!loadProject(operatorsExample)){*detail="operators example load";return false;}
    start();QEventLoop operatorsWait;QTimer::singleShot(180,&operatorsWait,&QEventLoop::quit);operatorsWait.exec();refresh();auto operators=engine_->monitor();stop();
    if(!operators.variables.count("numero")||std::get<int64_t>(operators.variables.at("numero"))!=1099511627777LL||std::get<int64_t>(operators.variables.at("intersecao"))!=136||std::get<int64_t>(operators.variables.at("uniao"))!=238||std::get<int64_t>(operators.variables.at("diferenca"))!=102||std::get<int64_t>(operators.variables.at("invertido"))!=85||std::get<int64_t>(operators.variables.at("quociente"))!=-4||std::get<int64_t>(operators.variables.at("resto"))!=-1||pie::number(operators.variables.at("real"))!=4.5||!pie::truth(operators.variables.at("habilitado"))||pie::display(operators.variables.at("texto"))!="ação: -4, 4.5"){*detail="typed operators/casts/aliases example and Watch";return false;}
    QString basicExample=findExample("String_BASIC.spie");
    if(!loadProject(basicExample)){*detail="BASIC String example load";return false;}
    start();QEventLoop basicWait;QTimer::singleShot(180,&basicWait,&QEventLoop::quit);basicWait.exec();refresh();auto basic=engine_->monitor();stop();
    const auto& strings=basic.variables;
    if(!strings.count("limpa")||pie::display(strings.at("original"))!="  Sensor=42 T=23.5  "||pie::display(strings.at("limpa"))!="Sensor=42 T=23.5"||pie::display(strings.at("prefixo"))!="Sensor"||pie::display(strings.at("numero"))!="42"||pie::display(strings.at("final"))!="23.5"||std::get<int64_t>(strings.at("posicao"))!=1||std::get<int64_t>(strings.at("ultima"))!=12||std::get<int64_t>(strings.at("comparacao"))!=0||pie::display(strings.at("substituida"))!="Canal=42 T=23.5"||pie::display(strings.at("maiuscula"))!="AÇÃO"||pie::display(strings.at("minuscula"))!="ação"||pie::display(strings.at("invertida"))!="cba"||pie::display(strings.at("barra"))!="----"||pie::display(strings.at("euro"))!="€"||std::get<int64_t>(strings.at("codigo"))!=128||std::get<int64_t>(strings.at("caracteres"))!=4||std::get<int64_t>(strings.at("bytes"))!=4){*detail="BASIC String example, NLS and ANSI Watch";return false;}
    functions_->setPlainText("// BASIC errors\n");loop_->setPlainText("On Error Resume Next\nDim t As String = Mid(\"x\", 0)\nDim codigo As Long = Err.Number\n");start();QEventLoop basicErrorWait;QTimer::singleShot(120,&basicErrorWait,&QEventLoop::quit);basicErrorWait.exec();auto caughtBasic=engine_->monitor();stop();
    if(!caughtBasic.variables.count("codigo")||std::get<int64_t>(caughtBasic.variables.at("codigo"))!=5){*detail="BASIC argument error handler";return false;}
    loop_->setPlainText("Dim t As String = Left(\"x\", -1)\n");start();QEventLoop basicFailureWait;QTimer::singleShot(120,&basicFailureWait,&QEventLoop::quit);basicFailureWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"||errors_->item(0,1)->text()!="1"){*detail="BASIC runtime error diagnostic";return false;}
    functions_->setPlainText("// typed operators\n");loop_->setPlainText("Dim text As String = \"a\" + \"b\"\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="String + String type diagnostic";return false;}
    loop_->setPlainText("Dim divisor As Integer\nOn Error Resume Next\nDim resto As Long = 5 Mod divisor\nDim codigo As Long = Err.Number\n");start();QEventLoop modWait;QTimer::singleShot(120,&modWait,&QEventLoop::quit);modWait.exec();auto modulo=engine_->monitor();stop();
    if(!modulo.variables.count("codigo")||std::get<int64_t>(modulo.variables.at("codigo"))!=11){*detail="Mod zero participates in On Error";return false;}
    QString temporalExample=findExample("TempoBordas.spie");
    if(!loadProject(temporalExample)){*detail="temporal example load";return false;}
    start();QEventLoop temporalWait;QTimer::singleShot(400,&temporalWait,&QEventLoop::quit);temporalWait.exec();refresh();auto timing=engine_->monitor();stop();
    if(!timing.variables.count("pulsos")||std::get<int64_t>(timing.variables.at("pulsos"))<1||std::get<int64_t>(timing.variables.at("ciclo"))!=int64_t(timing.cycles)-1||pie::number(timing.variables.at("decorrido"))<0.25||pie::number(timing.variables.at("intervalo"))<0.001||!timing.buttons.count("keyboard.a")){*detail="temporal example, monotonic clocks, Every and input snapshot";return false;}
    Engine::Monitor watchFrame;watchFrame.buttons["keyboard.a"]={false,2,2,0};
    if(temporalWatch("pressed(keyboard.a)",watchFrame)!="ON (1)"||temporalWatch("released(keyboard.a)",watchFrame)!="ON (1)"||temporalWatch("presscount(keyboard.a)",watchFrame)!="2"||temporalWatch("heldtime(keyboard.a)",watchFrame)!="0"){*detail="temporal Watch snapshot queries";return false;}
    functions_->setPlainText("// temporal diagnostics\n");loop_->setPlainText("Dim flag As Boolean\nDim p As Boolean = Pressed(flag)\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"||errors_->item(0,1)->text()!="2"){*detail="temporal property reference type diagnostic";return false;}
    QString mathExample=findExample("Matematica.spie");
    if(!loadProject(mathExample)){*detail="mathematics example load";return false;}
    start();QEventLoop mathWait;QTimer::singleShot(140,&mathWait,&QEventLoop::quit);mathWait.exec();refresh();auto mathematical=engine_->monitor();stop();
    const auto& math=mathematical.variables;
    if(!math.count("seno")||std::abs(pie::number(math.at("seno"))-.5)>1e-12||std::abs(pie::number(math.at("direcao"))-135)>1e-12||pie::number(math.at("magnitude"))!=5||std::get<int64_t>(math.at("arredondadopositivo"))!=3||std::get<int64_t>(math.at("arredondadonegativo"))!=-3||pie::number(math.at("centro"))!=0||pie::number(math.at("limitado"))!=1||pie::number(math.at("extrapolado"))!=2||std::abs(pie::number(math.at("diferenca"))-2)>1e-10||pie::number(math.at("normalizado"))!=-180||!math.count("onda")){*detail="mathematics example: trig, Round, Map, angular transforms and Watch";return false;}
    bool roundWatch=false;for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="ArredondadoNegativo"){roundWatch=watch_->item(row,1)->text()=="-3";}
    if(!roundWatch){*detail="mathematics Watch rounding result";return false;}
    functions_->setPlainText("// mathematics diagnostics\n");loop_->setPlainText("On Error Resume Next\nDim bad As Double = Sqrt(-1)\nDim code As Long = Err.Number\n");start();QEventLoop mathErrorWait;QTimer::singleShot(100,&mathErrorWait,&QEventLoop::quit);mathErrorWait.exec();auto caughtMath=engine_->monitor();stop();
    if(!caughtMath.variables.count("code")||std::get<int64_t>(caughtMath.variables.at("code"))!=5){*detail="mathematics domain error handler";return false;}
    loop_->setPlainText("Dim bad As Double = Exp(1000)\n");start();QEventLoop mathOverflowWait;QTimer::singleShot(100,&mathOverflowWait,&QEventLoop::quit);mathOverflowWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="6"||errors_->item(0,1)->text()!="1"){*detail="mathematics overflow IDE diagnostic";return false;}
    loop_->setPlainText("Dim bad As Double = Map(1, 0, 2, 0, 1, 1)\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="Map Optional Boolean IDE diagnostic";return false;}
    QString filtersExample=findExample("Filtros.spie");
    if(!loadProject(filtersExample)){*detail="history filters example load";return false;}
    start();QEventLoop filtersWait;QTimer::singleShot(300,&filtersWait,&QEventLoop::quit);filtersWait.exec();refresh();auto filters=engine_->monitor();stop();
    const auto& history=filters.variables;
    if(!history.count("suave")||filters.cycles<12||pie::number(history.at("taxa"))!=100||pie::number(filters.inputs.at("system.fps"))!=100||pie::number(history.at("deltams"))<10||pie::number(history.at("suave"))<=0||pie::number(history.at("suave"))>=100||std::abs(pie::number(history.at("canalb"))-pie::number(history.at("canala"))-100)>1e-10||!filters.outputs.empty()){*detail="filters example, 100 FPS, ms clock, channels and output isolation";return false;}
    bool fpsWatch=false;for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="System.FPS")fpsWatch=watch_->item(row,1)->text()=="100";
    if(!fpsWatch){*detail="script FPS Watch readback";return false;}
    functions_->setPlainText("// filter/FPS diagnostics\n");loop_->setPlainText("System.FPS = 1001\n");start();QEventLoop fpsErrorWait;QTimer::singleShot(80,&fpsErrorWait,&QEventLoop::quit);fpsErrorWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"){*detail="FPS range diagnostic";return false;}
    loop_->setPlainText("FSuave.Factor = True\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="filter factor type diagnostic";return false;}
    QString binaryExample=findExample("TiposBinarios.spie");
    if(!loadProject(binaryExample)){*detail="binary example load";return false;}
    start();QEventLoop binaryWait;QTimer::singleShot(150,&binaryWait,&QEventLoop::quit);binaryWait.exec();refresh();auto binary=engine_->monitor();stop();
    const auto& layout=binary.variables;
    if(!layout.count("tamanho")||pie::number(layout.at("tamanho"))!=17||pie::number(layout.at("offsetsequencia"))!=1||pie::number(layout.at("offsetposicao"))!=9||pie::number(layout.at("byteslista"))!=34||pie::number(layout.at("bytesinteger"))!=4||pie::number(layout.at("bytesshort"))!=2||pie::number(layout.at("byteslong"))!=8||pie::number(layout.at("copia.sequencia"))!=305419896||pie::number(layout.at("copia.posicao.x"))!=-2){*detail="packed Type layout, fixed widths and protocol roundtrip";return false;}
    if(arrayWatch("lista(0).sequencia",binary)!="305419896"||arrayWatch("lista(1).posicao.y",binary)!="99"||arrayWatch("wire(1)",binary)!="120"||arrayWatch("bigwire(1)",binary)!="18"){*detail="Type array fields and endian bytes in Watch";return false;}
    functions_->setPlainText("// fixed width diagnostics\n");loop_->setPlainText("Dim value As Short = 32768\n");start();QEventLoop shortWait;QTimer::singleShot(80,&shortWait,&QEventLoop::quit);shortWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="6"){*detail="Short overflow IDE diagnostic";return false;}
    QString sortingExample=findExample("Ordenacao.spie");
    if(!loadProject(sortingExample)){*detail="sorting example load";return false;}
    start();QEventLoop sortingWait;QTimer::singleShot(120,&sortingWait,&QEventLoop::quit);sortingWait.exec();refresh();auto sorted=engine_->monitor();stop();
    if(!sorted.arrays.count("inteiros")||!sorted.arrays.count("reais")||arrayWatch("inteiros(-2)",sorted)!="-7"||arrayWatch("inteiros(4)",sorted)!="9007199254740993"||arrayWatch("inteiros(5)",sorted)!="9007199254740995"||arrayWatch("reais(-2)",sorted)!="99"||arrayWatch("reais(-1)",sorted)!="-2.25"||arrayWatch("reais(3)",sorted)!="3.5"||arrayWatch("reais(4)",sorted)!="88"){*detail="native HeapSort/ShellSort example, exact Long and untouched outside range in Watch";return false;}
    auto sortHelp=basic::helpAt({"HeapSort",QString()},0,2);
    if(!sortHelp.signature.contains("As Byte")||!sortHelp.signature.contains("As Short")||!sortHelp.signature.contains("As Integer")||!sortHelp.signature.contains("As Long")||!sortHelp.signature.contains("As Float")||!sortHelp.signature.contains("As Double")){*detail="sorting type overload signatures";return false;}
    QString basesExample=findExample("BasesNumericas.spie");
    if(!loadProject(basesExample)){*detail="hex/binary numeric example load";return false;}
    start();QEventLoop basesWait;QTimer::singleShot(100,&basesWait,&QEventLoop::quit);basesWait.exec();refresh();auto bases=engine_->monitor();stop();
    if(!bases.variables.count("exato")||std::get<int64_t>(bases.variables.at("exato"))!=9007199254740993LL||std::get<int64_t>(bases.variables.at("todos"))!=-1||std::get<int64_t>(bases.variables.at("minimo"))!=INT64_MIN||std::get<int64_t>(bases.variables.at("binario64"))!=1||std::get<int64_t>(bases.variables.at("bitalto"))!=INT64_MIN||std::get<int64_t>(bases.variables.at("ligados"))!=165){*detail="based integer values, exact Long and Watch";return false;}
    functions_->clear();editors_->setCurrentWidget(loop_);
    for(const auto& base:QStringList{"0x1","0b1"}){
        loop_->setPlainText("Dim Value As Long\nValue="+base);loop_->moveCursor(QTextCursor::End);start();QEventLoop padWait;QTimer::singleShot(70,&padWait,&QEventLoop::quit);padWait.exec();auto padded=engine_->monitor();stop();
        auto expected=base=="0x1"?"Value = 0x01":"Value = 0b00000001";
        if(!loop_->toPlainText().contains(expected)||!padded.variables.count("value")||std::get<int64_t>(padded.variables.at("value"))!=1){*detail="F5 formats based literal in the current line before compilation";return false;}
    }
    loop_->setPlainText("Dim value As Long=0b102");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"||loop_->textCursor().positionInBlock()!=loop_->toPlainText().indexOf('2')){*detail="invalid binary digit diagnostic and exact caret";return false;}
    loop_->setPlainText("Dim value As Long=0x00000000000000000");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="6"){*detail="overwide zero-filled hex is rejected without truncation";return false;}
    QString hidExample=findExample("HID_Enumeracao.spie");
    if(!loadProject(hidExample)){*detail="HID filtered enumeration example load";return false;}
    start();auto hidUntil=QDateTime::currentMSecsSinceEpoch()+3000;
    while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<hidUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(10,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto hidListing=engine_->monitor();stop();
    if(!hidListing.variables.count("quantidade")||pie::number(hidListing.variables.at("quantidade"))<0||errors_->rowCount()!=0){*detail="HID filtered enumeration example and Watch";return false;}
    if(pie::number(hidListing.variables.at("quantidade"))>0&&(!hidListing.variables.count("caminho")||pie::display(hidListing.variables.at("caminho")).empty()||pie::number(hidListing.variables.at("vid"))!=9025||pie::number(hidListing.variables.at("pid"))!=32823)){*detail="HID path and exact VID/PID metadata in Watch";return false;}
    auto hidHelp=basic::helpAt({"HID.Devices",QString()},0,6);
    if(!hidHelp.signature.contains("VID As Long = -1")||!hidHelp.signature.contains("PID As Long = -1")){*detail="HID optional filter signature";return false;}
    functions_->clear();loop_->setPlainText("Dim caminhos() As String\nOn Error Resume Next\ncaminhos = HID.Devices(65536)\nDim codigo As Long = Err.Number\n");start();
    auto hidErrorUntil=QDateTime::currentMSecsSinceEpoch()+1500;
    while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<hidErrorUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    auto hidError=engine_->monitor();stop();if(!hidError.variables.count("codigo")||pie::number(hidError.variables.at("codigo"))!=5){*detail="HID filter error recovery and Watch";return false;}
    functions_->clear();loop_->setPlainText("Dim caminhos() As String\nDim caminho As String\nDim count As Long\nDim opened As Boolean\nDim inputBytes As Long\nDim outputBytes As Long\nDim featureBytes As Long\nDim closedCode As Long\nDim buf(3) As Byte\nIf System.Cycle=0 Then\ncaminhos=HID.Devices()\ncount=caminhos.Length\nOn Error Resume Next\nFor Each caminho In caminhos\nIf Not HID.IsOpen Then HID.Open(caminho,\"Metadata\")\nNext caminho\nIf HID.IsOpen Then\nopened=True\ninputBytes=HID.InputReportLength\noutputBytes=HID.OutputReportLength\nfeatureBytes=HID.FeatureReportLength\nHID.Close()\nHID.Read(buf())\nclosedCode=Err.Number\nEndIf\nEndIf\n");start();
    auto hidSessionUntil=QDateTime::currentMSecsSinceEpoch()+3000;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<hidSessionUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(10,&wait,&QEventLoop::quit);wait.exec();}
    auto hidSession=engine_->monitor();stop();if(!hidSession.variables.count("count")||(pie::truth(hidSession.variables.at("opened"))&&pie::number(hidSession.variables.at("closedcode"))!=52)){*detail="HID metadata Open/lengths/Close and closed session error in IDE";return false;}
    auto hidOpenHelp=basic::helpAt({"HID.Open",QString()},0,5);if(!hidOpenHelp.signature.contains("ReadWrite")||!hidOpenHelp.signature.contains("64")){*detail="HID open signature and queue help";return false;}
    loop_->setPlainText("HID.Read(\"buffer\")");start();if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="HID binary buffer type diagnostic";return false;}
    for(const auto& name:QStringList{"HID.GetFeature","HID.SetFeature"}){
        auto help=basic::helpAt({name,QString()},0,6);if(!help.signature.contains("As Byte")||!help.signature.contains("offset As Long = 0")||!help.signature.endsWith("As Long")){*detail="HID Feature signature/help";return false;}
        loop_->setPlainText(name+"(\"buffer\")");start();if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="HID Feature Byte buffer diagnostic";return false;}
    }
    functions_->clear();loop_->setPlainText("Dim buffer(7) As Byte\nDim getCode As Long\nDim setCode As Long\nOn Error Resume Next\nHID.GetFeature(buffer())\ngetCode=Err.Number\nHID.SetFeature(buffer())\nsetCode=Err.Number\n");start();
    auto featureUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<featureUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    auto feature=engine_->monitor();stop();if(!feature.variables.count("getcode")||pie::number(feature.variables.at("getcode"))!=52||pie::number(feature.variables.at("setcode"))!=52){*detail="HID Feature error recovery and Watch";return false;}
    QString dynamicExample=findExample("Arrays_Dinamicos.spie");
    if(!loadProject(dynamicExample)){*detail="dynamic array example load";return false;}
    start();auto dynamicUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<dynamicUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto dynamic=engine_->monitor();stop();
    if(!dynamic.variables.count("quantidade")||pie::number(dynamic.variables.at("quantidade"))!=200||pie::number(dynamic.variables.at("soma"))!=10.5||pie::number(dynamic.variables.at("primeiro"))!=10.5||pie::number(dynamic.variables.at("ultimo"))!=0||dynamic.arrays.at("valores").elements.size()!=200||arrayWatch("ubound(valores)",dynamic)!="199"){*detail="dynamic Dim/ReDim Preserve 100->200, For Each typed iteration and Watch";return false;}
    QString currencyExample=findExample("Currency_Centavos.spie");
    if(!loadProject(currencyExample)){*detail="Currency example load";return false;}
    start();auto currencyUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<currencyUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto currency=engine_->monitor();stop();
    if(!currency.variables.count("restante")||std::get<pie::CurrencyValue>(currency.variables.at("restante")).scaled!=1000||std::get<pie::CurrencyValue>(currency.variables.at("decentavos")).scaled!=1000||pie::number(currency.variables.at("centavos"))!=10||pie::display(currency.variables.at("exibido"))!="0,10"||pie::display(currency.variables.at("generico"))!="0,10"||pie::number(currency.variables.at("tipo"))!=6||pie::display(currency.variables.at("nome"))!="Currency"){*detail="Currency exact 1.00-0.90, cents conversion, Format/Any and concrete type";return false;}
    QString formatExample=findExample("Format_Any.spie");
    if(!loadProject(formatExample)){*detail="Format/Any example load";return false;}
    start();auto formatUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<formatUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto formatted=engine_->monitor();stop();
    if(!formatted.variables.count("dataformatada")||pie::display(formatted.variables.at("dataformatada"))!="31/12/2012 15:05"||pie::display(formatted.variables.at("numeroformatado"))!="1.234,50"||pie::display(formatted.variables.at("inteiroformatado"))!="9.223.372.036.854.775.807,00"||pie::number(formatted.variables.at("tipodata"))!=7||pie::number(formatted.variables.at("tipointeiro"))!=3||pie::display(formatted.variables.at("nomedata"))!="Date"){*detail="Format masks, exact Long and external Any/VarType Select Case dispatch";return false;}
    QString dateExample=findExample("Datas.spie");
    if(!loadProject(dateExample)){*detail="Date example load";return false;}
    start();auto dateUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<dateUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto dates=engine_->monitor();stop();
    if(!dates.variables.count("codigo")||pie::display(dates.variables.at("d"))!="2012-12-12 15:15:15"||pie::display(dates.variables.at("amanha"))!="2012-12-13 15:15:15"||pie::number(dates.variables.at("diferenca"))!=1||pie::number(dates.variables.at("ano"))!=2012||pie::number(dates.variables.at("hora"))!=15||!pie::truth(dates.variables.at("iguais"))||pie::number(dates.variables.at("codigo"))!=5||!std::holds_alternative<pie::DateValue>(dates.variables.at("atual"))){*detail="DateTime explicit orders, strict invalid calendar, components, Now and Date arithmetic/Watch";return false;}
    auto dateHelp=basic::helpAt({"DateTime",QString()},0,2);if(dateHelp.signature!="DateTime(texto As String, ordem As Long) As Date"){*detail="DateTime contextual signature";return false;}
    QString numericExample=findExample("Conversoes_Texto.spie");
    if(!loadProject(numericExample)){*detail="numeric text example load";return false;}
    start();auto numericUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<numericUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto numeric=engine_->monitor();stop();
    if(!numeric.variables.count("codigo")||pie::number(numeric.variables.at("puro"))!=-123.45||std::get<int64_t>(numeric.variables.at("preciso"))!=9007199254740993LL||pie::number(numeric.variables.at("inteiro"))!=-123||pie::number(numeric.variables.at("extraido"))!=5.66||pie::number(numeric.variables.at("brasileiro"))!=1234.56||pie::number(numeric.variables.at("internacional"))!=1234.56||pie::number(numeric.variables.at("cientifico"))!=-125||pie::number(numeric.variables.at("primeiro"))!=12||pie::number(numeric.variables.at("ausente"))!=0||pie::number(numeric.variables.at("codigo"))!=13||pie::display(numeric.variables.at("texto"))!="R$ 5,66"){*detail="strict String casts, exact Long, first-number Val/grouping/scientific, no-number zero and error recovery";return false;}
    auto valHelp=basic::helpAt({"Val",QString()},0,1);if(valHelp.signature!="Val(texto As String) As Double"||arrayWatch("val(texto)",numeric)==text(numeric.variables.at("extraido"))){*detail="Val help and Watch does not execute functions";return false;}
    for(const auto& example:QStringList{"Regex_Instancias.spie","String_Escrita.spie"}){
        QString path=findExample(example);
        if(!loadProject(path)){*detail="Regex/String write example load: "+example;return false;}
        start();auto until=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<until){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
        refresh();auto monitor=engine_->monitor();stop();const auto& values=monitor.variables;
        if(example.startsWith("Regex")){
            if(!values.count("segundo")||pie::display(values.at("primeiro"))!="12"||pie::display(values.at("segundo"))!="34"||pie::display(values.at("outrafonte"))!="7"||pie::display(values.at("fontepadrao"))!="9"||pie::display(values.at("fonteb.value"))!="7"||!arrayWatch("fontea.search(1)",monitor).isNull()){
                QStringList seen;
                for(const auto* field:{"primeiro","segundo","outrafonte","fontepadrao","fonteb.value"})if(auto value=values.find(field);value!=values.end())seen<<QString::fromLatin1(field)+"="+text(value->second);
                *detail=QString("Regex As New independent instances/results and pure Watch: cycles=%1, failure=%2, values=[%3]").arg(monitor.cycles).arg(monitor.failureMessage,seen.join(", "));
                return false;
            }
            auto namedSources=sources();namedSources[0]="Dim Busca As New Regex\nBusca.Search";
            auto namedRegexHelp=basic::helpAt(namedSources,0,30);if(!namedRegexHelp.signature.contains("Search(")||!namedRegexHelp.signature.contains("As Boolean")){*detail="named Regex contextual help";return false;}
        }else if(!values.count("codigo")||pie::display(values.at("copia"))!="ABCD"||pie::number(values.at("tamanho"))!=4||pie::number(values.at("bytes"))!=8||!pie::truth(values.at("nulo"))||pie::number(values.at("codigo"))!=5||arrayWatch("texto(1)",monitor)!="Z"||arrayWatch("texto(2)",monitor)!="x"){*detail="String indexed write/COW/ByRef/NUL, lengths, recovery and indexed Watch";return false;}
    }
    functions_->clear();loop_->setPlainText("Dim Texto As String=\"AB\"\nTexto(1)=\"XY\"\n");start();if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"){*detail="String indexed literal length compile diagnostic";return false;}
    QString splitExample=findExample("Split_Fontes.spie");
    if(!loadProject(splitExample)){*detail="Split instance example load";return false;}
    start();auto splitUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<splitUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto split=engine_->monitor();stop();
    if(!split.variables.count("camposlidos")||pie::number(split.variables.at("camposlidos"))!=5||pie::display(split.variables.at("fontepadrao"))!="fonte"||pie::display(split.variables.at("primeiro"))!="a;b"||pie::display(split.variables.at("linhadireta"))!="c;;"||pie::display(split.variables.at("linhadepoistoken"))!="a;b"||pie::display(split.variables.at("split.delimiter"))!=" "||pie::number(split.variables.at("split.compare"))!=0||pie::truth(split.variables.at("linhas.success"))){*detail="Split default/new objects, nested tokens, independent direct access and snapshots";return false;}
    auto splitHelp=basic::helpAt({"Dim Campos As New Split\nCampos.Token",QString()},0,32);if(splitHelp.signature!="Campos.Token(indice As Long) As String"){*detail="Split instance contextual help";return false;}
    QString regexExample=findExample("Regex_Busca.spie");
    if(!loadProject(regexExample)){*detail="Regex example load";return false;}
    start();auto regexUntil=QDateTime::currentMSecsSinceEpoch()+1500;while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<regexUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto regex=engine_->monitor();stop();
    if(!regex.variables.count("quantidade")||pie::number(regex.variables.at("quantidade"))!=3||pie::number(regex.variables.at("primeiroindice"))!=7||pie::display(regex.variables.at("ultimovalor"))!="8.2"||pie::number(regex.variables.at("ultimotamanho"))!=3||!pie::truth(regex.variables.at("valido"))||pie::truth(regex.variables.at("regex.success"))||pie::number(regex.variables.at("regex.index"))!=0||!arrayWatch("regex.search(1)",regex).isNull()){*detail="Regex Matches/Search loop, base-1 result snapshots and pure Watch";return false;}
    auto regexSources=sources();regexSources[0]="Regex.Search";
    auto regexSearchHelp=basic::helpAt(regexSources,0,8);if(!regexSearchHelp.signature.contains("Search(")||!regexSearchHelp.signature.contains("As Boolean")){*detail="Regex contextual signature";return false;}
    functions_->clear();loop_->setPlainText("Regex.Mode = 1");start();if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"){*detail="Regex has no Mode diagnostic";return false;}
    loop_->setPlainText("Regex.Text = 1");start();if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="13"){*detail="Regex Text type diagnostic";return false;}
    QString serialExample=findExample("Serial_Portas.spie");
    if(!loadProject(serialExample)){*detail="serial enumeration example load";return false;}
    start();auto serialUntil=QDateTime::currentMSecsSinceEpoch()+2500;
    while(engine_->running()&&engine_->monitor().cycles==0&&QDateTime::currentMSecsSinceEpoch()<serialUntil){QCoreApplication::processEvents();QEventLoop wait;QTimer::singleShot(10,&wait,&QEventLoop::quit);wait.exec();}
    refresh();auto serial=engine_->monitor();stop();
    if(!serial.variables.count("quantidade")||pie::number(serial.variables.at("quantidade"))<0||errors_->rowCount()!=0){*detail="generic COM enumeration example and Watch";return false;}
    auto serialHelp=basic::helpAt({"Dim Com As New Serial\nCom.Open",QString()},0,27);
    if(serialHelp.signature!="Com.Open(Optional porta As String, Optional baud As Long)"){*detail="serial configuration contextual signature";return false;}
    functions_->clear();loop_->setPlainText("On Error Resume Next\nDim texto As String = Serial.ReadText()\nDim codigo As Long = Err.Number\n");start();
    QEventLoop serialErrorWait;QTimer::singleShot(80,&serialErrorWait,&QEventLoop::quit);serialErrorWait.exec();auto serialError=engine_->monitor();stop();
    if(!serialError.variables.count("codigo")||pie::number(serialError.variables.at("codigo"))!=52){*detail="serial closed-port error recovery and Watch";return false;}
    QString declareExample=findExample("Declare_DLL.spie");
    if(!loadProject(declareExample)){*detail="Declare example load";return false;}
    start();QEventLoop declareWait;QTimer::singleShot(180,&declareWait,&QEventLoop::quit);declareWait.exec();refresh();auto foreign=engine_->monitor();stop();
    const auto& dll=foreign.variables;
    if(!dll.count("nomeunicode")||pie::display(dll.at("nomeunicode")).empty()||pie::number(dll.at("sucessow"))!=1||pie::number(dll.at("nomereservado"))!=63||pie::number(dll.at("bytesreservados"))!=518||pie::number(dll.at("processo"))<=0||!QString::fromUtf8(pie::display(dll.at("caminho"))).endsWith("ScriptPIE.exe",Qt::CaseInsensitive)||pie::number(dll.at("erronativo"))!=-2147483647||pie::number(dll.at("erroconsultado"))!=-2147483647||pie::number(dll.at("err.lastdllerror"))!=-2147483647){*detail="Shift F8 over / Ctrl F8 out with depth and release guards; release-only F5 toggle, separate F8 step, F12 stop, hold/repeat cancellation; debugger F5/F8/F9/F12, first/next cycle, routine locals, Shift+F2, Ctrl+T, Ctrl+F/F3 and breakpoint persistence; Declare Win32 example: Unicode direct storage/header, native signed bits, LastDllError and Watch";return false;}
    bool pathWatch=false;
    for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="Caminho"){
        auto value=watch_->item(row,1);auto expected=QString::fromUtf8(pie::display(dll.at("caminho")));
        pathWatch=value->text()==expected&&value->toolTip()==expected;
    }
    int watchWidth=watch_->viewport()->width();
    if(!pathWatch||watch_->columnWidth(0)<watchWidth/3||watch_->columnWidth(1)>watchWidth*2/3||watch_->columnWidth(0)+watch_->columnWidth(1)>watchWidth+1){*detail="long native String Watch preserves names, fits viewport and retains full value/tooltip";return false;}
    bool nativeWatch=false;for(int row=0;row<watch_->rowCount();++row)if(watch_->item(row,0)->text()=="Err.LastDllError")nativeWatch=watch_->item(row,1)->text()=="-2147483647";
    if(!nativeWatch){*detail="LastDllError Watch snapshot";return false;}
    functions_->setPlainText("Declare Sub Bad Lib \"kernel32.dll\" (ByVal p As Any)\n");loop_->setPlainText("// invalid Any\n");start();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="5"||errors_->item(0,1)->data(Qt::UserRole+1).toInt()!=1){*detail="ByVal Any rejected in declarations tab";return false;}
    functions_->setPlainText("Declare Sub Missing Lib \"ScriptPIE_missing_entry_foo.dll\" ()\n");loop_->setPlainText("On Error Resume Next\nMissing()\nDim code As Long = Err.Number\nDim nativeCode As Long = Err.LastDllError\n");start();QEventLoop loadWait;QTimer::singleShot(80,&loadWait,&QEventLoop::quit);loadWait.exec();auto nativeError=engine_->monitor();stop();
    if(!nativeError.variables.count("code")||pie::number(nativeError.variables.at("code"))!=5||pie::number(nativeError.variables.at("nativecode"))==0){*detail="DLL loader errors participate in On Error";return false;}
    loop_->setBreakpoints({});functions_->setBreakpoints({});functions_->setPlainText("Function F(ByVal n As Long) As Long\nDim local As Long\nlocal = n + 1\nReturn local\nEnd Function\n");loop_->setPlainText("Static n As Long\nStatic value As Long\nn++\nvalue = F(n)\n");
    auto executionKey=[this](int code,QEvent::Type type,bool repeat=false,Qt::KeyboardModifiers modifiers=Qt::NoModifier){QKeyEvent event(type,code,modifiers,QString(),repeat,1);QCoreApplication::sendEvent(currentEditor(),&event);};
    auto activate=[&](const QString& key){
        if(key=="F5"||key=="F8"||key=="F12"||key=="Shift+F8"||key=="Ctrl+F8"){activateWindow();currentEditor()->setFocus();QCoreApplication::processEvents();int code=key=="F5"?Qt::Key_F5:key=="F12"?Qt::Key_F12:Qt::Key_F8;Qt::KeyboardModifiers modifiers=key=="Shift+F8"?Qt::ShiftModifier:key=="Ctrl+F8"?Qt::ControlModifier:Qt::NoModifier;executionKey(code,QEvent::KeyPress,false,modifiers);executionKey(code,QEvent::KeyRelease,false,modifiers);return true;}
        for(auto shortcut:findChildren<QShortcut*>())if(shortcut->key()==QKeySequence(key)){QMetaObject::invokeMethod(shortcut,"activated",Qt::DirectConnection);return true;}
        for(auto action:findChildren<QAction*>())if(action->shortcut()==QKeySequence(key)){action->trigger();return true;}
        return false;
    };
    auto pausedAt=[&](int document,int line,uint64_t cycle){auto until=QDateTime::currentMSecsSinceEpoch()+2000;while(QDateTime::currentMSecsSinceEpoch()<until){QCoreApplication::processEvents();auto monitor=engine_->monitor();auto editor=editorForDocument(document);if(engine_->paused()&&monitor.paused&&monitor.point.at.document==document&&monitor.point.at.line==line&&monitor.point.cycle==cycle&&currentEditor()==editor&&(line==0||editor->executionLine()==line)&&state_->text().contains("Pausado"))return true;QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}return false;};
    if(!activate("F8")||!pausedAt(0,3,0)||pie::number(engine_->monitor().variables.at("n"))!=0){*detail="F8 starts before the first cycle instruction";stop();return false;}
    stop();
    initialization_->setPlainText("Public Total As Long = 10\nDim Temporario As Long = 7\nTotal = Total + Temporario\n");
    loop_->setPlainText("Total++\n");functions_->clear();
    if(!activate("F8")||!pausedAt(2,1,0)||engine_->monitor().variables.count("total")||!engine_->monitor().point.initializing){*detail="F8 stops before startup initializer";stop();return false;}
    if(!activate("F8")||!pausedAt(2,2,0)||pie::number(engine_->monitor().variables.at("total"))!=10){*detail="F8 steps across startup initializer";stop();return false;}
    cycle_->click();if(!pausedAt(0,1,0)||pie::number(engine_->monitor().variables.at("total"))!=17||engine_->monitor().variables.count("temporario")){*detail="startup finishes before first cycle, its locals are released";stop();return false;}
    stop();initialization_->clear();
    functions_->setPlainText("Function F(ByVal n As Long) As Long\nDim local As Long\nlocal = n + 1\nReturn local\nEnd Function\n");loop_->setPlainText("Static n As Long\nStatic value As Long\nn++\nvalue = F(n)\n");
    start(pie::DebugControl::Mode::Cycle);
    if(!pausedAt(0,3,1)||loop_->executionLine()!=3||!loop_->isReadOnly()||!run_->isEnabled()||pie::number(engine_->monitor().variables.at("n"))!=1){*detail="one cycle bootstrap, declaration exclusion and paused UI";stop();return false;}
    auto nHelp=basic::helpAt(sources(),0,loop_->toPlainText().indexOf("n++"));
    if(!assistanceHelp(nHelp,false).contains("Valor na pausa:</b> 1")){*detail="paused variable tooltip snapshot";stop();return false;}
    if(assistanceHelp(basic::helpAt(sources(),1,functions_->toPlainText().indexOf("n As Long")),false).contains("Valor na pausa:")){*detail="inactive local does not borrow a global value";stop();return false;}
    if(!activate("F8")||!pausedAt(0,4,1)||pie::number(engine_->monitor().variables.at("n"))!=2){*detail="F8 one line";stop();return false;}
    if(!activate("F8")||!pausedAt(1,3,1)||functions_->executionLine()!=3||!engine_->monitor().variables.count("local")){*detail="F8 routine entry and locals";stop();return false;}
    if(!assistanceHelp(basic::helpAt(sources(),1,functions_->toPlainText().indexOf("n As Long")),false).contains("Valor na pausa:</b> 2")){*detail="paused parameter tooltip active scope";stop();return false;}
    editors_->setCurrentWidget(loop_);auto declarationCursor=loop_->textCursor();declarationCursor.setPosition(loop_->toPlainText().indexOf("F(n)"));loop_->setTextCursor(declarationCursor);
    if(!activate("Shift+F2")||currentEditor()!=functions_||functions_->textCursor().blockNumber()!=0){*detail="Shift+F2 declaration navigation";stop();return false;}
    if(!activate("F8")||!pausedAt(1,4,1)){*detail="F8 follows execution rather than navigation caret";stop();return false;}
    cycle_->click();if(!pausedAt(0,3,2)){*detail="one-cycle toolbar action";stop();return false;}
    auto breakpointCursor=loop_->textCursor();breakpointCursor.setPosition(loop_->document()->findBlockByNumber(3).position());loop_->setTextCursor(breakpointCursor);editors_->setCurrentWidget(loop_);
    if(!activate("F9")||loop_->breakpoints()!=QList<int>{4}||!activate("F5")||!pausedAt(0,4,2)){*detail="F9 breakpoint and F5 continue";stop();return false;}
    selectEditor(functions_);if(!activate("Ctrl+F")||findBar_->isHidden()){*detail="Ctrl+F search bar";stop();return false;}findQuery_->setText("local");
    if(!activate("F3")||functions_->textCursor().selectedText().compare("local",Qt::CaseInsensitive)){*detail="F3 find next";stop();return false;}
    if(!activate("F12")||engine_->running()||loop_->isReadOnly()||loop_->executionLine()!=-1||functions_->executionLine()!=-1){*detail="F12 release stop and execution highlight cleanup";return false;}
    if(assistanceHelp(nHelp,false).contains("Valor na pausa:")){*detail="stopped editor hides runtime values";return false;}
    QString breakpointProject=temp.path()+"/breakpoints.spie";if(!saveProject(breakpointProject,false)||!loadProject(breakpointProject)||loop_->breakpoints()!=QList<int>{4}){*detail="breakpoint project persistence";return false;}
    loop_->setBreakpoints({});functions_->setBreakpoints({});findBar_->hide();functions_->setPlainText("");loop_->setPlainText("if true then\ndim x as long\nx++\nendif");editors_->setCurrentWidget(loop_);
    if(!activate("Ctrl+T")||loop_->toPlainText()!="If True Then\n    Dim x As Long\n    x++\nEndIf"){*detail="Ctrl+T indentation shortcut";return false;}
    functions_->setPlainText("Function F(ByVal value As Long) As Long\nDim local As Long\nlocal = G(value)\nReturn local + 10\nEnd Function\nFunction G(ByVal value As Long) As Long\nvalue++\nReturn value\nEnd Function\n");
    loop_->setPlainText("Static n As Long\nStatic x As Long\nn++\nx = F(n) * 10\nx++\n");
    start(pie::DebugControl::Mode::Cycle);
    if(!pausedAt(0,3,1)||!activate("Shift+F8")||!pausedAt(0,4,1)){*detail="Shift F8 over ordinary instruction";stop();return false;}
    auto beforeOver=engine_->monitor();executionKey(Qt::Key_F8,QEvent::KeyPress,false,Qt::ShiftModifier);
    for(int i=0;i<4;++i){executionKey(Qt::Key_F8,QEvent::KeyRelease,true,Qt::ShiftModifier);executionKey(Qt::Key_F8,QEvent::KeyPress,true,Qt::ShiftModifier);}
    if(engine_->monitor().point.sequence!=beforeOver.point.sequence){*detail="held Shift F8 does not advance";stop();return false;}
    executionKey(Qt::Key_F8,QEvent::KeyRelease,false,Qt::ShiftModifier);
    if(!pausedAt(0,5,1)||engine_->monitor().point.depth!=0||pie::number(engine_->monitor().variables.at("x"))!=130){*detail="Shift F8 skips nested calls and stops at caller";stop();return false;}
    auto beforeOut=engine_->monitor().point.sequence;activate("Ctrl+F8");if(!engine_->paused()||engine_->monitor().point.sequence!=beforeOut){*detail="Ctrl F8 does not leave main loop";stop();return false;}
    cycle_->click();if(!pausedAt(0,3,2)||!activate("F8")||!pausedAt(0,4,2)||!activate("F8")||!pausedAt(1,3,2)||!activate("F8")||!pausedAt(1,7,2)){*detail="F8 enters nested call before step out";stop();return false;}
    if(!activate("Ctrl+F8")||!pausedAt(1,4,2)||engine_->monitor().point.depth!=1||functions_->executionLine()!=4){*detail="Ctrl F8 returns to immediate caller routine";stop();return false;}
    if(!activate("Ctrl+F8")||!pausedAt(0,5,2)||engine_->monitor().point.depth!=0||loop_->executionLine()!=5||pie::number(engine_->monitor().variables.at("x"))!=140){*detail="Ctrl F8 completes caller and selects next main instruction";stop();return false;}
    activate("F12");
    functions_->clear();loop_->setPlainText("Static total As Long\ntotal++\n");
    executionKey(Qt::Key_F5,QEvent::KeyPress);
    for(int i=0;i<4;++i){executionKey(Qt::Key_F5,QEvent::KeyRelease,true);executionKey(Qt::Key_F5,QEvent::KeyPress,true);}
    if(engine_->running()){*detail="F5 press/auto-repeat must not start";return false;}
    executionKey(Qt::Key_F5,QEvent::KeyRelease);
    if(!engine_->running()||run_->text()!="Pausar (F5)"||!run_->isEnabled()||step_->isEnabled()){*detail="F5 release starts and changes Run to Pause";stop();return false;}
    if(assistanceHelp(basic::helpAt(sources(),0,loop_->toPlainText().indexOf("total++")),false).contains("Valor na pausa:")){*detail="running editor hides runtime values";stop();return false;}
    executionKey(Qt::Key_F8,QEvent::KeyPress);executionKey(Qt::Key_F8,QEvent::KeyRelease);
    executionKey(Qt::Key_F5,QEvent::KeyPress);
    for(int i=0;i<4;++i){executionKey(Qt::Key_F5,QEvent::KeyRelease,true);executionKey(Qt::Key_F5,QEvent::KeyPress,true);}
    QEventLoop runningWait;QTimer::singleShot(60,&runningWait,&QEventLoop::quit);runningWait.exec();
    if(engine_->paused()||engine_->monitor().cycles<2){*detail="F8 does not pause; held F5 does not toggle";stop();return false;}
    executionKey(Qt::Key_F5,QEvent::KeyRelease);
    auto waitPause=[&](uint64_t previous){auto until=QDateTime::currentMSecsSinceEpoch()+2000;while(QDateTime::currentMSecsSinceEpoch()<until){QCoreApplication::processEvents();auto m=engine_->monitor();if(engine_->paused()&&m.paused&&m.point.sequence>previous)return true;QEventLoop wait;QTimer::singleShot(5,&wait,&QEventLoop::quit);wait.exec();}return false;};
    if(!waitPause(0)||run_->text()!="Continuar (F5)"||!step_->isEnabled()){*detail="F5 release pauses and enables separate Step";stop();return false;}
    auto pausedTotal=engine_->monitor();executionKey(Qt::Key_F5,QEvent::KeyRelease);
    if(!engine_->paused()){*detail="orphan F5 release cannot continue";stop();return false;}
    executionKey(Qt::Key_F8,QEvent::KeyPress);
    for(int i=0;i<4;++i){executionKey(Qt::Key_F8,QEvent::KeyRelease,true);executionKey(Qt::Key_F8,QEvent::KeyPress,true);}
    if(engine_->monitor().point.sequence!=pausedTotal.point.sequence){*detail="held F8 must not advance";stop();return false;}
    executionKey(Qt::Key_F8,QEvent::KeyRelease);
    if(!waitPause(pausedTotal.point.sequence)||pie::number(engine_->monitor().variables.at("total"))!=pie::number(pausedTotal.variables.at("total"))+1){*detail="F8 release advances exactly one instruction";stop();return false;}
    activate("F5");QEventLoop resumedWait;QTimer::singleShot(30,&resumedWait,&QEventLoop::quit);resumedWait.exec();
    if(engine_->paused()||run_->text()!="Pausar (F5)"){*detail="F5 release continues without restarting runtime";stop();return false;}
    executionKey(Qt::Key_F6,QEvent::KeyPress);executionKey(Qt::Key_F6,QEvent::KeyRelease);
    executionKey(Qt::Key_F12,QEvent::KeyPress);executionKey(Qt::Key_F12,QEvent::KeyRelease,true);
    if(!engine_->running()){*detail="F6 and F12 press do not stop";return false;}
    executionKey(Qt::Key_F12,QEvent::KeyRelease);
    if(engine_->running()||run_->text()!="Executar (F5)"||stop_->isEnabled()){*detail="F12 release stops and restores Execute";stop();return false;}
    auto* refBrowser=ensureReferenceBrowser();
    refBrowser->refreshAll();
    if(refBrowser->libraryCount()<2||refBrowser->classCount()<40||refBrowser->docCount()<20){*detail="ReferenceBrowser catalog/docs population";return false;}
    if(!refBrowser->selectSymbol("Clipboard.GetFormat")||!refBrowser->currentDetailPlainText().contains("GetFormat")){*detail="ReferenceBrowser built-in object member lookup";return false;}
    if(!refBrowser->selectSymbol("Regex.Search")||!refBrowser->currentDetailPlainText().contains("Search")){*detail="ReferenceBrowser SPX library lookup";return false;}
    if(QFileInfo::exists(QDir(libraryDirectory()).filePath("Speech.spx"))&&(!refBrowser->selectSymbol("Speech.Say")||!refBrowser->currentDetailPlainText().contains("Say"))){*detail="ReferenceBrowser Speech SPX lookup";return false;}
    if(!refBrowser->selectSymbol("Map")||!refBrowser->currentDetailPlainText().contains("Map")){*detail="ReferenceBrowser global function lookup";return false;}
    refBrowser->close();
    refresh();auto finalPerformance=engine_->monitor().performance;
    if(performance_->rowCount()!=15||performance_->item(10,1)->text().toULongLong()!=finalPerformance.samples){*detail="performance UI reflects completed run";return false;}
    functions_->clear();loop_->setPlainText("Dim n As Long\nDebug.Print(\"ação😀é\"): n = 1 / 0\n");start();QEventLoop unicodeWait;QTimer::singleShot(120,&unicodeWait,&QEventLoop::quit);unicodeWait.exec();
    auto physical=loop_->document()->findBlockByNumber(1).text();int offset=physical.indexOf('/'),visual=basic::displayColumn(physical,offset);
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,0)->text()!="Loop"||errors_->item(0,1)->text()!="2"||errors_->item(0,2)->text()!=QString::number(visual)||errors_->item(0,3)->text()!="11"||loop_->textCursor().positionInBlock()!=offset){*detail="Unicode diagnostic table source/visual column and caret";return false;}
    errors_->cellClicked(0,2);if(loop_->textCursor().positionInBlock()!=offset||!position_->text().contains("Col "+QString::number(visual)+"  │")){*detail="Unicode error navigation and footer column agree";return false;}
    QString unchanged=loop_->toPlainText();int watchRows=watch_->rowCount(),selectedRate=fps_->currentData().toInt();
    QString invalidProject=temp.path()+"/future.spie";QFile invalid(invalidProject);if(!invalid.open(QIODevice::WriteOnly)){*detail="invalid project fixture";return false;}invalid.write("{\"format\":\"ScriptPIE\",\"version\":2,\"loop\":\"changed\",\"functions\":\"\"}");invalid.close();
    if(loadProject(invalidProject)||loop_->toPlainText()!=unchanged||watch_->rowCount()!=watchRows||fps_->currentData().toInt()!=selectedRate){*detail="unsupported project cannot partially replace the current session";return false;}
    functions_->setPlainText("// fatal budget\n");loop_->setPlainText("On Error Resume Next\nDo : Loop\n");start();QEventLoop fatalWait;QTimer::singleShot(150,&fatalWait,&QEventLoop::quit);fatalWait.exec();
    if(engine_->running()||errors_->rowCount()!=1||errors_->item(0,3)->text()!="1001"||errors_->item(0,1)->text()!="2"){*detail="fatal error code/budget bypasses handler";return false;}
    *detail="Dynamic arrays/ReDim Preserve/typed For Each and descriptor/Watch; Currency scaled64 exact cents/Format/Any; Format date/numeric masks and external Any/VarType dispatch/exact Long; Date special Double/OLE, DateTime explicit orders/strict Gregorian calendar, Now/components/arithmetic/Watch; Strict String numeric casts/exact Long and first-number Val/currency/grouping/scientific/zero/recovery; Regex As New independent instances and String indexed writes/COW/ByRef/NUL/validation/Watch; Split default/As New instances, nested sources and Token(N) independent of cursor; Regex Voodoo Matches/Search example, cursor/results/Watch/help and no Mode; String X(I) NUL loop, base-1 units, Len/LenB Watch and no String dot properties; HID Feature Get/Set help, Byte diagnostics and error recovery; HID session metadata Open/lengths/Close, error 52, binary buffer diagnostic and help; Hex/binary literals, exact 64-bit values, grouped current-line formatting on F5, Watch and numeric diagnostics; HID optional VID/PID filters, collection paths/metadata example, Watch, help and error 5 recovery; Generic serial enumeration example, metadata Watch, configuration help and error 52 recovery; Shift F8 over / Ctrl F8 out with depth and release guards; release-only F5 toggle, separate F8 step, F12 stop, hold/repeat cancellation; debugger F5/F8/F9/F12, first/next cycle, routine locals, Shift+F2, Ctrl+T, Ctrl+F/F3 and breakpoint persistence; Declare Win32 ACP/UTF-16 buffers, signed DWORD/pointers, LastDllError Watch and loader/Any errors; packed Type/Short/Integer32/Long64, nested fields, golden endian bytes and Watch; history filters example/channels, script FPS=100, DeltaTimer ms, Watch and errors 5/13; mathematics example/Round/Map/angles and errors 5/6/13; project UTF-8 roundtrip; temporal example/Every/clocks/Watch and property-reference errors; unlimited 1 ms floor; BASIC String functions/example, NLS, ANSI Watch and error 5 recovery/diagnostics; typed operators/casts/fixed widths example, Watch and errors 13/11; all snippets incl On Error with unique labels; errors/labels example, propagation/Resume/Err Watch, fatal code 1001; Select outputs/release; control-flow and Const/array examples; ByRef/ByVal arrays, Static, indexed Watch/metadata/ANSI; immutable Const/bounds diagnostics; ByRef/Optional calls; Static cycles; FPS 30/60/90/120 measured: "+frequencies.join("/")+"; main/routine errors stop at exact tab/line; colon column/navigation; ANSI display/lengths and ANSI unrepresentable literal";return true;
}
