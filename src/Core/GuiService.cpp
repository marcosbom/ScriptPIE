#include "GuiService.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace pie {
bool guiControlType(std::string_view type){
    return type=="guilabel"||type=="guibutton"||type=="guitextbox"||type=="guicheckbox"||
           type=="guislider"||type=="guiprogress"||type=="guicanvas"||type=="guiframe"||
           type=="guicombobox"||type=="guilistbox"||type=="guiradio";
}
std::optional<GuiControlKind> guiControlKindFromType(std::string_view type){
    if(type=="guilabel")return GuiControlKind::Label;
    if(type=="guibutton")return GuiControlKind::Button;
    if(type=="guitextbox")return GuiControlKind::TextBox;
    if(type=="guicheckbox")return GuiControlKind::CheckBox;
    if(type=="guislider")return GuiControlKind::Slider;
    if(type=="guiprogress")return GuiControlKind::Progress;
    if(type=="guicanvas")return GuiControlKind::Canvas;
    if(type=="guiframe")return GuiControlKind::Frame;
    if(type=="guicombobox")return GuiControlKind::ComboBox;
    if(type=="guilistbox")return GuiControlKind::ListBox;
    if(type=="guiradio")return GuiControlKind::Radio;
    return {};
}
std::string_view guiControlTypeName(GuiControlKind kind){
    switch(kind){
    case GuiControlKind::Label:return "guilabel";
    case GuiControlKind::Button:return "guibutton";
    case GuiControlKind::TextBox:return "guitextbox";
    case GuiControlKind::CheckBox:return "guicheckbox";
    case GuiControlKind::Slider:return "guislider";
    case GuiControlKind::Progress:return "guiprogress";
    case GuiControlKind::Canvas:return "guicanvas";
    case GuiControlKind::Frame:return "guiframe";
    case GuiControlKind::ComboBox:return "guicombobox";
    case GuiControlKind::ListBox:return "guilistbox";
    case GuiControlKind::Radio:return "guiradio";
    }
    return {};
}
std::string_view guiControlDisplayPrefix(GuiControlKind kind){
    switch(kind){
    case GuiControlKind::Label:return "Label";
    case GuiControlKind::Button:return "Button";
    case GuiControlKind::TextBox:return "TextBox";
    case GuiControlKind::CheckBox:return "CheckBox";
    case GuiControlKind::Slider:return "Slider";
    case GuiControlKind::Progress:return "Progress";
    case GuiControlKind::Canvas:return "Canvas";
    case GuiControlKind::Frame:return "Frame";
    case GuiControlKind::ComboBox:return "ComboBox";
    case GuiControlKind::ListBox:return "ListBox";
    case GuiControlKind::Radio:return "Radio";
    }
    return {};
}
std::optional<GuiControlKind> guiControlKindFromMember(std::string_view name){
    if(name=="label")return GuiControlKind::Label;
    if(name=="button")return GuiControlKind::Button;
    if(name=="textbox")return GuiControlKind::TextBox;
    if(name=="checkbox")return GuiControlKind::CheckBox;
    if(name=="slider")return GuiControlKind::Slider;
    if(name=="progress")return GuiControlKind::Progress;
    if(name=="canvas")return GuiControlKind::Canvas;
    if(name=="frame")return GuiControlKind::Frame;
    if(name=="combobox")return GuiControlKind::ComboBox;
    if(name=="listbox")return GuiControlKind::ListBox;
    if(name=="radio")return GuiControlKind::Radio;
    return {};
}
std::optional<int64_t> guiAlignConstant(std::string_view name){
    if(name=="guialign.left")return int64_t(GuiAlign::Left);
    if(name=="guialign.center")return int64_t(GuiAlign::Center);
    if(name=="guialign.right")return int64_t(GuiAlign::Right);
    return {};
}
std::optional<int64_t> guiAnchorConstant(std::string_view name){
    if(name=="guianchor.topleft")return int64_t(GuiAnchor::TopLeft);
    if(name=="guianchor.topcenter")return int64_t(GuiAnchor::TopCenter);
    if(name=="guianchor.topright")return int64_t(GuiAnchor::TopRight);
    if(name=="guianchor.middleleft")return int64_t(GuiAnchor::MiddleLeft);
    if(name=="guianchor.center")return int64_t(GuiAnchor::Center);
    if(name=="guianchor.middleright")return int64_t(GuiAnchor::MiddleRight);
    if(name=="guianchor.bottomleft")return int64_t(GuiAnchor::BottomLeft);
    if(name=="guianchor.bottomcenter")return int64_t(GuiAnchor::BottomCenter);
    if(name=="guianchor.bottomright")return int64_t(GuiAnchor::BottomRight);
    return {};
}
void computeGuiAnchorPosition(int64_t areaLeft,int64_t areaTop,int64_t areaWidth,int64_t areaHeight,
                              int64_t winWidth,int64_t winHeight,GuiAnchor anchor,int64_t marginX,int64_t marginY,
                              int64_t& outX,int64_t& outY){
    const int idx=std::clamp(int(anchor),0,8);
    const int col=idx%3;
    const int row=idx/3;
    if(col==0)outX=areaLeft+marginX;
    else if(col==1)outX=areaLeft+(areaWidth-winWidth)/2;
    else outX=areaLeft+areaWidth-winWidth-marginX;
    if(row==0)outY=areaTop+marginY;
    else if(row==1)outY=areaTop+(areaHeight-winHeight)/2;
    else outY=areaTop+areaHeight-winHeight-marginY;
}

