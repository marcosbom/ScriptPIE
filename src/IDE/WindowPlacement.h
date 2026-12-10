#pragma once
#include <QObject>
#include <QRect>
#include <QTimer>
#include <QVector>
class QWidget;
class WindowPlacement:public QObject {
    QWidget* window_;
    QString path_;
    QRect normal_;
    bool maximized_=false,restoring_=true,firstShow_=true;
    QTimer saveTimer_;
    void observe();
protected:
    bool eventFilter(QObject* watched,QEvent* event)override;
public:
    WindowPlacement(QWidget* window,QString path);
    bool save();
    static QRect fit(QRect rectangle,const QVector<QRect>& screens,QSize minimum);
};
