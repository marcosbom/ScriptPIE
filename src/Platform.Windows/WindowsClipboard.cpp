#include "WindowsClipboard.h"
#include "WindowsImage.h"
#include "Core/BinaryStorage.h"
#include <cstring>
#include <cwchar>
#include <vector>

namespace pie {
namespace {
[[noreturn]] void fail(const char* action,Location at){
    throw Error(at,std::string("Clipboard: ")+action+" (Win32 "+std::to_string(GetLastError())+").",ErrorCode::DeviceIo);
}
struct OpenClipboardGuard {
    OpenClipboardGuard(HWND owner,Location at){if(!OpenClipboard(owner))fail("abrir area de transferencia",at);}
    ~OpenClipboardGuard(){CloseClipboard();}
};
struct OwnedMemory {
    HGLOBAL handle;
    explicit OwnedMemory(size_t bytes,Location at):handle(GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,bytes)){
        if(!handle)fail("alocar memoria",at);
    }
    ~OwnedMemory(){if(handle)GlobalFree(handle);}
};
struct Lock {
    HGLOBAL handle;void* data;
    explicit Lock(HGLOBAL value,Location at):handle(value),data(GlobalLock(value)){
        if(!data)fail("acessar memoria",at);
    }
    ~Lock(){GlobalUnlock(handle);}
};
struct ScreenDc {
    HDC dc;
    explicit ScreenDc(Location at):dc(GetDC(nullptr)){if(!dc)fail("obter contexto de imagem",at);}
    ~ScreenDc(){ReleaseDC(nullptr,dc);}
};
class WindowsClipboard final:public ClipboardService {
    HWND owner_;
public:
    explicit WindowsClipboard(HWND hwnd):owner_(hwnd){}
    bool getFormat(int64_t id,Location at)const override{
        if(id==CF_TEXT)return IsClipboardFormatAvailable(CF_UNICODETEXT)||IsClipboardFormatAvailable(CF_TEXT);
        const auto token=uint16_t(id);
        UINT format=token;
        const wchar_t* name=token==0xbf01?L"Rich Text Format":token==0xbf00?L"Link":nullptr;
        if(name){format=RegisterClipboardFormatW(name);if(!format)fail("registrar formato",at);}
        return IsClipboardFormatAvailable(format)!=FALSE;
    }
    void setText(std::string_view utf16le,Location at)const override{
        OwnedMemory memory(utf16le.size()+sizeof(wchar_t),at);
        {Lock lock(memory.handle,at);if(!utf16le.empty())std::memcpy(lock.data,utf16le.data(),utf16le.size());}
        OpenClipboardGuard clipboard(owner_,at);
        if(!EmptyClipboard())fail("limpar area de transferencia",at);
        if(!SetClipboardData(CF_UNICODETEXT,memory.handle))fail("gravar texto Unicode",at);
        memory.handle=nullptr; // Windows owns it after SetClipboardData succeeds.
    }
    std::string getText(Location at)const override{
        OpenClipboardGuard clipboard(owner_,at);
        if(!IsClipboardFormatAvailable(CF_UNICODETEXT))return {};
        const auto handle=GetClipboardData(CF_UNICODETEXT);
        if(!handle)fail("ler texto Unicode",at);
        Lock lock(handle,at);
        const auto* text=static_cast<const wchar_t*>(lock.data);
        constexpr size_t maxUnits=1024*1024/sizeof(wchar_t);
        const auto available=GlobalSize(handle)/sizeof(wchar_t);
        const auto* end=std::wmemchr(text,L'\0',std::min(available,maxUnits+1));
        if(!end){
            if(available>maxUnits)throw Error(at,"Texto Clipboard excede 1 MiB.",ErrorCode::StringLimit);
            throw Error(at,"Texto Clipboard sem terminador Unicode.",ErrorCode::Encoding);
        }
        return std::string(reinterpret_cast<const char*>(text),size_t(end-text)*sizeof(wchar_t));
    }
    std::optional<std::string> picture(std::string_view format,Location at)const override{
        int width=0;
        int height=0;
        std::vector<uint32_t> pixels;
        {
            OpenClipboardGuard clipboard(owner_,at);
            if(!IsClipboardFormatAvailable(CF_BITMAP))return {};
            const auto bitmap=static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
            if(!bitmap)fail("ler bitmap",at);
            BITMAP dimensions{};
            if(GetObjectW(bitmap,sizeof(dimensions),&dimensions)!=sizeof(dimensions))fail("consultar bitmap",at);
            width=dimensions.bmWidth;
            height=dimensions.bmHeight;
            if(width<1||height<1||uint64_t(width)*uint64_t(height)>16*1024*1024)
                throw Error(at,"Bitmap Clipboard fora do limite de 16 Mi pixels.",ErrorCode::ResourceLimit);
            pixels.resize(size_t(width)*size_t(height));
            ScreenDc screen(at);
            BITMAPINFO info{};
            info.bmiHeader.biSize=sizeof(info.bmiHeader);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
            info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
            if(GetDIBits(screen.dc,bitmap,0,UINT(height),pixels.data(),&info,DIB_RGB_COLORS)!=height)fail("copiar pixels",at);
        }
        // BI_RGB has no defined alpha channel; export the copy as opaque RGB.
        for(uint32_t& px:pixels)px|=0xff000000u;
        std::string encoded;
        if(!encodeBgraImage(pixels.data(),width,height,format=="png",encoded))
            throw Error(at,"Clipboard: nao foi possivel codificar a imagem.",ErrorCode::DeviceIo);
        if(encoded.size()>size_t(MaxBinaryBytes))throw Error(at,"Imagem Clipboard excede 16 MiB.",ErrorCode::ResourceLimit);
        return encoded;
    }
    void clear(Location at)const override{
        OpenClipboardGuard clipboard(owner_,at);
        if(!EmptyClipboard())fail("limpar area de transferencia",at);
    }
};
}
std::shared_ptr<const ClipboardService> windowsClipboardService(HWND owner){return std::make_shared<WindowsClipboard>(owner);}
}
