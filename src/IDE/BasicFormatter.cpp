#include "BasicFormatter.h"
#include "Common/IntegerLiteral.h"
#include <QHash>
#include <QSet>
#include <algorithm>

namespace basic {
namespace {
enum class Kind { Word, Number, Literal, Symbol, Comment };
struct Token {
    int start=0,length=0;
    QString text;
    Kind kind=Kind::Symbol;
    bool declaration=false;
    QString scope,labelScope;
};
struct Line {
    int start=0;
    QString text;
    QVector<Token> tokens;
};
struct Document { QString source; QVector<Line> lines; };
using Names=QHash<QString,QString>;
struct Symbols { QHash<QString,QString> objectTypes;Names globals,fields;QSet<QString> ambiguousFields,classNames; QHash<QString,Names> locals,labels,fileRoutines,classMembers; };
const Names& keywords() {
    static const Names names=[] {
        Names m;
        for(const auto& word:QStringList{"Declare","List","Dictionary","Of","Lib","Alias","Ansi","Unicode","Any","Public","Private","Class","Module","#DefSub","#DefFunc","#EndDef","Property","Get","Let","Set","Nothing","This","Option","Dim","As","New","Inc","Dec","If","Then","Else","For","Each","In","ReDim","Preserve","To","Step","Next","While","Wend","And","Or","Xor","Not","Mod","True","False","Byte","Integer","Long","Float","Double","Boolean","Short","Type","Date","Currency","String","Function","End","Sub","Return","Static","Const","Select","Case","Is","Do","Loop","GoTo","On","Error","Resume","ByVal","ByRef","Optional","Until","Exit","Call","With"})m.insert(word.toCaseFolded(),word);
        m.insert("endif","EndIf");
        m.insert("enum","Enum");
        for(const auto& word:QStringList{"SByte","UShort","UInteger","ULong","Wrap"})m.insert(word.toCaseFolded(),word);
        m.insert("lset","LSet");
        m.insert("elseif","ElseIf");
        return m;
    }();
    return names;
}
const Names& builtins() {
    static const Names names=[] {
        const QStringList workThreadNames{"AddressOf"};
        Names result{{"sizeof","SizeOf"},{"offsetof","OffsetOf"},{"writebytes","WriteBytes"},{"readbytes","ReadBytes"},{"abs","Abs"},{"min","Min"},{"max","Max"},{"clamp","Clamp"},{"deadzone","DeadZone"},{"lbound","LBound"},{"ubound","UBound"}};
        for(const auto& word:workThreadNames)result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"Format","VarType","TypeName","vbCurrency","vbByte","vbShort","vbInteger","vbLong","vbFloat","vbDouble","vbDate","vbString","vbObject","vbBoolean","vbUserDefinedType","DateTime","DateSerial","TimeSerial","Now","Year","Month","Day","Hour","Minute","Second","vbDayFirst","vbMonthFirst","vbYearFirst"})result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"Val","Left","Right","Mid","Chr","Asc","Len","LenB","Trim","LTrim","RTrim","LCase","UCase","InStr","InStrRev","StrComp","Replace","Space","String","StrReverse","vbBinaryCompare","vbTextCompare","vbUseCompareOption","vbCr","vbLf","vbCrLf","vbNewLine","vbTab","vbNullString","vbNullChar","vbBack","vbFormFeed","vbVerticalTab"})result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"Pressed","Released","PressCount","ReleaseCount","HeldTime","HeldDown","Every"})result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"PI","HALF_PI","TWO_PI","DEG_TO_RAD","RAD_TO_DEG","EULER","Sin","Cos","Tan","Asin","Acos","Atan","Atan2","Sqrt","Pow","Sq","Exp","Log","Log10","Radians","Degrees","Floor","Ceil","Round","Trunc","Hypot","Map","Lerp","Wrap","WrapAngle","AngleDelta"})result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"HeapSort","ShellSort","AnsiPtrToString","UnicodePtrToString"})result.insert(word.toCaseFolded(),word);
        for(const auto& word:QStringList{"RotL","RotR","RGB","vbTimerCancel","vbCFText","vbCFBitmap","vbCFMetafile","vbCFDIB","vbCFPalette","vbCFUnicodeText","vbCFEMetafile","vbCFFiles","vbCFDIBV5","vbCFLink","vbCFRTF"})result.insert(word.toCaseFolded(),word);
        return result;
    }();
    return names;
}
bool wordStart(QChar c) { return c.isLetter()||c=='_'; }
bool wordPart(QChar c) { return c.isLetterOrNumber()||c=='_'; }
Document scan(const QString& source) {
    Document doc;doc.source=source;
    bool blockComment=false;
    int offset=0;
    const auto lines=source.split('\n');
    for(const auto& text:lines) {
        Line line;line.start=offset;line.text=text;
        int i=0;
        auto add=[&](int start,Kind kind){line.tokens.push_back({start,i-start,text.mid(start,i-start),kind,false,{},{}});};
        while(i<text.size()) {
            int start=i;
            if(blockComment) {
                int end=text.indexOf("*/",i);
                if(end<0)i=text.size();else{i=end+2;blockComment=false;}
                add(start,Kind::Comment);continue;
            }
            if(text[i].isSpace()){++i;continue;}
            if(text.mid(i,2)=="//"){i=text.size();add(start,Kind::Comment);break;}
            if(text.mid(i,2)=="/*") {
                int end=text.indexOf("*/",i+2);
                if(end<0){i=text.size();blockComment=true;}else i=end+2;
                add(start,Kind::Comment);continue;
            }
            if(text[i]=='#'){
                int end=i+1;while(end<text.size()&&text[end].isLetter())++end;
                const auto directive=text.mid(i,end-i).toCaseFolded();
                if(directive=="#defsub"||directive=="#deffunc"||directive=="#enddef"){i=end;add(start,Kind::Word);continue;}
            }
            if(text[i]=='"'||text[i]=='\''||text[i]=='#') {
                QChar quote=text[i++];
                while(i<text.size()) {
                    QChar c=text[i++];
                    if(quote=='\''&&c=='\\'&&i<text.size()){++i;continue;}
                    if(c==quote){if(quote=='"'&&i<text.size()&&text[i]==quote){++i;continue;}break;}
                }
                add(start,Kind::Literal);continue;
            }
            if(wordStart(text[i])) {while(i<text.size()&&wordPart(text[i]))++i;add(start,Kind::Word);continue;}
            if(text[i]=='0'&&i+1<text.size()&&QString("xXbB").contains(text[i+1])){
                i+=2;while(i<text.size()&&(wordPart(text[i])||text[i]=='.'))++i;
                add(start,Kind::Number);continue;
            }
            if(text[i].isDigit()||(text[i]=='.'&&i+1<text.size()&&text[i+1].isDigit())) {
                while(i<text.size()&&text[i].isDigit())++i;
                if(i<text.size()&&text[i]=='.'){++i;while(i<text.size()&&text[i].isDigit())++i;}
                if(i<text.size()&&(text[i]=='e'||text[i]=='E')){++i;if(i<text.size()&&(text[i]=='+'||text[i]=='-'))++i;while(i<text.size()&&text[i].isDigit())++i;}
                if(text.mid(i,2).compare("UL",Qt::CaseInsensitive)==0&&(i+2>=text.size()||!wordPart(text[i+2])))i+=2;
                add(start,Kind::Number);continue;
            }
            static const QSet<QString> pairs{"++","--","==","<=",">=","<>","<<",">>","+=","-=","*=","/=","&="};
            const auto triple=text.mid(i,3);
            i+=triple=="<<="||triple==">>="?3:pairs.contains(text.mid(i,2))?2:1;add(start,Kind::Symbol);
        }
        doc.lines.push_back(std::move(line));offset+=text.size()+1;
    }
    return doc;
}
void declare(Token& token,Names& names) {
    if(token.kind!=Kind::Word)return;
    token.declaration=true;
    auto key=token.text.toCaseFolded();
    if(!names.contains(key))names.insert(key,token.text);
}
Symbols declarations(QVector<Document>& documents) {
    Symbols symbols;
    for(int d=0;d<documents.size();++d) {
        QString scope,typeScope,enumScope,classScope,moduleScope;
        for(auto& line:documents[d].lines) {
            int first=0;
            while(first<line.tokens.size()) {
                QVector<int> code;int last=first;
                for(;last<line.tokens.size()&&line.tokens[last].text!=":";++last)if(line.tokens[last].kind!=Kind::Comment)code.push_back(last);
                auto word=[&](int i){return i<code.size()?line.tokens[code[i]].text.toCaseFolded():QString();};
                int declared=word(0)=="declare"?0:(word(0)=="public"||word(0)=="private")&&word(1)=="declare"?1:-1;
                if(declared>=0){int n=declared+1;if(word(n)=="ansi"||word(n)=="unicode")++n;if((word(n)=="function"||word(n)=="sub")&&n+1<code.size())declare(line.tokens[code[n+1]],symbols.globals);}
                int enumAt=word(0)=="enum"?0:(word(0)=="public"||word(0)=="private")&&word(1)=="enum"?1:-1;
                if(enumAt>=0&&enumAt+1<code.size()){declare(line.tokens[code[enumAt+1]],symbols.globals);enumScope=word(enumAt+1);}
                else if(word(0)=="end"&&word(1)=="enum")enumScope.clear();
                else if(!enumScope.isEmpty()&&!code.isEmpty()&&line.tokens[code[0]].kind==Kind::Word){
                    auto& field=line.tokens[code[0]];auto key=word(0);field.declaration=true;
                    if(symbols.fields.contains(key)&&symbols.fields.value(key)!=field.text){symbols.fields.remove(key);symbols.ambiguousFields.insert(key);}
                    else if(!symbols.ambiguousFields.contains(key))symbols.fields.insert(key,field.text);
                    symbols.classMembers[enumScope].insert(key,field.text);
                }else if(word(0)=="type"&&code.size()>1){declare(line.tokens[code[1]],symbols.globals);typeScope=word(1);}
                else if(word(0)=="end"&&word(1)=="type")typeScope.clear();
                else if(!typeScope.isEmpty()&&code.size()>1&&line.tokens[code[0]].kind==Kind::Word){auto& field=line.tokens[code[0]];field.declaration=true;auto key=field.text.toCaseFolded();if(symbols.fields.contains(key)&&symbols.fields.value(key)!=field.text){symbols.fields.remove(key);symbols.ambiguousFields.insert(key);}else if(!symbols.ambiguousFields.contains(key))symbols.fields.insert(key,field.text);}
                const int modifier=(word(0)=="public"||word(0)=="private")?1:0;
                if(word(modifier)=="class"&&code.size()>modifier+1){classScope=word(modifier+1);symbols.classNames.insert(classScope);declare(line.tokens[code[modifier+1]],symbols.globals);}
                if(word(0)=="end"&&word(1)=="class")classScope.clear();
                if(word(0)=="module"&&code.size()>1){moduleScope=word(1);declare(line.tokens[code[1]],symbols.globals);}
                if(word(0)=="end"&&word(1)=="module")moduleScope.clear();
                const bool property=!classScope.isEmpty()&&word(modifier)=="property";
                const bool routine=word(modifier)=="function"||word(modifier)=="sub";
                const bool definition=!scope.isEmpty()&&(word(0)=="#defsub"||word(0)=="#deffunc");
                const int nameIndex=modifier+(property?2:1);
                if((routine||property||definition)&&nameIndex<code.size()&&line.tokens[code[nameIndex]].kind==Kind::Word) {
                    auto& name=line.tokens[code[nameIndex]];name.declaration=true;
                    if(definition){
                        declare(name,symbols.locals[scope]);
                        scope+=".@def."+name.text.toCaseFolded();
                        declare(name,symbols.locals[scope]);
                    }else{
                        if(classScope.isEmpty()&&moduleScope.isEmpty()){
                            if(word(0)=="private")declare(name,symbols.fileRoutines[QString::number(d)]);
                            else declare(name,symbols.globals);
                        }else if(classScope.isEmpty()){declare(name,symbols.globals);symbols.classMembers[moduleScope].insert(name.text.toCaseFolded(),name.text);}
                        else symbols.classMembers[classScope].insert(name.text.toCaseFolded(),name.text);
                        auto owner=classScope.isEmpty()?moduleScope:classScope;
                        scope=QString::number(d)+":"+(owner.isEmpty()?QString():owner+".")+(property?word(modifier+1)+".":QString())+name.text.toCaseFolded();
                    }
                    int depth=0;bool argument=false;
                    for(int n=nameIndex+1;n<code.size();++n) {
                        auto& token=line.tokens[code[n]];QString value=token.text.toCaseFolded();
                        if(value=="("){++depth;if(depth==1)argument=true;continue;}
                        if(value==")"){if(--depth==0)break;continue;}
                        if(value==","&&depth==1){argument=true;continue;}
                        if(depth==1&&argument&&token.kind==Kind::Word&&!keywords().contains(value)) {declare(token,symbols.locals[scope]);argument=false;}
                    }
                }
                auto labelScope=scope.isEmpty()?QString::number(d)+":":scope;
                for(int i=first;i<last;++i){line.tokens[i].scope=scope;line.tokens[i].labelScope=labelScope;}
                if(first==0&&code.size()==1&&last<line.tokens.size()&&line.tokens[code[0]].kind==Kind::Word&&!keywords().contains(word(0)))declare(line.tokens[code[0]],symbols.labels[labelScope]);
                Names& names=scope.isEmpty()?symbols.globals:symbols.locals[scope];
                if(d==2&&word(0)=="public"&&word(1)!="dim"&&word(1)!="const"&&word(1)!="enum"&&code.size()>1)
                    declare(line.tokens[code[1]],names);
                if(scope.isEmpty()&&classScope.isEmpty()&&(d==1||d>=3)&&modifier&&code.size()>2&&
                   line.tokens[code[1]].kind==Kind::Word&&(word(2)=="as"||word(2)=="("))
                    declare(line.tokens[code[1]],word(0)=="private"?symbols.fileRoutines[QString::number(d)]:names);
                if(word(0)=="for"&&word(1)=="each"&&word(3)=="as"&&code.size()>4)declare(line.tokens[code[2]],names);
                for(int n=0;n<code.size();++n) {
                    auto key=word(n);
                    if((key!="dim"&&key!="static"&&key!="const")||(n>0&&word(n-1)=="."))continue;
                    bool expectName=true;int depth=0;
                    for(int a=n+1;a<code.size();++a) {
                        auto& token=line.tokens[code[a]];
                        if(expectName){if(token.kind==Kind::Word)declare(token,names);expectName=false;}
                        if(token.text=="(")++depth;
                        else if(token.text==")")--depth;
                        else if(token.text==","&&depth==0)expectName=true;
                    }
                }
                if(!classScope.isEmpty()&&scope.isEmpty()){
                    const int field=modifier+(word(modifier)=="dim"?1:0);
                    if(word(field+1)=="as"&&line.tokens[code[field]].kind==Kind::Word){line.tokens[code[field]].declaration=true;symbols.classMembers[classScope].insert(word(field),line.tokens[code[field]].text);}
                }
                if(word(0)=="#enddef")scope=scope.section(".@def.",0,0);
                if((word(0)=="end"&&(word(1)=="function"||word(1)=="sub"||word(1)=="property"))||word(0)=="endfunction"||word(0)=="endsub")scope.clear();
                first=last+1;
            }
        }
    }
    for(const auto& document:documents)for(const auto& line:document.lines)for(int i=0;i<line.tokens.size();++i)if(line.tokens[i].declaration){
        for(int j=i+1,depth=0;j<line.tokens.size();++j){auto key=line.tokens[j].text.toCaseFolded();if(key=="(")++depth;else if(key==")"){if(depth)--depth;else break;}if(!depth&&(key==","||key==":"))break;
            if(!depth&&key=="as"&&j+1<line.tokens.size()){int type=j+1;if(line.tokens[type].text.compare("New",Qt::CaseInsensitive)==0)++type;if(type<line.tokens.size()){auto objectType=line.tokens[type].text.toCaseFolded();if(objectType=="split"||objectType=="stream"||objectType=="json"||objectType=="serial"||objectType=="hid"||objectType=="timer"||objectType=="thread"||objectType=="udp"||objectType=="process"||objectType=="virtualjoy"||objectType=="joystick"||objectType=="wiimote"||objectType=="xinput"||objectType=="dualshock"||objectType=="gui"||objectType=="guilabel"||objectType=="guibutton"||objectType=="guitextbox"||objectType=="guicheckbox"||objectType=="guislider"||objectType=="guiprogress"||objectType=="guicanvas"||objectType=="guiframe"||objectType=="guicombobox"||objectType=="guilistbox"||objectType=="guiradio"||symbols.classNames.contains(objectType))symbols.objectTypes.insert(line.tokens[i].scope+"|"+line.tokens[i].text.toCaseFolded(),objectType);}break;}
        }
    }
    return symbols;
}
QString objectName(const QString& name) {
    auto key=name.toCaseFolded();
    if(key=="virtualjoy")return "VirtualJoy";
    if(key=="virtualjoyaxis")return "VirtualJoyAxis";
    if(key=="virtualjoypovtype")return "VirtualJoyPovType";
    if(key=="ffbaxis")return "FfbAxis";
    if(key=="ffbeffectkind")return "FfbEffectKind";
    if(key=="xinput")return "XInput";
    if(key=="xinputsubtype")return "XInputSubType";
    if(key=="xinputbatterytype")return "XInputBatteryType";
    if(key=="xinputbatterylevel")return "XInputBatteryLevel";
    if(key=="dualshock")return "DualShock";
    if(key=="dualshockmodel")return "DualShockModel";
    if(key=="audio")return "Audio";
    if(key=="sound")return "Sound";
    if(key=="audiowave")return "AudioWave";
    if(key=="worker")return "Worker";
    if(key=="process")return "Process";
    if(key=="memorykind")return "MemoryKind";
    if(key=="processaccess")return "ProcessAccess";
    if(key=="windowstate")return "WindowState";
    if(key=="gui")return "Gui";
    if(key=="guialign")return "GuiAlign";
    if(key=="guianchor")return "GuiAnchor";
    if(key=="guilabel")return "GuiLabel";
    if(key=="guibutton")return "GuiButton";
    if(key=="guitextbox")return "GuiTextBox";
    if(key=="guicheckbox")return "GuiCheckBox";
    if(key=="guislider")return "GuiSlider";
    if(key=="guiprogress")return "GuiProgress";
    if(key=="guicanvas")return "GuiCanvas";
    if(key=="guiframe")return "GuiFrame";
    if(key=="guicombobox")return "GuiComboBox";
    if(key=="guilistbox")return "GuiListBox";
    if(key=="guiradio")return "GuiRadio";
    if(key=="dialog")return "Dialog";
    if(key=="dialogbuttons")return "DialogButtons";
    if(key=="dialogicon")return "DialogIcon";
    if(key=="dialogresult")return "DialogResult";
    if(key=="dialoginputmode")return "DialogInputMode";
    if(key=="dialogvalidation")return "DialogValidation";
    static const Names objects{{"keyboard","Keyboard"},{"mouse","Mouse"},{"joystick","Joystick"},{"bluetooth","Bluetooth"},{"system","System"},{"debug","Debug"},{"err","Err"},{"split","Split"},{"stream","Stream"},{"json","Json"},{"serial","Serial"},{"hid","HID"},{"timer","Timer"},{"thread","Thread"},{"udp","UDP"},{"clipboard","Clipboard"},{"windows","Windows"},{"controls","Controls"},{"processes","Processes"},{"files","Files"},{"registry","Registry"}};
    if(objects.contains(key))return objects.value(key);
    if(key=="wiimote")return "Wiimote";
    return {};
}
QString memberName(QString object,const QString& name) {
    object=object.toCaseFolded();auto key=name.toCaseFolded();
    if(key=="length")return "Length";
    if(key=="bytelength")return "ByteLength";
    if(key=="lowerbound")return "LowerBound";
    if(key=="upperbound")return "UpperBound";
    if(object=="registry"){
        static const Names names{{"getstring","GetString"},{"getdword","GetDword"},{"getorcreatestring","GetOrCreateString"},{"getorcreatedword","GetOrCreateDword"},
            {"setstring","SetString"},{"setdword","SetDword"},{"keyexists","KeyExists"},{"valueexists","ValueExists"},{"deletevalue","DeleteValue"}};
        return names.value(key);
    }
    if(object=="files"){
        static const Names names{{"apppath","AppPath"},{"localpath","LocalPath"},{"dir","Dir"},{"drives","Drives"},{"copy","Copy"},{"delete","Delete"},{"mkdir","MkDir"},{"rmdir","RmDir"},{"fileexists","FileExists"},{"direxists","DirExists"},
            {"move","Move"},{"size","Size"},{"filedatetime","FileDateTime"},{"name","Name"},{"extension","Extension"},{"parent","Parent"},
            {"freespace","FreeSpace"},{"readstring","ReadString"},{"writestring","WriteString"},
            {"writetype","WriteType"},{"readtype","ReadType"},{"writearray","WriteArray"},{"readarray","ReadArray"},{"readtext","ReadText"},{"writetext","WriteText"}};
        return names.value(key);
    }
    if(object=="processes"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"List","Find","Exists","Name","Path","ParentPid","ParentName","ParentPath","Threads","User","CommandLine","Memory","CpuTimeMs","CreatedAt","SessionId","SystemAffinity","Kill"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="processaccess"){
        static const Names names{{"observe","Observe"},{"control","Control"},{"memoryread","MemoryRead"},{"memorywrite","MemoryWrite"}};
        return names.value(key);
    }
    if(object=="memorykind"){
        static const Names names{{"working","Working"},{"private","Private"},{"shared","Shared"},{"commit","Commit"}};
        return names.value(key);
    }
    if(object=="process"){
        static const Names names{{"start","Start"},{"open","Open"},{"close","Close"},{"kill","Kill"},{"running","Running"},{"pid","Pid"},{"exitcode","ExitCode"},{"executable","Executable"},{"directory","Directory"},{"affinity","Affinity"},{"launchaccess","LaunchAccess"},{"memory","Memory"}};
        return names.value(key);
    }
    if(object=="process.memory"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"PointerSize","ModuleBase","ModuleSize","ResolvePointer","IsReadable","ReadByte","ReadSByte","ReadShort","ReadUShort","ReadInteger","ReadUInteger","ReadLong","ReadULong","ReadFloat","ReadDouble","ReadString","ReadArray","ReadType","WriteByte","WriteSByte","WriteShort","WriteUShort","WriteInteger","WriteUInteger","WriteLong","WriteULong","WriteFloat","WriteDouble","WriteArray","WriteType"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="windows"){
        static const Names names{{"active","Active"},{"list","List"},{"find","Find"},{"findall","FindAll"},{"title","Title"},{"processid","ProcessId"},{"exists","Exists"},{"getrect","GetRect"},{"getclientrect","GetClientRect"},{"getmonitorrect","GetMonitorRect"},{"activate","Activate"},{"move","Move"},{"setborderless","SetBorderless"},{"settopmost","SetTopMost"},{"getstyle","GetStyle"},{"setstyle","SetStyle"},{"getexstyle","GetExStyle"},{"setexstyle","SetExStyle"},{"setstate","SetState"},{"setopacity","SetOpacity"}};
        return names.value(key);
    }
    if(object=="windowstate"){
        static const Names names{{"hide","Hide"},{"show","Show"},{"minimize","Minimize"},{"maximize","Maximize"},{"restore","Restore"}};
        return names.value(key);
    }
    if(object=="gui"){
        static const Names names{{"title","Title"},{"x","X"},{"y","Y"},{"width","Width"},{"height","Height"},{"visible","Visible"},{"borderless","Borderless"},{"topmost","TopMost"},{"noactivate","NoActivate"},{"clickthrough","ClickThrough"},{"resizable","Resizable"},{"backcolor","BackColor"},{"transparentcolor","TransparentColor"},{"opacity","Opacity"},{"hwnd","Hwnd"},{"closed","Closed"},{"create","Create"},{"position","Position"},{"move","Move"},{"size","Size"},{"center","Center"},{"anchor","Anchor"},{"show","Show"},{"hide","Hide"},{"close","Close"},{"exists","Exists"},{"remove","Remove"},{"clear","Clear"},{"label","Label"},{"button","Button"},{"textbox","TextBox"},{"checkbox","CheckBox"},{"slider","Slider"},{"progress","Progress"},{"canvas","Canvas"},{"frame","Frame"},{"combobox","ComboBox"},{"listbox","ListBox"},{"radio","Radio"}};
        return names.value(key);
    }
    if(object=="gui.create"){
        static const Names names{{"label","Label"},{"button","Button"},{"textbox","TextBox"},{"checkbox","CheckBox"},{"slider","Slider"},{"progress","Progress"},{"canvas","Canvas"},{"frame","Frame"},{"combobox","ComboBox"},{"listbox","ListBox"},{"radio","Radio"}};
        return names.value(key);
    }
    if(object=="guialign"){
        static const Names names{{"left","Left"},{"center","Center"},{"right","Right"}};
        return names.value(key);
    }
    if(object=="guianchor"){
        static const Names names{{"topleft","TopLeft"},{"topcenter","TopCenter"},{"topright","TopRight"},{"middleleft","MiddleLeft"},{"center","Center"},{"middleright","MiddleRight"},{"bottomleft","BottomLeft"},{"bottomcenter","BottomCenter"},{"bottomright","BottomRight"}};
        return names.value(key);
    }
    if(object=="dialog"){
        static const Names names{{"running","Running"},{"done","Done"},{"accepted","Accepted"},{"result","Result"},{"text","Text"},{"rawtext","RawText"},{"selectedindex","SelectedIndex"},{"colorvalue","ColorValue"},{"itemcount","ItemCount"},{"inputmode","InputMode"},{"validation","Validation"},{"autocomplete","AutoComplete"},{"mask","Mask"},{"message","Message"},{"openfile","OpenFile"},{"savefile","SaveFile"},{"selectfolder","SelectFolder"},{"color","Color"},{"input","Input"},{"startmessage","StartMessage"},{"startopenfile","StartOpenFile"},{"startsavefile","StartSaveFile"},{"startselectfolder","StartSelectFolder"},{"startcolor","StartColor"},{"startinput","StartInput"},{"cancel","Cancel"},{"reset","Reset"},{"clearitems","ClearItems"},{"additem","AddItem"},{"setitems","SetItems"}};
        return names.value(key);
    }
    if(object=="dialogbuttons"){
        static const Names names{{"ok","Ok"},{"okcancel","OkCancel"},{"yesno","YesNo"},{"yesnocancel","YesNoCancel"},{"retrycancel","RetryCancel"}};
        return names.value(key);
    }
    if(object=="dialogicon"){
        static const Names names{{"none","None"},{"info","Info"},{"question","Question"},{"warning","Warning"},{"error","Error"}};
        return names.value(key);
    }
    if(object=="dialogresult"){
        static const Names names{{"none","None"},{"ok","Ok"},{"cancel","Cancel"},{"yes","Yes"},{"no","No"},{"retry","Retry"}};
        return names.value(key);
    }
    if(object=="dialoginputmode"){
        static const Names names{{"text","Text"},{"password","Password"},{"combo","Combo"},{"combolist","ComboList"},{"list","List"}};
        return names.value(key);
    }
    if(object=="dialogvalidation"){
        static const Names names{{"none","None"},{"date","Date"},{"number","Number"}};
        return names.value(key);
    }
    if(object=="guilabel"||object=="guibutton"||object=="guitextbox"||object=="guicheckbox"||object=="guislider"||object=="guiprogress"||object=="guicanvas"||object=="guiframe"||object=="guicombobox"||object=="guilistbox"||object=="guiradio"){
        static const Names common{{"name","Name"},{"x","X"},{"y","Y"},{"width","Width"},{"height","Height"},{"visible","Visible"},{"enabled","Enabled"},{"backcolor","BackColor"},{"forecolor","ForeColor"},{"fontname","FontName"},{"fontsize","FontSize"},{"bold","Bold"},{"italic","Italic"},{"tooltip","Tooltip"},{"focused","Focused"},{"hover","Hover"},{"position","Position"},{"move","Move"},{"size","Size"},{"focus","Focus"}};
        if(common.contains(key))return common.value(key);
        if(object=="guilabel"){
            static const Names extra{{"caption","Caption"},{"align","Align"}};return extra.value(key);
        }
        if(object=="guibutton"){
            static const Names extra{{"caption","Caption"},{"clicked","Clicked"},{"down","Down"}};return extra.value(key);
        }
        if(object=="guitextbox"){
            static const Names extra{{"text","Text"},{"changed","Changed"},{"readonly","ReadOnly"},{"multiline","MultiLine"},{"password","Password"},{"maxlength","MaxLength"},{"appendline","AppendLine"},{"clear","Clear"}};return extra.value(key);
        }
        if(object=="guicheckbox"){
            static const Names extra{{"caption","Caption"},{"checked","Checked"},{"changed","Changed"}};return extra.value(key);
        }
        if(object=="guislider"){
            static const Names extra{{"value","Value"},{"min","Min"},{"max","Max"},{"step","Step"},{"changed","Changed"}};return extra.value(key);
        }
        if(object=="guiprogress"){
            static const Names extra{{"value","Value"},{"min","Min"},{"max","Max"}};return extra.value(key);
        }
        if(object=="guiframe"){
            static const Names extra{{"caption","Caption"}};return extra.value(key);
        }
        if(object=="guicombobox"||object=="guilistbox"){
            static const Names extra{{"count","Count"},{"selectedindex","SelectedIndex"},{"selectedtext","SelectedText"},{"changed","Changed"},{"additem","AddItem"},{"setitems","SetItems"},{"removeitem","RemoveItem"},{"clear","Clear"},{"item","Item"}};return extra.value(key);
        }
        if(object=="guiradio"){
            static const Names extra{{"caption","Caption"},{"checked","Checked"},{"changed","Changed"},{"group","Group"}};return extra.value(key);
        }
        static const Names canvas{{"mousex","MouseX"},{"mousey","MouseY"},{"mouseover","MouseOver"},{"mousedown","MouseDown"},{"mouseclicked","MouseClicked"},{"mouserightclicked","MouseRightClicked"},{"clear","Clear"},{"pixel","Pixel"},{"line","Line"},{"rect","Rect"},{"circle","Circle"},{"text","Text"},{"drawimage","DrawImage"},{"scroll","Scroll"},{"present","Present"}};
        return canvas.value(key);
    }
    if(object=="controls"){
        static const Names names{{"list","List"},{"findbyid","FindById"},{"id","Id"},{"classname","ClassName"},{"gettext","GetText"},{"settext","SetText"},{"click","Click"}};
        return names.value(key);
    }
    if(object=="clipboard"){
        static const Names names{{"getformat","GetFormat"},{"settext","SetText"},{"gettext","GetText"},{"savepicture","SavePicture"},{"clear","Clear"}};
        return names.value(key);
    }
    if(object=="udp"){
        static const Names names{{"listener","Listener"},{"localaddress","LocalAddress"},{"localport","LocalPort"},{"boundport","BoundPort"},{"targetaddress","TargetAddress"},{"targetport","TargetPort"},{"broadcast","Broadcast"},{"encoding","Encoding"},{"lastsenderaddress","LastSenderAddress"},{"lastsenderport","LastSenderPort"},{"lastsize","LastSize"},{"dropped","Dropped"},{"available","Available"},{"send","Send"},{"receive","Receive"},{"sendtext","SendText"},{"receivetext","ReceiveText"}};
        return names.value(key);
    }
    if(object=="worker"){
        static const Names names{{"cancelled","Cancelled"},{"receive","Receive"},{"reply","Reply"}};
        return names.value(key);
    }
    if(object=="thread"){
        static const Names names{{"execute","Execute"},{"value","Value"},{"status","Status"},{"lastreturn","LastReturn"},{"error","Error"},{"start","Start"},{"pause","Pause"},{"resume","Resume"},{"stop","Stop"},{"cancel","Cancel"},{"post","Post"},{"poll","Poll"}};
        return names.value(key);
    }
    if(object=="timer"){
        static const Names names{{"execute","Execute"},{"start","Start"},{"stop","Stop"},{"reset","Reset"},{"elapsed","Elapsed"},{"interval","Interval"},{"count","Count"},{"id","Id"},{"running","Running"},{"lastreturn","LastReturn"}};
        return names.value(key);
    }
    if(object=="serial"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"Port","Baud","DataBits","Parity","StopBits","FlowControl","Dtr","Rts","IsOpen","Connected","Error","Available","Pending","Open","Close","Read","Write","ReadText","Ports","PortDescription","PortId"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="hid"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"Path","Access","QueueReports","IsOpen","Connected","Error","Available","Pending","InputReportLength","OutputReportLength","FeatureReportLength","Open","Close","Read","Write","GetFeature","SetFeature","Devices","Name","Manufacturer","SerialNumber","VID","PID","UsagePage","Usage"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="json"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"Parse","Stringify","Clear","Has","IsNull","SetNull","Remove","GetString","SetString","GetLong","SetLong","GetDouble","SetDouble","GetBoolean","SetBoolean","HasAt","TypeAt","CountAt","IsNullAt","SetNullAt","RemoveAt","GetJsonAt","SetJsonAt","GetStringAt","SetStringAt","GetLongAt","SetLongAt","GetDoubleAt","SetDoubleAt","GetBooleanAt","SetBooleanAt"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="stream"){
        static const Names names=[] {Names result;for(const auto& member:QStringList{"File","Mode","Encoding","IsOpen","Eof","Position","NewLine","ReadLine","WriteLine","ReadBytes","WriteBytes","ReadType","WriteType","Seek","Flush","Close"})result.insert(member.toCaseFolded(),member);return result;}();
        return names.value(key);
    }
    if(object=="split"){static const Names names{{"text","Text"},{"delimiter","Delimiter"},{"compare","Compare"},{"value","Value"},{"index","Index"},{"length","Length"},{"success","Success"},{"next","Next"},{"reset","Reset"},{"token","Token"}};return names.value(key);}
    if(object=="wiimote.nunchuk") {
        static const Names names{{"joyx","JoyX"},{"joyy","JoyY"},{"accelx","AccelX"},{"accely","AccelY"},{"accelz","AccelZ"},{"c","C"},{"z","Z"}};
        return names.value(key);
    }
    if(object=="wiimote.motionplus") {
        static const Names names{{"yaw","Yaw"},{"roll","Roll"},{"pitch","Pitch"},{"yawslow","YawSlow"},{"rollslow","RollSlow"},{"pitchslow","PitchSlow"}};
        return names.value(key);
    }
    if(object=="wiimote") {
        static const Names names{
            {"connected","Connected"},{"hasnunchuk","HasNunchuk"},{"hasmotionplus","HasMotionPlus"},
            {"attached","Attached"},{"count","Count"},{"index","Index"},{"attach","Attach"},{"detach","Detach"},{"deviceconnected","DeviceConnected"},
            {"battery","Battery"},{"status","Status"},{"lasterror","LastError"},{"uniqueid","UniqueId"},
            {"vid","VID"},{"pid","PID"},{"path","Path"},
            {"a","A"},{"b","B"},{"one","One"},{"two","Two"},{"plus","Plus"},{"minus","Minus"},{"home","Home"},
            {"up","Up"},{"down","Down"},{"left","Left"},{"right","Right"},
            {"accelx","AccelX"},{"accely","AccelY"},{"accelz","AccelZ"},
            {"dot1vis","Dot1Vis"},{"dot2vis","Dot2Vis"},{"dot3vis","Dot3Vis"},{"dot4vis","Dot4Vis"},
            {"dot1x","Dot1X"},{"dot2x","Dot2X"},{"dot3x","Dot3X"},{"dot4x","Dot4X"},
            {"dot1y","Dot1Y"},{"dot2y","Dot2Y"},{"dot3y","Dot3Y"},{"dot4y","Dot4Y"},
            {"rumble","Rumble"},{"led1","Led1"},{"led2","Led2"},{"led3","Led3"},{"led4","Led4"},
            {"nunchuk","Nunchuk"},{"motionplus","MotionPlus"},
            {"setirsensitivity","SetIRSensitivity"},{"forcerestart","ForceRestart"},
            {"readeeprom","ReadEEPROM"},{"writeeeprom","WriteEEPROM"},
            {"readregister","ReadRegister"},{"writeregister","WriteRegister"}
        };
        return names.value(key);
    }
    if(object=="ffbaxis"){
        static const Names names{{"x","X"},{"y","Y"}};
        return names.value(key);
    }
    if(object=="ffbeffectkind"){
        static const Names names=[] {Names r;for(const auto& m:QStringList{"None","Constant","Ramp","Square","Sine","Triangle","SawtoothUp","SawtoothDown","Spring","Damper","Inertia","Friction","Custom"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    }
    if(object=="joystick.ffb"){
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Supported","AxisCount","Acquired","Status","LastError","Enabled","Paused","Active","Gain","AutoCenter","ForceX","ForceY","ForceMagnitude","ForceDirection","EffectCount","Supports","EffectId","Effect","SetForce","SetForcePolar","StopAll","Reset","Clear"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    }
    if(object=="ffboutputeffect"){
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Exists","Playing","Type","Duration","Period","Magnitude","Direction","Phase","Gain","Offset","StartMagnitude","EndMagnitude","AttackLevel","AttackTime","FadeLevel","FadeTime","CenterOffset","DeadBand","PositiveCoefficient","NegativeCoefficient","PositiveSaturation","NegativeSaturation","Condition","Start","StartSolo","Stop","Free"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    }
    if(object=="ffboutputcondition"){
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Present","CenterOffset","DeadBand","PositiveCoefficient","NegativeCoefficient","PositiveSaturation","NegativeSaturation"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    }
    if(object=="virtualjoy"){
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Installed","Available","Status","DriverVersion","DllVersion","LastError","Count","Id","Attached","Connected","ButtonCount","PovCount","FFB","X","Y","Z","Rx","Ry","Rz","Slider","Dial","Wheel","Devices","DeviceStatus","Refresh","Attach","Detach","Reset","HasAxis","HasButton","HasPov","PovType","SetAxis","SetButton","SetPov"})r.insert(m.toCaseFolded(),m);return r;}();
        if(names.contains(key))return names.value(key);
        if(key.startsWith("button")){bool ok=false;key.mid(6).toInt(&ok);if(ok)return "Button"+name.mid(6);}
        return {};
    }
    if(object=="joystick") {
        static const Names names{{"count","Count"},{"attached","Attached"},{"connected","Connected"},{"index","Index"},{"hasffb","HasFFB"},{"ffb","FFB"},
            {"name","Name"},{"vid","VID"},{"pid","PID"},{"path","Path"},{"serialnumber","SerialNumber"},{"lasterror","LastError"},
            {"axiscount","AxisCount"},{"buttoncount","ButtonCount"},
            {"x","X"},{"y","Y"},{"z","Z"},{"rx","Rx"},{"ry","Ry"},{"rz","Rz"},{"pov","POV"},
            {"devicename","DeviceName"},{"devicevid","DeviceVID"},{"devicepid","DevicePID"},{"devicepath","DevicePath"},{"deviceserial","DeviceSerial"},{"devicehasffb","DeviceHasFFB"},
            {"attach","Attach"},{"attachbyid","AttachById"},{"attachbypath","AttachByPath"},{"detach","Detach"}};
        if(names.contains(key))return names.value(key);
        for(const QString& prefix:QStringList{"button","axis"})if(key.startsWith(prefix)){bool ok=false;key.mid(prefix.size()).toInt(&ok);if(ok)return (prefix=="button"?"Button":"Axis")+name.mid(prefix.size());}
        return {};
    } else if(object=="xinput") {
        static const Names names=[] {
            Names r;
            for(const auto& m:QStringList{
                "Count","Attached","Connected","Index","LastError","SubType","BatteryType","BatteryLevel","Wireless",
                "LeftStickX","LeftStickY","RightStickX","RightStickY","LeftTrigger","RightTrigger",
                "A","B","X","Y","LeftShoulder","RightShoulder","LeftThumb","RightThumb",
                "Up","Down","Left","Right","Start","Back","Guide",
                "LeftMotor","RightMotor","DeviceConnected","DeviceSubType","Attach","Detach","SetVibration","StopVibration"
            }) r.insert(m.toCaseFolded(),m);
            return r;
        }();
        return names.value(key);
    } else if(object=="xinputsubtype") {
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Unknown","Gamepad","Wheel","ArcadeStick","FlightStick","DancePad","Guitar","GuitarAlternate","DrumKit","GuitarBass","ArcadePad"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    } else if(object=="xinputbatterytype") {
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Disconnected","Wired","Alkaline","NiMH","Unknown"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    } else if(object=="xinputbatterylevel") {
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Empty","Low","Medium","Full"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    } else if(object=="dualshock") {
        static const Names names=[] {
            Names r;
            for(const auto& m:QStringList{
                "Count","Attached","Connected","Index","Model","ModelName","Name","VID","PID",
                "Wireless","Charging","Battery","HasSensors","HasTouchpad","NeedsDriver","LastError",
                "LeftStickX","LeftStickY","RightStickX","RightStickY","L2","R2",
                "AccelX","AccelY","AccelZ","GyroX","GyroY","GyroZ",
                "Touch1Active","Touch1X","Touch1Y","Touch2Active","Touch2X","Touch2Y",
                "Cross","Circle","Square","Triangle","L1","R1","L2Button","R2Button","L3","R3",
                "Up","Down","Left","Right","Share","Options","Select","Start","PS","Touchpad","Mute",
                "LeftMotor","RightMotor","LedR","LedG","LedB",
                "DeviceConnected","DeviceModel","Attach","Detach","SetVibration","StopVibration","SetLed"
            }) r.insert(m.toCaseFolded(),m);
            return r;
        }();
        return names.value(key);
    } else if(object=="dualshockmodel") {
        static const Names names=[] {Names r;for(const auto& m:QStringList{"Unknown","DualShock3","DualShock4","DualSense"})r.insert(m.toCaseFolded(),m);return r;}();
        return names.value(key);
    } else if(object=="keyboard") {
        if(key.size()==1&&(key[0].isLetter()||key[0].isDigit()))return key.toUpper();
        if(key.startsWith('f')){bool ok=false;int n=key.mid(1).toInt(&ok);if(ok&&n>=1&&n<=24)return "F"+key.mid(1);}
        static const Names names=[] {
            Names m;
            for(const QString& word:QStringList{"Connected","BlockedKeys","Block","Unblock","BlockAll","UnblockAll","IsBlocked","Space","Enter","Escape","Tab","Backspace","Left","Right","Up","Down","Insert","Delete","Home","End","PageUp","PageDown","LeftShift","RightShift","LeftCtrl","RightCtrl","LeftAlt","RightAlt","LeftWin","RightWin","Shift","Ctrl","Alt","CapsLock","NumLock","ScrollLock","PrintScreen","Pause","Minus","Equal","Comma","Period","Slash","Semicolon","Quote","LeftBracket","RightBracket","Backslash","Grave","NumpadAdd","NumpadSubtract","NumpadMultiply","NumpadDivide","NumpadDecimal"})m.insert(word.toCaseFolded(),word);
            for(int i=0;i<10;++i)m.insert("numpad"+QString::number(i),"Numpad"+QString::number(i));
            return m;
        }();
        return names.value(key);
    } else if(object=="mouse") {
        static const Names names{{"connected","Connected"},{"x","X"},{"y","Y"},{"cursorposx","CursorPosX"},{"cursorposy","CursorPosY"},{"deltax","DeltaX"},{"deltay","DeltaY"},{"wheel","Wheel"},{"wheelup","WheelUp"},{"wheeldown","WheelDown"},{"leftbutton","LeftButton"},{"rightbutton","RightButton"},{"middlebutton","MiddleButton"},{"button4","Button4"},{"button5","Button5"}};
        return names.value(key);
    } else if(object=="system") {
        static const Names names{{"version","Version"},{"fps","FPS"},{"interval","Interval"},{"elapsed","Elapsed"},{"cycle","Cycle"},{"deltatimer","DeltaTimer"},{"processid","ProcessId"},{"affinity","Affinity"},{"cycleinstructionlimit","CycleInstructionLimit"}};return names.value(key);
    } else if(object=="debug"&&key=="print")return "Print";
    else if(object=="bluetooth") {
        static const Names names{{"available","Available"},{"radioname","RadioName"},{"radioaddress","RadioAddress"},{"busy","Busy"},{"status","Status"},{"lastmessage","LastMessage"},{"lasterror","LastError"},{"count","Count"},{"refresh","Refresh"},{"startscan","StartScan"},{"stopscan","StopScan"},{"name","Name"},{"address","Address"},{"connected","Connected"},{"remembered","Remembered"},{"authenticated","Authenticated"},{"classofdevice","ClassOfDevice"},{"pairwiimote","PairWiimote"},{"pair","Pair"},{"enablehid","EnableHid"},{"remove","Remove"},{"removewiimotes","RemoveWiimotes"}};return names.value(key);
    }
    else if(object=="audio") {
        static const Names names{{"available","Available"},{"volume","Volume"},{"muted","Muted"},{"peak","Peak"},{"devicename","DeviceName"},{"micavailable","MicAvailable"},{"micvolume","MicVolume"},{"micmuted","MicMuted"},{"micpeak","MicPeak"},{"micdevicename","MicDeviceName"},{"activevoices","ActiveVoices"},{"lasterror","LastError"},{"appvolume","AppVolume"},{"setappvolume","SetAppVolume"},{"appmuted","AppMuted"},{"setappmuted","SetAppMuted"},{"play","Play"},{"beep","Beep"},{"playpcm","PlayPCM"},{"stopall","StopAll"}};return names.value(key);
    }
    else if(object=="sound") {
        static const Names names{{"volume","Volume"},{"pan","Pan"},{"speed","Speed"},{"looping","Looping"},{"position","Position"},{"playing","Playing"},{"paused","Paused"},{"loaded","Loaded"},{"duration","Duration"},{"samplerate","SampleRate"},{"channels","Channels"},{"lasterror","LastError"},{"load","Load"},{"loadpcm","LoadPCM"},{"play","Play"},{"pause","Pause"},{"resume","Resume"},{"stop","Stop"},{"close","Close"}};return names.value(key);
    }
    else if(object=="audiowave") {
        static const Names names{{"sine","Sine"},{"square","Square"},{"saw","Saw"},{"triangle","Triangle"}};return names.value(key);
    }
    else if(object=="err") {static const Names names{{"number","Number"},{"description","Description"},{"line","Line"},{"column","Column"},{"document","Document"},{"source","Source"},{"clear","Clear"},{"lastdllerror","LastDllError"}};return names.value(key);}
    return {};
}
QVector<int> stringOptionTokens(const Line& line,int index){
    int first=index;while(first>0&&line.tokens[first-1].text!=":")--first;
    QVector<int> code;
    for(int i=first;i<line.tokens.size()&&line.tokens[i].text!=":";++i)if(line.tokens[i].kind!=Kind::Comment)code.push_back(i);
    if(code.size()<3||line.tokens[code[0]].text.compare("option",Qt::CaseInsensitive)||line.tokens[code[1]].text.compare("string",Qt::CaseInsensitive)||line.tokens[code[2]].text.compare("code",Qt::CaseInsensitive))return {};
    return code;
}
QString guiControlFromMethodName(const QString& methodKey){
    static const QHash<QString,QString> map{{"label","guilabel"},{"button","guibutton"},{"textbox","guitextbox"},{"checkbox","guicheckbox"},{"slider","guislider"},{"progress","guiprogress"},{"canvas","guicanvas"},{"frame","guiframe"},{"combobox","guicombobox"},{"listbox","guilistbox"},{"radio","guiradio"}};
    return map.value(methodKey);
}
QString resolveOwnerKey(const QString& rawOwner,const QString& scope,const Symbols& symbols){
    QString trimmed=rawOwner.trimmed();
    if(trimmed.endsWith(')')){
        int depth=0,open=-1;
        for(int i=trimmed.size()-1;i>=0;--i){
            if(trimmed[i]==')')++depth;
            else if(trimmed[i]=='('){if(--depth==0){open=i;break;}}
        }
        if(open>0){
            const auto head=trimmed.left(open).trimmed();
            const int lastDot=head.lastIndexOf('.');
            if(lastDot>0){
                const auto methodKey=head.mid(lastDot+1).trimmed().toCaseFolded();
                const auto ctrl=guiControlFromMethodName(methodKey);
                const auto parentResolved=resolveOwnerKey(head.left(lastDot),scope,symbols).toCaseFolded();
                if(!ctrl.isEmpty()&&(parentResolved=="gui"||parentResolved=="gui.create"))return ctrl;
                if(methodKey=="effect"&&parentResolved=="joystick.ffb")return "ffboutputeffect";
                if(methodKey=="condition"&&parentResolved=="ffboutputeffect")return "ffboutputcondition";
            }
        }
    }
    const auto parts=trimmed.split('.');
    if(parts.size()>=2){
        const auto parentKey=parts[parts.size()-2].trimmed().toCaseFolded();
        const auto childKey=parts.last().trimmed().toCaseFolded();
        const bool parentLocal=symbols.locals.value(scope).contains(parentKey);
        const auto parentType=symbols.objectTypes.value((parentLocal?scope:QString())+"|"+parentKey);
        if(parentKey=="wiimote")return "wiimote."+childKey;
        if((parentKey=="joystick"||parentType.compare("joystick",Qt::CaseInsensitive)==0)&&childKey=="ffb")return "joystick.ffb";
        if((parentKey=="process"||parentType.compare("process",Qt::CaseInsensitive)==0)&&childKey=="memory")return "process.memory";
        if((parentKey=="gui"||parentType.compare("gui",Qt::CaseInsensitive)==0)&&childKey=="create")return "gui.create";
        return rawOwner;
    }
    const auto key=rawOwner.trimmed().toCaseFolded();
    const bool local=symbols.locals.value(scope).contains(key);
    const auto objectType=symbols.objectTypes.value((local?scope:QString())+"|"+key);
    return objectType.isEmpty()?rawOwner.trimmed():objectType;
}
QString canonical(const Line& line,int index,const Symbols& symbols,const QString& withOwner=QString()) {
    const auto& token=line.tokens[index];
    if(token.kind!=Kind::Word||token.declaration)return token.text;
    auto key=token.text.toCaseFolded();
    auto option=stringOptionTokens(line,index);int part=option.indexOf(index);
    if(part==2)return "Code";
    if(part==3&&key=="ansi")return "ANSI";
    if(part==3&&key=="unicode")return "Unicode";
    if(index>0&&line.tokens[index-1].text==".") {
        static const QSet<QString> beforeDot{"with","if","elseif","else","then","while","until","return","case","to","step","set","lset","inc","dec","call","not","and","or","xor","mod","is","in"};
        const bool leadingDot=index<2||(line.tokens[index-2].text!=")"&&(line.tokens[index-2].kind!=Kind::Word||beforeDot.contains(line.tokens[index-2].text.toCaseFolded())));
        if(leadingDot){
            if(!withOwner.isEmpty()){
                const auto resolvedOwner=resolveOwnerKey(withOwner,token.scope,symbols);
                auto member=memberName(resolvedOwner,token.text);
                if(member.isEmpty())member=symbols.classMembers.value(resolvedOwner.toCaseFolded()).value(key);
                if(!member.isEmpty())return member;
            }
        }else if(index>=2){
            auto owner=line.tokens[index-2].text;auto ownerKey=owner.toCaseFolded();
            if(owner==")"){
                int depth=1,k=index-3;
                while(k>=0&&depth>0){
                    if(line.tokens[k].text==")")++depth;
                    else if(line.tokens[k].text=="(")--depth;
                    --k;
                }
                if(k>=0&&line.tokens[k].kind==Kind::Word){
                    const auto ctrl=guiControlFromMethodName(line.tokens[k].text.toCaseFolded());
                    if(!ctrl.isEmpty()&&k>=1&&line.tokens[k-1].text=="."){
                        const bool callLeading=k<2||(line.tokens[k-2].text!=")"&&(line.tokens[k-2].kind!=Kind::Word||beforeDot.contains(line.tokens[k-2].text.toCaseFolded())));
                        QString parentResolved;
                        if(callLeading&&!withOwner.isEmpty())parentResolved=resolveOwnerKey(withOwner,token.scope,symbols).toCaseFolded();
                        else if(k>=2){
                            QString parentExpr=line.tokens[k-2].text;
                            if(k>=4&&line.tokens[k-3].text==".")parentExpr=line.tokens[k-4].text+"."+parentExpr;
                            else if(k>=3&&line.tokens[k-3].text=="."&&!withOwner.isEmpty())parentExpr=withOwner+"."+parentExpr;
                            parentResolved=resolveOwnerKey(parentExpr,token.scope,symbols).toCaseFolded();
                        }
                        if(parentResolved=="gui"||parentResolved=="gui.create")owner=ctrl;
                    }
                }
            }else if(index>=3&&line.tokens[index-3].text=="."){
                const bool parentLeading=index<5||(line.tokens[index-4].text!=")"&&(line.tokens[index-4].kind!=Kind::Word||beforeDot.contains(line.tokens[index-4].text.toCaseFolded())));
                if(parentLeading&&!withOwner.isEmpty()){
                    owner=resolveOwnerKey(withOwner+"."+owner,token.scope,symbols);
                }else if(index>=4){
                    auto parentKey=line.tokens[index-4].text.toCaseFolded();
                    bool parentLocal=symbols.locals.value(token.scope).contains(parentKey);
                    auto parentType=symbols.objectTypes.value((parentLocal?token.scope:QString())+"|"+parentKey);
                    if(parentKey=="wiimote")owner="wiimote."+ownerKey;
                    else if((parentKey=="process"||parentType.compare("process",Qt::CaseInsensitive)==0)&&ownerKey=="memory")owner="process.memory";
                    else if((parentKey=="gui"||parentType.compare("gui",Qt::CaseInsensitive)==0)&&ownerKey=="create")owner="gui.create";
                }
            }else{
                bool local=symbols.locals.value(token.scope).contains(ownerKey);auto objectType=symbols.objectTypes.value((local?token.scope:QString())+"|"+ownerKey);if(!objectType.isEmpty())owner=objectType;
            }
            auto member=memberName(owner,token.text);
            if(member.isEmpty())member=symbols.classMembers.value(owner.toCaseFolded()).value(key);
            if(!member.isEmpty())return member;
        }
        if(symbols.fields.contains(key))return symbols.fields.value(key);
        return token.text;
    }
    if(keywords().contains(key))return keywords().value(key);
    if(index>0&&(line.tokens[index-1].text.compare("goto",Qt::CaseInsensitive)==0||line.tokens[index-1].text.compare("resume",Qt::CaseInsensitive)==0)){
        auto labels=symbols.labels.constFind(token.labelScope);
        return labels!=symbols.labels.cend()&&labels->contains(key)?labels->value(key):token.text;
    }
    if(index+1<line.tokens.size()&&line.tokens[index+1].text==".") {auto object=objectName(token.text);if(!object.isEmpty())return object;}
    auto local=symbols.locals.constFind(token.scope);
    if(local!=symbols.locals.cend()&&local->contains(key))return local->value(key);
    const auto file=symbols.fileRoutines.constFind(token.labelScope.section(':',0,0));
    if(file!=symbols.fileRoutines.cend()&&file->contains(key))return file->value(key);
    if(symbols.globals.contains(key))return symbols.globals.value(key);
    if(builtins().contains(key))return builtins().value(key);
    auto object=objectName(token.text);return object.isEmpty()?token.text:object;
}
bool binary(const Token& token) {
    static const QSet<QString> operators{"=","==","+","-","*","/","&","<",">","<=",">=","<>","<<",">>","+=","-=","*=","/=","&=","<<=",">>="};
    return token.kind==Kind::Symbol&&operators.contains(token.text);
}
QVector<bool> castClosings(const QVector<Token>& tokens){
    QVector<bool> casts(tokens.size(),false);QVector<int> code;
    for(int i=0;i<tokens.size();++i)if(tokens[i].kind!=Kind::Comment)code.push_back(i);
    static const QSet<QString> types{"byte","short","integer","long","float","double","boolean","string","date","currency"};
    for(int n=2;n<code.size();++n)if(tokens[code[n-2]].text=="("&&tokens[code[n-1]].kind==Kind::Word&&types.contains(tokens[code[n-1]].text.toCaseFolded())&&tokens[code[n]].text==")")casts[code[n]]=true;
    return casts;
}
QVector<bool> unarySigns(const QVector<Token>& tokens,const QVector<bool>& casts) {
    QVector<bool> unary(tokens.size(),false);int previous=-1;
    static const QSet<QString> beforeValue{"return","then","elseif","else","to","step","case","not","and","or","xor","mod","if","while","until"};
    for(int i=0;i<tokens.size();++i) {
        const auto& token=tokens[i];if(token.kind==Kind::Comment)continue;
        if(token.text=="+"||token.text=="-") {
            unary[i]=previous<0||casts[previous]||tokens[previous].text=="("||tokens[previous].text==","||tokens[previous].text==":"||binary(tokens[previous])||beforeValue.contains(tokens[previous].text.toCaseFolded());
        }
        previous=i;
    }
    return unary;
}
QString gap(const QVector<Token>& tokens,const QVector<bool>& unary,const QVector<bool>& casts,int index,bool stringOption=false) {
    const auto& left=tokens[index-1];const auto& right=tokens[index];
    if(stringOption&&((left.text.compare("utf",Qt::CaseInsensitive)==0&&right.text=="-")||(left.text=="-"&&right.text=="8")))return {};
    if(right.text=="."){
        if(left.text==")"||left.text=="("||left.text==".")return {};
        if(unary[index-1])return {};
        static const QSet<QString> beforeDot{"with","if","elseif","else","then","while","until","return","case","to","step","set","lset","inc","dec","call","not","and","or","xor","mod","is","in"};
        if(left.kind==Kind::Word&&!beforeDot.contains(left.text.toCaseFolded()))return {};
        return " ";
    }
    if(right.text==")"||right.text==","||right.text==":")return {};
    if(right.text=="="&&left.kind==Kind::Word){
        static const QSet<QString> compoundWords{"and","or","xor","mod"};
        if(compoundWords.contains(left.text.toCaseFolded())&&(index<2||tokens[index-2].text!="."))return {};
    }
    if(left.text=="."||left.text=="(")return {};
    if(left.kind==Kind::Comment||right.kind==Kind::Comment)return " ";
    if(casts[index-1])return {};
    if(right.text=="++"||right.text=="--")return {};
    if(unary[index-1])return left.text==right.text&&(right.text=="+"||right.text=="-")?QString(" "):QString();
    if(right.text=="(") {
        static const QSet<QString> separated{"if","elseif","while","not","return","case","select","until","then","else","to","step","and","or","xor","mod"};
        return left.kind==Kind::Word&&!separated.contains(left.text.toCaseFolded())?QString():QString(" ");
    }
    return " ";
}
void planLine(const Line& line,const Symbols& symbols,QVector<Edit>& edits,const QString& withOwner=QString()) {
    auto replace=[&](int start,int length,const QString& value){if(line.text.mid(start,length)!=value)edits.push_back({line.start+start,length,value});};
    if(line.tokens.isEmpty()) {QString indentation=line.text;indentation.replace('\t',"    ");replace(0,line.text.size(),indentation);return;}
    const auto& tokens=line.tokens;
    QString indentation=line.text.left(tokens.first().start);indentation.replace('\t',"    ");replace(0,tokens.first().start,indentation);
    auto casts=castClosings(tokens);auto unary=unarySigns(tokens,casts);
    for(int i=0;i<tokens.size();++i) {
        auto& token=tokens[i];
        if(i>0){auto& previous=tokens[i-1];int start=previous.start+previous.length;replace(start,token.start-start,gap(tokens,unary,casts,i,!stringOptionTokens(line,i).isEmpty()));}
        if(token.kind==Kind::Number){
            const bool ul=token.text.endsWith("UL",Qt::CaseInsensitive);
            const QString digits=ul?token.text.chopped(2):token.text;
            if(ul)replace(token.start+token.length-2,2,"UL");
            auto value=pie::literal::parse(digits.toStdString());
            if(value.status==pie::literal::Status::Valid){
                replace(token.start,2,value.base==16?QString("0x"):QString("0b"));
                int zeros=int(pie::literal::paddedDigits(value)-value.digits);
                if(zeros)replace(token.start+2,0,QString(zeros,'0'));
                replace(token.start+2,int(digits.size())-2,digits.mid(2).toUpper());
                continue;
            }
        }
        if(token.kind==Kind::Number)continue;
        replace(token.start,token.length,canonical(line,i,symbols,withOwner));
    }
    int end=tokens.last().start+tokens.last().length;replace(end,line.text.size()-end,QString());
}
void updateWithStack(const Line& line,QStringList& stack){
    QVector<Token> code;for(const auto& token:line.tokens)if(token.kind!=Kind::Comment)code.push_back(token);
    int start=0;
    while(start<code.size()){
        int end=start;while(end<code.size()&&code[end].text!=":")++end;
        auto word=[&](int n){return start+n<end?code[start+n].text.toCaseFolded():QString();};
        const auto head=word(0),second=word(1);
        if(head=="sub"||head=="function"||head=="property"||head=="class"||head=="module"||
           ((head=="public"||head=="private")&&(second=="sub"||second=="function"||second=="property"||second=="class"))||
           (head=="end"&&(second=="sub"||second=="function"||second=="property"||second=="class"||second=="module"))){
            stack.clear();
        }else if(head=="end"&&second=="with"){
            if(!stack.isEmpty())stack.removeLast();
        }else if(head=="with"&&start+1<end){
            QString expr;for(int i=start+1;i<end;++i)expr+=code[i].text;
            if(expr.startsWith('.')&&!stack.isEmpty())expr=stack.last()+expr;
            stack.push_back(expr);
        }
        start=end+1;
    }
}
QVector<Edit> plan(const QStringList& sources,int document,int line,int last=-1) {
    if(document<0||document>=sources.size())return {};
    QVector<Document> documents;for(const auto& source:sources)documents.push_back(scan(source));
    auto symbols=declarations(documents);QVector<Edit> edits;
    const auto& lines=documents[document].lines;
    const int firstTarget=line>=0?line:0,lastTarget=line>=0?std::max(line,last):int(lines.size())-1;
    QStringList withStack;
    for(int i=0;i<lines.size()&&i<=lastTarget;++i){
        if(i>=firstTarget)planLine(lines[i],symbols,edits,withStack.isEmpty()?QString():withStack.last());
        updateWithStack(lines[i],withStack);
    }
    return edits;
}
}
QVector<Edit> formatLine(const QStringList& sources,int document,int line){return plan(sources,document,line);}
QVector<Edit> formatLines(const QStringList& sources,int document,int first,int last){return plan(sources,document,first,last);}
QVector<Edit> formatDocument(const QStringList& sources,int document){return plan(sources,document,-1);}
QString applyEdits(QString source,const QVector<Edit>& edits) {
    for(auto i=edits.crbegin();i!=edits.crend();++i)source.replace(i->start,i->length,i->replacement);
    return source;
}
int mapPosition(int position,const QVector<Edit>& edits) {
    int offset=0;
    for(const auto& edit:edits) {
        if(position<edit.start)return position+offset;
        if(edit.length==0){offset+=edit.replacement.size();continue;}
        if(position<=edit.start+edit.length)return edit.start+offset+std::min(position-edit.start,int(edit.replacement.size()));
        offset+=edit.replacement.size()-edit.length;
    }
    return position+offset;
}
QVector<Edit> indentDocument(const QString& source){
    auto document=scan(source);QStringList stack;QVector<Edit> result;bool continuation=false;int continuationBase=0;
    auto close=[&](const QString& kind){for(int i=stack.size()-1;i>=0;--i)if(stack[i]==kind){while(stack.size()>i)stack.removeLast();return;}};
    for(const auto& line:document.lines){
        QVector<Token> code;for(const auto& token:line.tokens)if(token.kind!=Kind::Comment)code.push_back(token);
        bool opaque=!line.tokens.isEmpty()&&line.tokens.first().kind==Kind::Comment&&line.tokens.first().start==0&&!line.text.startsWith("//")&&!line.text.startsWith("/*");
        int level=stack.size();bool first=true;
        if(continuation)level=continuationBase+1;
        else{
            int start=0;
            while(start<code.size()){
                int end=start;while(end<code.size()&&code[end].text!=":")++end;
                auto word=[&](int n){return start+n<end?code[start+n].text.toCaseFolded():QString();};
                QString head=word(0),second=word(1);
                if(head=="#enddef")close("#def");
                else if(head=="endif"||(head=="end"&&second=="if"))close("if");
                else if(head=="next")close("for");else if(head=="wend")close("while");else if(head=="loop")close("do");
                else if(head=="end"&&(second=="function"||second=="sub"||second=="type"||second=="enum"||second=="class"||second=="module"||second=="property"||second=="with"))close(second);
                else if(head=="end"&&second=="select")close("select");
                else if(head=="case"&&!stack.isEmpty()&&stack.last()=="case")stack.removeLast();
                if(first){level=stack.size();if(head=="else"||head=="elseif")level=std::max(0,level-1);if(end==start+1&&end<code.size()&&code[start].kind==Kind::Word&&!keywords().contains(head))level=0;first=false;}
                if(head=="if"){
                    int then=-1;for(int n=start+1;n<end;++n)if(code[n].kind==Kind::Word&&code[n].text.compare("then",Qt::CaseInsensitive)==0){then=n;break;}
                    if(then==end-1)stack.push_back("if");
                }else if(head=="#defsub"||head=="#deffunc")stack.push_back("#def");
                else if((head=="public"||head=="private")&&(second=="sub"||second=="function"))stack.push_back(second);
                else if(head=="for"||head=="while"||head=="do"||head=="function"||head=="sub"||head=="type"||head=="class"||head=="module"||head=="property"||head=="with")stack.push_back(head);
                else if((head=="public"||head=="private")&&second=="class")stack.push_back("class");
                else if(head=="enum"||((head=="public"||head=="private")&&second=="enum"))stack.push_back("enum");
                else if(head=="select"&&second=="case")stack.push_back("select");
                else if(head=="case")stack.push_back("case");
                start=end+1;
            }
        }
        bool next=!code.isEmpty()&&code.last().text=="_";
        if(next&&!continuation)continuationBase=level;
        continuation=next;
        if(opaque)continue;
        int count=0;while(count<line.text.size()&&line.text[count].isSpace())++count;
        QString indentation=code.isEmpty()&&line.tokens.isEmpty()?QString():QString(std::max(0,level)*4,' ');
        if(line.text.left(count)!=indentation)result.push_back({line.start,count,indentation});
    }
    return result;
}
namespace {
struct Navigation {QVector<Document> documents;QVector<Declaration> entries;bool scoped=false;};
Navigation navigation(const QStringList& sources){
    Navigation index;index.scoped=sources.size()>=3;for(const auto& source:sources)index.documents.push_back(scan(source));declarations(index.documents);
    for(int d=0;d<index.documents.size();++d){QString owner,module,enumOwner,className;bool exported=true,enumPublic=true,classPublic=false;
        const auto& lines=index.documents[d].lines;
        for(int row=0;row<lines.size();++row){const auto& line=lines[row];
            QVector<int> code;for(int i=0;i<line.tokens.size();++i)if(line.tokens[i].kind!=Kind::Comment)code.push_back(i);
            auto word=[&](int n){return n<code.size()?line.tokens[code[n]].text.toCaseFolded():QString();};
            bool typeStart=word(0)=="type"&&code.size()>1;
            const int modifier=(word(0)=="public"||word(0)=="private")?1:0;
            const bool classStart=word(modifier)=="class"&&code.size()>modifier+1;
            if(classStart){className=line.tokens[code[modifier+1]].text;classPublic=false;}
            if(!className.isEmpty()&&(word(0)=="public"||word(0)=="private"))classPublic=word(0)=="public";
            if(word(0)=="end"&&word(1)=="class"){
                Declaration end;end.kind="classEnd";end.name=className;end.document=d;end.position=line.start;index.entries.push_back(end);className.clear();
            }
            const bool propertyHeader=word(modifier)=="property"&&!className.isEmpty();
            const bool methodHeader=(word(modifier)=="sub"||word(modifier)=="function")&&!className.isEmpty();
            if(word(0)=="module"&&code.size()>1){module=line.tokens[code[1]].text;exported=true;}
            if(word(0)=="end"&&word(1)=="module"){
                Declaration end;end.kind="moduleEnd";end.name=module;end.document=d;end.position=line.start;index.entries.push_back(end);module.clear();
            }
            const int variableIndex=word(0)=="dim"?1:modifier?(word(1)=="dim"?2:1):-1;
            const bool moduleVariable=className.isEmpty()&&(d==1||d>=3)&&variableIndex>=0&&variableIndex+1<code.size()&&
                line.tokens[code[variableIndex]].scope.isEmpty()&&(word(variableIndex+1)=="as"||word(variableIndex+1)=="(")&&
                !QSet<QString>{"sub","function","class","declare","enum","type","const"}.contains(word(variableIndex));
            if(!module.isEmpty()&&modifier&&!moduleVariable)exported=word(0)=="public";
            int enumAt=word(0)=="enum"?0:(word(0)=="public"||word(0)=="private")&&word(1)=="enum"?1:-1;
            if(word(0)=="end"&&word(1)=="enum")enumOwner.clear();
            if(enumAt>=0&&enumAt+1<code.size()){
                enumOwner=(module.isEmpty()?QString():module+".")+line.tokens[code[enumAt+1]].text;enumPublic=module.isEmpty()||exported;
            }
            if(word(0)=="end"&&word(1)=="type")owner.clear();
            if(typeStart)owner=word(1);
            for(int n=0;n<code.size();++n){int i=code[n];const auto& token=line.tokens[i];if(!token.declaration)continue;
                Declaration entry;entry.name=token.text;entry.document=d;entry.position=line.start+token.start;entry.line=row+1;entry.column=token.start+1;entry.scope=token.scope;entry.kind="variable";
                if(n==1&&(word(0)=="#defsub"||word(0)=="#deffunc")&&entry.scope.contains(".@def.")){
                    entry.kind="localDefinition";entry.scope=entry.scope.section(".@def.",0,0);
                }
                else if(classStart&&n==modifier+1){
                    entry.kind="class";entry.type=entry.name;entry.scope.clear();entry.filePrivate=word(0)=="private";
                    if(row>0){
                        const auto prev=lines[row-1].text.trimmed();
                        if(prev=="// @spx-default")entry.spxDefault=true;
                        else if(prev=="// @spx-singleton")entry.spxSingleton=true;
                    }
                }
                else if(word(0)=="module"&&n==1){entry.kind="module";entry.scope.clear();}
                else if(!className.isEmpty()){
                    if((propertyHeader&&n==modifier+2)||(methodHeader&&n==modifier+1)){
                        entry.kind=propertyHeader?"property"+word(modifier+1):QString("method");
                        entry.owner=className;entry.scope.clear();entry.memberPublic=classPublic;
                    }else if(token.scope.isEmpty()&&word(n+1)=="as"){
                        entry.kind="classField";entry.owner=className;entry.memberPublic=classPublic;
                    }
                }
                else if(typeStart&&n==1){entry.kind="type";entry.type=entry.name.toCaseFolded();entry.scope.clear();}
                else if(enumAt>=0&&n==enumAt+1){entry.kind="enum";entry.name=enumOwner;entry.scope.clear();}
                else if(!enumOwner.isEmpty()&&n==0){entry.kind="enumMember";entry.owner=enumOwner;entry.type="Long";entry.scope.clear();}
                else if(!owner.isEmpty()){entry.kind="field";entry.owner=owner;entry.scope.clear();}
                else if(n>0&&(word(n-1)=="function"||word(n-1)=="sub")){
                    entry.kind="routine";entry.scope.clear();entry.owner=module;entry.memberPublic=exported;
                    entry.filePrivate=module.isEmpty()&&word(0)=="private"&&(word(1)=="function"||word(1)=="sub");
                }
                else if(n==0&&n+1<code.size()&&word(n+1)==":"){entry.kind="label";entry.scope=token.labelScope;}
                int start=n;while(start>0&&word(start-1)!=":")--start;
                entry.shared=d==2&&entry.kind=="variable"&&word(start)=="public";
                if(moduleVariable&&n==variableIndex){entry.moduleVariable=true;entry.owner=module;entry.shared=word(0)=="public";entry.filePrivate=module.isEmpty()&&!entry.shared;}
                entry.constant=entry.kind=="variable"&&((n>0&&word(n-1)=="const")||word(start)=="const");
                if(entry.kind=="enum"||entry.kind=="enumMember")entry.shared=enumPublic;
                if(entry.kind=="enumMember")entry.constant=true;
                entry.array=entry.kind!="routine"&&entry.kind!="method"&&entry.kind!="localDefinition"&&!entry.kind.startsWith("property")&&word(n+1)=="(";
                if(entry.kind!="type"&&entry.kind!="class"){
                    int depth=0;
                    for(int j=n+1;j<code.size();++j){auto text=word(j);if(text=="(")++depth;else if(text==")"){if(depth>0)--depth;else break;}else if(depth==0&&(text==","||text==":"))break;
                        if(depth==0&&text=="as"&&j+1<code.size()){
                            const int type=word(j+1)=="new"&&j+2<code.size()?j+2:j+1;
                            entry.type=word(type);
                            if((entry.type=="list"||entry.type=="dictionary")&&word(type+1)=="("&&word(type+2)=="of"){
                                QString inner;int nesting=0;
                                for(int k=type+3;k<code.size();++k){const auto text=word(k);
                                    if(text==")"&&!nesting){entry.type+="<"+inner+">";break;}
                                    if(text=="(")++nesting;else if(text==")")--nesting;
                                    inner+=text;
                                }
                            }
                            break;
                        }
                    }
                }
                index.entries.push_back(std::move(entry));
            }
        }
    }
    return index;
}
Declaration named(const Navigation& index,const QString& name,const QString& scope,int document,bool label=false){
    auto matches=[&](const Declaration& d){return d.name.compare(name,Qt::CaseInsensitive)==0;};
    if(label){for(const auto& d:index.entries)if(d.kind=="label"&&d.scope==scope&&matches(d))return d;return {};}
    if(!scope.isEmpty())for(const auto& d:index.entries)if(d.kind=="variable"&&d.scope==scope&&matches(d))return d;
    if(!scope.isEmpty())for(const auto& d:index.entries)if(d.kind=="localDefinition"&&d.scope==scope.section(".@def.",0,0)&&matches(d))return d;
    for(const auto& d:index.entries)if(d.moduleVariable&&!d.owner.isEmpty()&&!scope.isEmpty()&&
        scope.section(':',1).startsWith(d.owner+".",Qt::CaseInsensitive)&&matches(d))return d;
    for(const auto& d:index.entries)if(d.filePrivate&&d.document==document&&matches(d))return d;
    for(const auto& d:index.entries)if(!d.moduleVariable&&d.scope.isEmpty()&&d.owner.isEmpty()&&d.kind!="label"&&d.kind!="classEnd"&&d.kind!="moduleEnd"&&matches(d)&&declarationVisible(d,document,scope,index.scoped))return d;
    Declaration exported;
    for(const auto& d:index.entries)if(d.moduleVariable&&d.shared&&matches(d)&&declarationVisible(d,document,scope,index.scoped)){
        if(exported.position>=0)return {};
        exported=d;
    }
    return exported;
}
}
bool declarationVisible(const Declaration& d,int document,const QString& scope,bool scoped){
    if(!d.scope.isEmpty())return d.scope==scope;
    if(document>=3&&d.kind=="variable"&&!d.constant&&d.document!=document)return false;
    if(d.filePrivate)return d.document==document;
    if(d.moduleVariable)return d.shared||(!d.owner.isEmpty()&&scope.section(':',1).startsWith(d.owner+".",Qt::CaseInsensitive));
    return !scoped||d.shared||d.kind=="routine"||d.kind=="type"||d.kind=="class"||d.document==document;
}
Declaration findDeclaration(const QStringList& sources,int document,int position){
    auto index=navigation(sources);if(document<0||document>=index.documents.size())return {};
    const auto& doc=index.documents[document];
    for(const auto& line:doc.lines){if(position<line.start||position>line.start+line.text.size())continue;
        for(int n=0;n<line.tokens.size();++n){const auto& token=line.tokens[n];if(token.kind!=Kind::Word||position<line.start+token.start||position>line.start+token.start+token.length)continue;
            for(const auto& d:index.entries)if(d.document==document&&d.position==line.start+token.start)return d;
            if(n>0&&(line.tokens[n-1].text.compare("goto",Qt::CaseInsensitive)==0||line.tokens[n-1].text.compare("resume",Qt::CaseInsensitive)==0))return named(index,token.text,token.labelScope,document,true);
            QVector<QString> chain{token.text};int i=n;
            while(i>=2&&line.tokens[i-1].text=="."){
                i-=2;
                if(line.tokens[i].text==")"){int depth=1;--i;while(i>=0&&depth){if(line.tokens[i].text==")")++depth;else if(line.tokens[i].text=="(")--depth;--i;}}
                if(i<0||line.tokens[i].kind!=Kind::Word)break;
                chain.prepend(line.tokens[i].text);
            }
            QString currentModule;
            for(const auto& entry:index.entries)if(entry.document==document&&entry.position<=position){
                if(entry.kind=="module")currentModule=entry.name;
                else if(entry.kind=="moduleEnd")currentModule.clear();
            }
            if(chain.size()>1){
                if(chain.size()==2)for(const auto& member:index.entries)if(member.kind=="routine"&&!member.owner.isEmpty()&&
                    member.owner.compare(chain.front(),Qt::CaseInsensitive)==0&&member.name.compare(chain.back(),Qt::CaseInsensitive)==0&&
                    (member.memberPublic||member.owner.compare(currentModule,Qt::CaseInsensitive)==0))return member;
                auto declaration=named(index,chain[0],token.scope,document);int firstMember=1;
                if(declaration.position<0||declaration.kind=="module")for(const auto& entry:index.entries)if(entry.moduleVariable&&
                    entry.owner.compare(chain[0],Qt::CaseInsensitive)==0&&entry.name.compare(chain[1],Qt::CaseInsensitive)==0){
                    if((document>=3&&entry.document!=document)||(!entry.shared&&entry.owner.compare(currentModule,Qt::CaseInsensitive)!=0))return {};
                    if(chain.size()==2)return entry;
                    declaration=entry;firstMember=2;break;
                }
                QString type=declaration.type;
                const auto generic=type.indexOf('<');
                if(generic>=0&&type.endsWith('>')&&line.tokens[n-2].text==")"){
                    auto parameters=type.mid(generic+1,type.size()-generic-2);
                    type=parameters.section(',',-1);
                }
                auto currentClass=classAt(index.entries,document,position);
                if(chain[0].compare("This",Qt::CaseInsensitive)==0)type=currentClass;
                if(type.isEmpty()&&!currentClass.isEmpty())for(const auto& member:index.entries)
                    if((member.kind=="classField"||member.kind=="propertyget")&&member.owner==currentClass&&member.name.compare(chain[0],Qt::CaseInsensitive)==0){type=member.type;break;}
                QString owner;
                for(int part=0;part<chain.size()-1;++part){if(part)owner+='.';owner+=chain[part];}
                for(const auto& member:index.entries)if(member.kind=="enumMember"&&declarationVisible(member,document,token.scope,index.scoped)&&
                   member.owner.compare(owner,Qt::CaseInsensitive)==0&&member.name.compare(chain.back(),Qt::CaseInsensitive)==0)return member;
                for(int part=firstMember;part<chain.size();++part){Declaration field;for(const auto& d:index.entries)if((d.kind=="field"||((d.kind=="classField"||d.kind=="propertyget"||d.kind=="propertylet"||d.kind=="method")&&(d.memberPublic||d.owner.compare(currentClass,Qt::CaseInsensitive)==0)))&&d.owner.compare(type,Qt::CaseInsensitive)==0&&d.name.compare(chain[part],Qt::CaseInsensitive)==0){field=d;break;}if(field.position<0)return {};if(part==chain.size()-1)return field;type=field.type;}
            }
            auto match=named(index,token.text,token.scope,document);
            if(match.position>=0&&!match.scope.isEmpty())return match;
            const auto currentClass=classAt(index.entries,document,position);
            for(const auto& member:index.entries)if(member.name.compare(token.text,Qt::CaseInsensitive)==0&&
                ((member.kind=="method"&&!currentClass.isEmpty()&&member.owner.compare(currentClass,Qt::CaseInsensitive)==0)||
                 (member.kind=="routine"&&!currentModule.isEmpty()&&member.owner.compare(currentModule,Qt::CaseInsensitive)==0)))return member;
            return match;
        }
    }
    return {};
}
QVector<Declaration> routineDeclarations(const QStringList& sources){auto index=navigation(sources);QVector<Declaration> result;for(const auto& d:index.entries)if(d.kind=="routine")result.push_back(d);return result;}
QVector<Declaration> declarationList(const QStringList& sources){
    return navigation(sources).entries;
}
QString codeMask(const QString& source){
    QString result=source;auto doc=scan(source);
    for(const auto& line:doc.lines)for(const auto& token:line.tokens)if(token.kind==Kind::Comment||token.kind==Kind::Literal)for(int i=0;i<token.length;++i)result[line.start+token.start+i]='~';
    return result;
}
QString scopeAt(const QStringList& sources,int document,int position){
    if(document<0||document>=sources.size())return {};
    QString scope,className;auto doc=scan(sources[document]);
    for(const auto& line:doc.lines){if(line.start>position)break;QVector<QString> words;for(const auto& t:line.tokens)if(t.kind!=Kind::Comment)words.push_back(t.text.toCaseFolded());
        if(words.size()>1&&words[0]=="class")className=words[1];
        const int start=!words.isEmpty()&&(words[0]=="public"||words[0]=="private")?1:0;
        if(words.size()>start+1&&(words[start]=="function"||words[start]=="sub"))scope=QString::number(document)+":"+(className.isEmpty()?QString():className+".")+words[start+1];
        if(!className.isEmpty()&&words.size()>start+2&&words[start]=="property")scope=QString::number(document)+":"+className+"."+words[start+1]+"."+words[start+2];
        if(!scope.isEmpty()&&words.size()>1&&(words[0]=="#defsub"||words[0]=="#deffunc"))scope+=".@def."+words[1];
        if(!words.isEmpty()&&words[0]=="#enddef")scope=scope.section(".@def.",0,0);
        if(words.size()>1&&words[0]=="end"){
            if(words[1]=="function"||words[1]=="sub"||words[1]=="property")scope.clear();
            if(words[1]=="class"){className.clear();scope.clear();}
        }
    }
    return scope;
}
QString classAt(const QVector<Declaration>& entries,int document,int position){
    QString type;for(const auto& entry:entries)if(entry.document==document&&entry.position<=position){
        if(entry.kind=="class")type=entry.name;
        else if(entry.kind=="classEnd")type.clear();
    }
    return type;
}

}
