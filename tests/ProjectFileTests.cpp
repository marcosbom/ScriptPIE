#include "IDE/ProjectFile.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <iostream>
#include <stdexcept>
int checks=0;void require(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
QByteArray bytes(const QJsonObject& object){return QJsonDocument(object).toJson();}
QByteArray read(const QString& path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};return file.readAll();}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    QJsonObject base{{"format","ScriptPIE"},{"version",3},{"loop","// ação😀\nDim n As Long\nn++\n"},{"functions","// módulo\n"},{"initialization",""}};basic::ProjectData data;QString error;
    require(basic::ProjectFile::decode(bytes(base),data,error)&&data.fps==60&&!data.hasWatch,"minimal project defaults");
    auto scoped=base;scoped["initialization"]="Public Baud As Long = 115200\n// ação\n";
    scoped["breakpoints"]=QJsonArray{QJsonArray{0,3},QJsonArray{1,2},QJsonArray{2,1},QJsonArray{2,1}};
    basic::ProjectData modern,reloaded;
    require(basic::ProjectFile::decode(bytes(scoped),modern,error)&&modern.breakpoints.size()==3,"v3 validates three documents");
    require(basic::ProjectFile::decode(basic::ProjectFile::encode(modern),reloaded,error)&&reloaded.initialization==modern.initialization&&reloaded.breakpoints==modern.breakpoints,"v3 round trips startup source and breakpoints");
    auto full=base;full["fps"]=90;full["layoutVersion"]=2;full["watch"]=QJsonArray{"n","ação😀",""};full["horizontal"]=QString::fromLatin1(QByteArray("splitter state").toBase64());full["breakpoints"]=QJsonArray{QJsonArray{0,3},QJsonArray{1,2},QJsonArray{0,3}};full["authorMetadata"]=QJsonObject{{"label","ação"}};
    require(basic::ProjectFile::decode(bytes(full),data,error)&&data.fps==90&&data.layoutVersion==2&&data.watch.size()==2,"modern project UI fields");require(data.breakpoints.size()==2&&data.splitters.value("horizontal")=="splitter state","breakpoints deduplicated and binary state decoded");
    auto encoded=basic::ProjectFile::encode(data);basic::ProjectData round;require(basic::ProjectFile::decode(encoded,round,error)&&round.loop==data.loop&&round.functions==data.functions,"Unicode source roundtrip");require(round.extensions["authorMetadata"]==full["authorMetadata"],"unknown metadata preserved");
    for(int rate:{0,30,60,90,120}){data.fps=rate;require(basic::ProjectFile::decode(basic::ProjectFile::encode(data),round,error)&&round.fps==rate,"all selectable FPS roundtrip");}
    auto unknownRate=base;unknownRate["fps"]=100;require(basic::ProjectFile::decode(bytes(unknownRate),round,error)&&round.fps==60,"unlisted combo FPS falls back to 60");
    auto fail=[&](QJsonObject object){basic::ProjectData sentinel;sentinel.loop="unchanged";require(!basic::ProjectFile::decode(bytes(object),sentinel,error)&&sentinel.loop=="unchanged"&&!error.isEmpty(),"invalid project rejected before applying any state");};
    auto bad=base;bad["version"]=2;fail(bad);bad=base;bad["version"]=1;fail(bad);bad=base;bad["version"]=3.1;fail(bad);bad=base;bad["format"]="other";fail(bad);bad=base;bad.remove("functions");fail(bad);bad=base;bad.remove("initialization");fail(bad);bad=base;bad["loop"]=3;fail(bad);bad=base;bad["watch"]=42;fail(bad);bad=base;bad["watch"]=QJsonArray{"n",2};fail(bad);bad=base;bad["fps"]="60";fail(bad);bad=base;bad["fps"]=1001;fail(bad);bad=base;bad["horizontal"]=9;fail(bad);bad=base;bad["layoutVersion"]=-1;fail(bad);bad=base;bad["breakpoints"]=QJsonArray{QJsonArray{3,1}};fail(bad);bad=base;bad["breakpoints"]=QJsonArray{QJsonArray{0,0}};fail(bad);bad=base;bad["breakpoints"]=QJsonArray{QJsonArray{0,1.5}};fail(bad);
    const QJsonObject spi{{"kind","spi"},{"name","Add.spi"},{"size",7},{"modified","2026-12-09T12:34:56Z"},{"sha256",QString(64,'a')},{"extra","preservar"}};
    auto duplicate=spi;duplicate["name"]="ADD.SPI";
    auto properties=base;
    properties["properties"]=QJsonObject{{"name","Ação"},{"custom",123},{"dependencies",QJsonArray{spi,duplicate}}};
    require(basic::ProjectFile::decode(bytes(properties),round,error),"properties load");
    require(round.properties["dependencies"].toArray()==QJsonArray{spi},"case-insensitive dedup and nested unknowns preserved");
    require(basic::ProjectFile::decode(basic::ProjectFile::encode(round),reloaded,error)&&reloaded.properties==round.properties,"properties roundtrip");
    auto invalid=spi;invalid["name"]="../Add.spi";
    bad=base;bad["properties"]=QJsonObject{{"dependencies",QJsonArray{invalid}}};fail(bad);
    invalid=spi;invalid["size"]=10000001;
    bad["properties"]=QJsonObject{{"dependencies",QJsonArray{invalid}}};fail(bad);
    bad["properties"]=QJsonObject{{"name",QString(81,'a')}};fail(bad);
    require(!basic::ProjectFile::decode("{broken",round,error)&&error.contains("byte"),"JSON diagnostic includes byte offset");auto invalidUtf8=bytes(base);invalidUtf8.insert(invalidUtf8.indexOf("ação"),char(0xff));require(!basic::ProjectFile::decode(invalidUtf8,round,error)&&error.contains("UTF-8"),"invalid UTF8 cannot silently replace source text");
    require(basic::ProjectFile::decode(QByteArray::fromHex("efbbbf")+bytes(base),round,error),"UTF8 BOM accepted");
    QTemporaryDir temp;require(temp.isValid(),"temporary project directory");QString path=temp.path()+"/ação projeto.spie";data.fps=90;require(basic::ProjectFile::write(path,data,error),"atomic save to Unicode path");auto original=read(path);require(basic::ProjectFile::read(path,round,error)&&round.loop==data.loop,"saved project loads");
    basic::ProjectData oversized=data;oversized.loop=QString(basic::ProjectFile::MaximumBytes,'x');require(!basic::ProjectFile::write(path,oversized,error)&&read(path)==original,"oversized save preserves previous file");
    require(!basic::ProjectFile::write(temp.path()+"/missing/Project.spie",data,error),"write failure reported");round.loop="sentinel";require(!basic::ProjectFile::read(temp.path()+"/absent.spie",round,error)&&round.loop=="sentinel","read failure preserves in-memory state");
    auto corruptLayout=base;corruptLayout["horizontal"]="%%%";require(basic::ProjectFile::decode(bytes(corruptLayout),round,error)&&round.splitters.isEmpty(),"unusable optional splitter state does not discard source");
    std::cout<<"PASS: "<<checks<<" project checks (v3, UTF8/properties, validation before apply and atomic persistence)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
