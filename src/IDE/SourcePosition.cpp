#include "SourcePosition.h"
#include <QTextBoundaryFinder>
#include <algorithm>
namespace basic {
int utf16Offset(const QString& line,int column){
    int bytes=std::max(0,column-1),used=0,offset=0;
    while(offset<line.size()){
        int units=line[offset].isHighSurrogate()&&offset+1<line.size()&&line[offset+1].isLowSurrogate()?2:1;
        int length=line.mid(offset,units).toUtf8().size();if(used+length>bytes)break;used+=length;offset+=units;
    }
    return offset;
}
int utf8Column(const QString& line,int offset){
    offset=std::clamp(offset,0,int(line.size()));if(offset>0&&offset<line.size()&&line[offset].isLowSurrogate()&&line[offset-1].isHighSurrogate())--offset;
    return line.left(offset).toUtf8().size()+1;
}
int displayColumn(const QString& line,int offset,int tabWidth){
    offset=std::clamp(offset,0,int(line.size()));tabWidth=std::max(1,tabWidth);int column=0,start=0;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme,line);
    for(int end=finder.toNextBoundary();end>=0&&end<=offset;end=finder.toNextBoundary()){
        if(line.mid(start,end-start)=="\t")column+=tabWidth-column%tabWidth;else ++column;start=end;
    }
    return column+1;
}
}
