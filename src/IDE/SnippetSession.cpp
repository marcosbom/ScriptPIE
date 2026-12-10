#include "SnippetSession.h"
#include "SnippetTemplate.h"
#include "CodeEditor.h"
#include <QKeyEvent>
#include <QTimer>
#include <QTextCursor>
#include <QRegularExpression>
#include <algorithm>
namespace {
QString rangeText(QTextDocument* document,int start,int end){QTextCursor cursor(document);cursor.setPosition(start);cursor.setPosition(end,QTextCursor::KeepAnchor);return cursor.selectedText().replace(QChar::ParagraphSeparator,'\n');}
}
SnippetSession::SnippetSession(CodeEditor* editor):QObject(editor),editor_(editor){
    editor_->installEventFilter(this);
    connect(editor_->document(),&QTextDocument::contentsChange,this,&SnippetSession::changed);
    connect(editor_,&QPlainTextEdit::cursorPositionChanged,this,&SnippetSession::cursorChanged);
}
void SnippetSession::finish(){
    ++generation_;pending_=false;fields_.clear();order_.clear();occurrence_=-1;editor_->refreshSelections();
}
void SnippetSession::insert(const QString& source){
    if(editor_->isReadOnly())return;
    finish();
    auto cursor=editor_->textCursor();QString prefix;auto line=cursor.block().text();for(auto c:line){if(!c.isSpace())break;prefix+=c;}prefix.replace('\t',"    ");
    QString text=source;
    // Align subsequent lines to the insertion context; start a new statement after existing code.
    text.replace("\n","\n"+prefix);
    if(!cursor.hasSelection()&&!line.left(cursor.positionInBlock()).trimmed().isEmpty()&&!text.startsWith('\n'))text="\n"+prefix+text;
    auto parsed=basic::expandSnippet(text);int start=cursor.selectionStart();
    internal_=true;bool formatting=editor_->formatting_;editor_->formatting_=true;cursor.beginEditBlock();cursor.insertText(parsed.text);cursor.endEditBlock();editor_->setTextCursor(cursor);editor_->activeBlock_=cursor.block();editor_->formatting_=formatting;
    for(const auto& f:parsed.fields){fields_.push_back({f.id,start+f.start,start+f.start+f.length});if(!order_.contains(f.id))order_<<f.id;}
    std::sort(order_.begin(),order_.end());exit_=start+parsed.exitPosition;internal_=false;
    if(!order_.isEmpty())select(order_.front());
    editor_->setFocus();
}
void SnippetSession::select(int id){
    for(int i=0;i<fields_.size();++i)if(fields_[i].id==id){
        occurrence_=i;navigating_=true;QTextCursor cursor(editor_->document());cursor.setPosition(fields_[i].start);cursor.setPosition(fields_[i].end,QTextCursor::KeepAnchor);editor_->setTextCursor(cursor);editor_->ensureCursorVisible();navigating_=false;editor_->refreshSelections();return;
    }
}
void SnippetSession::navigate(bool backwards){
    mirrors();if(!active()||occurrence_<0)return;int index=order_.indexOf(fields_[occurrence_].id);
    if(backwards){select(order_[std::max(0,index-1)]);return;}
    if(index+1<order_.size()){select(order_[index+1]);return;}
    int exit=exit_;finish();QTextCursor cursor(editor_->document());cursor.setPosition(std::clamp(exit,0,editor_->document()->characterCount()-1));editor_->setTextCursor(cursor);
}
QString SnippetSession::current()const{
    return occurrence_>=0&&occurrence_<fields_.size()?rangeText(editor_->document(),fields_[occurrence_].start,fields_[occurrence_].end):QString();
}
QList<QTextEdit::ExtraSelection> SnippetSession::selections()const{
    QList<QTextEdit::ExtraSelection> result;if(!active())return result;
    for(const auto& field:fields_){if(field.start==field.end)continue;QTextEdit::ExtraSelection mark;mark.cursor=QTextCursor(editor_->document());mark.cursor.setPosition(field.start);mark.cursor.setPosition(field.end,QTextCursor::KeepAnchor);mark.format.setBackground(QColor(occurrence_>=0&&field.id==fields_[occurrence_].id?"#2e3c54":"#202739"));mark.format.setUnderlineColor(QColor("#bd83ef"));mark.format.setUnderlineStyle(QTextCharFormat::SingleUnderline);result<<mark;}
    return result;
}
void SnippetSession::translate(int position,int removed,int added,int edited){
    int delta=added-removed;
    for(int i=0;i<fields_.size();++i){auto& field=fields_[i];
        if(i==edited){field.end+=delta;continue;}
        if(removed==0&&field.start==position){field.start+=added;field.end+=added;continue;}
        if(field.end<=position)continue;
        if(field.start>=position+removed){field.start+=delta;field.end+=delta;}
        else{field.start=std::min(field.start,position);field.end=std::max(position+added,field.end+delta);}
    }
    if(exit_>=position+removed)exit_+=delta;else if(exit_>position)exit_=position+added;
}
void SnippetSession::changed(int position,int removed,int added){
    if(!active()||internal_||editor_->snippetFormatting_||(!removed&&!added))return;
    bool editing=false;if(occurrence_>=0){const auto& field=fields_[occurrence_];editing=position>=field.start&&position+removed<=field.end;}
    if(!editing){finish();return;}
    translate(position,removed,added,occurrence_);
    if(editing&&!pending_){pending_=true;int token=generation_;QTimer::singleShot(0,this,[this,token]{if(token==generation_)mirrors();});}
    editor_->refreshSelections();
}
void SnippetSession::mirrors(){
    pending_=false;if(!active()||occurrence_<0||internal_)return;
    int id=fields_[occurrence_].id;QString value=current();QVector<int> copies;
    for(int i=0;i<fields_.size();++i)if(i!=occurrence_&&fields_[i].id==id&&rangeText(editor_->document(),fields_[i].start,fields_[i].end)!=value)copies<<i;
    if(copies.isEmpty())return;
    std::sort(copies.begin(),copies.end(),[&](int a,int b){return fields_[a].start>fields_[b].start;});
    auto caret=editor_->textCursor();QTextCursor edit(editor_->document());internal_=true;navigating_=true;edit.joinPreviousEditBlock();
    for(int i:copies){int start=fields_[i].start,end=fields_[i].end;edit.setPosition(start);edit.setPosition(end,QTextCursor::KeepAnchor);translate(start,end-start,value.size(),i);edit.insertText(value);}
    edit.endEditBlock();editor_->setTextCursor(caret);navigating_=false;internal_=false;editor_->refreshSelections();
}
void SnippetSession::cursorChanged(){
    if(!active()||internal_||navigating_||editor_->snippetFormatting_)return;
    auto cursor=editor_->textCursor();
    if(pending_)mirrors();
    for(int i=0;i<fields_.size();++i)if(cursor.selectionStart()>=fields_[i].start&&cursor.selectionEnd()<=fields_[i].end){occurrence_=i;editor_->refreshSelections();return;}
    finish();
}
bool SnippetSession::eventFilter(QObject* target,QEvent* event){
    if(target==editor_&&active()){
        if(event->type()==QEvent::ReadOnlyChange&&editor_->isReadOnly()){finish();return false;}
        if(event->type()==QEvent::KeyPress){auto key=static_cast<QKeyEvent*>(event);
            if(key->matches(QKeySequence::Undo)||key->matches(QKeySequence::Redo)){finish();return false;}
            if(key->key()==Qt::Key_Escape){mirrors();finish();auto cursor=editor_->textCursor();cursor.clearSelection();editor_->setTextCursor(cursor);return true;}
            if(!(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier))&&(key->key()==Qt::Key_Tab||key->key()==Qt::Key_Backtab)){navigate(key->key()==Qt::Key_Backtab||key->modifiers().testFlag(Qt::ShiftModifier));return true;}
        }
    }
    return QObject::eventFilter(target,event);
}
