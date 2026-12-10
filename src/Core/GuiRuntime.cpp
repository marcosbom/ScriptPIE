#include "Script.h"
#include "GuiService.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>

namespace pie {
namespace {
constexpr size_t MaxLiveGuis=64;
constexpr size_t MaxControlsPerGui=512;
constexpr size_t MaxListItems=4096;

int64_t guiInt(const Value& v,Location at){
    return std::get<int64_t>(detail::convert(v,"long",at));
}
uint32_t guiColor(const Value& v,Location at){
    return uint32_t(std::get<int64_t>(detail::convert(v,"uinteger",at)));
}
std::string guiUtf8(const Value& v,StringCode code,Location at){
    auto s=std::get_if<StringValue>(&v);
    if(!s)throw Error(at,"Esperado String.",ErrorCode::TypeMismatch);
    return stringToUtf8(*s,code,at);
}
std::vector<std::string> splitGuiPipeItems(const std::string& text){
    std::vector<std::string> out;
    if(text.empty())return out;
    size_t start=0;
    for(;;){
        auto bar=text.find('|',start);
        if(out.size()>=MaxListItems)break;
        out.push_back(text.substr(start,bar==std::string::npos?std::string::npos:bar-start));
        if(bar==std::string::npos)break;
        start=bar+1;
    }
    return out;
}
std::pair<std::string,std::string> resolveControlKey(GuiControlKind kind,const Value& v,StringCode code,Location at){
    if(auto s=std::get_if<StringValue>(&v)){
        auto text=stringToUtf8(*s,code,at);
        if(text.empty())throw Error(at,"Nome de controle nao pode ser vazio.");
        return {text,lower(text)};
    }
    if(auto n=std::get_if<int64_t>(&v)){
        auto canonical=std::string(guiControlDisplayPrefix(kind))+std::to_string(*n);
        return {canonical,lower(canonical)};
    }
    if(auto u=std::get_if<uint64_t>(&v)){
        auto canonical=std::string(guiControlDisplayPrefix(kind))+std::to_string(*u);
        return {canonical,lower(canonical)};
    }
    throw Error(at,"Chave de controle requer String ou inteiro.",ErrorCode::TypeMismatch);
}
void initControlDefaults(GuiControlObject& ctrl,uint32_t windowBack){
    switch(ctrl.kind){
    case GuiControlKind::Label:
        ctrl.width=140;ctrl.height=24;ctrl.backColor=0;ctrl.foreColor=0xFFF0F0F0u;break;
    case GuiControlKind::Button:
        ctrl.width=110;ctrl.height=32;ctrl.backColor=windowBack;ctrl.foreColor=0xFFF0F0F0u;break;
    case GuiControlKind::TextBox:
        ctrl.width=160;ctrl.height=26;ctrl.backColor=0xFFFFFFFFu;ctrl.foreColor=0xFF101010u;break;
    case GuiControlKind::CheckBox:
        ctrl.width=140;ctrl.height=24;ctrl.backColor=windowBack;ctrl.foreColor=0xFFF0F0F0u;break;
    case GuiControlKind::Slider:
        ctrl.width=160;ctrl.height=28;ctrl.backColor=windowBack;ctrl.foreColor=0xFFF0F0F0u;break;
    case GuiControlKind::Progress:
        ctrl.width=180;ctrl.height=22;ctrl.backColor=0xFF282C34u;ctrl.foreColor=0xFF00CC66u;break;
    case GuiControlKind::Canvas:
        ctrl.width=200;ctrl.height=150;ctrl.backColor=0xFF10141Cu;ctrl.foreColor=0xFFF0F0F0u;
        ctrl.canvas=std::make_shared<CanvasSurface>();
        ctrl.canvas->resize(int(ctrl.width),int(ctrl.height),ctrl.backColor);
        ctrl.canvas->present();
        break;
    case GuiControlKind::Frame:
        ctrl.width=220;ctrl.height=140;ctrl.backColor=0;ctrl.foreColor=0xFFF0F0F0u;break;
    case GuiControlKind::ComboBox:
        ctrl.width=160;ctrl.height=28;ctrl.backColor=0xFFFFFFFFu;ctrl.foreColor=0xFF101010u;break;
    case GuiControlKind::ListBox:
        ctrl.width=160;ctrl.height=120;ctrl.backColor=0xFFFFFFFFu;ctrl.foreColor=0xFF101010u;break;
    case GuiControlKind::Radio:
        ctrl.width=140;ctrl.height=24;ctrl.backColor=windowBack;ctrl.foreColor=0xFFF0F0F0u;break;
    }
}
void uncheckSiblingRadios(GuiObject& owner,GuiControlObject& selected){
    const auto groupKey=lower(selected.group);
    std::vector<std::shared_ptr<GuiControlObject>> changed;
    {
        std::lock_guard lock(owner.eventMutex);
        for(const auto& other:owner.controls){
            if(other.get()==&selected||other->kind!=GuiControlKind::Radio)continue;
            if(lower(other->group)!=groupKey)continue;
            if(other->checked||other->liveChecked){
                other->checked=false;
                other->liveChecked=false;
                other->hasLiveChecked=false;
                changed.push_back(other);
            }
        }
    }
    if(owner.handle)for(const auto& other:changed)owner.handle->syncControl(other);
}
}

GuiInstance Runtime::newGui(Location at){
    guiObjects_.erase(std::remove_if(guiObjects_.begin(),guiObjects_.end(),[](const auto& w){return w.expired();}),guiObjects_.end());
    if(guiObjects_.size()>=MaxLiveGuis)throw Error(at,"Limite de 64 janelas Gui simultaneas excedido.",ErrorCode::ResourceLimit);
    auto obj=std::make_shared<GuiObject>();
    guiObjects_.push_back(obj);
    return obj;
}

GuiInstance Runtime::guiObject(const std::string& owner,Location at){
    if(owner=="gui"){
        if(!gui_)gui_=newGui(at);
        return gui_;
    }
    auto value=read(owner,at);
    auto ptr=std::get_if<GuiInstance>(&value);
    if(!ptr||!*ptr)throw Error(at,"Instancia Gui nao inicializada: "+owner,ErrorCode::Uninitialized);
    return *ptr;
}

GuiControlInstance Runtime::guiControlObject(const std::string& owner,Location at){
    auto value=read(owner,at);
    auto ptr=std::get_if<GuiControlInstance>(&value);
    if(!ptr||!*ptr||!(*ptr)->owner||!(*ptr)->control)
        throw Error(at,"Referencia de controle Gui nao inicializada: "+owner,ErrorCode::Uninitialized);
    return *ptr;
}

void Runtime::snapshotGuis(){
    if(gui_)gui_->snapshotEvents();
    guiObjects_.erase(std::remove_if(guiObjects_.begin(),guiObjects_.end(),[](const auto& w){return w.expired();}),guiObjects_.end());
    for(const auto& weak:guiObjects_){
        if(auto obj=weak.lock();obj&&obj!=gui_)obj->snapshotEvents();
    }
}

void Runtime::closeGuis() noexcept{
    if(gui_){try{gui_->close();}catch(...){} gui_.reset();}
    for(const auto& weak:guiObjects_){
        if(auto obj=weak.lock()){try{obj->close();}catch(...){}}
    }
    guiObjects_.clear();
}

Value Runtime::guiGet(const std::string& owner,const std::string& member,Location at){
    auto obj=guiObject(owner,at);
    if(member=="title")return encodeString(obj->title,program_.stringCode,at);
    if(member=="x")return obj->x;
    if(member=="y")return obj->y;
    if(member=="width")return obj->width;
    if(member=="height")return obj->height;
    if(member=="visible")return obj->visible;
    if(member=="borderless")return obj->borderless;
    if(member=="topmost")return obj->topMost;
    if(member=="noactivate")return obj->noActivate;
    if(member=="clickthrough")return obj->clickThrough;
    if(member=="resizable")return obj->resizable;
    if(member=="backcolor")return int64_t(obj->backColor);
    if(member=="transparentcolor")return int64_t(obj->transparentColor);
    if(member=="opacity")return int64_t(obj->opacity);
    if(member=="hwnd")return obj->handle?obj->handle->hwnd():int64_t(0);
    if(member=="closed")return obj->cycleClosed;
    throw Error(at,"Propriedade Gui desconhecida: "+member);
}

void Runtime::guiSet(const std::string& owner,const std::string& member,const Value& value,Location at){
    auto obj=guiObject(owner,at);
    bool geometryOnly=false;
    if(member=="title")obj->title=guiUtf8(value,program_.stringCode,at);
    else if(member=="x"){obj->x=guiInt(value,at);geometryOnly=true;}
    else if(member=="y"){obj->y=guiInt(value,at);geometryOnly=true;}
    else if(member=="width"){obj->width=std::max<int64_t>(1,guiInt(value,at));geometryOnly=true;}
    else if(member=="height"){obj->height=std::max<int64_t>(1,guiInt(value,at));geometryOnly=true;}
    else if(member=="visible"){
        const bool show=detail::strictBool(value,at);
        if(show){
            if(!obj->handle&&program_.guiService)obj->handle=program_.guiService->createWindow(obj,at);
            obj->visible=true;obj->cycleClosed=false;
            {std::lock_guard lock(obj->eventMutex);obj->pendingClosed=false;}
            if(obj->handle)obj->handle->show();
            return;
        }
        obj->visible=false;
        if(obj->handle)obj->handle->hide();
        return;
    }
    else if(member=="borderless")obj->borderless=detail::strictBool(value,at);
    else if(member=="topmost")obj->topMost=detail::strictBool(value,at);
    else if(member=="noactivate")obj->noActivate=detail::strictBool(value,at);
    else if(member=="clickthrough")obj->clickThrough=detail::strictBool(value,at);
    else if(member=="resizable")obj->resizable=detail::strictBool(value,at);
    else if(member=="backcolor"){
        uint32_t c=guiColor(value,at);
        const uint8_t a=uint8_t((c>>24)&0xFFu);
        if(a>0&&a<255&&!obj->opacityExplicit)obj->opacity=a;
        obj->backColor=(a==0&&(c&0x00FFFFFFu)!=0)?(c|0xFF000000u):c;
        for(const auto& ctrl:obj->controls){
            if(ctrl->canvas&&((ctrl->backColor>>24)&0xFFu)==0)ctrl->canvas->defaultFill=obj->backColor;
        }
    }
    else if(member=="transparentcolor")obj->transparentColor=guiColor(value,at);
    else if(member=="opacity"){
        obj->opacity=uint8_t(std::get<int64_t>(detail::convert(value,"byte",at)));
        obj->opacityExplicit=true;
    }
    else throw Error(at,"Propriedade Gui somente leitura ou desconhecida: "+member);
    if(obj->handle){
        if(geometryOnly)obj->handle->syncGeometry();
        else obj->handle->syncWindow();
    }
}

Value Runtime::guiCall(const std::string& owner,const std::string& member,const std::vector<Expression>& arguments,Location at){
    auto obj=guiObject(owner,at);
    if(member=="position"){
        obj->x=guiInt(evaluate(arguments[0]),arguments[0]->at);
        obj->y=guiInt(evaluate(arguments[1]),arguments[1]->at);
        obj->width=std::max<int64_t>(1,guiInt(evaluate(arguments[2]),arguments[2]->at));
        obj->height=std::max<int64_t>(1,guiInt(evaluate(arguments[3]),arguments[3]->at));
        if(obj->handle)obj->handle->syncGeometry();
        return int64_t(0);
    }
    if(member=="move"){
        obj->x=guiInt(evaluate(arguments[0]),arguments[0]->at);
        obj->y=guiInt(evaluate(arguments[1]),arguments[1]->at);
        if(obj->handle)obj->handle->syncGeometry();
        return int64_t(0);
    }
    if(member=="size"){
        obj->width=std::max<int64_t>(1,guiInt(evaluate(arguments[0]),arguments[0]->at));
        obj->height=std::max<int64_t>(1,guiInt(evaluate(arguments[1]),arguments[1]->at));
        if(obj->handle)obj->handle->syncGeometry();
        return int64_t(0);
    }
    if(member=="center"){
        int64_t cx=obj->x,cy=obj->y;
        if(program_.guiService)program_.guiService->anchorWindowRect(obj,GuiAnchor::Center,0,0,false,cx,cy);
        else computeGuiAnchorPosition(0,0,1920,1080,obj->width,obj->height,GuiAnchor::Center,0,0,cx,cy);
        obj->x=cx;
        obj->y=cy;
        if(obj->handle)obj->handle->syncGeometry();
        return int64_t(0);
    }
    if(member=="anchor"){
        const int64_t raw=guiInt(evaluate(arguments[0]),arguments[0]->at);
        if(raw<0||raw>8)throw Error(arguments[0]->at,"Quadrante GuiAnchor invalido; use GuiAnchor.TopLeft..BottomRight.");
        const int64_t marginX=arguments.size()>=2&&arguments[1]?guiInt(evaluate(arguments[1]),arguments[1]->at):0;
        const int64_t marginY=arguments.size()>=3&&arguments[2]?guiInt(evaluate(arguments[2]),arguments[2]->at):marginX;
        const bool fullScreen=arguments.size()>=4&&arguments[3]?detail::strictBool(evaluate(arguments[3]),arguments[3]->at):false;
        const auto anchor=GuiAnchor(raw);
        int64_t cx=obj->x,cy=obj->y;
        if(program_.guiService)program_.guiService->anchorWindowRect(obj,anchor,marginX,marginY,fullScreen,cx,cy);
        else computeGuiAnchorPosition(0,0,1920,1080,obj->width,obj->height,anchor,marginX,marginY,cx,cy);
        obj->x=cx;
        obj->y=cy;
        if(obj->handle)obj->handle->syncGeometry();
        return int64_t(0);
    }
    if(member=="show"){
        if(!obj->handle&&program_.guiService)obj->handle=program_.guiService->createWindow(obj,at);
        obj->visible=true;obj->cycleClosed=false;
        {std::lock_guard lock(obj->eventMutex);obj->pendingClosed=false;}
        if(obj->handle)obj->handle->show();
        return int64_t(0);
    }
    if(member=="hide"){
        obj->visible=false;
        if(obj->handle)obj->handle->hide();
        return int64_t(0);
    }
    if(member=="close"){
        obj->close();
        return int64_t(0);
    }
    if(member=="exists"){
        auto key=lower(guiUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
        return obj->controlByKey.count(key)>0;
    }
    if(member=="remove"){
        auto key=lower(guiUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
        auto it=obj->controlByKey.find(key);
        if(it==obj->controlByKey.end())return false;
        auto ctrl=it->second;
        obj->controlByKey.erase(it);
        obj->controls.erase(std::remove(obj->controls.begin(),obj->controls.end(),ctrl),obj->controls.end());
        if(obj->handle)obj->handle->removeControl(ctrl->id);
        return true;
    }
    if(member=="clear"){
        obj->controls.clear();
        obj->controlByKey.clear();
        if(obj->handle)obj->handle->clearControls();
        return int64_t(0);
    }
    if(member.rfind("create.",0)==0){
        auto kind=guiControlKindFromMember(member.substr(7));
        if(!kind)throw Error(at,"Tipo de controle Gui desconhecido: "+member);
        if(obj->controls.size()>=MaxControlsPerGui)throw Error(at,"Limite de 512 controles por janela Gui excedido.",ErrorCode::ResourceLimit);
        auto [canonical,key]=resolveControlKey(*kind,evaluate(arguments[0]),program_.stringCode,arguments[0]->at);
        if(obj->controlByKey.count(key))throw Error(at,"Ja existe um controle com este nome nesta janela Gui: "+canonical);
        auto ctrl=std::make_shared<GuiControlObject>();
        ctrl->kind=*kind;ctrl->name=canonical;ctrl->key=key;ctrl->id=obj->nextControlId++;
        initControlDefaults(*ctrl,obj->backColor);
        obj->controls.push_back(ctrl);
        obj->controlByKey.emplace(key,ctrl);
        if(obj->handle)obj->handle->addControl(ctrl);
        return std::make_shared<GuiControlRef>(GuiControlRef{obj,ctrl});
    }
    if(auto kind=guiControlKindFromMember(member)){
        auto [canonical,key]=resolveControlKey(*kind,evaluate(arguments[0]),program_.stringCode,arguments[0]->at);
        auto it=obj->controlByKey.find(key);
        if(it==obj->controlByKey.end())throw Error(at,"Controle Gui nao encontrado: "+canonical);
        if(it->second->kind!=*kind)throw Error(at,"Controle '"+it->second->name+"' nao e do tipo "+std::string(guiControlDisplayPrefix(*kind))+".",ErrorCode::TypeMismatch);
        return std::make_shared<GuiControlRef>(GuiControlRef{obj,it->second});
    }
    throw Error(at,"Metodo Gui desconhecido: "+member);
}

Value Runtime::guiControlGet(const GuiControlInstance& ref,const std::string& member,Location at){
    if(!ref||!ref->owner||!ref->control)throw Error(at,"Referencia de controle Gui nao inicializada.",ErrorCode::Uninitialized);
    const auto& ctrl=*ref->control;
    if(member=="name")return encodeString(ctrl.name,program_.stringCode,at);
    if(member=="x")return ctrl.x;
    if(member=="y")return ctrl.y;
    if(member=="width")return ctrl.width;
    if(member=="height")return ctrl.height;
    if(member=="visible")return ctrl.visible;
    if(member=="enabled")return ctrl.enabled;
    if(member=="backcolor")return int64_t(ctrl.backColor);
    if(member=="forecolor")return int64_t(ctrl.foreColor);
    if(member=="fontname")return encodeString(ctrl.fontName,program_.stringCode,at);
    if(member=="fontsize")return ctrl.fontSize;
    if(member=="bold")return ctrl.bold;
    if(member=="italic")return ctrl.italic;
    if(member=="tooltip")return encodeString(ctrl.tooltip,program_.stringCode,at);
    if(member=="focused")return ctrl.cycleFocused;
    if(member=="hover")return ctrl.cycleHover;
    if(member=="caption"&&(ctrl.kind==GuiControlKind::Label||ctrl.kind==GuiControlKind::Button||
                           ctrl.kind==GuiControlKind::CheckBox||ctrl.kind==GuiControlKind::Frame||
                           ctrl.kind==GuiControlKind::Radio))
        return encodeString(ctrl.caption,program_.stringCode,at);
    if(member=="text"&&ctrl.kind==GuiControlKind::TextBox)
        return encodeString(ctrl.caption,program_.stringCode,at);
    if(member=="align"&&ctrl.kind==GuiControlKind::Label)return int64_t(ctrl.align);
    if(member=="clicked"&&ctrl.kind==GuiControlKind::Button)return ctrl.cycleClicked;
    if(member=="down"&&ctrl.kind==GuiControlKind::Button)return ctrl.cycleDown;
    if(member=="changed"&&(ctrl.kind==GuiControlKind::TextBox||ctrl.kind==GuiControlKind::CheckBox||
                           ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::ComboBox||
                           ctrl.kind==GuiControlKind::ListBox||ctrl.kind==GuiControlKind::Radio))
        return ctrl.cycleChanged;
    if(member=="readonly"&&ctrl.kind==GuiControlKind::TextBox)return ctrl.readOnly;
    if(member=="multiline"&&ctrl.kind==GuiControlKind::TextBox)return ctrl.multiLine;
    if(member=="password"&&ctrl.kind==GuiControlKind::TextBox)return ctrl.password;
    if(member=="maxlength"&&ctrl.kind==GuiControlKind::TextBox)return ctrl.maxLength;
    if(member=="checked"&&(ctrl.kind==GuiControlKind::CheckBox||ctrl.kind==GuiControlKind::Radio))return ctrl.checked;
    if(member=="group"&&ctrl.kind==GuiControlKind::Radio)return encodeString(ctrl.group,program_.stringCode,at);
    if(member=="value"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress))return ctrl.value;
    if(member=="min"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress))return ctrl.minValue;
    if(member=="max"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress))return ctrl.maxValue;
    if(member=="step"&&ctrl.kind==GuiControlKind::Slider)return ctrl.step;
    if(ctrl.kind==GuiControlKind::ComboBox||ctrl.kind==GuiControlKind::ListBox){
        if(member=="count")return int64_t(ctrl.items.size());
        if(member=="selectedindex")return ctrl.selectedIndex;
        if(member=="selectedtext"){
            if(ctrl.selectedIndex>=0&&size_t(ctrl.selectedIndex)<ctrl.items.size())
                return encodeString(ctrl.items[size_t(ctrl.selectedIndex)],program_.stringCode,at);
            return encodeString({},program_.stringCode,at);
        }
    }
    if(ctrl.kind==GuiControlKind::Canvas){
        if(member=="mousex")return ctrl.cycleMouseX;
        if(member=="mousey")return ctrl.cycleMouseY;
        if(member=="mouseover")return ctrl.cycleMouseOver;
        if(member=="mousedown")return ctrl.cycleMouseDown;
        if(member=="mouseclicked")return ctrl.cycleMouseClicked;
        if(member=="mouserightclicked")return ctrl.cycleMouseRightClicked;
    }
    throw Error(at,"Propriedade de controle Gui desconhecida: "+member);
}