const GuiPropertyInfo* guiProperty(std::string_view member){
    static const std::map<std::string_view,GuiPropertyInfo> table{
        {"title",{"string",true}},
        {"x",{"long",true}},{"y",{"long",true}},{"width",{"long",true}},{"height",{"long",true}},
        {"visible",{"boolean",true}},{"borderless",{"boolean",true}},{"topmost",{"boolean",true}},
        {"noactivate",{"boolean",true}},{"clickthrough",{"boolean",true}},{"resizable",{"boolean",true}},
        {"backcolor",{"uinteger",true}},{"transparentcolor",{"uinteger",true}},{"opacity",{"byte",true}},
        {"hwnd",{"long",false}},{"closed",{"boolean",false}}
    };
    auto it=table.find(member);return it==table.end()?nullptr:&it->second;
}

// Argument kind codes: 'i'=integer, 'u'=uinteger/color, 's'=string, 'b'=boolean, 'k'=control key (string or integer), 'I'=items (String or String())
const GuiSignature* guiMethod(std::string_view member){
    static const std::map<std::string_view,GuiSignature> table{
        {"position",{"void","iiii",4}},
        {"move",{"void","ii",2}},
        {"size",{"void","ii",2}},
        {"center",{"void","",0}},
        {"anchor",{"void","iiib",1}},
        {"show",{"void","",0}},
        {"hide",{"void","",0}},
        {"close",{"void","",0}},
        {"exists",{"boolean","s",1}},
        {"remove",{"boolean","s",1}},
        {"clear",{"void","",0}},
        {"create.label",{"guilabel","k",1}},
        {"create.button",{"guibutton","k",1}},
        {"create.textbox",{"guitextbox","k",1}},
        {"create.checkbox",{"guicheckbox","k",1}},
        {"create.slider",{"guislider","k",1}},
        {"create.progress",{"guiprogress","k",1}},
        {"create.canvas",{"guicanvas","k",1}},
        {"create.frame",{"guiframe","k",1}},
        {"create.combobox",{"guicombobox","k",1}},
        {"create.listbox",{"guilistbox","k",1}},
        {"create.radio",{"guiradio","k",1}},
        {"label",{"guilabel","k",1}},
        {"button",{"guibutton","k",1}},
        {"textbox",{"guitextbox","k",1}},
        {"checkbox",{"guicheckbox","k",1}},
        {"slider",{"guislider","k",1}},
        {"progress",{"guiprogress","k",1}},
        {"canvas",{"guicanvas","k",1}},
        {"frame",{"guiframe","k",1}},
        {"combobox",{"guicombobox","k",1}},
        {"listbox",{"guilistbox","k",1}},
        {"radio",{"guiradio","k",1}}
    };
    auto it=table.find(member);return it==table.end()?nullptr:&it->second;
}

