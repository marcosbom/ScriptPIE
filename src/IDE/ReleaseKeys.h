#pragma once
#include <QObject>
#include <QHash>
#include <QVector>
#include <functional>
class QWidget;
// Local execution controls: a physical press arms; only its non-repeat release dispatches.
class ReleaseKeys:public QObject {
    QWidget* root_;
    QVector<int> keys_;
    QHash<int,quint64> armed_;
    QHash<int,int> bindings_,armedAction_;
    std::function<quint64()> state_;
    std::function<void(int)> action_;
    bool accepts(QObject* target)const;
protected:
    bool eventFilter(QObject* target,QEvent* event)override;
public:
    ReleaseKeys(QWidget* root,QVector<int> keys,std::function<quint64()> state,std::function<void(int)> action);
    void bind(int key,Qt::KeyboardModifiers modifiers);
};
