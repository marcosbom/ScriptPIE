#pragma once
#include "Script.h"
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pie {
enum class GuiAlign : int64_t {Left=0,Center=1,Right=2};
enum class GuiAnchor : int64_t {
    TopLeft=0,TopCenter=1,TopRight=2,
    MiddleLeft=3,Center=4,MiddleRight=5,
    BottomLeft=6,BottomCenter=7,BottomRight=8
};
enum class GuiControlKind {Label,Button,TextBox,CheckBox,Slider,Progress,Canvas,Frame,ComboBox,ListBox,Radio};

struct GuiSignature {std::string_view result,args;size_t required;};
struct GuiPropertyInfo {const char* type;bool writable;};

bool guiControlType(std::string_view type);
std::optional<GuiControlKind> guiControlKindFromType(std::string_view type);
std::string_view guiControlTypeName(GuiControlKind kind);
std::string_view guiControlDisplayPrefix(GuiControlKind kind);
std::optional<GuiControlKind> guiControlKindFromMember(std::string_view name);
std::optional<int64_t> guiAlignConstant(std::string_view name);
std::optional<int64_t> guiAnchorConstant(std::string_view name);
void computeGuiAnchorPosition(int64_t areaLeft,int64_t areaTop,int64_t areaWidth,int64_t areaHeight,
                              int64_t winWidth,int64_t winHeight,GuiAnchor anchor,int64_t marginX,int64_t marginY,
                              int64_t& outX,int64_t& outY);

const GuiPropertyInfo* guiProperty(std::string_view member);
const GuiSignature* guiMethod(std::string_view member);
const GuiPropertyInfo* guiControlProperty(GuiControlKind kind,std::string_view member);
const GuiSignature* guiControlMethod(GuiControlKind kind,std::string_view member);

bool guiMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member);
bool guiControlMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,GuiControlKind& kind,std::string& member);

struct CanvasSurface {
    int width=0,height=0;
    uint32_t defaultFill=0xFF10141Cu;
    std::vector<uint32_t> back;
    mutable std::mutex frontMutex;
    std::vector<uint32_t> front;
    int frontWidth=0,frontHeight=0;
    uint64_t generation=0;

    void resize(int w,int h,uint32_t fill);
    void clear(uint32_t color);
    void pixel(int x,int y,uint32_t color);
    void line(int x1,int y1,int x2,int y2,uint32_t color,int thickness);
    void rect(int x,int y,int w,int h,uint32_t color,bool filled);
    void circle(int cx,int cy,int radius,uint32_t color,bool filled);
    void scroll(int dx,int dy,uint32_t fillColor);
    void blitArgb(int dstX,int dstY,const uint32_t* pixels,int srcW,int srcH,int drawW=0,int drawH=0);
    void present();
};

class GuiWindowHandle;

struct GuiControlObject {
    GuiControlKind kind=GuiControlKind::Label;
    std::string name; // Canonical display name (e.g. "Nome1", "Label1").
    std::string key;  // Case-folded lookup key.
    uint32_t id=0;
    int64_t x=0,y=0,width=120,height=28;
    bool visible=true,enabled=true;
    uint32_t backColor=0;
    uint32_t foreColor=0xFFF0F0F0u;
    std::string fontName="Segoe UI";
    int64_t fontSize=11;
    bool bold=false,italic=false;
    std::string tooltip;

    // Kind-specific state
    std::string caption;
    GuiAlign align=GuiAlign::Left;
    bool readOnly=false,multiLine=false,password=false;
    int64_t maxLength=0;
    bool pendingScrollBottom=false;
    bool checked=false;
    std::string group;
    int64_t value=0,minValue=0,maxValue=100,step=1;
    std::vector<std::string> items;
    int64_t selectedIndex=-1;
    uint64_t itemsGeneration=0;

    // Cycle-snapshotted events (updated at cycle start, stable throughout cycle)
    bool cycleClicked=false,cycleChanged=false,cycleDown=false;
    bool cycleFocused=false,cycleHover=false;
    int64_t cycleMouseX=-1,cycleMouseY=-1;
    bool cycleMouseOver=false,cycleMouseDown=false,cycleMouseClicked=false,cycleMouseRightClicked=false;

