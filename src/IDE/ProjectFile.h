#pragma once
#include "Core/ProjectProperties.h"
#include <QStringList>
#include <QJsonObject>
#include <QMap>
#include <QVector>
namespace basic {
struct ProjectData {
    QString loop,functions,initialization;
    QStringList watch;
    bool hasWatch=false;
    int fps=60,layoutVersion=0;
    QMap<QString,QByteArray> splitters;
    QVector<QPair<int,int>> breakpoints;
    QJsonObject extensions;
    QJsonObject properties;
};
bool decodeProjectProperties(const QJsonObject& properties, std::vector<pie::ProjectDependency>& dependencies,
                             QString& error);
class ProjectFile {
public:
    static constexpr int Version=pie::ProjectFileVersion;
    static constexpr int MaximumBytes=4*1024*1024;
    static bool decode(const QByteArray& bytes,ProjectData& result,QString& error);
    static QByteArray encode(const ProjectData& data);
    static bool read(const QString& path,ProjectData& result,QString& error);
    static bool write(const QString& path,const ProjectData& data,QString& error);
};
}
