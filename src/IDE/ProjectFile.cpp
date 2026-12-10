#include "ProjectFile.h"
#include "Common/MiniJson.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <QStringConverter>
#include <QSet>
#include <cmath>
#include <algorithm>
namespace basic {
namespace {
bool integer(const QJsonValue& value){return value.isDouble()&&std::isfinite(value.toDouble())&&std::trunc(value.toDouble())==value.toDouble();}
}
bool decodeProjectProperties(const QJsonObject& properties,std::vector<pie::ProjectDependency>& dependencies,
                             QString& error){
    pie::minijson::Value parsed;
    std::string detail;
    const auto bytes=QJsonDocument(properties).toJson(QJsonDocument::Compact);
    if(!pie::minijson::parse(std::string_view(bytes.constData(),bytes.size()),parsed,detail)||
       !pie::parseProjectProperties(parsed,dependencies,detail)){
        error=QString::fromUtf8(detail);
        return false;
    }
    error.clear();
    return true;
}
bool ProjectFile::decode(const QByteArray& bytes,ProjectData& result,QString& error){
    auto fail=[&](QString message){error=std::move(message);return false;};
    if(bytes.size()>MaximumBytes)return fail("O projeto excede 4 MiB.");
    QStringDecoder decoder(QStringDecoder::Utf8);QString decoded=decoder(bytes);Q_UNUSED(decoded);if(decoder.hasError())return fail("O projeto deve estar codificado em UTF-8 válido.");
    QJsonParseError parse;auto document=QJsonDocument::fromJson(bytes,&parse);
    if(parse.error!=QJsonParseError::NoError)return fail(QString("JSON inválido no byte %1: %2").arg(parse.offset+1).arg(parse.errorString()));
    if(!document.isObject())return fail("A raiz do projeto deve ser um objeto JSON.");
    auto object=document.object();
    if(object["format"]!="ScriptPIE")return fail("Formato de projeto diferente de ScriptPIE.");
    if(object["version"].toDouble()!=Version)return fail("Versão de projeto não suportada; esperado .spie v3.");
    if(!object["loop"].isString()||!object["functions"].isString())return fail("O projeto deve conter os textos loop e functions.");
    ProjectData data;data.loop=object["loop"].toString();data.functions=object["functions"].toString();
    if(!object["initialization"].isString())return fail("O projeto deve conter o texto initialization.");
    data.initialization=object["initialization"].toString();
    if(object.contains("properties")){
        if(!object["properties"].isObject())return fail("properties deve ser um objeto JSON.");
        data.properties=object["properties"].toObject();
        std::vector<pie::ProjectDependency> dependencies;
        if(!decodeProjectProperties(data.properties,dependencies,error))return false;
        if(data.properties.contains("dependencies")){
            QJsonArray unique;
            QSet<QString> seen;
            for(const auto& entry:data.properties["dependencies"].toArray()){
                const auto name=QString::fromUtf8(pie::lower(entry.toObject()["name"].toString().toStdString()));
                if(!seen.contains(name)){seen.insert(name);unique.append(entry);}
            }
            data.properties["dependencies"]=unique;
        }
    }
    if(object.contains("fps")){
        if(!integer(object["fps"])||object["fps"].toDouble()<0||object["fps"].toDouble()>1000)return fail("fps deve ser um inteiro de 0 a 1000.");
        int rate=object["fps"].toInt();data.fps=QList<int>{0,30,60,90,120}.contains(rate)?rate:60;
    }
    if(object.contains("layoutVersion")){if(!integer(object["layoutVersion"])||object["layoutVersion"].toDouble()<0||object["layoutVersion"].toDouble()>2147483647)return fail("layoutVersion inválido.");data.layoutVersion=object["layoutVersion"].toInt();}
    if(object.contains("watch")){
        if(!object["watch"].isArray())return fail("watch deve ser uma lista de expressões de texto.");
        data.hasWatch=true;
        for(const auto& value:object["watch"].toArray()){if(!value.isString())return fail("Cada entrada do Watch deve ser texto.");if(!value.toString().trimmed().isEmpty())data.watch<<value.toString();}
    }
    for(const auto& key:QStringList{"horizontal","vertical","left"})if(object.contains(key)){
        if(!object[key].isString())return fail("A configuração de divisórias "+key+" deve ser texto Base64.");
        auto value=QByteArray::fromBase64(object[key].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);if(!value.isNull())data.splitters[key]=value;
    }
    if(object.contains("breakpoints")){
        if(!object["breakpoints"].isArray())return fail("breakpoints deve ser uma lista de pares [aba, linha].");
        QSet<QString> seen;
        for(const auto& value:object["breakpoints"].toArray()){
            auto pair=value.toArray();if(!value.isArray()||pair.size()!=2||!integer(pair[0])||!integer(pair[1])||pair[0].toDouble()<0||pair[0].toDouble()>2||pair[1].toDouble()<1||pair[1].toDouble()>2147483647)return fail("Breakpoint inválido: informe uma aba válida e linha positiva.");
            int doc=pair[0].toInt(),line=pair[1].toInt();QString key=QString::number(doc)+":"+QString::number(line);if(!seen.contains(key)){seen.insert(key);data.breakpoints.push_back({doc,line});}
        }
    }
    data.extensions=object;for(const auto& key:QStringList{"format","version","loop","functions","initialization","properties","fps","fpsIndex","layoutVersion","watch","horizontal","vertical","left","breakpoints"})data.extensions.remove(key);
    result=std::move(data);error.clear();return true;
}
QByteArray ProjectFile::encode(const ProjectData& data){
    QJsonObject object=data.extensions;object["format"]="ScriptPIE";object["version"]=Version;object["loop"]=data.loop;object["functions"]=data.functions;
    object["initialization"]=data.initialization;
    if(!data.properties.isEmpty())object["properties"]=data.properties;
    object["fps"]=data.fps;object["layoutVersion"]=data.layoutVersion;
    QJsonArray watch;for(const auto& expression:data.watch)watch.append(expression);object["watch"]=watch;
    for(auto it=data.splitters.begin();it!=data.splitters.end();++it)object[it.key()]=QString::fromLatin1(it.value().toBase64());
    if(!data.breakpoints.isEmpty()){QJsonArray points;for(auto pair:data.breakpoints)points.append(QJsonArray{pair.first,pair.second});object["breakpoints"]=points;}else object.remove("breakpoints");
    return QJsonDocument(object).toJson();
}
bool ProjectFile::read(const QString& path,ProjectData& result,QString& error){
    QFile file(path);if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return false;}if(file.size()>MaximumBytes){error="O projeto excede 4 MiB.";return false;}return decode(file.readAll(),result,error);
}
bool ProjectFile::write(const QString& path,const ProjectData& data,QString& error){
    auto bytes=encode(data);if(bytes.size()>MaximumBytes){error="O projeto excede 4 MiB; o arquivo anterior foi preservado.";return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}error.clear();return true;
}
}
