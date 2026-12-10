#pragma once
#include "Script.h"
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pie {
enum class DialogButtons : int64_t {Ok=0,OkCancel=1,YesNo=2,YesNoCancel=3,RetryCancel=4};
enum class DialogIcon : int64_t {None=0,Info=1,Question=2,Warning=3,Error=4};
enum class DialogResult : int64_t {None=0,Ok=1,Cancel=2,Yes=3,No=4,Retry=5};
enum class DialogInputMode : int64_t {Text=0,Password=1,Combo=2,ComboList=3,List=4};
enum class DialogValidation : int64_t {None=0,Date=1,Number=2};
enum class DialogKind {Message,OpenFile,SaveFile,SelectFolder,Color,Input};

struct DialogSignature {std::string_view result,args;size_t required;};
struct DialogPropertyInfo {const char* type;bool writable;};

std::optional<int64_t> dialogConstant(std::string_view name);
const DialogPropertyInfo* dialogProperty(std::string_view name);
const DialogSignature* dialogSignature(std::string_view name);

struct DialogMaskResult {
    std::string formatted;
    std::string raw;
    bool complete=true;
};

void dialogParseMaskSpec(std::string_view spec,DialogValidation fallbackValidation,std::string& outMask,DialogValidation& outValidation);
DialogMaskResult dialogApplyMask(std::string_view input,std::string_view mask);
bool dialogValidateInput(std::string_view formatted,std::string_view raw,std::string_view mask,DialogValidation validation,std::string& errorUtf8);
int dialogFindAutoComplete(const std::vector<std::string>& items,std::string_view prefix);
std::vector<int> dialogFilterItems(const std::vector<std::string>& items,std::string_view query);

struct DialogRequest {
    DialogKind kind=DialogKind::Message;
    std::string title;
    std::string prompt;
    std::string text;
    std::string filter;
    std::string initialPath;
    std::string mask;
    DialogButtons buttons=DialogButtons::Ok;
    DialogIcon icon=DialogIcon::None;
    uint32_t initialColor=0xFFFFFFFFu;
    DialogInputMode inputMode=DialogInputMode::Text;
    DialogValidation validation=DialogValidation::None;
    bool autoComplete=true;
    std::vector<std::string> items;
};

struct DialogOutcome {
    bool accepted=false;
    DialogResult result=DialogResult::None;
    std::string text;
    std::string rawText;
    int64_t selectedIndex=-1;
    uint32_t colorValue=0xFF000000u;
};

class DialogSession {
public:
    virtual ~DialogSession()=default;
    virtual bool finished()const=0;
    virtual bool waitFor(std::chrono::milliseconds timeout)=0;
    virtual DialogOutcome outcome()const=0;
    virtual void cancel()=0;
};

class DialogService {
public:
    virtual ~DialogService()=default;
    virtual std::shared_ptr<DialogSession> start(const DialogRequest& request,Location at)const=0;
};

struct DialogState {
    bool running=false;
    bool cycleDone=false;
    bool accepted=false;
    DialogResult result=DialogResult::None;
    std::string text;
    std::string rawText;
    int64_t selectedIndex=-1;
    uint32_t colorValue=0xFF000000u;

    // Persistent InputBox configuration (no auto-reset; cleared only via Dialog.Reset()).
    DialogInputMode inputMode=DialogInputMode::Text;
    DialogValidation validation=DialogValidation::None;
    bool autoComplete=true;
    std::string mask;
    std::vector<std::string> items;

    std::shared_ptr<DialogSession> session;

    void resetConfig();
    void applyOutcome(const DialogOutcome& outcome);
};
}
