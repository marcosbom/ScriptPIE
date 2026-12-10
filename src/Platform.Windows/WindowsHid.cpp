#include "WindowsHid.h"
#include <windows.h>
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <algorithm>
#include <cwctype>

namespace pie {
namespace {
struct DeviceSet {HDEVINFO value=INVALID_HANDLE_VALUE;~DeviceSet(){if(value!=INVALID_HANDLE_VALUE)SetupDiDestroyDeviceInfoList(value);}};
struct Handle {HANDLE value=INVALID_HANDLE_VALUE;~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}};
struct Preparsed {PHIDP_PREPARSED_DATA value=nullptr;~Preparsed(){if(value)HidD_FreePreparsedData(value);}};
[[noreturn]] void failure(Location at,const std::string& operation,DWORD code){throw Error(at,operation+" (Windows "+std::to_string(code)+").",ErrorCode::DeviceIo);}
std::string utf8(const std::wstring& text){
    if(text.empty())return {};
    int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    if(!count)return {};
    std::string result(size_t(count),0);WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),count,nullptr,nullptr);return result;
}
std::wstring property(HDEVINFO set,SP_DEVINFO_DATA& device,DWORD key){
    DWORD required=0,type=0;SetupDiGetDeviceRegistryPropertyW(set,&device,key,&type,nullptr,0,&required);
    if(!required||required>65536)return {};
    std::vector<wchar_t> data(required/sizeof(wchar_t)+1,0);
    if(!SetupDiGetDeviceRegistryPropertyW(set,&device,key,&type,reinterpret_cast<BYTE*>(data.data()),required,nullptr))return {};
    return std::wstring(data.data(),type==REG_MULTI_SZ?required/sizeof(wchar_t):wcslen(data.data()));
}
int64_t identifier(const std::wstring& text,const std::wstring& prefix){
    auto start=text.find(prefix);if(start==std::wstring::npos)return -1;start+=prefix.size();if(text.size()-start<4)return -1;
    int64_t result=0;
    for(size_t i=0;i<4;++i){wchar_t c=text[start+i];int digit=c>=L'0'&&c<=L'9'?c-L'0':c>=L'a'&&c<=L'f'?c-L'a'+10:-1;if(digit<0)return -1;result=result*16+digit;}
    return result;
}
int64_t bluetoothIdentifier(const std::wstring& text,const std::wstring& prefix){
    auto start=text.find(prefix);if(start==std::wstring::npos)return -1;start+=prefix.size();
    size_t end=start;
    while(end<text.size()){wchar_t c=text[end];if((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f'))++end;else break;}
    if(end-start<4)return -1;
    int64_t result=0;
    for(size_t i=end-4;i<end;++i){
        wchar_t c=text[i];
        result=result*16+(c>=L'0'&&c<=L'9'?c-L'0':c-L'a'+10);
    }
    return result;
}
std::string deviceString(HANDLE device,BOOLEAN(__stdcall* get)(HANDLE,PVOID,ULONG)){
    wchar_t text[256]{};if(!get(device,text,sizeof(text)))return {};text[255]=0;return utf8(text);
}
std::vector<HidDeviceInfo> enumerate(int64_t vid,int64_t pid,Location at){
    validateHidFilter(vid,pid,at);GUID guid{};HidD_GetHidGuid(&guid);
    DeviceSet set;set.value=SetupDiGetClassDevsW(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(set.value==INVALID_HANDLE_VALUE)failure(at,"Falha ao enumerar interfaces HID",GetLastError());
    std::vector<HidDeviceInfo> result;
    for(DWORD index=0;;++index){
        SP_DEVICE_INTERFACE_DATA interface{};interface.cbSize=sizeof(interface);
        if(!SetupDiEnumDeviceInterfaces(set.value,nullptr,&guid,index,&interface)){
            DWORD code=GetLastError();if(code==ERROR_NO_MORE_ITEMS)break;failure(at,"SetupDiEnumDeviceInterfaces HID falhou",code);
        }
        DWORD required=0;SetupDiGetDeviceInterfaceDetailW(set.value,&interface,nullptr,0,&required,nullptr);
        if(required<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||required>1024*1024)continue;
        std::vector<uint8_t> bytes(required);auto detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(bytes.data());detail->cbSize=sizeof(*detail);
        SP_DEVINFO_DATA device{};device.cbSize=sizeof(device);
        if(!SetupDiGetDeviceInterfaceDetailW(set.value,&interface,detail,required,nullptr,&device))continue; // A collection may disappear during hotplug.
        HidDeviceInfo info;info.path=utf8(detail->DevicePath);if(info.path.empty())continue;
        auto hardware=property(set.value,device,SPDRP_HARDWAREID);hardware+=detail->DevicePath;
        std::transform(hardware.begin(),hardware.end(),hardware.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
        info.vid=identifier(hardware,L"vid_");if(info.vid<0)info.vid=bluetoothIdentifier(hardware,L"vid&");
        info.pid=identifier(hardware,L"pid_");if(info.pid<0)info.pid=bluetoothIdentifier(hardware,L"pid&");
        info.usagePage=identifier(hardware,L"up:");info.usage=identifier(hardware,L"_u:");
        Handle handle;handle.value=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(handle.value!=INVALID_HANDLE_VALUE){HIDD_ATTRIBUTES attributes{};attributes.Size=sizeof(attributes);if(HidD_GetAttributes(handle.value,&attributes)){info.vid=attributes.VendorID;info.pid=attributes.ProductID;}}
        if(!matchesHidFilter(info,vid,pid))continue;
        auto name=property(set.value,device,SPDRP_FRIENDLYNAME);if(name.empty())name=property(set.value,device,SPDRP_DEVICEDESC);info.name=utf8(name);
        if(handle.value!=INVALID_HANDLE_VALUE){
            auto product=deviceString(handle.value,HidD_GetProductString);if(!product.empty())info.name=std::move(product);
            info.manufacturer=deviceString(handle.value,HidD_GetManufacturerString);info.serialNumber=deviceString(handle.value,HidD_GetSerialNumberString);
            Preparsed preparsed;if(HidD_GetPreparsedData(handle.value,&preparsed.value)){HIDP_CAPS caps{};if(HidP_GetCaps(preparsed.value,&caps)==HIDP_STATUS_SUCCESS){info.usagePage=caps.UsagePage;info.usage=caps.Usage;}}
        }
        if(info.name.empty())info.name=info.path;
        result.push_back(std::move(info));
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.path<b.path;});return result;
}
}
HidServices windowsHidServices(){return {enumerate,openWindowsHid};}
}
