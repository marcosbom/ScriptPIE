#include "IDE/ReleaseKeys.h"
#include <QApplication>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QDialog>
#include <QKeyEvent>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>
int checks=0;
void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
void wait(int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();}
void send(QObject* target,QEvent::Type type,int key,bool repeat=false,Qt::KeyboardModifiers mods=Qt::NoModifier){QKeyEvent event(type,key,mods,QString(),repeat,1);QCoreApplication::sendEvent(target,&event);}
int main(int argc,char** argv){QApplication app(argc,argv);
    try{
        QWidget root;auto layout=new QVBoxLayout(&root);auto edit=new QLineEdit;layout->addWidget(edit);root.resize(400,120);
        quint64 state=0;QVector<int> actions;auto controls=new ReleaseKeys(&root,{Qt::Key_F5,Qt::Key_F8,Qt::Key_F12},[&]{return state;},[&](int key){actions<<key;});
        root.show();root.raise();root.activateWindow();edit->setFocus();wait(50);require(root.isActiveWindow(),"active test window");
        for(int key:{Qt::Key_F5,Qt::Key_F8,Qt::Key_F12}){
            int before=actions.size();send(edit,QEvent::KeyPress,key);require(actions.size()==before,"press never dispatches");
            for(int i=0;i<8;++i){send(edit,QEvent::KeyRelease,key,true);send(edit,QEvent::KeyPress,key,true);}require(actions.size()==before,"auto-repeat never dispatches");
            send(edit,QEvent::KeyRelease,key);require(actions.size()==before+1&&actions.last()==key,"real release dispatches once");
            send(edit,QEvent::KeyRelease,key);require(actions.size()==before+1,"orphan release ignored");
        }
        QObject nativeDelivery;
        int nativeBefore=actions.size();send(edit,QEvent::KeyPress,Qt::Key_F5);send(&nativeDelivery,QEvent::KeyPress,Qt::Key_F5,true);send(&nativeDelivery,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==nativeBefore,"native wrapper does not dispatch");send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==nativeBefore+1,"native wrapper cannot consume widget release latch");
        int before=actions.size();send(edit,QEvent::KeyPress,Qt::Key_F5);++state;send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before,"changed execution state cancels held key");
        send(edit,QEvent::KeyPress,Qt::Key_F5);QEvent deactivate(QEvent::WindowDeactivate);QCoreApplication::sendEvent(&root,&deactivate);send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before,"focus loss cancels held key");
        send(edit,QEvent::KeyPress,Qt::Key_F5);QEvent appDeactivate(QEvent::ApplicationDeactivate);QCoreApplication::sendEvent(qApp,&appDeactivate);send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before,"application deactivation cancels held key");
        for(int key:{Qt::Key_F5,Qt::Key_F8,Qt::Key_F12}){send(edit,QEvent::KeyPress,key,false,Qt::ControlModifier);send(edit,QEvent::KeyRelease,key,false,Qt::ControlModifier);}require(actions.size()==before,"modified chords are not local execution keys");
        send(edit,QEvent::KeyPress,Qt::Key_F12,false,Qt::ControlModifier|Qt::AltModifier);send(edit,QEvent::KeyRelease,Qt::Key_F12);require(actions.size()==before,"global stop chord cannot become local release");
        send(edit,QEvent::KeyPress,Qt::Key_F5);send(edit,QEvent::KeyRelease,Qt::Key_F5,false,Qt::ShiftModifier);require(actions.size()==before,"modifier added before release cancels action");
        send(edit,QEvent::KeyPress,Qt::Key_F5,true);send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before,"repeat without original press cannot arm");
        send(edit,QEvent::KeyPress,Qt::Key_F6);send(edit,QEvent::KeyRelease,Qt::Key_F6);require(actions.size()==before,"F6 is not an execution command");
        QDialog modal(&root);modal.setModal(true);auto modalEdit=new QLineEdit(&modal);modal.show();modal.activateWindow();wait(30);send(modalEdit,QEvent::KeyPress,Qt::Key_F5);send(modalEdit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before,"modal dialogs cannot run or pause scripts");modal.close();root.activateWindow();edit->setFocus();wait(30);
        send(edit,QEvent::KeyPress,Qt::Key_F5);send(edit,QEvent::KeyRelease,Qt::Key_F5);require(actions.size()==before+1,"fresh press works after cancellation");
        controls->bind(Qt::Key_F8,Qt::ShiftModifier);controls->bind(Qt::Key_F8,Qt::ControlModifier);
        for(auto modifier:{Qt::ShiftModifier,Qt::ControlModifier}){
            before=actions.size();send(edit,QEvent::KeyPress,Qt::Key_F8,false,modifier);require(actions.size()==before,"modified F8 press does not dispatch");
            for(int i=0;i<5;++i){send(edit,QEvent::KeyRelease,Qt::Key_F8,true,modifier);send(edit,QEvent::KeyPress,Qt::Key_F8,true,modifier);}require(actions.size()==before,"modified F8 repeat ignored");
            send(edit,QEvent::KeyRelease,Qt::Key_F8,false,modifier);require(actions.size()==before+1&&actions.last()==(int(Qt::Key_F8)|int(modifier)),"exact modified F8 release dispatches its own action");
            before=actions.size();send(edit,QEvent::KeyPress,Qt::Key_F8,false,modifier);send(edit,QEvent::KeyRelease,Qt::Key_F8);require(actions.size()==before+1&&actions.last()==(int(Qt::Key_F8)|int(modifier)),"modifier released first preserves original command, never ordinary F8");before=actions.size();
            send(edit,QEvent::KeyPress,Qt::Key_F8,false,modifier);++state;send(edit,QEvent::KeyRelease,Qt::Key_F8,false,modifier);require(actions.size()==before,"state change cancels held modified F8");
        }
        before=actions.size();send(edit,QEvent::KeyPress,Qt::Key_F8,false,Qt::ControlModifier|Qt::ShiftModifier);send(edit,QEvent::KeyRelease,Qt::Key_F8,false,Qt::ControlModifier|Qt::ShiftModifier);require(actions.size()==before,"unassigned combined modifiers do not become another step");
        std::cout<<"PASS: "<<checks<<" release-key checks (F5/F8/F12, hold/repeat, orphan release, state/focus cancellation, modifiers and modal isolation)\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}
}
