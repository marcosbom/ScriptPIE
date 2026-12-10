#pragma once
#include "Script.h"
#include <string_view>
#include <filesystem>
#include <optional>

namespace pie::detail {
struct FilesSignature { const char* result; const char* arguments; size_t required; };
bool filesProperty(std::string_view name);
const FilesSignature* filesSignature(std::string_view name);
bool filesBinaryMethod(std::string_view name);
std::filesystem::path filesStreamPath(const Value&,StringCode,bool create,Location);
std::string filesReadRaw(const Value& source,StringCode code,Location at);
void filesWriteRaw(const Value& target,StringCode code,std::string_view bytes,bool overwrite,Location at);
using FilesResult=std::variant<Value,std::vector<std::string>>;
FilesResult filesOperation(std::string_view name,const std::vector<std::optional<Value>>& arguments,
                           StringCode code,Location at,const std::function<void()>& checkpoint);
}
