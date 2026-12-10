#pragma once
#include <QString>
namespace basic {
// Core columns are one-based UTF-8 byte offsets; Qt cursors use UTF-16 offsets.
int utf16Offset(const QString& line,int utf8Column);
int utf8Column(const QString& line,int utf16Offset);
// Human-readable column: graphemes, with tabs expanded to four-column stops.
int displayColumn(const QString& line,int utf16Offset,int tabWidth=4);
}
