#include "IDE/WindowPlacement.h"
#include <QApplication>
#include <QWidget>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>
int checks=0;
void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
void wait(int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();}
QJsonObject load(const QString& path){QFile f(path);if(!f.open(QIODevice::ReadOnly))return {};return QJsonDocument::fromJson(f.readAll()).object();}
int main(int argc,char** argv){QApplication app(argc,argv);try{
    QVector<QRect> screens{{0,0,1440,860},{-1920,0,1920,1080}};
    require(WindowPlacement::fit({90,70,1200,740},screens,{1080,700})==QRect(90,70,1200,740),"visible placement preserved");
    auto moved=WindowPlacement::fit({8000,8000,1200,740},screens,{1080,700});require(screens[0].contains(moved),"disconnected monitor relocates to primary");
    require(WindowPlacement::fit({-1800,60,1200,740},screens,{1080,700})==QRect(-1800,60,1200,740),"negative monitor coordinates preserved");
    auto shrunk=WindowPlacement::fit({-20,-30,6000,3000},screens,{1080,700});require(screens[0].contains(shrunk)&&shrunk.width()==1440,"oversized placement fitted");
    require(WindowPlacement::fit({10,10,10,10},screens,{1080,700}).size()==QSize(1080,700),"application minimum preserved");
    QTemporaryDir temp;require(temp.isValid(),"temporary settings");QString path=temp.path()+"/window.json";QRect normal;
    {
        QWidget first;first.setWindowFlags(Qt::Window|Qt::FramelessWindowHint);first.setMinimumSize(100,100);first.setGeometry(80,70,500,350);auto settings=new WindowPlacement(&first,path);first.show();wait(40);first.setGeometry(95,85,510,360);wait(20);normal=first.geometry();require(settings->save(),"atomic normal save");auto object=load(path);require(object["normal"].toArray()==QJsonArray({normal.x(),normal.y(),normal.width(),normal.height()}),"position and size saved");require(!object["maximized"].toBool(),"normal state saved");first.close();
    }
    {
        QWidget second;second.setWindowFlags(Qt::Window|Qt::FramelessWindowHint);second.setMinimumSize(100,100);new WindowPlacement(&second,path);require(second.geometry()==normal,"normal placement restored before show");second.show();wait(30);second.showMaximized();wait(40);require(second.isMaximized(),"maximize test window");second.close();require(load(path)["maximized"].toBool(),"maximized state saved");require(load(path)["normal"].toArray()==QJsonArray({normal.x(),normal.y(),normal.width(),normal.height()}),"normal rectangle survives maximizing");
    }
    {
        QWidget third;third.setWindowFlags(Qt::Window|Qt::FramelessWindowHint);third.setMinimumSize(100,100);third.winId();auto settings=new WindowPlacement(&third,path);require(third.geometry()==normal,"normal bounds prepared before first show");third.show();wait(40);require(third.isMaximized(),"ordinary show restores maximized state with native handle already created");third.showMinimized();wait(20);settings->save();require(load(path)["maximized"].toBool(),"minimizing remembers prior maximized state");third.showNormal();wait(40);require(third.geometry()==normal,"unmaximize restores normal bounds");third.close();require(!load(path)["maximized"].toBool(),"normal after restore saved");
    }
    QFile bad(path);require(bad.open(QIODevice::WriteOnly|QIODevice::Truncate),"corrupt fixture");bad.write("not json");bad.close();QWidget fallback;fallback.setGeometry(50,60,450,320);new WindowPlacement(&fallback,path);require(fallback.geometry()==QRect(50,60,450,320),"corrupt settings leave defaults");
    QWidget absent;absent.setGeometry(30,40,400,300);new WindowPlacement(&absent,temp.path()+"/absent.json");require(absent.geometry()==QRect(30,40,400,300),"legacy installation without settings unchanged");
    std::cout<<"PASS: "<<checks<<" window placement checks (normal/maximized/minimized, atomic persistence, multiple monitors, fitting and legacy settings)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
