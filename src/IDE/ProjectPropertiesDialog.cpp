#include "MainWindow.h"
#include "ProjectFile.h"
#include "Platform.Windows/WindowsProjectHash.h"

#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSet>
#include <QSignalBlocker>
#include <QUrl>
#include <algorithm>

namespace {
using pie::DependencyKind;

QJsonObject withFingerprint(QJsonObject object, const pie::FileFingerprint& fingerprint) {
    object["size"]=qint64(fingerprint.size);
    object["modified"]=QString::fromStdString(fingerprint.modified);
    object["sha256"]=QString::fromStdString(fingerprint.sha256);
    return object;
}

QString dependencyKey(const QString& name) {
    return QString::fromStdString(pie::lower(name.toStdString()));
}

struct Entry {
    QString name;
    DependencyKind kind;
    bool inGlobal;
};

struct Details {
    QString path, description, symbols, error;
    pie::ResourceOrigin origin=pie::ResourceOrigin::Global;
    pie::ProjectResources resolved;
};

Details inspect(const Entry& entry, const pie::ProjectPaths& paths) {
    Details details;
    const auto name=entry.name.toStdString();
    const bool library=entry.kind==DependencyKind::Library;
    const auto resource=library?pie::resolveLibraryManifest(name,paths):pie::resolveIncludeFile(name,paths);
    if(!resource){
        details.error="Ausente";
        return details;
    }
    details.path=QString::fromUtf8(resource->path);
    details.origin=resource->origin;
    try{
        pie::IncludePlan plan;
        auto& items=library?plan.libraries:plan.active;
        items.emplace_back(name,pie::Location{0,0,pie::ProjectDependencyDocument});
        details.resolved=pie::resolveProjectResources(plan,paths);
        QFile file(details.path);
        if(file.open(QIODevice::ReadOnly)){
            const auto text=QString::fromUtf8(file.read(16384));
            static const QRegularExpression description(R"(^\s*//[ \t]*([^\r\n]+))",QRegularExpression::MultilineOption);
            static const QRegularExpression symbols(R"(^[ \t]*(?:Public[ \t]+)?(?:Object|Module|Class|Function|Sub|Enum)[ \t]+([A-Za-z_]\w*))",
                                                    QRegularExpression::MultilineOption|QRegularExpression::CaseInsensitiveOption);
            details.description=description.match(text).captured(1).trimmed();
            QStringList names;
            auto matches=symbols.globalMatch(text);
            while(matches.hasNext())names.append(matches.next().captured(1));
            names.removeDuplicates();
            details.symbols=names.join(", ");
        }
    }catch(const pie::Error& error){
        details.error=QString::fromUtf8(error.what());
    }
    return details;
}

class ProjectPropertiesDialog final : public QDialog {
public:
    ProjectPropertiesDialog(QWidget* parent,QJsonObject properties,const QString& defaultName,pie::ProjectPaths paths,
                            const QString& initialization,QString code)
        :QDialog(parent),properties_(std::move(properties)),paths_(std::move(paths)),
         selected_(properties_["dependencies"].toArray()),code_(std::move(code)){
        setObjectName("projectPropertiesDialog");
        setWindowTitle("Propriedades do Projeto");
        resize(880,580);
        auto* layout=new QVBoxLayout(this);
        auto* tabs=new QTabWidget;
        layout->addWidget(tabs);
        auto* general=new QWidget;
        auto* generalForm=new QFormLayout(general);
        const auto fallback=defaultName.toUcs4().mid(0,80);
        const std::u32string defaultTitle(fallback.constBegin(),fallback.constEnd());
        name_=new QLineEdit(properties_["name"].toString(QString::fromUcs4(defaultTitle.data(),qsizetype(defaultTitle.size()))));
        name_->setObjectName("projectName");
        role_=new QLineEdit(properties_["role"].toString());
        description_=new QPlainTextEdit(properties_["description"].toString());
        generalForm->addRow("Nome do projeto:",name_);
        generalForm->addRow("Função:",role_);
        generalForm->addRow("Descrição:",description_);
        tabs->addTab(general,"Geral");

        auto* dependenciesTab=new QWidget;
        auto* dependenciesLayout=new QVBoxLayout(dependenciesTab);
        auto* filterRow=new QHBoxLayout;
        auto* filter=new QLineEdit;
        filter->setPlaceholderText("Filtrar dependências…");
        filterRow->addWidget(filter,1);
        auto* refresh=new QPushButton("Atualizar lista");
        filterRow->addWidget(refresh);
        dependenciesLayout->addLayout(filterRow);
        tree_=new QTreeWidget;
        tree_->setObjectName("projectDependencies");
        tree_->setHeaderLabels({"Nome","Tipo","Descrição","Objetos/rotinas","Status"});
        tree_->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        tree_->header()->setSectionResizeMode(4,QHeaderView::Stretch);
        tree_->setColumnWidth(1,55);
        tree_->setColumnWidth(2,160);
        tree_->setColumnWidth(3,165);
        dependenciesLayout->addWidget(tree_,1);

        auto* actions=new QHBoxLayout;
        auto* openFolder=new QPushButton("Abrir pasta");
        auto* openFile=new QPushButton("Abrir arquivo");
        acceptVersion_=new QPushButton("Aceitar versão atual");
        auto* detect=new QPushButton("Detectar usadas");
        for(auto* button:{openFolder,openFile,acceptVersion_,detect})actions->addWidget(button);
        actions->addStretch();
        dependenciesLayout->addLayout(actions);
        suggestions_=new QLabel;
        suggestions_->setTextFormat(Qt::PlainText);
        suggestions_->setWordWrap(true);
        dependenciesLayout->addWidget(suggestions_);
        auto* directives=new QPlainTextEdit;
        directives->setReadOnly(true);
        directives->setMaximumHeight(75);
        try{
            const auto plan=pie::prepareIncludes(initialization.toStdString());
            QStringList names;
            for(const auto& [name,at]:plan.libraries)names<<"#Library "+QString::fromStdString(name);
            for(const auto& [name,at]:plan.active)names<<"#Include "+QString::fromStdString(name);
            directives->setPlainText(names.isEmpty()?"Nenhuma diretiva ativa.":names.join('\n'));
        }catch(const pie::Error& error){
            directives->setPlainText(QString::fromUtf8(error.what()));
        }
        dependenciesLayout->addWidget(new QLabel("Já declaradas por diretivas ativas na Inicialização:"));
        dependenciesLayout->addWidget(directives);
        tabs->addTab(dependenciesTab,"Dependências");

        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        connect(buttons,&QDialogButtonBox::accepted,this,[this]{
            auto updated=properties_;
            updated["name"]=name_->text().trimmed();
            updated["role"]=role_->text();
            updated["description"]=description_->toPlainText();
            if(!selected_.isEmpty()||updated.contains("dependencies"))updated["dependencies"]=selected_;
            std::vector<pie::ProjectDependency> checked;
            QString error;
            if(!basic::decodeProjectProperties(updated,checked,error)){
                QMessageBox::warning(this,"Propriedades do Projeto",error);
                return;
            }
            properties_=std::move(updated);
            accept();
        });
        connect(refresh,&QPushButton::clicked,this,[this,filter]{rebuild();applyFilter(filter->text());});
        connect(filter,&QLineEdit::textChanged,this,[this](const QString& text){applyFilter(text);});
        connect(tree_,&QTreeWidget::currentItemChanged,this,[this,openFile]{
            auto* selected=tree_->currentItem();
            openFile->setEnabled(selected&&!selected->data(0,Qt::UserRole+1).toString().isEmpty());
            updateVersionButton();
        });
        connect(tree_,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem* item,int column){
            if(column!=0||!item->parent())return;
            const auto& entry=entries_.at(item->data(0,Qt::UserRole).toInt());
            const int index=selectedIndex(entry.name);
            if(item->checkState(0)==Qt::Checked)capture(entry,index);
            else if(index>=0)selected_.removeAt(index);
            QSignalBlocker blocker(tree_);
            populate(item,entry);
            updateVersionButton();
        });
        connect(acceptVersion_,&QPushButton::clicked,this,[this]{
            auto* item=tree_->currentItem();
            if(!item||!item->parent())return;
            const auto& entry=entries_.at(item->data(0,Qt::UserRole).toInt());
            const int index=selectedIndex(entry.name);
            if(index>=0)capture(entry,index);
            QSignalBlocker blocker(tree_);
            populate(item,entry);
            updateVersionButton();
        });
        connect(openFile,&QPushButton::clicked,this,[this]{
            const auto* item=tree_->currentItem();
            if(item)QDesktopServices::openUrl(QUrl::fromLocalFile(item->data(0,Qt::UserRole+1).toString()));
        });
        connect(openFolder,&QPushButton::clicked,this,[this]{
            const auto* item=tree_->currentItem();
            const bool include=item&&(item==includes_||item->parent()==includes_);
            const auto path=item?item->data(0,Qt::UserRole+1).toString():QString();
            const auto folder=path.isEmpty()?QString::fromUtf8(include?paths_.globalIncludeDir:paths_.globalLibraryDir):QFileInfo(path).absolutePath();
            QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
        });
        connect(detect,&QPushButton::clicked,this,[this]{detectUsed();});
        openFile->setEnabled(false);
        rebuild();
    }

