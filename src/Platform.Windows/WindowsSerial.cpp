#include "WindowsSerial.h"
#include "WindowsDevicePresence.h"
#include <windows.h>
#include <setupapi.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cwctype>
#include <deque>
#include <mutex>
#include <thread>

namespace pie {
namespace {
struct Handle {
    HANDLE value=INVALID_HANDLE_VALUE;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
};
[[noreturn]] void ioError(Location at,const std::string& operation,DWORD code){throw Error(at,operation+" (Windows "+std::to_string(code)+").",ErrorCode::DeviceIo);}
std::string utf8(const std::wstring& value){
    if(value.empty())return {};
    int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0,nullptr,nullptr);
    std::string result(size_t(count),0);if(count)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),int(value.size()),result.data(),count,nullptr,nullptr);return result;
}
std::wstring portName(std::string name,Location at){
    if(name.rfind("\\\\.\\",0)==0)name.erase(0,4);
    name=lower(name);
    if(name.size()<4||name.size()>12||name.substr(0,3)!="com"||name[3]=='0'||std::any_of(name.begin()+3,name.end(),[](char c){return c<'0'||c>'9';}))throw Error(at,"Serial.Open requer nome COM, por exemplo COM3 ou COM12.");
    std::wstring result(name.begin(),name.end());for(auto& c:result)c=wchar_t(std::towupper(c));return result;
}
std::wstring property(HDEVINFO info,SP_DEVINFO_DATA& device,DWORD key){
    DWORD size=0,type=0;SetupDiGetDeviceRegistryPropertyW(info,&device,key,&type,nullptr,0,&size);
    if(!size||size>65536)return {};
    std::vector<wchar_t> data(size/sizeof(wchar_t)+1,0);
    if(!SetupDiGetDeviceRegistryPropertyW(info,&device,key,&type,reinterpret_cast<BYTE*>(data.data()),size,nullptr))return {};
    return data.data();
}
std::vector<SerialPortInfo> enumerate(Location at){
    std::vector<wchar_t> names(4096);DWORD length=0;
    while(!(length=QueryDosDeviceW(nullptr,names.data(),DWORD(names.size())))){
        DWORD code=GetLastError();if(code!=ERROR_INSUFFICIENT_BUFFER||names.size()>=1048576)ioError(at,"Falha ao enumerar portas serial",code);names.resize(names.size()*2);
    }
    std::map<std::wstring,SerialPortInfo> found;
    for(const wchar_t* p=names.data();*p;p+=wcslen(p)+1){
        std::wstring name=p;
        if(name.size()>3&&name.substr(0,3)==L"COM"&&name[3]!=L'0'&&std::all_of(name.begin()+3,name.end(),[](wchar_t c){return c>=L'0'&&c<=L'9';}))found[name]={utf8(name),utf8(name),utf8(name)};
    }
    HDEVINFO devices=SetupDiGetClassDevsW(nullptr,nullptr,nullptr,DIGCF_PRESENT|DIGCF_ALLCLASSES);
    if(devices!=INVALID_HANDLE_VALUE){
        for(DWORD i=0;;++i){
            SP_DEVINFO_DATA device{};device.cbSize=sizeof(device);if(!SetupDiEnumDeviceInfo(devices,i,&device))break;
            HKEY key=SetupDiOpenDevRegKey(devices,&device,DICS_FLAG_GLOBAL,0,DIREG_DEV,KEY_QUERY_VALUE);
            if(key==INVALID_HANDLE_VALUE)continue;
            wchar_t name[256]{};DWORD bytes=sizeof(name),type=0;LSTATUS status=RegQueryValueExW(key,L"PortName",nullptr,&type,reinterpret_cast<BYTE*>(name),&bytes);RegCloseKey(key);
            name[255]=0;if(status!=ERROR_SUCCESS||type!=REG_SZ)continue;
            auto port=found.find(name);if(port==found.end())continue;
            auto friendly=property(devices,device,SPDRP_FRIENDLYNAME);if(friendly.empty())friendly=property(devices,device,SPDRP_DEVICEDESC);if(!friendly.empty())port->second.description=utf8(friendly);
            DWORD required=0;SetupDiGetDeviceInstanceIdW(devices,&device,nullptr,0,&required);
            if(required&&required<65536){std::vector<wchar_t> id(required);if(SetupDiGetDeviceInstanceIdW(devices,&device,id.data(),required,nullptr))port->second.id=utf8(id.data());}
        }
        SetupDiDestroyDeviceInfoList(devices);
    }
    std::vector<SerialPortInfo> result;for(auto& entry:found)result.push_back(std::move(entry.second));
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){auto x=a.name.substr(3),y=b.name.substr(3);return x.size()!=y.size()?x.size()<y.size():x<y;});return result;
}
class WindowsSerialPort final:public SerialPort {
    Handle device_,stop_,wake_,readEvent_,writeEvent_;
    WindowsDevicePresence presence_;
    std::thread worker_;
    mutable std::mutex mutex_;
    std::mutex deviceMutex_;
    std::deque<uint8_t> rx_,tx_;
    std::atomic<DWORD> error_{0};
    std::atomic_bool closed_{false};
    bool rtsHandshake_=false;
    void fail(DWORD code) noexcept {DWORD expected=0;error_.compare_exchange_strong(expected,code?code:ERROR_GEN_FAILURE);}
    void check(Location at) const {
        if(closed_.load())throw Error(at,"Porta serial fechada.",ErrorCode::BadHandle);
        if(auto code=error())ioError(at,"Falha de comunicacao serial",code);
    }
    void run() noexcept {
        OVERLAPPED read{},write{};read.hEvent=readEvent_.value;write.hEvent=writeEvent_.value;
        bool reading=false,writing=false;
        std::array<uint8_t,4096> incoming{},outgoing{};
        auto received=[&](DWORD count){std::lock_guard lock(mutex_);rx_.insert(rx_.end(),incoming.begin(),incoming.begin()+count);};
        auto sent=[&](DWORD count){std::lock_guard lock(mutex_);while(count--&&!tx_.empty())tx_.pop_front();};
        try{
            while(WaitForSingleObject(stop_.value,0)!=WAIT_OBJECT_0&&!error()){
                DWORD count=0;
                if(reading){
                    if(GetOverlappedResult(device_.value,&read,&count,FALSE)){reading=false;received(count);}
                    else if(GetLastError()!=ERROR_IO_INCOMPLETE){fail(GetLastError());break;}
                }
                if(writing){
                    if(GetOverlappedResult(device_.value,&write,&count,FALSE)){writing=false;if(!count){fail(ERROR_SEM_TIMEOUT);break;}sent(count);}
                    else if(GetLastError()!=ERROR_IO_INCOMPLETE){fail(GetLastError());break;}
                }
                COMSTAT status{};DWORD errors=0;
                {std::lock_guard lock(deviceMutex_);if(!ClearCommError(device_.value,&errors,&status)){fail(GetLastError());break;}}
                // Never silently discard driver-reported overflow, framing or parity errors.
                if(errors){fail(ERROR_IO_DEVICE);break;}
                if(!reading&&status.cbInQue){
                    size_t space;{std::lock_guard lock(mutex_);space=SerialBufferCapacity-rx_.size();}
                    DWORD wanted=DWORD(std::min({space,incoming.size(),size_t(status.cbInQue)}));
                    if(wanted){ResetEvent(read.hEvent);if(ReadFile(device_.value,incoming.data(),wanted,&count,&read))received(count);else if(GetLastError()==ERROR_IO_PENDING)reading=true;else{fail(GetLastError());break;}}
                }
                if(!writing){
                    size_t wanted;{std::lock_guard lock(mutex_);wanted=std::min(tx_.size(),outgoing.size());std::copy_n(tx_.begin(),wanted,outgoing.begin());}
                    if(wanted){ResetEvent(write.hEvent);if(WriteFile(device_.value,outgoing.data(),DWORD(wanted),&count,&write)){if(!count){fail(ERROR_SEM_TIMEOUT);break;}sent(count);}else if(GetLastError()==ERROR_IO_PENDING)writing=true;else{fail(GetLastError());break;}}
                }
                HANDLE events[4]={stop_.value,wake_.value};DWORD eventCount=2;
                if(reading)events[eventCount++]=read.hEvent;
                if(writing)events[eventCount++]=write.hEvent;
                DWORD wait=WaitForMultipleObjects(eventCount,events,FALSE,2);if(wait==WAIT_FAILED){fail(GetLastError());break;}
            }
        }catch(...){fail(ERROR_NOT_ENOUGH_MEMORY);}
        // Keep OVERLAPPED structures/buffers alive until the driver has acknowledged cancellation.
        CancelIoEx(device_.value,nullptr);DWORD count=0;
        if(reading)GetOverlappedResult(device_.value,&read,&count,TRUE);
        if(writing)GetOverlappedResult(device_.value,&write,&count,TRUE);
    }
public:
    explicit WindowsSerialPort(SerialConfig config,Location at){
        validateSerialConfig(config,at);auto name=portName(config.port,at);
        device_.value=CreateFileW((L"\\\\.\\"+name).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(device_.value==INVALID_HANDLE_VALUE)ioError(at,"Nao foi possivel abrir "+utf8(name),GetLastError());
        DCB dcb{};dcb.DCBlength=sizeof(dcb);if(!GetCommState(device_.value,&dcb))ioError(at,"GetCommState falhou",GetLastError());
        dcb.BaudRate=DWORD(config.baud);dcb.ByteSize=BYTE(config.dataBits);dcb.Parity=config.parity=="odd"?ODDPARITY:config.parity=="even"?EVENPARITY:config.parity=="mark"?MARKPARITY:config.parity=="space"?SPACEPARITY:NOPARITY;
        dcb.StopBits=config.stopBits==1.5?ONE5STOPBITS:config.stopBits==2?TWOSTOPBITS:ONESTOPBIT;
        dcb.fBinary=TRUE;dcb.fParity=dcb.Parity!=NOPARITY;dcb.fOutxCtsFlow=config.flowControl=="rtscts";dcb.fOutxDsrFlow=FALSE;dcb.fDtrControl=config.dtr?DTR_CONTROL_ENABLE:DTR_CONTROL_DISABLE;dcb.fDsrSensitivity=FALSE;dcb.fTXContinueOnXoff=TRUE;
        dcb.fOutX=dcb.fInX=config.flowControl=="xonxoff";dcb.fErrorChar=FALSE;dcb.fNull=FALSE;dcb.fRtsControl=config.flowControl=="rtscts"?RTS_CONTROL_HANDSHAKE:config.rts?RTS_CONTROL_ENABLE:RTS_CONTROL_DISABLE;dcb.fAbortOnError=FALSE;
        dcb.XonChar=0x11;dcb.XoffChar=0x13;dcb.XonLim=dcb.XoffLim=128;
        if(!SetCommState(device_.value,&dcb))ioError(at,"Configuracao serial rejeitada pelo driver",GetLastError());
        COMMTIMEOUTS timeouts{};timeouts.ReadIntervalTimeout=MAXDWORD; // ReadFile consumes only bytes already queued.
        // Transmission may be held indefinitely by hardware flow control; it is cancelled on Close/Stop.
        if(!SetCommTimeouts(device_.value,&timeouts))ioError(at,"SetCommTimeouts falhou",GetLastError());
        if(!SetupComm(device_.value,DWORD(SerialBufferCapacity),DWORD(SerialBufferCapacity)))ioError(at,"SetupComm falhou",GetLastError());
        rtsHandshake_=config.flowControl=="rtscts";
        stop_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);wake_.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);readEvent_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);writeEvent_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!stop_.value||!wake_.value||!readEvent_.value||!writeEvent_.value)ioError(at,"Falha ao criar eventos serial",GetLastError());
        presence_.watch(device_.value);
        worker_=std::thread([this]{run();});
    }
    ~WindowsSerialPort() override {close();}
    bool connected() const noexcept override {return !closed_.load()&&!error();}
    uint32_t error() const noexcept override {return presence_.removed()?ERROR_DEVICE_NOT_CONNECTED:uint32_t(error_.load());}
    size_t available(Location at) override {check(at);std::lock_guard lock(mutex_);return rx_.size();}
    size_t pending(Location at) override {check(at);std::lock_guard lock(mutex_);return tx_.size();}
    size_t read(uint8_t* data,size_t count,Location at) override {
        check(at);std::lock_guard lock(mutex_);count=std::min(count,rx_.size());for(size_t i=0;i<count;++i){data[i]=rx_.front();rx_.pop_front();}SetEvent(wake_.value);return count;
    }
    size_t write(const uint8_t* data,size_t count,Location at) override {
        check(at);std::lock_guard lock(mutex_);count=std::min(count,SerialBufferCapacity-tx_.size());tx_.insert(tx_.end(),data,data+count);SetEvent(wake_.value);return count;
    }
    void line(bool dtr,bool enabled,Location at) override {
        check(at);if(!dtr&&rtsHandshake_)throw Error(at,"RTS esta sob controle do fluxo RTSCTS.");
        std::lock_guard lock(deviceMutex_);
        if(!EscapeCommFunction(device_.value,dtr?(enabled?SETDTR:CLRDTR):(enabled?SETRTS:CLRRTS))){const DWORD code=GetLastError();if(code==ERROR_DEVICE_NOT_CONNECTED||code==ERROR_INVALID_HANDLE||code==ERROR_GEN_FAILURE||code==ERROR_OPERATION_ABORTED)fail(code);ioError(at,"Falha ao alterar linha serial",code);}
    }
    void close() noexcept override {
        if(closed_.exchange(true))return;
        if(stop_.value)SetEvent(stop_.value);
        if(wake_.value)SetEvent(wake_.value);
        if(worker_.joinable())worker_.join();
        presence_.close();
        if(device_.value!=INVALID_HANDLE_VALUE){CloseHandle(device_.value);device_.value=INVALID_HANDLE_VALUE;}
        std::lock_guard lock(mutex_);rx_.clear();tx_.clear();
    }
};
}
SerialServices windowsSerialServices(){return {enumerate,[](const SerialConfig& config,Location at){return std::make_shared<WindowsSerialPort>(config,at);}};}
}
