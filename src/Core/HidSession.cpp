#include "Hid.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>

namespace pie {
namespace {
int64_t requireInt(const Value& value, Location at) {
    if (!std::holds_alternative<int64_t>(value) && !std::holds_alternative<uint64_t>(value))
        throw Error(at, "Argumento HID requer inteiro.", ErrorCode::TypeMismatch);
    return std::get<int64_t>(detail::convert(value, "long", at));
}

std::string requireStr(const Value& value, StringCode code, Location at) {
    const auto* text = std::get_if<StringValue>(&value);
    if (!text) throw Error(at, "Argumento HID requer String.", ErrorCode::TypeMismatch);
    return stringToUtf8(*text, code, at);
}
}

HidInstance Runtime::newHid(Location at) {
    hids_.erase(std::remove_if(hids_.begin(), hids_.end(), [](const auto& item) { return item.expired(); }), hids_.end());
    if (hids_.size() >= 64) throw Error(at, "Limite de 64 instancias HID simultaneas.", ErrorCode::ResourceLimit);
    auto state = std::make_shared<HidObject>(program_.stringCode);
    hids_.push_back(state);
    return state;
}

HidInstance Runtime::hidState(const std::string& owner, Location at) {
    if (owner == "hid") {
        if (!hid_) hid_ = newHid(at);
        return hid_;
    }
    auto slot = reference(owner, at);
    if (slot.exists()) {
        auto value = slot.get();
        if (auto state = std::get_if<HidInstance>(&value); state && *state) return *state;
    }
    throw Error(at, "Instancia HID ainda nao inicializada: " + owner, ErrorCode::Uninitialized);
}

void Runtime::closeHidDevices() noexcept {
    if (hid_) hid_->closeQuietly();
    for (const auto& weak : hids_) if (auto state = weak.lock()) state->closeQuietly();
}

Value Runtime::hidGet(const std::string& owner, const std::string& member, Location at) {
    auto state = hidState(owner, at);
    auto result = streamIo([&] { return state->get(member, at); }, at);
    tick(at, true);
    return result;
}

void Runtime::hidSet(const std::string& owner, const std::string& member, const Value& value, Location at) {
    auto state = hidState(owner, at);
    streamIo([&] { state->set(member, value, at); return true; }, at);
    tick(at, true);
}

Value Runtime::hidCall(const std::string& owner, const std::string& member, const std::vector<Expression>& arguments, Location at, ArraySlotPtr* arrayResult) {
    auto state = hidState(owner, at);
    std::vector<std::optional<Value>> args(arguments.size());
    Array buffer;
    const bool isTransfer = member == "read" || member == "write" || member == "getfeature" || member == "setfeature";
    for (size_t i = 0; i < arguments.size(); ++i) if (arguments[i]) {
        if (i == 0 && isTransfer) buffer = array(arguments[i], arguments[i]->at);
        else args[i] = evaluate(arguments[i]);
    }
    auto optionalInteger = [&](size_t index, int64_t fallback) -> int64_t {
        if (index >= args.size() || !args[index]) return fallback;
        return requireInt(*args[index], at);
    };
    auto refreshDevices = [&](int64_t vendor, int64_t product) {
        if (!program_.hidServices.list)
            throw Error(at, "Enumeracao HID indisponivel neste backend.", ErrorCode::Uninitialized);
        auto candidate = program_.hidServices.list(vendor, product, at);
        candidate.erase(std::remove_if(candidate.begin(), candidate.end(), [&](const auto& device) {
            return !matchesHidFilter(device, vendor, product);
        }), candidate.end());
        std::sort(candidate.begin(), candidate.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
        candidate.erase(std::unique(candidate.begin(), candidate.end(), [](const auto& a, const auto& b) { return a.path == b.path; }), candidate.end());
        hidDevices_ = std::move(candidate);
        hidListed_ = true;
    };
    if (member == "devices") {
        if (!arrayResult) throw Error(at, "Use o array retornado por HID.Devices.", ErrorCode::TypeMismatch);
        const int64_t vid = optionalInteger(0, -1);
        const int64_t pid = optionalInteger(1, -1);
        validateHidFilter(vid, pid, at);
        streamIo([&] { refreshDevices(vid, pid); return true; }, at);
        tick(at, true);
        if (hidDevices_.size() > MaxArrayElements)
            throw Error(at, "HID.Devices excedeu o limite de elementos do array.", ErrorCode::ResourceLimit);
        VariableInfo definition;
        definition.type = "string";
        definition.dynamic = true;
        definition.at = at;
        auto slot = makeArraySlot(definition);
        if (!hidDevices_.empty()) {
            definition.lower = 0;
            definition.upper = int64_t(hidDevices_.size()) - 1;
            slot->buffer = makeArray(definition);
            for (size_t i = 0; i < hidDevices_.size(); ++i) {
                tick(at);
                slot->buffer->set(i, encodeString(hidDevices_[i].path, program_.stringCode, at), at);
            }
        }
        *arrayResult = std::move(slot);
        return int64_t(0);
    }
    if (member == "name" || member == "manufacturer" || member == "serialnumber" ||
        member == "vid" || member == "pid" || member == "usagepage" || member == "usage") {
        const auto query = lower(requireStr(*args.at(0), program_.stringCode, at));
        const bool numeric = member == "vid" || member == "pid" || member == "usagepage" || member == "usage";
        auto result = streamIo([&]() -> Value {
            if (!hidListed_) refreshDevices(-1, -1);
            for (const auto& device : hidDevices_) {
                if (lower(device.path) == query) {
                    if (member == "vid") return device.vid;
                    if (member == "pid") return device.pid;
                    if (member == "usagepage") return device.usagePage;
                    if (member == "usage") return device.usage;
                    const auto& field = member == "name" ? device.name : member == "manufacturer" ? device.manufacturer : device.serialNumber;
                    return encodeString(field, program_.stringCode, at);
                }
            }
            if (numeric) return int64_t(-1);
            return StringValue::bytes("", program_.stringCode);
        }, at);
        tick(at, true);
        return result;
    }
    if (member == "open") {
        HidConfig candidate = state->config();
        if (!args.empty() && args[0]) candidate.path = requireStr(*args[0], program_.stringCode, at);
        if (args.size() > 1 && args[1]) candidate.access = requireStr(*args[1], program_.stringCode, at);
        if (args.size() > 2 && args[2]) candidate.queueReports = requireInt(*args[2], at);
        auto result = streamIo([&]() -> Value {
            size_t activeOpen = 0;
            hids_.erase(std::remove_if(hids_.begin(), hids_.end(), [](const auto& item) { return item.expired(); }), hids_.end());
            for (const auto& weak : hids_) if (auto item = weak.lock(); item && item->isOpen()) ++activeOpen;
            state->open(std::move(candidate), program_.hidServices, activeOpen, at);
            return int64_t(0);
        }, at);
        tick(at, true);
        return result;
    }
    if (member == "close") {
        auto result = streamIo([&]() -> Value { state->close(); return int64_t(0); }, at);
        tick(at, true);
        return result;
    }
    if (isTransfer) {
        if (!buffer) throw Error(at, "Transferencia HID requer array Byte.", ErrorCode::TypeMismatch);
        const int64_t offset = optionalInteger(1, 0);
        auto result = streamIo([&]() -> Value { return state->transfer(member, *buffer, offset, at); }, at);
        tick(at, true);
        return result;
    }
    throw Error(at, "Metodo HID desconhecido: " + member);
}
}
