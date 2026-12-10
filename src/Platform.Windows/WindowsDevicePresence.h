#pragma once
#include <windows.h>
#include <atomic>
#include <cstring>

namespace pie {
// MinGW's cfgmgr32.h in the portable kit does not declare the Windows 8+
// CM_Register_Notification API. Bind the documented DEVICEHANDLE form at runtime.
class WindowsDevicePresence {
    enum : DWORD { DeviceHandle=1, RemovePending=4, RemoveComplete=5 };
    struct Filter {
        DWORD size,flags,type,reserved;
        union { HANDLE target; WCHAR instanceId[200]; } data;
    };
    static_assert(sizeof(Filter)==416);
    using Callback=DWORD (CALLBACK*)(void*,void*,DWORD,void*,DWORD);
    using Register=DWORD (WINAPI*)(Filter*,void*,Callback,void**);
    using Unregister=DWORD (WINAPI*)(void*);
    struct Api {Register add=nullptr;Unregister remove=nullptr;};
    static const Api& api(){
        static const auto functions=[] {
            Api out;
            if(auto module=LoadLibraryExW(L"cfgmgr32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){
                auto add=GetProcAddress(module,"CM_Register_Notification");
                auto remove=GetProcAddress(module,"CM_Unregister_Notification");
                std::memcpy(&out.add,&add,sizeof(add));std::memcpy(&out.remove,&remove,sizeof(remove));
            }
            return out;
        }();
        return functions;
    }
    static DWORD CALLBACK notified(void*,void* context,DWORD action,void*,DWORD) noexcept{
        if(action==RemovePending||action==RemoveComplete)
            static_cast<WindowsDevicePresence*>(context)->removed_=true;
        return ERROR_SUCCESS;
    }
    void* registration_=nullptr;
    std::atomic_bool removed_{false};
public:
    WindowsDevicePresence()=default;
    ~WindowsDevicePresence(){close();}
    void watch(HANDLE device){
        const auto& functions=api();
        if(functions.add&&functions.remove){
            Filter filter{};filter.size=sizeof(filter);filter.type=DeviceHandle;filter.data.target=device;
            void* registration=nullptr;
            if(functions.add(&filter,this,notified,&registration)==0)registration_=registration;
        }
    }
    void close() noexcept{
        if(registration_){api().remove(registration_);registration_=nullptr;}
    }
    bool removed() const noexcept{return removed_.load();}
};
}
