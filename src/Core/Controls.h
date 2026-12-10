#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
struct ControlsSignature {std::string_view result,args;};
const ControlsSignature* controlsSignature(std::string_view name);
inline constexpr size_t MaxControlTextUnits=32767;
class ControlService {
public:
    virtual ~ControlService()=default;
    virtual std::vector<int64_t> list(int64_t window,Location)const=0;
    virtual int64_t findById(int64_t window,int32_t id,Location)const=0;
    virtual int32_t id(int64_t control,Location)const=0;
    virtual std::string className(int64_t control,Location)const=0; // UTF-16LE
    virtual std::string getText(int64_t control,Location)const=0; // UTF-16LE
    virtual bool setText(int64_t control,std::string_view utf16,Location)const=0;
    virtual bool click(int64_t control,Location)const=0;
};
}
