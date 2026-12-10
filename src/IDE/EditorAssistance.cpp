#include "EditorAssistance.h"
#include "CodeEditor.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QListWidget>
#include <QScrollBar>
#include <QScreen>
#include <QToolTip>
#include <algorithm>

namespace {
int positionAt(CodeEditor* editor,QPoint point){
    auto cursor=editor->cursorForPosition(point);if(editor->cursorRect(cursor).left()>point.x()&&cursor.position()>cursor.block().position())cursor.movePosition(QTextCursor::PreviousCharacter);return cursor.position();
}
}

EditorAssistance::EditorAssistance(CodeEditor* editor,int document,std::function<QStringList()> sources,
    std::function<QString(const basic::HelpTopic&,bool)> render,std::function<void(const basic::HelpTopic&)> context,
    std::function<basic::DirectiveContext()> directives)
    :QObject(editor),editor_(editor),popup_(new QListWidget(editor)),document_(document),sources_(std::move(sources)),directives_(std::move(directives)),render_(std::move(render)),context_(std::move(context)){
    popup_->setObjectName("completionList");popup_->setWindowFlags(Qt::ToolTip|Qt::FramelessWindowHint|Qt::WindowDoesNotAcceptFocus);popup_->setAttribute(Qt::WA_ShowWithoutActivating);popup_->setFocusPolicy(Qt::NoFocus);popup_->setFrameShape(QFrame::NoFrame);popup_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);popup_->setStyleSheet("QListWidget{background:#202534;color:#eef0f6;border:1px solid #795b9a;padding:0;font-family:'Segoe UI';font-size:13px;} QListWidget::item{padding:5px 10px;} QListWidget::item:selected{background:#513969;color:#ffffff;}");popup_->hide();
    editor_->installEventFilter(this);editor_->viewport()->installEventFilter(this);editor_->viewport()->setMouseTracking(true);
    hover_.setSingleShot(true);hover_.setInterval(1000);
    connect(&hover_,&QTimer::timeout,this,[this]{
        if(!editor_->isVisible()||popup_->isVisible())return;
        auto topic=basic::helpAt(sources_(),document_,positionAt(editor_,hoverPoint_),directives_?directives_():basic::DirectiveContext{});
        if(topic.valid()){auto html=render_(topic,false);if(!html.isEmpty())QToolTip::showText(editor_->viewport()->mapToGlobal(hoverPoint_)+QPoint(12,18),html,editor_->viewport());}
    });
    connect(editor_,&QPlainTextEdit::cursorPositionChanged,this,[this]{cancelHover();if(!accepting_)popup_->hide();});
    connect(editor_,&QPlainTextEdit::textChanged,this,[this]{cancelHover();if(!accepting_)popup_->hide();});
    for(auto bar:{editor_->verticalScrollBar(),editor_->horizontalScrollBar()})connect(bar,&QScrollBar::valueChanged,this,[this]{++generation_;popup_->hide();cancelHover();});
    connect(popup_,&QListWidget::itemClicked,this,[this](QListWidgetItem*){accept(Qt::Key_Tab);});
}
void EditorAssistance::cancelHover(){hover_.stop();QToolTip::hideText();}
void EditorAssistance::updateCompletion(){
    if(accepting_||editor_->isReadOnly()||!editor_->hasFocus()||editor_->textCursor().hasSelection()){popup_->hide();return;}
    QString selected=popup_->isVisible()&&popup_->currentItem()?popup_->currentItem()->text():QString();
    int previousStart=completion_.start;
    completion_=basic::completions(sources_(),document_,editor_->textCursor().position(),directives_?directives_():basic::DirectiveContext{});
    if(completion_.start!=previousStart)selected.clear();
    popup_->clear();if(completion_.items.isEmpty()){popup_->hide();return;}
    for(int i=0;i<completion_.items.size();++i){
        const QString label=i<completion_.displayItems.size()&&!completion_.displayItems[i].isEmpty()?completion_.displayItems[i]:completion_.items[i];
        auto* item=new QListWidgetItem(label,popup_);
        item->setData(Qt::UserRole,completion_.items[i]);
    }
    popup_->setCurrentRow(-1);
    if(!selected.isEmpty()){auto matches=popup_->findItems(selected,Qt::MatchExactly);if(!matches.isEmpty())popup_->setCurrentItem(matches.first());}
    int width=180;for(int i=0;i<popup_->count();++i)width=std::max(width,popup_->fontMetrics().horizontalAdvance(popup_->item(i)->text())+36);width=std::min(460,width);
    int height=std::min(10,popup_->count())*std::max(27,popup_->sizeHintForRow(0))+2;
    auto point=editor_->viewport()->mapToGlobal(editor_->cursorRect().bottomLeft()+QPoint(0,2));auto area=editor_->screen()->availableGeometry();
    point.setX(std::max(area.left(),std::min(point.x(),area.right()-width+1)));if(point.y()+height>area.bottom()+1)point.setY(std::max(area.top(),point.y()-height-editor_->cursorRect().height()-4));
    popup_->resize(width,height);popup_->move(point);popup_->show();
}
void EditorAssistance::accept(int key,QKeyEvent* event){
    auto item=popup_->currentItem();if(!item||completion_.start<0||editor_->isReadOnly())return;
    QString name=item->data(Qt::UserRole).toString();if(name.isEmpty())name=item->text();accepting_=true;++generation_;popup_->hide();cancelHover();
    auto cursor=editor_->textCursor();cursor.beginEditBlock();cursor.setPosition(completion_.start);cursor.setPosition(completion_.start+completion_.length,QTextCursor::KeepAnchor);cursor.insertText(name);editor_->setTextCursor(cursor);
    if(event&&key!=Qt::Key_Tab){QKeyEvent forward(QEvent::KeyPress,event->key(),event->modifiers(),event->text(),event->isAutoRepeat(),event->count());QCoreApplication::sendEvent(editor_,&forward);}
    cursor.endEditBlock();accepting_=false;editor_->setFocus();
}
bool EditorAssistance::eventFilter(QObject* object,QEvent* event){
    if(object==editor_->viewport()){
        if(event->type()==QEvent::ToolTip)return true; // The one-second stationary timer owns tooltips.
        if(event->type()==QEvent::MouseMove){auto mouse=static_cast<QMouseEvent*>(event);auto point=mouse->position().toPoint();if(point!=hoverPoint_){hoverPoint_=point;cancelHover();if(mouse->buttons()==Qt::NoButton)hover_.start();}}
        else if(event->type()==QEvent::Leave||event->type()==QEvent::Wheel)cancelHover();
        else if(event->type()==QEvent::MouseButtonPress){++generation_;popup_->hide();cancelHover();auto mouse=static_cast<QMouseEvent*>(event);if(mouse->button()==Qt::LeftButton){auto topic=basic::helpAt(sources_(),document_,positionAt(editor_,mouse->position().toPoint()),directives_?directives_():basic::DirectiveContext{});if(topic.valid())context_(topic);}}
    }
    if(object==editor_){
        if(event->type()==QEvent::FocusOut||event->type()==QEvent::Hide||event->type()==QEvent::ReadOnlyChange){++generation_;popup_->hide();cancelHover();}
        if(event->type()==QEvent::KeyPress&&!accepting_){
            auto key=static_cast<QKeyEvent*>(event);cancelHover();++generation_;
            bool plain=!(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier));
            if(popup_->isVisible()){
                if(plain&&(key->key()==Qt::Key_Up||key->key()==Qt::Key_Down)){
                    int row=popup_->currentRow();if(key->key()==Qt::Key_Down)row=row<0?0:std::min(popup_->count()-1,row+1);else row=row<0?popup_->count()-1:std::max(0,row-1);popup_->setCurrentRow(row);return true;
                }
                if(key->key()==Qt::Key_Escape){popup_->hide();return true;}
                if(plain&&popup_->currentItem()&&(key->key()==Qt::Key_Return||key->key()==Qt::Key_Enter||key->key()==Qt::Key_Space||key->key()==Qt::Key_Tab)){accept(key->key(),key);return true;}
            }
            if(plain&&(!key->text().isEmpty()||key->key()==Qt::Key_Backspace||key->key()==Qt::Key_Delete)){
                int token=generation_;QTimer::singleShot(0,this,[this,token]{if(token==generation_)updateCompletion();});
            }else popup_->hide();
        }
    }
    return QObject::eventFilter(object,event);
}
