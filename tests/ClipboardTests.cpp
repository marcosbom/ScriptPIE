#include "Platform.Windows/WindowsClipboard.h"
#include <QCoreApplication>
#include <QImage>
#include <filesystem>
#include <cstring>
#include <iostream>

using namespace pie;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string(message)+" (Win32 "+std::to_string(GetLastError())+")");}
class PrivateDesktop {
    HWINSTA original_=GetProcessWindowStation(),station_=nullptr;
    HDESK previous_=GetThreadDesktop(GetCurrentThreadId()),desktop_=nullptr;
    HWND owner_=nullptr;
    void reset(){
        if(owner_)DestroyWindow(owner_);
        if(desktop_){SetThreadDesktop(previous_);CloseDesktop(desktop_);}
        if(station_){SetProcessWindowStation(original_);CloseWindowStation(station_);}
    }
public:
    PrivateDesktop(){
        try{
            const auto name=L"ScriptPIEClipboardTest"+std::to_wstring(GetCurrentProcessId());
            station_=CreateWindowStationW(name.c_str(),0,WINSTA_ALL_ACCESS,nullptr);
            require(station_&&SetProcessWindowStation(station_),"create/use isolated clipboard station");
            desktop_=CreateDesktopW(L"ScriptPIEClipboard",nullptr,nullptr,0,GENERIC_ALL,nullptr);
            require(desktop_&&SetThreadDesktop(desktop_),"create/use isolated desktop");
            owner_=CreateWindowExW(0,L"STATIC",L"Clipboard test",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            require(owner_!=nullptr,"create clipboard owner");
        }catch(...){reset();throw;}
    }
    ~PrivateDesktop(){reset();}
    HWND owner()const{return owner_;}
    void put(UINT format,const void* bytes,size_t count){
        require(OpenClipboard(owner_)!=FALSE,"open isolated clipboard");
        struct Close {~Close(){CloseClipboard();}} guard;
        require(EmptyClipboard()!=FALSE,"empty isolated clipboard");
        struct Memory {HGLOBAL h;~Memory(){if(h)GlobalFree(h);}} memory{GlobalAlloc(GMEM_MOVEABLE,count)};
        require(memory.h!=nullptr,"reserve fixture memory");
        auto data=GlobalLock(memory.h);require(data!=nullptr,"lock fixture memory");
        std::memcpy(data,bytes,count);GlobalUnlock(memory.h);
        require(SetClipboardData(format,memory.h)!=nullptr,"publish fixture data");memory.h=nullptr;
    }
};
struct TempDir {
    std::filesystem::path root;
    TempDir():root(std::filesystem::temp_directory_path()/("scriptpie-clipboard-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()))){std::filesystem::create_directory(root);}
    ~TempDir(){std::error_code error;std::filesystem::remove_all(root,error);}
};
bool noDevice(const std::string&,PropertyInfo&){return false;}
Runtime script(std::string text,const std::shared_ptr<const ClipboardService>& service){auto p=compile(text,noDevice);p.clipboardService=service;return Runtime(std::move(p));}
void textAndFormats(PrivateDesktop& desktop,const std::shared_ptr<const ClipboardService>& service){
    auto rt=script(R"(Clipboard.Clear()
Dim NoText As Boolean = Not Clipboard.GetFormat(vbCFText)
Dim EmptyRead As String = Clipboard.GetText()
Clipboard.SetText("")
Dim EmptyFormat As Boolean = Clipboard.GetFormat(vbCFText)
Clipboard.SetText("ação ∎")
Dim TextRead As String = Clipboard.GetText()
Dim UnicodeFormat As Boolean = Clipboard.GetFormat(vbCFUnicodeText)
Dim Code As Long = vbCFRTF
Dim Dib As Long = vbCFDIB
Dim LinkCode As Long = vbCFLink
Dim NoRtf As Boolean = Not Clipboard.GetFormat(vbCFRTF)
)",service);
    rt.cycle({});const auto& v=rt.variables();
    require(truth(v.at("notext"))&&display(v.at("emptyread")).empty()&&truth(v.at("emptyformat")),"absence and empty Unicode text are distinct");
    require(display(v.at("textread"))==u8"ação ∎"&&truth(v.at("unicodeformat"))&&truth(v.at("nortf")),"Unicode roundtrip and format availability");
    require(std::get<int64_t>(v.at("code"))==-16639&&std::get<int64_t>(v.at("dib"))==8&&std::get<int64_t>(v.at("linkcode"))==-16640,"VB6 numeric constants");
    auto ansi=script(u8"Option String Code ANSI\nClipboard.SetText(\"ação\")\nDim Copia As String = Clipboard.GetText()\n",service);
    ansi.cycle({});require(display(ansi.variables().at("copia"))==u8"ação","ANSI script bridges Unicode clipboard");
    static constexpr char rich[]="{\\rtf1 fixture}";
    auto format=RegisterClipboardFormatW(L"Rich Text Format");require(format!=0,"register RTF fixture");
    desktop.put(format,rich,sizeof(rich));
    auto probe=script("Dim Legacy As Boolean = Clipboard.GetFormat(vbCFRTF)\nDim HexId As Boolean = Clipboard.GetFormat(0xBF01)\n",service);
    probe.cycle({});require(truth(probe.variables().at("legacy"))&&truth(probe.variables().at("hexid")),"VB6 RTF token maps to the registered Windows format");
    auto rejected=script("On Error Resume Next\nClipboard.SetText(Chr(0))\nDim Code As Long = Err.Number\nDim Rtf As Boolean = Clipboard.GetFormat(vbCFRTF)\n",service);
    rejected.cycle({});require(std::get<int64_t>(rejected.variables().at("code"))==5&&truth(rejected.variables().at("rtf")),"reject embedded NUL before replacing the clipboard");
}
void pictures(PrivateDesktop& desktop,const std::shared_ptr<const ClipboardService>& service){
    struct Bitmap {BITMAPINFOHEADER header;DWORD pixels[2];} input{};
    input.header.biSize=sizeof(BITMAPINFOHEADER);input.header.biWidth=2;input.header.biHeight=1;
    input.header.biPlanes=1;input.header.biBitCount=32;input.header.biCompression=BI_RGB;
    input.pixels[0]=0x00ff0000;input.pixels[1]=0x000000ff;
    desktop.put(CF_DIB,&input,sizeof(input));
    TempDir temporary;
    const auto png=temporary.root/"test.png",bmp=temporary.root/"test.bmp",absent=temporary.root/"absent.png";
    auto quoted=[](const std::filesystem::path& path){return "\""+path.u8string()+"\"";};
    auto rt=script("Dim HasImage As Boolean = Clipboard.GetFormat(vbCFDIB)\nDim Saved As Boolean = Clipboard.SavePicture("+quoted(png)+") And Clipboard.SavePicture("+quoted(bmp)+")\nClipboard.Clear()\nDim HasNone As Boolean = Not Clipboard.SavePicture("+quoted(absent)+")\n",service);
    rt.cycle({});
    require(truth(rt.variables().at("hasimage"))&&truth(rt.variables().at("saved"))&&truth(rt.variables().at("hasnone"))&&!std::filesystem::exists(absent),"save formats and no file when no image");
    for(const auto& file:{png,bmp}){
        QImage image(QString::fromStdString(file.u8string()));
        require(image.width()==2&&image.height()==1&&image.pixel(0,0)==qRgb(255,0,0)&&image.pixel(1,0)==qRgb(0,0,255),"valid exported image with expected pixels");
    }
}
}
int main(int argc,char** argv){try{
    PrivateDesktop desktop;QCoreApplication app(argc,argv);
    const auto service=windowsClipboardService(desktop.owner());
    textAndFormats(desktop,service);pictures(desktop,service);
    for(const auto* invalid:{"Clipboard.GetFormat(\"RTF\")\n","Clipboard.GetText(1)\n","Clipboard.Text = \"old\"\n"}){
        bool rejected=false;try{compile(invalid,noDevice);}catch(const Error&){rejected=true;}require(rejected,"invalid Clipboard syntax rejected");
    }
    std::cout<<"PASS: Clipboard VB6 constants, Unicode/ANSI text, RTF registration, empty content and BMP/PNG in an isolated window station\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
