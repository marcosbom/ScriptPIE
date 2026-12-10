#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
struct ClipboardSignature {const char* result;const char* args;};
const ClipboardSignature* clipboardSignature(std::string_view name);
std::optional<int64_t> clipboardConstant(std::string_view name);
class ClipboardService {
public:
    virtual ~ClipboardService()=default;
    virtual bool getFormat(int64_t,Location)const=0;
    virtual void setText(std::string_view utf16le,Location)const=0;
    virtual std::string getText(Location)const=0;
    virtual std::optional<std::string> picture(std::string_view format,Location)const=0;
    virtual void clear(Location)const=0;
};
}
