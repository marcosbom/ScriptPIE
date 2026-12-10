#include "IDE/MainWindow.h"
#include "Core/Version.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

int main(int argc,char** argv){
    QApplication app(argc,argv);app.setApplicationName("ScriptPIE");app.setApplicationVersion(QString::fromUtf8(pie::appVersion()));app.setStyle("Fusion");
    QTemporaryDir testData;
    const bool codeSmoke=app.arguments().contains("--project-code-smoke");
    bool smoke=codeSmoke||app.arguments().contains("--smoke-test");
    if(smoke)qputenv("SCRIPTPIE_TEST_SESSION",(testData.path()+"/session.spie").toUtf8());
    try{
        if(!smoke){
            QSettings reg("HKEY_CURRENT_USER\\Software\\ScriptPIE",QSettings::NativeFormat);
            reg.setValue("IdePath",QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
        }
        MainWindow window;window.show();
        if(!smoke){
            const auto args=app.arguments();
            for(int i=1;i<args.size();++i){
                if(!args[i].startsWith('-')&&QFileInfo::exists(args[i])){window.openProjectFromCommandLine(args[i]);break;}
            }
        }
        if(smoke)QTimer::singleShot(100,&window,[&]{QString detail;bool ok=false;try{ok=codeSmoke?window.projectCodeSmoke(&detail):window.smokeTest(&detail);}catch(const std::exception& e){detail=QString::fromUtf8(e.what());}
            int index=app.arguments().indexOf("--report");QString report=index>=0&&index+1<app.arguments().size()?app.arguments()[index+1]:"smoke-result.txt";
            QFile file(report);if(file.open(QIODevice::WriteOnly))file.write((QString(ok?"PASS: ":"FAIL: ")+detail+"\n").toUtf8());app.exit(ok?0:1);
        });
        return app.exec();
    }catch(const std::exception& error){
        if(smoke){QFile file("smoke-result.txt");if(file.open(QIODevice::WriteOnly))file.write(error.what());return 1;}
        QMessageBox::critical(nullptr,"ScriptPIE",QString::fromUtf8(error.what()));return 1;
    }
}
