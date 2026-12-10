#include "CodeEditor.h"
#include "EditorAssistance.h"
#include "SnippetSession.h"
#include "SourcePosition.h"
#include <algorithm>
#include <QPolygon>
#include <QFocusEvent>
#include <QMimeData>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTextBlockUserData>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>

namespace {struct LineMark:QTextBlockUserData {bool breakpoint=false;};}
LineNumbers::LineNumbers(CodeEditor* editor) : QWidget(editor), editor_(editor) {}
QSize LineNumbers::sizeHint() const { return {editor_->numberWidth(),0}; }
void LineNumbers::paintEvent(QPaintEvent* e) { editor_->paintNumbers(e); }
void LineNumbers::mousePressEvent(QMouseEvent* e){if(e->button()==Qt::LeftButton)editor_->toggleBreakpoint(editor_->lineAtY(int(e->position().y())));}
void CodeHighlighter::highlightBlock(const QString& text) {
    const QColor plain("#eff0f6"), keyword("#e88df4"), native("#5dcef6"), numeric("#f2d66d"), comment("#77ca8a"), string("#e9bd82");
    setFormat(0,text.size(),plain);
    bool inComment = previousBlockState() == 1;
    int i = 0;
    while (i < text.size()) {
        int start = i;
        if (inComment) {
            int end = text.indexOf("*/",i);
            if (end < 0) { setFormat(i,text.size()-i,comment); setCurrentBlockState(1); return; }
            i = end + 2; setFormat(start,i-start,comment); inComment = false; continue;
        }
        if (text.mid(i,2) == "//") { setFormat(i,text.size()-i,comment); break; }
        if (text.mid(i,2) == "/*") { inComment = true; i += 2; int end = text.indexOf("*/",i); if (end < 0) { setFormat(start,text.size()-start,comment); setCurrentBlockState(1); return; } i = end+2; setFormat(start,i-start,comment); inComment=false; continue; }
        if (text[i] == '"' || text[i] == '\'') {
            QChar quote = text[i++];
            while (i < text.size()) { if (text[i++] == quote) { if (quote == '"' && i < text.size() && text[i] == quote) { ++i; continue; } break; } if (quote == '\'' && i < text.size() && text[i-1] == '\\') ++i; }
            setFormat(start,i-start,quote == '"' ? string : numeric); continue;
        }
        if (text[i].isDigit()) { while (i < text.size() && (text[i].isLetterOrNumber() || text[i] == '.')) ++i; setFormat(start,i-start,numeric); continue; }
        if (text[i].isLetter() || text[i] == '_') {
            while (i < text.size() && (text[i].isLetterOrNumber() || text[i] == '_')) ++i;
            auto word = text.mid(start,i-start).toLower();
            static const QStringList keywords{"declare","lib","alias","ansi","unicode","any","public","private","option","dim","as","new","inc","dec","if","then","else","endif","for","each","in","redim","preserve","to","step","next","while","wend","and","or","xor","not","mod","true","false","byte","integer","long","float","double","boolean","short","type","date","currency","string","function","end","sub","return","exit","call","static","byval","byref","optional","const","select","case","is","do","loop","until","goto","on","error","resume","with"};
            static const QStringList basicNames{"format","vartype","typename","vbcurrency","vbbyte","vbshort","vbinteger","vblong","vbfloat","vbdouble","vbdate","vbstring","vbobject","vbboolean","vbuserdefinedtype","datetime","dateserial","timeserial","now","year","month","day","hour","minute","second","vbdayfirst","vbmonthfirst","vbyearfirst","val","left","right","mid","chr","asc","len","lenb","trim","ltrim","rtrim","lcase","ucase","instr","instrrev","strcomp","replace","space","strreverse","vbbinarycompare","vbtextcompare","vbusecompareoption","vbcr","vblf","vbcrlf","vbnewline","vbtab","vbnullstring","vbnullchar","vbback","vbformfeed","vbverticaltab"};
            static const QStringList mathNames{"sizeof","offsetof","writebytes","readbytes","pi","half_pi","two_pi","deg_to_rad","rad_to_deg","euler","sin","cos","tan","asin","acos","atan","atan2","sqrt","pow","sq","exp","log","log10","radians","degrees","floor","ceil","round","trunc","hypot","map","lerp","wrap","wrapangle","angledelta"};
            static const QStringList filterNames{"heapsort","shellsort","ansiptrtostring","unicodeptrtostring"};
            if (word=="elseif"||word=="enum"||word=="lset"||word=="sbyte"||word=="ushort"||word=="uinteger"||word=="ulong"||word=="wrap"||keywords.contains(word)) setFormat(start,i-start,keyword);
            else if (filterNames.contains(word))setFormat(start,i-start,native);
            else if (word=="rotl"||word=="rotr"||word=="rgb"||mathNames.contains(word))setFormat(start,i-start,native);
            else if (word=="pressed"||word=="released"||word=="presscount"||word=="releasecount"||word=="heldtime"||word=="helddown"||word=="every")setFormat(start,i-start,native);
            else if(word=="virtualjoy"||word=="virtualjoyaxis"||word=="virtualjoypovtype"||word=="ffbaxis"||word=="ffbeffectkind"||word=="xinput"||word=="xinputsubtype"||word=="xinputbatterytype"||word=="xinputbatterylevel"||word=="dualshock"||word=="dualshockmodel"||word=="bluetooth"||word=="audio"||word=="sound"||word=="audiowave")setFormat(start,i-start,native);
            else if (word=="vbtimercancel"||word=="clipboard"||word=="windows"||word=="processes"||word=="vbcftext"||word=="vbcfbitmap"||word=="vbcfmetafile"||word=="vbcfdib"||word=="vbcfpalette"||word=="vbcfunicodetext"||word=="vbcfemetafile"||word=="vbcffiles"||word=="vbcfdibv5"||word=="vbcflink"||word=="vbcfrtf"||basicNames.contains(word))setFormat(start,i-start,native);
            else if (word=="registry"||word=="controls"||word=="worker"||word=="process"||word=="memorykind"||word=="processaccess"||word=="windowstate"||word=="gui"||word=="guialign"||word=="guianchor"||word=="guilabel"||word=="guibutton"||word=="guitextbox"||word=="guicheckbox"||word=="guislider"||word=="guiprogress"||word=="guicanvas"||word=="guiframe"||word=="guicombobox"||word=="guilistbox"||word=="guiradio"||word=="dialog"||word=="dialogbuttons"||word=="dialogicon"||word=="dialogresult"||word=="dialoginputmode"||word=="dialogvalidation")setFormat(start,i-start,native);
            else if (word == "files" || word == "serial" || word == "hid" || word == "timer" || word == "thread" || word == "udp" || word == "split" || word == "keyboard" || word == "mouse" || word == "system" || word == "debug" || word == "err" || word == "joystick" || word == "wiimote" || word == "abs" || word == "clamp" || word == "deadzone" || word == "min" || word == "max" || word == "lbound" || word == "ubound") setFormat(start,i-start,native);
            continue;
        }
        const auto triple=text.mid(i,3);
        if(triple=="<<="||triple==">>="){setFormat(i,3,keyword);i+=3;continue;}
        static const QStringList operators{"++","--","+=","-=","*=","/=","&="};
        if(operators.contains(text.mid(i,2))){setFormat(i,2,keyword);i+=2;continue;}
        ++i;
    }
    setCurrentBlockState(0);
}
CodeEditor::CodeEditor(QWidget* parent) : QPlainTextEdit(parent), numbers_(new LineNumbers(this)) {
    setObjectName("codeEditor");
    setFont(QFont("Consolas",14)); setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
    setFrameStyle(QFrame::NoFrame);
    new CodeHighlighter(document());
    connect(this,&QPlainTextEdit::blockCountChanged,this,[this]{ setViewportMargins(numberWidth(),0,0,0); });
    connect(this,&QPlainTextEdit::updateRequest,this,[this](const QRect& r,int dy){ if(dy) numbers_->scroll(0,dy); else numbers_->update(0,r.y(),numbers_->width(),r.height()); if(r.contains(viewport()->rect())) setViewportMargins(numberWidth(),0,0,0); });
    connect(this,&QPlainTextEdit::cursorPositionChanged,this,&CodeEditor::cursorMoved);
    connect(this,&QPlainTextEdit::textChanged,this,[this]{ if(errorLine_ >= 0) clearError(); });
    setViewportMargins(numberWidth(),0,0,0); refreshSelections();
    activeBlock_=textCursor().block();
    snippet_=new SnippetSession(this);
}
int CodeEditor::numberWidth() const { return 50 + fontMetrics().horizontalAdvance('9') * QString::number(blockCount()).size(); }
void CodeEditor::resizeEvent(QResizeEvent* e) { QPlainTextEdit::resizeEvent(e); QRect r=contentsRect(); numbers_->setGeometry(r.left(),r.top(),numberWidth(),r.height()); }
void CodeEditor::paintNumbers(QPaintEvent* event) {
    QPainter painter(numbers_); painter.fillRect(event->rect(),QColor("#11141e")); painter.setFont(font());
    QTextBlock block = firstVisibleBlock(); int index=block.blockNumber();
    int top=qRound(blockBoundingGeometry(block).translated(contentOffset()).top()); int bottom=top+qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        if(block.isVisible()&&bottom>=event->rect().top()){
            auto mark=dynamic_cast<LineMark*>(block.userData());
            if(mark&&mark->breakpoint){painter.setPen(QColor("#ff939c"));painter.setBrush(QColor("#bd3449"));painter.drawEllipse(QPoint(11,top+fontMetrics().height()/2),6,6);}
            if(index+1==executionLine_){painter.setPen(QColor("#ffe17b"));painter.setBrush(QColor("#ffe17b"));QPolygon arrow;int mid=top+fontMetrics().height()/2;arrow<<QPoint(5,mid-5)<<QPoint(17,mid)<<QPoint(5,mid+5);painter.drawPolygon(arrow);}
            painter.setPen(index+1 == errorLine_ ? QColor("#ff747f") : QColor("#9298ab")); painter.drawText(22,top,numbers_->width()-37,fontMetrics().height(),Qt::AlignRight,QString::number(index+1)); }
        block=block.next(); top=bottom; bottom=top+qRound(blockBoundingRect(block).height()); ++index;
    }
}
void CodeEditor::refreshSelections() {
    QList<QTextEdit::ExtraSelection> selections;
    QTextEdit::ExtraSelection current; current.cursor=textCursor(); current.cursor.clearSelection(); current.format.setBackground(QColor("#171b29")); current.format.setProperty(QTextFormat::FullWidthSelection,true); selections << current;
    if(snippet_)selections.append(snippet_->selections());
    if (errorLine_ > 0) { auto b=document()->findBlockByNumber(errorLine_-1); if(b.isValid()){ QTextEdit::ExtraSelection error; error.cursor=QTextCursor(b); error.format.setBackground(QColor("#48202d")); error.format.setProperty(QTextFormat::FullWidthSelection,true); selections << error; } }
    if(executionLine_>0){auto block=document()->findBlockByNumber(executionLine_-1);if(block.isValid()){QTextEdit::ExtraSelection execution;execution.cursor=QTextCursor(block);execution.format.setBackground(QColor("#49401c"));execution.format.setProperty(QTextFormat::FullWidthSelection,true);selections<<execution;}}
    setExtraSelections(selections);numbers_->update();
}
void CodeEditor::showError(int line,int column) { errorLine_=line; auto block=document()->findBlockByNumber(line-1); if(block.isValid()){ QTextCursor c(block); c.setPosition(block.position()+basic::utf16Offset(block.text(),column)); setTextCursor(c); centerCursor(); } refreshSelections(); }
void CodeEditor::clearError() { errorLine_=-1; refreshSelections(); }
void CodeEditor::insertSnippet(const QString& text){snippet_->insert(text);}
bool CodeEditor::snippetActive()const{return snippet_&&snippet_->active();}
QString CodeEditor::snippetField()const{return snippet_?snippet_->current():QString();}
void CodeEditor::finishSnippet(){if(snippet_)snippet_->finish();}
void CodeEditor::toggleComment() {
    if(isReadOnly())return;
    QTextCursor original=textCursor(); int start=original.selectionStart(),end=original.selectionEnd();
    auto first=document()->findBlock(start),last=document()->findBlock(end);
    if (end > start && last.position() == end) last=last.previous();
    bool remove=true; for(auto b=first;b.isValid();b=b.next()){ if(!b.text().trimmed().startsWith("//") && !b.text().trimmed().isEmpty()) remove=false; if(b==last) break; }
    QTextCursor edit(document()); edit.beginEditBlock();
    for(auto b=last;b.isValid();b=b.previous()) { QString t=b.text(); int indent=0; while(indent<t.size() && t[indent].isSpace()) ++indent; edit.setPosition(b.position()+indent); if(remove && t.mid(indent,2)=="//"){ edit.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,2); edit.removeSelectedText(); } else if(!remove) edit.insertText("//"); if(b==first) break; }
    edit.endEditBlock();
}
void CodeEditor::keyPressEvent(QKeyEvent* e) {
    if(isReadOnly()){QPlainTextEdit::keyPressEvent(e);return;}
    if(e->key()==Qt::Key_T&&e->modifiers()==Qt::ControlModifier){formatIndented();return;}
    if(e->matches(QKeySequence::Undo)||e->matches(QKeySequence::Redo)) {
        formatting_=true;QPlainTextEdit::keyPressEvent(e);formatting_=false;activeBlock_=textCursor().block();refreshSelections();return;
    }
    if(e->key()==Qt::Key_F&&e->modifiers()==(Qt::ControlModifier|Qt::ShiftModifier)){formatDocument();return;}
    if (e->key()==Qt::Key_Slash && e->modifiers()==Qt::ControlModifier) { toggleComment(); return; }
    if(e->key()==Qt::Key_Backtab||(e->key()==Qt::Key_Tab&&e->modifiers()==Qt::ShiftModifier)){changeIndent(true);return;}
    if(e->key()==Qt::Key_Tab&&!(e->modifiers()&(Qt::ControlModifier|Qt::AltModifier))){if(textCursor().hasSelection())changeIndent(false);else insertPlainText("    ");return;}
    if (e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter) { QString line=textCursor().block().text(); QString indent; for(auto c:line){if(!c.isSpace())break;indent+=c;} indent.replace('\t',"    ");QPlainTextEdit::keyPressEvent(e); insertPlainText(indent); return; }
    QPlainTextEdit::keyPressEvent(e);
}
CodeEditor::~CodeEditor(){
    QObject::disconnect(this,nullptr,nullptr,nullptr);
    // Remove filters/queued controller callbacks while editor APIs are alive.
    const auto ownedChildren=children();
    for(auto child:ownedChildren)if(auto controller=dynamic_cast<EditorAssistance*>(child))delete controller;
    delete snippet_;snippet_=nullptr;
}
void CodeEditor::setPlainText(const QString& text) {
    finishSnippet();
    formatting_=true;executionLine_=-1;QPlainTextEdit::setPlainText(text);formatting_=false;activeBlock_=textCursor().block();refreshSelections();
}
void CodeEditor::setFormattingContext(std::function<QStringList()> sources,int index){sources_=std::move(sources);sourceIndex_=index;}
QStringList CodeEditor::formattingSources()const {
    auto sources=sources_?sources_():QStringList{toPlainText()};
    if(sourceIndex_<0||sourceIndex_>=sources.size())return {};
    sources[sourceIndex_]=toPlainText();return sources;
}
void CodeEditor::applyFormatting(const QVector<basic::Edit>& edits) {
    if(edits.isEmpty()||isReadOnly())return;
    auto cursor=textCursor();int position=basic::mapPosition(cursor.position(),edits),anchor=basic::mapPosition(cursor.anchor(),edits);
    int vertical=verticalScrollBar()->value(),horizontal=horizontalScrollBar()->value();
    bool previousSnippetFormatting=snippetFormatting_;formatting_=true;snippetFormatting_=true;
    QTextCursor edit(document());edit.beginEditBlock();
    for(auto i=edits.crbegin();i!=edits.crend();++i){edit.setPosition(i->start);edit.setPosition(i->start+i->length,QTextCursor::KeepAnchor);if(snippet_)snippet_->formatEdit(i->start,i->length,i->replacement.size());edit.insertText(i->replacement);}
    edit.endEditBlock();
    cursor=QTextCursor(document());cursor.setPosition(anchor);cursor.setPosition(position,QTextCursor::KeepAnchor);setTextCursor(cursor);
    verticalScrollBar()->setValue(vertical);horizontalScrollBar()->setValue(horizontal);
    snippetFormatting_=previousSnippetFormatting;formatting_=false;activeBlock_=textCursor().block();refreshSelections();
}
void CodeEditor::formatBlock(int line) {
    if(formatting_||isReadOnly()||line<0)return;
    applyFormatting(basic::formatLine(formattingSources(),sourceIndex_,line));
}
void CodeEditor::formatCurrentLine(){formatBlock(textCursor().blockNumber());}
void CodeEditor::formatDocument(){if(!formatting_&&!isReadOnly())applyFormatting(basic::formatDocument(formattingSources(),sourceIndex_));}
void CodeEditor::cursorMoved() {
    if(!formatting_) {
        auto previous=activeBlock_;activeBlock_=textCursor().block();
        if(previous.isValid()&&previous!=activeBlock_&&!isReadOnly())formatBlock(previous.blockNumber());
        activeBlock_=textCursor().block();
    }
    refreshSelections();
}
void CodeEditor::focusOutEvent(QFocusEvent* event){formatCurrentLine();QPlainTextEdit::focusOutEvent(event);}
void CodeEditor::insertFromMimeData(const QMimeData* source) {
    if(isReadOnly())return;
    int first=document()->findBlock(textCursor().selectionStart()).blockNumber();
    formatting_=true;QPlainTextEdit::insertFromMimeData(source);formatting_=false;activeBlock_=textCursor().block();
    int last=textCursor().blockNumber();
    if(last>first)applyFormatting(basic::formatLines(formattingSources(),sourceIndex_,first,last-1));
}
void CodeEditor::changeIndent(bool remove) {
    if(isReadOnly())return;
    auto cursor=textCursor();auto first=document()->findBlock(cursor.selectionStart()),last=document()->findBlock(cursor.selectionEnd());
    if(cursor.hasSelection()&&last.position()==cursor.selectionEnd()&&last!=first)last=last.previous();
    QVector<basic::Edit> edits;
    for(auto block=first;block.isValid();block=block.next()) {
        if(remove){QString text=block.text();int length=0;if(text.startsWith('\t'))length=1;else while(length<4&&length<text.size()&&text[length]==' ')++length;if(length)edits.push_back({block.position(),length,{}});}
        else edits.push_back({block.position(),0,"    "});
        if(block==last)break;
    }
    applyFormatting(edits);
}