void Runtime::guiControlSet(const GuiControlInstance& ref,const std::string& member,const Value& value,Location at){
    if(!ref||!ref->owner||!ref->control)throw Error(at,"Referencia de controle Gui nao inicializada.",ErrorCode::Uninitialized);
    auto& owner=*ref->owner;
    auto& ctrl=*ref->control;
    bool geometryOnly=false;
    if(member=="x"){ctrl.x=guiInt(value,at);geometryOnly=true;}
    else if(member=="y"){ctrl.y=guiInt(value,at);geometryOnly=true;}
    else if(member=="width"){
        ctrl.width=std::max<int64_t>(1,guiInt(value,at));geometryOnly=true;
        if(ctrl.canvas)ctrl.canvas->resize(int(ctrl.width),int(ctrl.height),ctrl.backColor?ctrl.backColor:owner.backColor);
    }
    else if(member=="height"){
        ctrl.height=std::max<int64_t>(1,guiInt(value,at));geometryOnly=true;
        if(ctrl.canvas)ctrl.canvas->resize(int(ctrl.width),int(ctrl.height),ctrl.backColor?ctrl.backColor:owner.backColor);
    }
    else if(member=="visible")ctrl.visible=detail::strictBool(value,at);
    else if(member=="enabled")ctrl.enabled=detail::strictBool(value,at);
    else if(member=="backcolor"){
        ctrl.backColor=guiColor(value,at);
        if(ctrl.canvas)ctrl.canvas->defaultFill=ctrl.backColor?ctrl.backColor:owner.backColor;
    }
    else if(member=="forecolor")ctrl.foreColor=guiColor(value,at);
    else if(member=="fontname"){
        auto name=guiUtf8(value,program_.stringCode,at);
        if(!name.empty())ctrl.fontName=std::move(name);
    }
    else if(member=="fontsize")ctrl.fontSize=std::clamp<int64_t>(guiInt(value,at),4,200);
    else if(member=="bold")ctrl.bold=detail::strictBool(value,at);
    else if(member=="italic")ctrl.italic=detail::strictBool(value,at);
    else if(member=="tooltip")ctrl.tooltip=guiUtf8(value,program_.stringCode,at);
    else if(member=="caption"&&(ctrl.kind==GuiControlKind::Label||ctrl.kind==GuiControlKind::Button||
                                ctrl.kind==GuiControlKind::CheckBox||ctrl.kind==GuiControlKind::Frame||
                                ctrl.kind==GuiControlKind::Radio))
        ctrl.caption=guiUtf8(value,program_.stringCode,at);
    else if(member=="text"&&ctrl.kind==GuiControlKind::TextBox){
        ctrl.caption=guiUtf8(value,program_.stringCode,at);
        std::lock_guard lock(owner.eventMutex);ctrl.hasLiveText=false;
    }
    else if(member=="align"&&ctrl.kind==GuiControlKind::Label){
        const auto raw=guiInt(value,at);
        if(raw<0||raw>2)throw Error(at,"Align invalido; use GuiAlign.Left, Center ou Right.");
        ctrl.align=GuiAlign(raw);
    }
    else if(member=="readonly"&&ctrl.kind==GuiControlKind::TextBox)ctrl.readOnly=detail::strictBool(value,at);
    else if(member=="multiline"&&ctrl.kind==GuiControlKind::TextBox)ctrl.multiLine=detail::strictBool(value,at);
    else if(member=="password"&&ctrl.kind==GuiControlKind::TextBox)ctrl.password=detail::strictBool(value,at);
    else if(member=="maxlength"&&ctrl.kind==GuiControlKind::TextBox)ctrl.maxLength=std::max<int64_t>(0,guiInt(value,at));
    else if(member=="checked"&&(ctrl.kind==GuiControlKind::CheckBox||ctrl.kind==GuiControlKind::Radio)){
        const bool nextChecked=detail::strictBool(value,at);
        ctrl.checked=nextChecked;
        {std::lock_guard lock(owner.eventMutex);ctrl.liveChecked=nextChecked;ctrl.hasLiveChecked=false;}
        if(ctrl.kind==GuiControlKind::Radio&&nextChecked)uncheckSiblingRadios(owner,ctrl);
    }
    else if(member=="group"&&ctrl.kind==GuiControlKind::Radio){
        ctrl.group=guiUtf8(value,program_.stringCode,at);
    }
    else if(member=="value"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress)){
        ctrl.value=std::clamp(guiInt(value,at),ctrl.minValue,std::max(ctrl.minValue,ctrl.maxValue));
        std::lock_guard lock(owner.eventMutex);ctrl.hasLiveValue=false;
    }
    else if(member=="min"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress)){
        ctrl.minValue=guiInt(value,at);
        if(ctrl.maxValue<ctrl.minValue)ctrl.maxValue=ctrl.minValue;
        ctrl.value=std::clamp(ctrl.value,ctrl.minValue,ctrl.maxValue);
    }
    else if(member=="max"&&(ctrl.kind==GuiControlKind::Slider||ctrl.kind==GuiControlKind::Progress)){
        ctrl.maxValue=guiInt(value,at);
        if(ctrl.minValue>ctrl.maxValue)ctrl.minValue=ctrl.maxValue;
        ctrl.value=std::clamp(ctrl.value,ctrl.minValue,ctrl.maxValue);
    }
    else if(member=="step"&&ctrl.kind==GuiControlKind::Slider)ctrl.step=std::max<int64_t>(1,guiInt(value,at));
    else if(member=="selectedindex"&&(ctrl.kind==GuiControlKind::ComboBox||ctrl.kind==GuiControlKind::ListBox)){
        const int64_t idx=guiInt(value,at);
        if(idx<-1||idx>=int64_t(ctrl.items.size()))
            throw Error(at,"SelectedIndex fora dos limites: "+std::to_string(idx),ErrorCode::Subscript);
        ctrl.selectedIndex=idx;
        std::lock_guard lock(owner.eventMutex);ctrl.hasLiveSelectedIndex=false;
    }
    else throw Error(at,"Propriedade de controle Gui somente leitura ou desconhecida: "+member);
    if(owner.handle){
        if(geometryOnly)owner.handle->syncControlGeometry(ref->control);
        else owner.handle->syncControl(ref->control);
    }
}