    QJsonObject properties() const { return properties_; }

private:
    QJsonObject properties_;
    pie::ProjectPaths paths_;
    QJsonArray selected_;
    QString code_;
    QLineEdit *name_,*role_;
    QPlainTextEdit* description_;
    QTreeWidget* tree_;
    QTreeWidgetItem *libraries_,*includes_;
    QLabel* suggestions_;
    QPushButton* acceptVersion_;
    std::vector<Entry> entries_;

    int selectedIndex(const QString& name) const {
        const auto key=dependencyKey(name);
        for(qsizetype i=0;i<selected_.size();++i){
            if(dependencyKey(selected_.at(i).toObject()["name"].toString())==key)return int(i);
        }
        return -1;
    }

    void capture(const Entry& entry,int index){
        const auto details=inspect(entry,paths_);
        try{
            if(!details.error.isEmpty())throw std::runtime_error(details.error.toStdString());
            auto value=index<0?QJsonObject():selected_.at(index).toObject();
            value["kind"]=entry.kind==DependencyKind::Library?"spx":"spi";
            value["name"]=entry.name;
            value=withFingerprint(value,pie::projectFingerprint(details.path.toStdString()));
            if(entry.kind==DependencyKind::Library){
                const auto& library=details.resolved.manifests.front();
                auto binary=withFingerprint(value["binary"].toObject(),pie::projectFingerprint(library.binary.path));
                binary["name"]=QString::fromUtf8(library.binaryName);
                value["binary"]=binary;
            }
            if(index<0)selected_.append(value);
            else selected_.replace(index,value);
        }catch(const std::exception& error){
            QMessageBox::warning(this,"Dependências",entry.name+": "+QString::fromUtf8(error.what()));
        }
    }

