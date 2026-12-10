#include "ReleaseKeys.h"
#include <QApplication>
#include <QWidget>
#include <QKeyEvent>
ReleaseKeys::ReleaseKeys(QWidget* root,QVector<int> keys,std::function<quint64()> state,std::function<void(int)> action)
    :QObject(root),root_(root),keys_(std::move(keys)),state_(std::move(state)),action_(std::move(action)){
    for(int key:keys_)bindings_.insert(key,key);
    qApp->installEventFilter(this);
}
void ReleaseKeys::bind(int key,Qt::KeyboardModifiers modifiers){
    if(!keys_.contains(key))keys_.push_back(key);
    int chord=key|int(modifiers);bindings_.insert(chord,chord);
}
bool ReleaseKeys::accepts(QObject* target)const{
    auto widget=qobject_cast<QWidget*>(target);auto modal=QApplication::activeModalWidget();
    return widget&&(widget==root_||root_->isAncestorOf(widget))&&root_->isActiveWindow()&&(!modal||modal==root_);
}
bool ReleaseKeys::eventFilter(QObject* target,QEvent* event){
    if((target==root_&&event->type()==QEvent::WindowDeactivate)||event->type()==QEvent::ApplicationDeactivate){armed_.clear();armedAction_.clear();return false;}
    if(event->type()!=QEvent::ShortcutOverride&&event->type()!=QEvent::KeyPress&&event->type()!=QEvent::KeyRelease)return false;
    // Native keys traverse QWindow before QWidget. Only the widget delivery may consume the latch.
    if(!qobject_cast<QWidget*>(target))return false;
    auto key=static_cast<QKeyEvent*>(event);if(!keys_.contains(key->key()))return false;
    int chord=key->key()|int(key->modifiers());bool bound=bindings_.contains(chord),allowed=accepts(target);
    if(event->type()==QEvent::ShortcutOverride){if(bound&&allowed){event->accept();return true;}return false;}
    if(event->type()==QEvent::KeyPress){
        if(!bound||!allowed){armed_.remove(key->key());armedAction_.remove(key->key());return false;}
        if(!key->isAutoRepeat()&&!armed_.contains(key->key())){armed_.insert(key->key(),state_());armedAction_.insert(key->key(),chord);}
        event->accept();return true;
    }
    if(key->isAutoRepeat()){if(allowed&&(bound||armed_.contains(key->key()))){event->accept();return true;}return false;}
    auto found=armed_.find(key->key());bool armed=found!=armed_.end();quint64 state=armed?found.value():0;if(armed)armed_.erase(found);
    int action=armedAction_.take(key->key());
    int pressedModifiers=action&int(Qt::KeyboardModifierMask);bool compatible=(int(key->modifiers())&~pressedModifiers)==0;
    if(armed&&allowed&&state==state_()&&compatible&&bindings_.contains(action))action_(bindings_.value(action));
    if(allowed&&(bound||armed)){event->accept();return true;}
    return false;
}