Value Runtime::guiControlCall(const GuiControlInstance& ref,const std::string& member,const std::vector<Expression>& arguments,Location at){
    if(!ref||!ref->owner||!ref->control)throw Error(at,"Referencia de controle Gui nao inicializada.",ErrorCode::Uninitialized);
    auto& owner=*ref->owner;
    auto& ctrl=*ref->control;
    if(member=="position"){
        ctrl.x=guiInt(evaluate(arguments[0]),arguments[0]->at);
        ctrl.y=guiInt(evaluate(arguments[1]),arguments[1]->at);
        ctrl.width=std::max<int64_t>(1,guiInt(evaluate(arguments[2]),arguments[2]->at));
        ctrl.height=std::max<int64_t>(1,guiInt(evaluate(arguments[3]),arguments[3]->at));
        if(ctrl.canvas)ctrl.canvas->resize(int(ctrl.width),int(ctrl.height),ctrl.backColor?ctrl.backColor:owner.backColor);
        if(owner.handle)owner.handle->syncControlGeometry(ref->control);
        return int64_t(0);
    }
    if(member=="move"){
        ctrl.x=guiInt(evaluate(arguments[0]),arguments[0]->at);
        ctrl.y=guiInt(evaluate(arguments[1]),arguments[1]->at);
        if(owner.handle)owner.handle->syncControlGeometry(ref->control);
        return int64_t(0);
    }
    if(member=="size"){
        ctrl.width=std::max<int64_t>(1,guiInt(evaluate(arguments[0]),arguments[0]->at));
        ctrl.height=std::max<int64_t>(1,guiInt(evaluate(arguments[1]),arguments[1]->at));
        if(ctrl.canvas)ctrl.canvas->resize(int(ctrl.width),int(ctrl.height),ctrl.backColor?ctrl.backColor:owner.backColor);
        if(owner.handle)owner.handle->syncControlGeometry(ref->control);
        return int64_t(0);
    }
    if(member=="focus"){
        {
            std::lock_guard lock(owner.eventMutex);
            for(const auto& other:owner.controls){
                other->liveFocused=(other.get()==&ctrl);
                other->cycleFocused=(other.get()==&ctrl);
            }
        }
        if(owner.handle)owner.handle->focusControl(ctrl.id);
        return int64_t(0);
    }
    if(ctrl.kind==GuiControlKind::TextBox){
        if(member=="appendline"){
            auto line=guiUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at);
            if(!ctrl.caption.empty()&&ctrl.caption.back()!='\n')ctrl.caption+="\r\n";
            ctrl.caption+=line;
            ctrl.pendingScrollBottom=true;
            {std::lock_guard lock(owner.eventMutex);ctrl.hasLiveText=false;}
            if(owner.handle)owner.handle->syncControl(ref->control);
            ctrl.pendingScrollBottom=false;
            return int64_t(0);
        }
        if(member=="clear"){
            ctrl.caption.clear();
            {std::lock_guard lock(owner.eventMutex);ctrl.hasLiveText=false;}
            if(owner.handle)owner.handle->syncControl(ref->control);
            return int64_t(0);
        }
    }
    if(ctrl.kind==GuiControlKind::ComboBox||ctrl.kind==GuiControlKind::ListBox){
        if(member=="additem"){
            if(ctrl.items.size()>=MaxListItems)throw Error(at,"Limite de 4096 itens excedido.",ErrorCode::ResourceLimit);
            ctrl.items.push_back(guiUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
            ++ctrl.itemsGeneration;
            if(owner.handle)owner.handle->syncControl(ref->control);
            return int64_t(0);
        }
        if(member=="setitems"){
            ctrl.items.clear();
            ctrl.selectedIndex=-1;
            auto arg=arguments[0];
            while(arg&&arg->kind==Expr::Group)arg=arg->args[0];
            const bool isArray=arg&&(arg->kind==Expr::ArrayCall||!detail::wholeArray(arg,program_,frames_.empty()?nullptr:frames_.back()->routine).empty());
            if(isArray){
                auto slot=arraySlot(arg,arg->at);
                if(slot->type!="string")throw Error(arg->at,"SetItems requer String ou array String().",ErrorCode::TypeMismatch);
                if(slot->buffer){
                    auto storage=borrowArray(slot,at);
                    if(storage->size()>MaxListItems)throw Error(at,"Limite de 4096 itens excedido.",ErrorCode::ResourceLimit);
                    ctrl.items.reserve(storage->size());
                    for(size_t i=0;i<storage->size();++i){
                        tick(at);
                        ctrl.items.push_back(guiUtf8(storage->get(i,at),program_.stringCode,arg->at));
                    }
                }
            }else{
                ctrl.items=splitGuiPipeItems(guiUtf8(evaluate(arguments[0]),program_.stringCode,arguments[0]->at));
            }
            ++ctrl.itemsGeneration;
            {std::lock_guard lock(owner.eventMutex);ctrl.hasLiveSelectedIndex=false;}
            if(owner.handle)owner.handle->syncControl(ref->control);
            return int64_t(0);
        }
        if(member=="removeitem"){
            const int64_t idx=guiInt(evaluate(arguments[0]),arguments[0]->at);
            if(idx<0||idx>=int64_t(ctrl.items.size()))return false;
            ctrl.items.erase(ctrl.items.begin()+ptrdiff_t(idx));
            if(ctrl.selectedIndex==idx)ctrl.selectedIndex=-1;
            else if(ctrl.selectedIndex>idx)--ctrl.selectedIndex;
            ++ctrl.itemsGeneration;
            {std::lock_guard lock(owner.eventMutex);ctrl.hasLiveSelectedIndex=false;}
            if(owner.handle)owner.handle->syncControl(ref->control);
            return true;
        }
        if(member=="clear"){
            ctrl.items.clear();
            ctrl.selectedIndex=-1;
            ++ctrl.itemsGeneration;
            {std::lock_guard lock(owner.eventMutex);ctrl.hasLiveSelectedIndex=false;}
            if(owner.handle)owner.handle->syncControl(ref->control);
            return int64_t(0);
        }
        if(member=="item"){
            const int64_t idx=guiInt(evaluate(arguments[0]),arguments[0]->at);
            if(idx<0||idx>=int64_t(ctrl.items.size()))
                throw Error(at,"Indice de item fora dos limites: "+std::to_string(idx),ErrorCode::Subscript);
            return encodeString(ctrl.items[size_t(idx)],program_.stringCode,at);
        }
    }
    if(ctrl.kind==GuiControlKind::Canvas&&ctrl.canvas){
        auto& surface=*ctrl.canvas;
        if(member=="clear"){
            uint32_t c=arguments.size()>=1&&arguments[0]?guiColor(evaluate(arguments[0]),arguments[0]->at):0u;
            surface.clear(c);return int64_t(0);
        }
        if(member=="pixel"){
            int x=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int y=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            uint32_t c=guiColor(evaluate(arguments[2]),arguments[2]->at);
            surface.pixel(x,y,c);return int64_t(0);
        }
        if(member=="line"){
            int x1=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int y1=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            int x2=int(guiInt(evaluate(arguments[2]),arguments[2]->at));
            int y2=int(guiInt(evaluate(arguments[3]),arguments[3]->at));
            uint32_t c=guiColor(evaluate(arguments[4]),arguments[4]->at);
            int thick=arguments.size()>=6&&arguments[5]?int(guiInt(evaluate(arguments[5]),arguments[5]->at)):1;
            surface.line(x1,y1,x2,y2,c,thick);return int64_t(0);
        }
        if(member=="rect"){
            int x=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int y=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            int w=int(guiInt(evaluate(arguments[2]),arguments[2]->at));
            int h=int(guiInt(evaluate(arguments[3]),arguments[3]->at));
            uint32_t c=guiColor(evaluate(arguments[4]),arguments[4]->at);
            bool filled=arguments.size()>=6&&arguments[5]?detail::strictBool(evaluate(arguments[5]),arguments[5]->at):false;
            surface.rect(x,y,w,h,c,filled);return int64_t(0);
        }
        if(member=="circle"){
            int cx=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int cy=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            int r=int(guiInt(evaluate(arguments[2]),arguments[2]->at));
            uint32_t c=guiColor(evaluate(arguments[3]),arguments[3]->at);
            bool filled=arguments.size()>=5&&arguments[4]?detail::strictBool(evaluate(arguments[4]),arguments[4]->at):false;
            surface.circle(cx,cy,r,c,filled);return int64_t(0);
        }
        if(member=="text"){
            int x=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int y=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            auto text=guiUtf8(evaluate(arguments[2]),program_.stringCode,arguments[2]->at);
            uint32_t c=guiColor(evaluate(arguments[3]),arguments[3]->at);
            if((c&0xFF000000u)==0&&c!=0)c|=0xFF000000u;
            int size=arguments.size()>=5&&arguments[4]?int(std::clamp<int64_t>(guiInt(evaluate(arguments[4]),arguments[4]->at),6,200)):10;
            if(program_.guiService)program_.guiService->drawCanvasText(ref->owner,ref->control,x,y,text,c,size);
            else if(owner.handle)owner.handle->drawCanvasText(ref->control,x,y,text,c,size);
            return int64_t(0);
        }
        if(member=="drawimage"){
            int x=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int y=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            auto path=guiUtf8(evaluate(arguments[2]),program_.stringCode,arguments[2]->at);
            int w=arguments.size()>=4&&arguments[3]?int(guiInt(evaluate(arguments[3]),arguments[3]->at)):0;
            int h=arguments.size()>=5&&arguments[4]?int(guiInt(evaluate(arguments[4]),arguments[4]->at)):0;
            if(program_.guiService)return program_.guiService->drawCanvasImage(ref->owner,ref->control,x,y,path,w,h);
            return false;
        }
        if(member=="scroll"){
            int dx=int(guiInt(evaluate(arguments[0]),arguments[0]->at));
            int dy=int(guiInt(evaluate(arguments[1]),arguments[1]->at));
            uint32_t c=arguments.size()>=3&&arguments[2]?guiColor(evaluate(arguments[2]),arguments[2]->at):0u;
            surface.scroll(dx,dy,c);return int64_t(0);
        }
        if(member=="present"){
            surface.present();
            if(owner.handle)owner.handle->presentCanvas(ref->control);
            return int64_t(0);
        }
    }
    throw Error(at,"Metodo de controle Gui desconhecido: "+member);
}

Runtime::Reference Runtime::guiControlPostfixReference(const Expression& e){
    auto receiver=evaluate(e->args[0]);
    auto ctrl=std::get_if<GuiControlInstance>(&receiver);
    if(!ctrl||!*ctrl||!(*ctrl)->owner||!(*ctrl)->control)
        throw Error(e->at,"Referencia de controle Gui nao inicializada: "+e->text,ErrorCode::Uninitialized);
    const auto* prop=guiControlProperty((*ctrl)->control->kind,e->text);
    if(!prop)throw Error(e->at,"Propriedade de controle Gui desconhecida: "+e->text);
    Reference result;
    result.type=prop->type;
    result.proxy=true;
    auto handle=*ctrl;
    result.load=[this,handle,member=e->text,at=e->at]{return guiControlGet(handle,member,at);};
    if(prop->writable)result.store=[this,handle,member=e->text,at=e->at](const Value& v){guiControlSet(handle,member,v,at);};
    return result;
}
}