    void populate(QTreeWidgetItem* item,const Entry& entry){
        const auto details=inspect(entry,paths_);
        const int index=selectedIndex(entry.name);
        item->setCheckState(0,index>=0?Qt::Checked:Qt::Unchecked);
        item->setText(0,entry.name);
        item->setText(1,entry.kind==DependencyKind::Library?".spx":".spi");
        item->setText(2,details.description);
        item->setToolTip(2,details.description);
        item->setText(3,details.symbols);
        item->setToolTip(3,details.symbols);
        item->setData(0,Qt::UserRole+1,details.path);
        QStringList status;
        if(!details.error.isEmpty())status<<details.error;
        if(!details.path.isEmpty()&&details.origin!=pie::ResourceOrigin::Global)
            status<<(entry.inGlobal?"Local sobrepõe global":"Local");
        if(index>=0&&details.error.isEmpty()){
            std::vector<pie::ProjectDependency> saved;
            QString error;
            if(basic::decodeProjectProperties(QJsonObject{{"dependencies",QJsonArray{selected_.at(index)}}},saved,error)){
                for(const auto& notice:pie::projectDependencyNotices(saved,details.resolved))status<<QString::fromUtf8(notice);
            }else status<<error;
        }
        if(status.isEmpty())status<<"OK";
        item->setText(4,status.join(" · "));
        QStringList paths{details.path};
        if(!details.resolved.manifests.empty())paths<<QString::fromUtf8(details.resolved.manifests.front().binary.path);
        item->setToolTip(4,status.join('\n')+'\n'+paths.join('\n'));
        item->setData(0,Qt::UserRole+2,details.error.isEmpty());
    }

