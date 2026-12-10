#pragma once
#include "Script.h"
namespace pie {
struct AnsiCodec {
    std::function<std::string(const std::string&,Location)> encode,decode; // UTF-8 <-> host ANSI bytes.
};
void configureAnsiCodec(AnsiCodec codec); // Host initialization before compiling scripts; immutable atomic snapshot.
const char* stringCodeName(StringCode code);
std::string utf8ToCp1252(const std::string& utf8,Location at={});
std::string cp1252ToUtf8(const std::string& bytes);
void validateUtf8(const std::string&,Location at={},const std::function<void()>& pulse={});
StringValue encodeString(const std::string& utf8,StringCode code,Location at={});
std::string stringToUtf8(const StringValue& bytes,StringCode code,Location at={});
std::string stringForDisplay(const StringValue& bytes);
size_t stringLength(const StringValue& bytes,StringCode code,Location at={});
uint32_t readStringCharacter(const StringValue& bytes,StringCode code,size_t& position,Location at={});
StringValue encodeCharacter(uint32_t codePoint,StringCode code,Location at={});
Properties stringsForDisplay(Properties values,StringCode code);
}
