#include "IDE/SourcePosition.h"
#include "IDE/CodeEditor.h"
#include "Core/Script.h"
#include <QApplication>
#include <iostream>
#include <stdexcept>
int checks=0;void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
int main(int argc,char** argv){QApplication app(argc,argv);try{
    auto resolver=[](const std::string&,pie::PropertyInfo&){return false;};
    QString line="\tDebug.Print(\"ação😀é\"): n = 1 / 0";int slash=line.indexOf('/'),byte=basic::utf8Column(line,slash);
    require(byte>slash+1,"Core byte column differs after multibyte text");require(basic::utf16Offset(line,byte)==slash,"byte to Qt cursor offset");
    require(basic::displayColumn("a😀b",3)==3,"emoji occupies one visual column");require(basic::displayColumn("éx",2)==2,"combining accent is one grapheme");require(basic::displayColumn("\tX",1)==5,"tab expands to four-column stop");
    require(basic::utf16Offset("ação",0)==0&&basic::utf16Offset("ação",999)==4,"column clamps to source bounds");
    require(basic::utf16Offset("😀",2)==0&&basic::utf16Offset("😀",5)==2,"UTF8 continuation cannot split surrogate pair");require(basic::utf8Column("😀",1)==1,"UTF16 surrogate interior snaps to start");
    CodeEditor editor;editor.setPlainText(line);editor.showError(1,byte);require(editor.textCursor().positionInBlock()==slash,"error navigation uses UTF8 column");editor.showExecution(1,byte);require(editor.textCursor().positionInBlock()==slash,"execution uses same conversion");
    auto runtimeError=[&](QString main,QString functions,int document,int row){
        auto source=document?functions:main;auto physical=source.split('\n').value(row-1);int expected=physical.indexOf('/');
        bool caught=false;try{auto program=pie::compile(main.toUtf8().toStdString(),functions.toUtf8().toStdString(),resolver);pie::Runtime runtime(program);runtime.cycle({});}catch(const pie::Error& error){caught=true;require(error.where.document==document&&error.where.line==row,"runtime source document/line");require(error.where.column==basic::utf8Column(physical,expected),"Core preserves byte column contract");editor.setPlainText(source);editor.showError(row,error.where.column);require(editor.textCursor().positionInBlock()==expected,"runtime diagnostic navigates after accents/emoji");require(basic::displayColumn(physical,basic::utf16Offset(physical,error.where.column))==basic::displayColumn(physical,expected),"visible diagnostic column matches caret");}require(caught,"division error caught");
    };
    runtimeError("Dim n As Long\nDebug.Print(\"ação😀é\"): n = 1 / 0\n",{},0,2);
    runtimeError("Dim n As Long = F()\n","Function F() As Long\n\tDebug.Print(\"ação😀\"): Return 1 / 0\nEnd Function\n",1,2);
    QString invalid="Debug.Print(\"ação😀\"): @\n";bool syntax=false;try{pie::compile(invalid.toUtf8().toStdString(),resolver);}catch(const pie::Error& error){syntax=true;require(error.where.column==basic::utf8Column(invalid,invalid.indexOf('@')),"lexer error byte column after Unicode");editor.setPlainText(invalid);editor.showError(1,error.where.column);require(editor.textCursor().positionInBlock()==invalid.indexOf('@'),"compile diagnostic exact caret");}require(syntax,"syntax diagnostic caught");
    std::cout<<"PASS: "<<checks<<" diagnostic checks (UTF8/UTF16/graphemes/tabs, compile/runtime and both source tabs)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