    // Pending events written by UI thread under owner->eventMutex
    bool pendingClicked=false,pendingChanged=false,liveDown=false;
    bool liveFocused=false,liveHover=false;
    bool hasLiveText=false,hasLiveChecked=false,hasLiveValue=false,hasLiveSelectedIndex=false;
    std::string liveText;
    bool liveChecked=false;
    int64_t liveValue=0;
    int64_t liveSelectedIndex=-1;
    int64_t liveMouseX=-1,liveMouseY=-1;
    bool liveMouseOver=false,liveMouseDown=false,pendingMouseClicked=false,pendingMouseRightClicked=false;

    std::shared_ptr<CanvasSurface> canvas;
};

struct GuiObject {
    std::string title="ScriptPIE";
    int64_t x=100,y=100,width=320,height=200;
    bool visible=false,borderless=false,topMost=false,noActivate=false,clickThrough=false,resizable=false;
    uint32_t backColor=0xFF1E1E1Eu;
    uint32_t transparentColor=0;
    uint8_t opacity=255;
    bool opacityExplicit=false;

    bool cycleClosed=false;
    bool pendingClosed=false;
    uint32_t nextControlId=1001;

    mutable std::mutex eventMutex;
    std::vector<std::shared_ptr<GuiControlObject>> controls;
    std::map<std::string,std::shared_ptr<GuiControlObject>> controlByKey;
    std::shared_ptr<GuiWindowHandle> handle;

    void snapshotEvents();
    void close();
};

struct GuiControlRef {
    std::shared_ptr<GuiObject> owner;
    std::shared_ptr<GuiControlObject> control;
};

class GuiWindowHandle {
public:
    virtual ~GuiWindowHandle()=default;
    virtual int64_t hwnd()const=0;
    virtual void show()=0;
    virtual void hide()=0;
    virtual void close()=0;
    virtual void syncWindow()=0;
    virtual void syncGeometry()=0;
    virtual void addControl(const std::shared_ptr<GuiControlObject>& control)=0;
    virtual void removeControl(uint32_t id)=0;
    virtual void clearControls()=0;
    virtual void syncControl(const std::shared_ptr<GuiControlObject>& control)=0;
    virtual void syncControlGeometry(const std::shared_ptr<GuiControlObject>& control)=0;
    virtual void focusControl(uint32_t /*id*/){}
    virtual void presentCanvas(const std::shared_ptr<GuiControlObject>& control)=0;
    virtual void drawCanvasText(const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int size)=0;
};

class GuiService {
public:
    virtual ~GuiService()=default;
    virtual std::shared_ptr<GuiWindowHandle> createWindow(const std::shared_ptr<GuiObject>& owner,Location at)const=0;
    virtual void drawCanvasText(const std::shared_ptr<GuiObject>& owner,const std::shared_ptr<GuiControlObject>& control,int x,int y,const std::string& utf8,uint32_t color,int size)const{
        if(owner&&owner->handle)owner->handle->drawCanvasText(control,x,y,utf8,color,size);
    }
    virtual bool drawCanvasImage(const std::shared_ptr<GuiObject>& /*owner*/,const std::shared_ptr<GuiControlObject>& /*control*/,int /*x*/,int /*y*/,const std::string& /*pathUtf8*/,int /*width*/,int /*height*/)const{
        return false;
    }
    virtual bool anchorWindowRect(const std::shared_ptr<GuiObject>& owner,GuiAnchor anchor,int64_t marginX,int64_t marginY,bool /*fullScreen*/,int64_t& outX,int64_t& outY)const{
        const int64_t w=owner?std::max<int64_t>(1,owner->width):320;
        const int64_t h=owner?std::max<int64_t>(1,owner->height):200;
        computeGuiAnchorPosition(0,0,1920,1080,w,h,anchor,marginX,marginY,outX,outY);
        return true;
    }
    virtual bool centerWindowRect(const std::shared_ptr<GuiObject>& owner,int64_t& outX,int64_t& outY)const{
        return anchorWindowRect(owner,GuiAnchor::Center,0,0,false,outX,outY);
    }
};
}
