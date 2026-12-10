#include "WindowsHid.h"
#include "WindowsDevicePresence.h"
#include <windows.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace pie {
namespace {
struct Handle {
    HANDLE value=INVALID_HANDLE_VALUE;
    Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};
struct Preparsed {PHIDP_PREPARSED_DATA value=nullptr;~Preparsed(){if(value)HidD_FreePreparsedData(value);}};
[[noreturn]] void failure(Location at,const std::string& message,DWORD code){throw Error(at,message+" (Windows "+std::to_string(code)+").",ErrorCode::DeviceIo);}
std::wstring wide(const std::string& text,Location at){
    if(text.empty())return {};
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    if(!size)throw Error(at,"Caminho HID nao e UTF-8 valido.",ErrorCode::Encoding);
    std::wstring result(size,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size);return result;
}
std::vector<uint8_t> reportIds(PHIDP_PREPARSED_DATA data,HIDP_REPORT_TYPE type,USHORT buttonCount,USHORT valueCount){
    std::vector<uint8_t> result;
    if(buttonCount){std::vector<HIDP_BUTTON_CAPS> caps(buttonCount);if(HidP_GetButtonCaps(type,caps.data(),&buttonCount,data)!=HIDP_STATUS_SUCCESS)return {};for(size_t i=0;i<buttonCount;++i)result.push_back(caps[i].ReportID);}
    if(valueCount){std::vector<HIDP_VALUE_CAPS> caps(valueCount);if(HidP_GetValueCaps(type,caps.data(),&valueCount,data)!=HIDP_STATUS_SUCCESS)return {};for(size_t i=0;i<valueCount;++i)result.push_back(caps[i].ReportID);}
    std::sort(result.begin(),result.end());result.erase(std::unique(result.begin(),result.end()),result.end());return result;
}
class WindowsHidConnection final:public HidConnection {
    Handle device_,stop_,wake_,readEvent_,writeEvent_;
    WindowsDevicePresence presence_;
    HidReportInfo reports_;
    bool readable_=false,writable_=false;
    size_t capacity_=64;
    std::vector<uint8_t> incoming_,outgoing_,feature_;
    std::mutex featureMutex_;
    std::deque<std::vector<uint8_t>> rx_,tx_;
    mutable std::mutex mutex_;
    std::thread worker_;
    std::atomic<DWORD> error_{0};
    std::atomic_bool closed_{false};
    void fail(DWORD code) noexcept {DWORD expected=0;error_.compare_exchange_strong(expected,code?code:ERROR_GEN_FAILURE);}
    void check(Location at) const {
        if(closed_.load())throw Error(at,"Conexao HID fechada.",ErrorCode::BadHandle);
        if(auto code=error())failure(at,"Falha de comunicacao HID",code);
    }
    void checkFeature(bool get,const uint8_t* data,size_t bytes,Location at) const {
        check(at);
        if((get&&!readable_)||(!get&&!writable_)||!reports_.featureBytes)throw Error(at,"Conexao HID nao permite esta transferencia Feature.");
        if((get&&bytes<reports_.featureBytes)||(!get&&bytes!=reports_.featureBytes))throw Error(at,"Buffer insuficiente para Feature Report HID inteiro.",ErrorCode::Subscript);
        if(!reports_.featureIds.empty()&&std::find(reports_.featureIds.begin(),reports_.featureIds.end(),data[0])==reports_.featureIds.end())throw Error(at,"Report ID HID Feature nao declarado pelo dispositivo.");
    }
    [[noreturn]] void featureFailure(Location at,DWORD code){
        fail(code);if(wake_.value&&wake_.value!=INVALID_HANDLE_VALUE)SetEvent(wake_.value);
        failure(at,"Falha de transferencia HID Feature",error_.load());
    }
    bool received(DWORD count){
        if(!count||count>reports_.inputBytes){fail(count?ERROR_INVALID_DATA:ERROR_DEVICE_NOT_CONNECTED);return false;}
        if(!reports_.inputIds.empty()&&std::find(reports_.inputIds.begin(),reports_.inputIds.end(),incoming_[0])==reports_.inputIds.end()){fail(ERROR_INVALID_DATA);return false;}
        std::lock_guard lock(mutex_);
        if(rx_.size()>=capacity_){fail(ERROR_BUFFER_OVERFLOW);return false;}
        rx_.emplace_back(incoming_.begin(),incoming_.begin()+count);return true;
    }
    bool sent(DWORD count){
        if(count!=reports_.outputBytes){fail(ERROR_WRITE_FAULT);return false;}
        std::lock_guard lock(mutex_);tx_.pop_front();return true;
    }
    void run() noexcept {
        OVERLAPPED read{},write{};read.hEvent=readEvent_.value;write.hEvent=writeEvent_.value;
        bool reading=false,writing=false;
        try{
            while(WaitForSingleObject(stop_.value,0)!=WAIT_OBJECT_0&&!error()){
                DWORD count=0;bool progress=false;
                if(reading){
                    if(GetOverlappedResult(device_.value,&read,&count,FALSE)){reading=false;if(!received(count))break;progress=true;}
                    else{DWORD code=GetLastError();if(code!=ERROR_IO_INCOMPLETE){fail(code);break;}}
                }
                if(writing){
                    if(GetOverlappedResult(device_.value,&write,&count,FALSE)){writing=false;if(!sent(count))break;progress=true;}
                    else{DWORD code=GetLastError();if(code!=ERROR_IO_INCOMPLETE){fail(code);break;}}
                }
                if(readable_&&reports_.inputBytes&&!reading){
                    ResetEvent(read.hEvent);
                    if(ReadFile(device_.value,incoming_.data(),DWORD(incoming_.size()),&count,&read)){if(!received(count))break;progress=true;}
                    else{DWORD code=GetLastError();if(code==ERROR_IO_PENDING)reading=true;else{fail(code);break;}}
                }
                if(writable_&&reports_.outputBytes&&!writing){
                    bool queued=false;{std::lock_guard lock(mutex_);if(!tx_.empty()){std::copy(tx_.front().begin(),tx_.front().end(),outgoing_.begin());queued=true;}}
                    if(queued){
                        ResetEvent(write.hEvent);
                        if(WriteFile(device_.value,outgoing_.data(),DWORD(outgoing_.size()),&count,&write)){if(!sent(count))break;progress=true;}
                        else{DWORD code=GetLastError();if(code==ERROR_IO_PENDING)writing=true;else{fail(code);break;}}
                    }
                }
                if(progress)continue;
                HANDLE events[4]={stop_.value,wake_.value};DWORD eventCount=2;
                if(reading)events[eventCount++]=read.hEvent;
                if(writing)events[eventCount++]=write.hEvent;
                if(WaitForMultipleObjects(eventCount,events,FALSE,250)==WAIT_FAILED){fail(GetLastError());break;}
            }
        }catch(...){fail(ERROR_NOT_ENOUGH_MEMORY);}
        // OVERLAPPED records and report buffers stay alive until cancellation is acknowledged.
        CancelIoEx(device_.value,nullptr);DWORD count=0;
        if(reading)GetOverlappedResult(device_.value,&read,&count,TRUE);
        if(writing)GetOverlappedResult(device_.value,&write,&count,TRUE);
    }
public:
    explicit WindowsHidConnection(HidConfig config,Location at){
        validateHidConfig(config,at);capacity_=size_t(config.queueReports);readable_=config.access=="read"||config.access=="readwrite";writable_=config.access=="write"||config.access=="readwrite";
        auto path=wide(config.path,at);DWORD access=(readable_?GENERIC_READ:0)|(writable_?GENERIC_WRITE:0);
        device_.value=CreateFileW(path.c_str(),access,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(device_.value==INVALID_HANDLE_VALUE)failure(at,"Nao foi possivel abrir a colecao HID",GetLastError());
        Preparsed data;if(!HidD_GetPreparsedData(device_.value,&data.value))failure(at,"Nao foi possivel consultar o descritor HID",GetLastError());
        HIDP_CAPS caps{};if(HidP_GetCaps(data.value,&caps)!=HIDP_STATUS_SUCCESS)failure(at,"Descritor HID invalido",ERROR_INVALID_DATA);
        reports_.inputBytes=caps.InputReportByteLength;reports_.outputBytes=caps.OutputReportByteLength;reports_.featureBytes=caps.FeatureReportByteLength;
        reports_.inputIds=reportIds(data.value,HidP_Input,caps.NumberInputButtonCaps,caps.NumberInputValueCaps);reports_.outputIds=reportIds(data.value,HidP_Output,caps.NumberOutputButtonCaps,caps.NumberOutputValueCaps);
        reports_.featureIds=reportIds(data.value,HidP_Feature,caps.NumberFeatureButtonCaps,caps.NumberFeatureValueCaps);
        feature_.resize(reports_.featureBytes);
        if((readable_&&reports_.inputBytes>MaxHidQueueBytes/capacity_)||(writable_&&reports_.outputBytes>MaxHidQueueBytes/capacity_))throw Error(at,"Capacidade de fila HID excede 4 MiB por direcao.");
        if(readable_)incoming_.resize(reports_.inputBytes);
        if(writable_)outgoing_.resize(reports_.outputBytes);
        presence_.watch(device_.value);
        if((readable_&&reports_.inputBytes)||(writable_&&reports_.outputBytes)){
            stop_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);wake_.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);readEvent_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);writeEvent_.value=CreateEventW(nullptr,TRUE,FALSE,nullptr);
            if(!stop_.value||!wake_.value||!readEvent_.value||!writeEvent_.value)failure(at,"Falha ao criar eventos HID",GetLastError());
            worker_=std::thread([this]{run();});
        }
    }
    ~WindowsHidConnection() override {close();}
    const HidReportInfo& reports() const noexcept override {return reports_;}
    bool connected() const noexcept override {return !closed_.load()&&!error();}
    uint32_t error() const noexcept override {return presence_.removed()?ERROR_DEVICE_NOT_CONNECTED:uint32_t(error_.load());}
    size_t available(Location at) override {check(at);if(!readable_||!reports_.inputBytes)throw Error(at,"Conexao HID nao permite Input Reports.");std::lock_guard lock(mutex_);return rx_.size();}
    size_t pending(Location at) override {check(at);if(!writable_||!reports_.outputBytes)throw Error(at,"Conexao HID nao permite Output Reports.");std::lock_guard lock(mutex_);return tx_.size();}
    size_t read(uint8_t* data,size_t bytes,Location at) override {
        check(at);if(!readable_||!reports_.inputBytes)throw Error(at,"Conexao HID nao permite Input Reports.");
        if(bytes<reports_.inputBytes)throw Error(at,"Buffer insuficiente para Input Report HID.",ErrorCode::Subscript);
        std::lock_guard lock(mutex_);if(rx_.empty())return 0;auto count=rx_.front().size();std::memcpy(data,rx_.front().data(),count);rx_.pop_front();return count;
    }
    size_t write(const uint8_t* data,size_t bytes,Location at) override {
        check(at);if(!writable_||!reports_.outputBytes)throw Error(at,"Conexao HID nao permite Output Reports.");
        if(bytes!=reports_.outputBytes)throw Error(at,"HID.Write requer um Output Report inteiro.",ErrorCode::Subscript);
        if(!reports_.outputIds.empty()&&std::find(reports_.outputIds.begin(),reports_.outputIds.end(),data[0])==reports_.outputIds.end())throw Error(at,"Report ID HID de saida nao declarado pelo dispositivo.");
        std::lock_guard lock(mutex_);if(tx_.size()>=capacity_)return 0;tx_.emplace_back(data,data+bytes);SetEvent(wake_.value);return bytes;
    }
    size_t getFeature(uint8_t* data,size_t bytes,Location at) override {
        std::lock_guard lock(featureMutex_);checkFeature(true,data,bytes,at);
        auto id=data[0];std::fill(feature_.begin(),feature_.end(),0);feature_[0]=id;
        if(!HidD_GetFeature(device_.value,feature_.data(),ULONG(feature_.size())))featureFailure(at,GetLastError());
        if(feature_[0]!=id)featureFailure(at,ERROR_INVALID_DATA);
        std::memcpy(data,feature_.data(),feature_.size());return feature_.size();
    }
    size_t setFeature(const uint8_t* data,size_t bytes,Location at) override {
        std::lock_guard lock(featureMutex_);checkFeature(false,data,bytes,at);
        std::copy(data,data+bytes,feature_.begin());
        if(!HidD_SetFeature(device_.value,feature_.data(),ULONG(feature_.size())))featureFailure(at,GetLastError());
        return feature_.size();
    }
    void close() noexcept override {
        if(closed_.exchange(true))return;
        std::lock_guard featureLock(featureMutex_);
        if(stop_.value&&stop_.value!=INVALID_HANDLE_VALUE)SetEvent(stop_.value);
        if(worker_.joinable())worker_.join();
        presence_.close();
        if(device_.value!=INVALID_HANDLE_VALUE){CloseHandle(device_.value);device_.value=INVALID_HANDLE_VALUE;}
        std::lock_guard lock(mutex_);rx_.clear();tx_.clear();
    }
};
}
std::shared_ptr<HidConnection> openWindowsHid(const HidConfig& config,Location at){return std::make_shared<WindowsHidConnection>(config,at);}
}