    void updateVersionButton(){
        const auto* item=tree_->currentItem();
        acceptVersion_->setEnabled(item&&item->parent()&&item->checkState(0)==Qt::Checked&&item->data(0,Qt::UserRole+2).toBool());
    }

    void rebuild(){
        QSignalBlocker blocker(tree_);
        tree_->clear();
        entries_.clear();
        libraries_=new QTreeWidgetItem(tree_,{"Bibliotecas .spx"});
        includes_=new QTreeWidgetItem(tree_,{"Includes .spi"});
        auto global=paths_;
        global.projectDirectory.clear();
        QSet<QString> seen;
        auto append=[&](const QString& name,DependencyKind kind,bool inGlobal){
            if(!pie::validDependencyName(kind,name.toStdString()))return;
            const auto key=dependencyKey(name);
            if(seen.contains(key))return;
            seen.insert(key);
            auto* item=new QTreeWidgetItem(kind==DependencyKind::Library?libraries_:includes_);
            item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
            item->setData(0,Qt::UserRole,int(entries_.size()));
            entries_.push_back({name,kind,inGlobal});
            populate(item,entries_.back());
        };
        for(const auto& item:pie::listAvailableLibraries(global))append(QString::fromUtf8(item.name),DependencyKind::Library,true);
        for(const auto& item:pie::listAvailableIncludes(global))append(QString::fromUtf8(item.name),DependencyKind::Include,true);
        for(const auto& value:selected_){
            const auto selected=value.toObject();
            append(selected["name"].toString(),selected["kind"]=="spx"?DependencyKind::Library:DependencyKind::Include,false);
        }
        tree_->expandAll();
        updateVersionButton();
    }

    void applyFilter(const QString& filter){
        for(auto* group:{libraries_,includes_}){
            for(int i=0;i<group->childCount();++i){
                auto* item=group->child(i);
                const auto searchable=item->text(0)+' '+item->text(2)+' '+item->text(3)+' '+item->text(4);
                item->setHidden(!searchable.contains(filter,Qt::CaseInsensitive));
            }
        }
    }

    void detectUsed(){
        static const QRegularExpression ignored(R"rx("[^"\r\n]*"|//[^\r\n]*|/\*[\s\S]*?\*/)rx");
        static const QRegularExpression identifiers(R"([A-Za-z_]\w*)");
        QString code=code_;
        code.replace(ignored," ");
        QSet<QString> words;
        auto matches=identifiers.globalMatch(code);
        while(matches.hasNext())words.insert(matches.next().captured().toLower());
        QStringList suggested;
        for(auto* group:{libraries_,includes_})for(int i=0;i<group->childCount();++i){
            const auto* item=group->child(i);
            if(item->checkState(0)==Qt::Checked)continue;
            const auto symbols=item->text(3).split(", ",Qt::SkipEmptyParts);
            if(std::any_of(symbols.begin(),symbols.end(),[&](const QString& name){return words.contains(name.toLower());}))
                suggested<<item->text(0);
        }
        suggestions_->setText(suggested.isEmpty()?"Nenhuma dependência adicional sugerida.":"Sugestões: "+suggested.join(", "));
    }
};
}

QString MainWindow::projectDisplayName() const {
    const auto name=projectProperties_["name"].toString();
    if(!name.isEmpty())return name;
    return projectPath_.isEmpty()?QString("Projeto sem título"):QFileInfo(projectPath_).completeBaseName();
}

void MainWindow::editProjectProperties(){
    if(engine_->running()){
        QMessageBox::information(this,"Propriedades do Projeto","Pare a execução para editar as propriedades.");
        return;
    }
    const auto initialization=initialization_->toPlainText();
    ProjectPropertiesDialog dialog(this,projectProperties_,projectDisplayName(),projectPaths(),initialization,
                                   initialization+'\n'+loop_->toPlainText()+'\n'+functions_->toPlainText());
    if(dialog.exec()!=QDialog::Accepted||dialog.properties()==projectProperties_)return;
    projectProperties_=dialog.properties();
    propertiesModified_=true;
    refreshLibraries();
    updateTitleSubtitle();
    updateContextHelp();
    saveTimer_.start(800);
}