void CodeEditor::formatIndented(){
    if(isReadOnly()||formatting_)return;
    bool previous=snippetFormatting_;snippetFormatting_=true;QTextCursor edit(document());edit.beginEditBlock();formatDocument();applyFormatting(basic::indentDocument(toPlainText()));edit.endEditBlock();snippetFormatting_=previous;
}
bool CodeEditor::findText(const QString& query,bool sensitive,bool backwards){
    if(query.isEmpty())return false;
    auto original=textCursor();QTextDocument::FindFlags flags;
    if(sensitive)flags|=QTextDocument::FindCaseSensitively;
    if(backwards)flags|=QTextDocument::FindBackward;
    if(find(query,flags))return true;
    auto cursor=textCursor();cursor.movePosition(backwards?QTextCursor::End:QTextCursor::Start);setTextCursor(cursor);
    if(find(query,flags))return true;
    setTextCursor(original);return false;
}
void CodeEditor::showExecution(int line,int column){
    executionLine_=line;auto block=document()->findBlockByNumber(line-1);
    if(block.isValid()){int offset=basic::utf16Offset(block.text(),column);QTextCursor cursor(block);cursor.setPosition(block.position()+std::min(offset,block.length()-1));setTextCursor(cursor);ensureCursorVisible();}
    refreshSelections();
}
void CodeEditor::clearExecution(){executionLine_=-1;refreshSelections();}
int CodeEditor::lineAtY(int y)const{auto block=firstVisibleBlock();while(block.isValid()){int top=qRound(blockBoundingGeometry(block).translated(contentOffset()).top());int bottom=top+qRound(blockBoundingRect(block).height());if(y>=top&&y<bottom)return block.blockNumber()+1;block=block.next();}return -1;}
QList<int> CodeEditor::breakpoints()const{QList<int> result;for(auto block=document()->begin();block.isValid();block=block.next())if(auto mark=dynamic_cast<LineMark*>(block.userData());mark&&mark->breakpoint)result.push_back(block.blockNumber()+1);return result;}
void CodeEditor::setBreakpoints(const QList<int>& lines){
    for(auto block=document()->begin();block.isValid();block=block.next())if(auto mark=dynamic_cast<LineMark*>(block.userData()))mark->breakpoint=false;
    for(int line:lines){auto block=document()->findBlockByNumber(line-1);if(block.isValid()){auto mark=dynamic_cast<LineMark*>(block.userData());if(!mark){mark=new LineMark;block.setUserData(mark);}mark->breakpoint=true;}}
    numbers_->update();emit breakpointsChanged();
}
void CodeEditor::toggleBreakpoint(int line){
    if(line<0)line=textCursor().blockNumber()+1;
    auto block=document()->findBlockByNumber(line-1);if(!block.isValid())return;
    auto mark=dynamic_cast<LineMark*>(block.userData());
    if(!mark||!mark->breakpoint){
        if(breakpointAllowed_){if(!breakpointAllowed_(line))return;}
        else{auto text=block.text().trimmed();static const QRegularExpression declaration("^(dim|const|type|declare|function|sub|end\\s+(type|function|sub))\\b",QRegularExpression::CaseInsensitiveOption);if(text.isEmpty()||text.startsWith("//")||declaration.match(text).hasMatch())return;}
    }
    if(!mark){mark=new LineMark;block.setUserData(mark);}mark->breakpoint=!mark->breakpoint;numbers_->update();emit breakpointsChanged();
}
