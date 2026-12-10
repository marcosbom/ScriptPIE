#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
struct WindowsSignature {std::string_view result,args;size_t required;};
const WindowsSignature* windowsSignature(std::string_view name);
enum class WindowState : int64_t {Hide=0,Show=1,Minimize=2,Maximize=3,Restore=4};
std::optional<int64_t> windowStateConstant(std::string_view name);
struct WindowRect {int32_t x=0,y=0,width=0,height=0;};
class WindowService {
public:
    virtual ~WindowService()=default;
    virtual int64_t active()const=0;
    virtual bool exists(int64_t)const=0;
    virtual std::vector<int64_t> find(std::string_view utf16,uint32_t pid,bool first,Location)const=0;
    virtual std::string title(int64_t,Location)const=0; // UTF-16LE
    virtual uint32_t processId(int64_t,Location)const=0;
    virtual WindowRect rect(int64_t,Location)const=0;
    virtual WindowRect clientRect(int64_t,Location)const=0;
    virtual WindowRect monitorRect(int64_t,Location)const=0; // 0 selects primary monitor.
    virtual bool activate(int64_t,Location)const=0;
    virtual bool move(int64_t,WindowRect,Location)const=0;
    virtual bool setBorderless(int64_t,bool,Location)const=0;
    virtual bool setTopMost(int64_t,bool,Location)const=0;
    virtual uint32_t style(int64_t,bool extended,Location)const=0;
    virtual bool setStyle(int64_t,bool extended,uint32_t,Location)const=0;
    virtual bool setState(int64_t,WindowState,Location)const=0;
    virtual bool setOpacity(int64_t,uint8_t,Location)const=0;
};
}