const GuiPropertyInfo* guiControlProperty(GuiControlKind kind,std::string_view member){
    static const std::map<std::string_view,GuiPropertyInfo> common{
        {"name",{"string",false}},
        {"x",{"long",true}},{"y",{"long",true}},{"width",{"long",true}},{"height",{"long",true}},
        {"visible",{"boolean",true}},{"enabled",{"boolean",true}},
        {"backcolor",{"uinteger",true}},{"forecolor",{"uinteger",true}},
        {"fontname",{"string",true}},{"fontsize",{"long",true}},
        {"bold",{"boolean",true}},{"italic",{"boolean",true}},
        {"tooltip",{"string",true}},{"focused",{"boolean",false}},{"hover",{"boolean",false}}
    };
    if(auto it=common.find(member);it!=common.end())return &it->second;
    static const std::map<std::string_view,GuiPropertyInfo> labelProps{
        {"caption",{"string",true}},{"align",{"long",true}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> buttonProps{
        {"caption",{"string",true}},{"clicked",{"boolean",false}},{"down",{"boolean",false}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> textBoxProps{
        {"text",{"string",true}},{"changed",{"boolean",false}},{"readonly",{"boolean",true}},
        {"multiline",{"boolean",true}},{"password",{"boolean",true}},{"maxlength",{"long",true}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> checkBoxProps{
        {"caption",{"string",true}},{"checked",{"boolean",true}},{"changed",{"boolean",false}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> sliderProps{
        {"value",{"long",true}},{"min",{"long",true}},{"max",{"long",true}},{"step",{"long",true}},{"changed",{"boolean",false}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> progressProps{
        {"value",{"long",true}},{"min",{"long",true}},{"max",{"long",true}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> canvasProps{
        {"mousex",{"long",false}},{"mousey",{"long",false}},{"mouseover",{"boolean",false}},
        {"mousedown",{"boolean",false}},{"mouseclicked",{"boolean",false}},{"mouserightclicked",{"boolean",false}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> frameProps{
        {"caption",{"string",true}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> listComboProps{
        {"count",{"long",false}},{"selectedindex",{"long",true}},
        {"selectedtext",{"string",false}},{"changed",{"boolean",false}}
    };
    static const std::map<std::string_view,GuiPropertyInfo> radioProps{
        {"caption",{"string",true}},{"checked",{"boolean",true}},{"changed",{"boolean",false}},{"group",{"string",true}}
    };
    const std::map<std::string_view,GuiPropertyInfo>* extra=nullptr;
    switch(kind){
    case GuiControlKind::Label:extra=&labelProps;break;
    case GuiControlKind::Button:extra=&buttonProps;break;
    case GuiControlKind::TextBox:extra=&textBoxProps;break;
    case GuiControlKind::CheckBox:extra=&checkBoxProps;break;
    case GuiControlKind::Slider:extra=&sliderProps;break;
    case GuiControlKind::Progress:extra=&progressProps;break;
    case GuiControlKind::Canvas:extra=&canvasProps;break;
    case GuiControlKind::Frame:extra=&frameProps;break;
    case GuiControlKind::ComboBox:
    case GuiControlKind::ListBox:extra=&listComboProps;break;
    case GuiControlKind::Radio:extra=&radioProps;break;
    }
    auto it=extra->find(member);return it==extra->end()?nullptr:&it->second;
}

const GuiSignature* guiControlMethod(GuiControlKind kind,std::string_view member){
    static const std::map<std::string_view,GuiSignature> common{
        {"position",{"void","iiii",4}},
        {"move",{"void","ii",2}},
        {"size",{"void","ii",2}},
        {"focus",{"void","",0}}
    };
    if(auto it=common.find(member);it!=common.end())return &it->second;
    if(kind==GuiControlKind::TextBox){
        static const std::map<std::string_view,GuiSignature> textMethods{
            {"appendline",{"void","s",1}},
            {"clear",{"void","",0}}
        };
        auto it=textMethods.find(member);return it==textMethods.end()?nullptr:&it->second;
    }
    if(kind==GuiControlKind::ComboBox||kind==GuiControlKind::ListBox){
        static const std::map<std::string_view,GuiSignature> listMethods{
            {"additem",{"void","s",1}},
            {"setitems",{"void","I",1}},
            {"removeitem",{"boolean","i",1}},
            {"clear",{"void","",0}},
            {"item",{"string","i",1}}
        };
        auto it=listMethods.find(member);return it==listMethods.end()?nullptr:&it->second;
    }
    if(kind!=GuiControlKind::Canvas)return nullptr;
    static const std::map<std::string_view,GuiSignature> canvasMethods{
        {"clear",{"void","u",0}},
        {"pixel",{"void","iiu",3}},
        {"line",{"void","iiiiui",5}},
        {"rect",{"void","iiiiub",5}},
        {"circle",{"void","iiiub",4}},
        {"text",{"void","iisui",4}},
        {"drawimage",{"boolean","iisii",3}},
        {"scroll",{"void","iiu",2}},
        {"present",{"void","",0}}
    };
    auto it=canvasMethods.find(member);return it==canvasMethods.end()?nullptr:&it->second;
}

bool guiMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member){
    auto dot=name.find('.');if(dot==std::string::npos)return false;
    auto head=name.substr(0,dot);
    if(head=="gui"){owner="gui";member=name.substr(dot+1);return true;}
    for(size_t pos=name.rfind('.');pos!=std::string::npos;pos=pos?name.rfind('.',pos-1):std::string::npos){
        auto candidate=name.substr(0,pos);
        if(detail::symbolType(program,scope,candidate)=="gui"){
            owner=std::move(candidate);member=name.substr(pos+1);return true;
        }
    }
    return false;
}

bool guiControlMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,GuiControlKind& kind,std::string& member){
    auto dot=name.rfind('.');if(dot==std::string::npos)return false;
    auto candidate=name.substr(0,dot);
    auto type=detail::symbolType(program,scope,candidate);
    if(auto parsed=guiControlKindFromType(type)){
        owner=std::move(candidate);kind=*parsed;member=name.substr(dot+1);return true;
    }
    return false;
}

namespace {
inline uint32_t blendPixel(uint32_t dst,uint32_t src){
    const uint32_t a=(src>>24)&0xFFu;
    if(a==255u)return src;
    if(a==0u)return dst;
    const uint32_t inv=255u-a;
    const uint32_t sr=(src>>16)&0xFFu,sg=(src>>8)&0xFFu,sb=src&0xFFu;
    const uint32_t dr=(dst>>16)&0xFFu,dg=(dst>>8)&0xFFu,db=dst&0xFFu;
    const uint32_t r=(sr*a+dr*inv+127u)/255u;
    const uint32_t g=(sg*a+dg*inv+127u)/255u;
    const uint32_t b=(sb*a+db*inv+127u)/255u;
    return 0xFF000000u|(r<<16)|(g<<8)|b;
}
}

void CanvasSurface::resize(int w,int h,uint32_t fill){
    w=std::clamp(w,1,4096);h=std::clamp(h,1,4096);
    defaultFill=fill;
    if(w==width&&h==height&&back.size()==size_t(w)*size_t(h))return;
    std::vector<uint32_t> next(size_t(w)*size_t(h),fill|0xFF000000u);
    const int copyW=std::min(width,w),copyH=std::min(height,h);
    for(int y=0;y<copyH;++y){
        std::memcpy(next.data()+size_t(y)*size_t(w),back.data()+size_t(y)*size_t(width),size_t(copyW)*sizeof(uint32_t));
    }
    width=w;height=h;back=std::move(next);
}

void CanvasSurface::clear(uint32_t color){
    if(width<=0||height<=0)return;
    const uint32_t effective=color==0u?(defaultFill|0xFF000000u):(color|0xFF000000u);
    std::fill(back.begin(),back.end(),effective);
}

void CanvasSurface::pixel(int x,int y,uint32_t color){
    if(x<0||y<0||x>=width||y>=height)return;
    auto& dst=back[size_t(y)*size_t(width)+size_t(x)];
    dst=blendPixel(dst,color);
}

void CanvasSurface::line(int x1,int y1,int x2,int y2,uint32_t color,int thickness){
    if(width<=0||height<=0)return;
    thickness=std::clamp(thickness,1,64);
    auto stamp=[&](int px,int py){
        if(thickness==1){pixel(px,py,color);return;}
        const int r=thickness/2;
        const int r2=r*r;
        for(int dy=-r;dy<=r;++dy)for(int dx=-r;dx<=r;++dx)if(dx*dx+dy*dy<=r2)pixel(px+dx,py+dy,color);
    };
    int dx=std::abs(x2-x1),dy=std::abs(y2-y1);
    int sx=x1<x2?1:-1,sy=y1<y2?1:-1;
    int err=dx-dy;
    for(;;){
        stamp(x1,y1);
        if(x1==x2&&y1==y2)break;
        int e2=2*err;
        if(e2>-dy){err-=dy;x1+=sx;}
        if(e2<dx){err+=dx;y1+=sy;}
    }
}

void CanvasSurface::rect(int x,int y,int w,int h,uint32_t color,bool filled){
    if(width<=0||height<=0||w<=0||h<=0)return;
    const int x0=std::max(0,x),y0=std::max(0,y);
    const int x1=std::min(width,x+w),y1=std::min(height,y+h);
    if(x0>=x1||y0>=y1)return;
    if(filled){
        for(int py=y0;py<y1;++py){
            auto* row=back.data()+size_t(py)*size_t(width);
            for(int px=x0;px<x1;++px)row[px]=blendPixel(row[px],color);
        }
        return;
    }
    line(x,y,x+w-1,y,color,1);
    line(x,y+h-1,x+w-1,y+h-1,color,1);
    if(h>2){
        line(x,y+1,x,y+h-2,color,1);
        line(x+w-1,y+1,x+w-1,y+h-2,color,1);
    }
}

void CanvasSurface::circle(int cx,int cy,int radius,uint32_t color,bool filled){
    if(width<=0||height<=0||radius<0)return;
    if(radius==0){pixel(cx,cy,color);return;}
    if(filled){
        const int64_t r2=int64_t(radius)*int64_t(radius);
        const int y0=std::max(0,cy-radius),y1=std::min(height-1,cy+radius);
        for(int py=y0;py<=y1;++py){
            const int64_t dy=int64_t(py)-cy;
            const int span=int(std::sqrt(double(r2-dy*dy)));
            const int x0=std::max(0,cx-span),x1=std::min(width-1,cx+span);
            auto* row=back.data()+size_t(py)*size_t(width);
            for(int px=x0;px<=x1;++px)row[px]=blendPixel(row[px],color);
        }
        return;
    }
    int x=radius,y=0,err=1-radius;
    while(x>=y){
        pixel(cx+x,cy+y,color);pixel(cx+y,cy+x,color);
        pixel(cx-y,cy+x,color);pixel(cx-x,cy+y,color);
        pixel(cx-x,cy-y,color);pixel(cx-y,cy-x,color);
        pixel(cx+y,cy-x,color);pixel(cx+x,cy-y,color);
        ++y;
        if(err<0)err+=2*y+1;
        else{--x;err+=2*(y-x)+1;}
    }
}

void CanvasSurface::scroll(int dx,int dy,uint32_t fillColor){
    if(width<=0||height<=0||(dx==0&&dy==0))return;
    const uint32_t fill=fillColor==0u?(defaultFill|0xFF000000u):(fillColor|0xFF000000u);
    if(std::abs(dx)>=width||std::abs(dy)>=height){std::fill(back.begin(),back.end(),fill);return;}
    const int yStart=dy>0?height-1:0;
    const int yEnd=dy>0?-1:height;
    const int yStep=dy>0?-1:1;
    for(int y=yStart;y!=yEnd;y+=yStep){
        const int srcY=y-dy;
        auto* dstRow=back.data()+size_t(y)*size_t(width);
        if(srcY<0||srcY>=height){
            std::fill(dstRow,dstRow+width,fill);
            continue;
        }
        const auto* srcRow=back.data()+size_t(srcY)*size_t(width);
        if(dx==0){
            std::memmove(dstRow,srcRow,size_t(width)*sizeof(uint32_t));
        }else if(dx<0){
            const int moveW=width+dx;
            std::memmove(dstRow,srcRow-dx,size_t(moveW)*sizeof(uint32_t));
            std::fill(dstRow+moveW,dstRow+width,fill);
        }else{
            const int moveW=width-dx;
            std::memmove(dstRow+dx,srcRow,size_t(moveW)*sizeof(uint32_t));
            std::fill(dstRow,dstRow+dx,fill);
        }
    }
}

void CanvasSurface::blitArgb(int dstX,int dstY,const uint32_t* pixels,int srcW,int srcH,int drawW,int drawH){
    if(width<=0||height<=0||!pixels||srcW<=0||srcH<=0)return;
    int w=srcW,h=srcH;
    if(drawW>0&&drawH>0){w=drawW;h=drawH;}
    else if(drawW>0){w=drawW;h=std::max(1,int(std::lround(double(srcH)*double(drawW)/double(srcW))));}
    else if(drawH>0){h=drawH;w=std::max(1,int(std::lround(double(srcW)*double(drawH)/double(srcH))));}
    w=std::clamp(w,1,4096);h=std::clamp(h,1,4096);
    const int x0=std::max(0,dstX),y0=std::max(0,dstY);
    const int x1=std::min(width,dstX+w),y1=std::min(height,dstY+h);
    if(x0>=x1||y0>=y1)return;
    if(w==srcW&&h==srcH){
        for(int py=y0;py<y1;++py){
            const auto* srcRow=pixels+size_t(py-dstY)*size_t(srcW);
            auto* dstRow=back.data()+size_t(py)*size_t(width);
            for(int px=x0;px<x1;++px)dstRow[px]=blendPixel(dstRow[px],srcRow[px-dstX]);
        }
        return;
    }
    for(int py=y0;py<y1;++py){
        const int sy=std::clamp(int((int64_t(py-dstY)*srcH)/h),0,srcH-1);
        const auto* srcRow=pixels+size_t(sy)*size_t(srcW);
        auto* dstRow=back.data()+size_t(py)*size_t(width);
        for(int px=x0;px<x1;++px){
            const int sx=std::clamp(int((int64_t(px-dstX)*srcW)/w),0,srcW-1);
            dstRow[px]=blendPixel(dstRow[px],srcRow[sx]);
        }
    }
}

void CanvasSurface::present(){
    std::lock_guard lock(frontMutex);
    front=back;
    frontWidth=width;
    frontHeight=height;
    ++generation;
}

void GuiObject::snapshotEvents(){
    std::lock_guard lock(eventMutex);
    cycleClosed=pendingClosed;
    pendingClosed=false;
    for(const auto& ctrl:controls){
        ctrl->cycleClicked=ctrl->pendingClicked;
        ctrl->cycleChanged=ctrl->pendingChanged;
        ctrl->cycleDown=ctrl->liveDown;
        ctrl->cycleFocused=ctrl->liveFocused;
        ctrl->cycleHover=ctrl->liveHover;
        ctrl->cycleMouseX=ctrl->liveMouseX;
        ctrl->cycleMouseY=ctrl->liveMouseY;
        ctrl->cycleMouseOver=ctrl->liveMouseOver;
        ctrl->cycleMouseDown=ctrl->liveMouseDown;
        ctrl->cycleMouseClicked=ctrl->pendingMouseClicked;
        ctrl->cycleMouseRightClicked=ctrl->pendingMouseRightClicked;
        ctrl->pendingClicked=false;
        ctrl->pendingChanged=false;
        ctrl->pendingMouseClicked=false;
        ctrl->pendingMouseRightClicked=false;
        if(ctrl->hasLiveText){ctrl->caption=ctrl->liveText;ctrl->hasLiveText=false;}
        if(ctrl->hasLiveChecked){ctrl->checked=ctrl->liveChecked;ctrl->hasLiveChecked=false;}
        if(ctrl->hasLiveValue){ctrl->value=ctrl->liveValue;ctrl->hasLiveValue=false;}
        if(ctrl->hasLiveSelectedIndex){
            const int64_t idx=ctrl->liveSelectedIndex;
            ctrl->selectedIndex=(idx>=0&&size_t(idx)<ctrl->items.size())?idx:int64_t(-1);
            ctrl->hasLiveSelectedIndex=false;
        }
    }
}

void GuiObject::close(){
    if(handle){
        handle->close();
        handle.reset();
    }
    visible=false;
}
}
