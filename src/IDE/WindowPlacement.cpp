#include "WindowPlacement.h"
#include <QWidget>
#include <QGuiApplication>
#include <QScreen>
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QEvent>
#include <algorithm>

QRect WindowPlacement::fit(QRect rectangle,const QVector<QRect>& screens,QSize minimum){
    if(screens.isEmpty())return rectangle;
    QRect area=screens.front();qint64 best=0;
    for(const auto& screen:screens){auto overlap=rectangle.intersected(screen);qint64 score=qint64(overlap.width())*overlap.height();if(score>best){best=score;area=screen;}}
    auto size=rectangle.size().expandedTo(minimum).boundedTo(area.size().expandedTo(minimum));
    int x=std::clamp(rectangle.x(),area.left(),std::max(area.left(),area.right()-size.width()+1));
    int y=std::clamp(rectangle.y(),area.top(),std::max(area.top(),area.bottom()-size.height()+1));
    return {QPoint(x,y),size};
}
WindowPlacement::WindowPlacement(QWidget* window,QString path):QObject(window),window_(window),path_(std::move(path)),normal_(window->geometry()){
    QFile file(path_);
    if(file.open(QIODevice::ReadOnly)&&file.size()<=8192){
        auto object=QJsonDocument::fromJson(file.readAll()).object();auto values=object["normal"].toArray();bool valid=object["version"].toInt()==1&&values.size()==4;
        for(const auto& value:values)valid=valid&&value.isDouble();
        QRect rectangle;if(valid)rectangle={values[0].toInt(),values[1].toInt(),values[2].toInt(),values[3].toInt()};
        if(valid&&rectangle.width()>0&&rectangle.height()>0){
            QVector<QRect> screens;if(auto primary=QGuiApplication::primaryScreen())screens<<primary->availableGeometry();for(auto screen:QGuiApplication::screens())if(screen!=QGuiApplication::primaryScreen())screens<<screen->availableGeometry();
            normal_=fit(rectangle,screens,window_->minimumSize());maximized_=object["maximized"].toBool();window_->setGeometry(normal_);
        }
    }
    saveTimer_.setSingleShot(true);saveTimer_.setInterval(500);connect(&saveTimer_,&QTimer::timeout,this,[this]{save();});window_->installEventFilter(this);
}
void WindowPlacement::observe(){
    if(restoring_||!window_->isVisible())return;
    if(!window_->isMinimized()){
        if(maximized_&&!window_->isMaximized()){
            // Frameless/native Windows handles can lose Qt's normalGeometry during maximize.
            // Restore the independent saved rectangle after the native state transition settles.
            maximized_=false;restoring_=true;
            QTimer::singleShot(0,this,[this]{
                window_->setGeometry(normal_);restoring_=false;save();
            });
            return;
        }
        maximized_=window_->isMaximized();
        if(!maximized_&&window_->geometry().isValid())normal_=window_->geometry();
    }
    saveTimer_.start();
}
bool WindowPlacement::save(){
    saveTimer_.stop();
    QJsonObject object{{"version",1},{"normal",QJsonArray{normal_.x(),normal_.y(),normal_.width(),normal_.height()}},{"maximized",maximized_}};
    auto bytes=QJsonDocument(object).toJson();QSaveFile file(path_);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
bool WindowPlacement::eventFilter(QObject* watched,QEvent* event){
    if(watched==window_){
        if(event->type()==QEvent::Show&&firstShow_){
            firstShow_=false;QTimer::singleShot(0,this,[this]{
                window_->setGeometry(normal_);if(maximized_)window_->showMaximized();restoring_=false;
            });
        }
        if(event->type()==QEvent::Move||event->type()==QEvent::Resize||event->type()==QEvent::WindowStateChange)observe();
        else if(event->type()==QEvent::Close){observe();save();}
    }
    return QObject::eventFilter(watched,event);
}
