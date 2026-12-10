#include "Serial.h"
#include "DeviceLink.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace pie {
namespace {
constexpr size_t MaxSerialTextBytes = 1024 * 1024;

std::string canonicalParity(const std::string& value, Location at) {
    const auto folded = lower(value);
    if (folded == "none") return "None";
    if (folded == "odd") return "Odd";
    if (folded == "even") return "Even";
    if (folded == "mark") return "Mark";
    if (folded == "space") return "Space";
    throw Error(at, "Paridade serial: None, Odd, Even, Mark ou Space.");
}

std::string canonicalFlowControl(const std::string& value, Location at) {
    const auto folded = lower(value);
    if (folded == "none") return "None";
    if (folded == "rtscts") return "RTSCTS";
    if (folded == "xonxoff") return "XONXOFF";
    throw Error(at, "Flow control serial: None, RTSCTS ou XONXOFF.");
}

int64_t requireSerialInteger(const Value& value, Location at) {
    if (!std::holds_alternative<int64_t>(value) && !std::holds_alternative<uint64_t>(value))
        throw Error(at, "Argumento serial requer inteiro.", ErrorCode::TypeMismatch);
    return std::get<int64_t>(detail::convert(value, "long", at));
}

std::string requireSerialString(const Value& value, StringCode code, Location at) {
    const auto* text = std::get_if<StringValue>(&value);
    if (!text) throw Error(at, "Argumento serial requer String.", ErrorCode::TypeMismatch);
    return stringToUtf8(*text, code, at);
}

std::string normalizedPortKey(std::string name) {
    if (name.rfind("\\\\.\\", 0) == 0) name.erase(0, 4);
    return lower(std::move(name));
}
}

const SerialProperty* serialProperty(std::string_view member) {
    static constexpr SerialProperty table[] = {
        {"port", "string", true},
        {"baud", "long", true},
        {"databits", "long", true},
        {"parity", "string", true},
        {"stopbits", "double", true},
        {"flowcontrol", "string", true},
        {"dtr", "boolean", true},
        {"rts", "boolean", true},
        {"isopen", "boolean", false},
        {"connected", "boolean", false},
        {"error", "long", false},
        {"available", "long", false},
        {"pending", "long", false},
    };
    for (const auto& entry : table) if (member == entry.name) return &entry;
    return nullptr;
}

const SerialSignature* serialSignature(std::string_view member) {
    static constexpr SerialSignature table[] = {
        {"open", "void", 0, 2},
        {"close", "void", 0, 0},
        {"read", "long", 1, 3},
        {"write", "long", 1, 3},
        {"readtext", "string", 0, 1},
        {"ports", "string()", 0, 0},
        {"portdescription", "string", 1, 1},
        {"portid", "string", 1, 1},
    };
    for (const auto& entry : table) if (member == entry.name) return &entry;
    return nullptr;
}

bool serialMember(const std::string& name, const Program& p, const Routine* scope, std::string& owner, std::string& member) {
    const auto dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    owner = name.substr(0, dot);
    member = name.substr(dot + 1);
    return owner == "serial" || detail::symbolType(p, scope, owner) == "serial";
}

void validateSerialConfig(SerialConfig& c, Location at) {
    c.parity = lower(c.parity);
    c.flowControl = lower(c.flowControl);
    if (c.baud < 1 || c.baud > 4000000 || c.dataBits < 5 || c.dataBits > 8)
        throw Error(at, "Serial requer baud de 1 a 4000000 e 5 a 8 bits de dados.");
    if (c.parity != "none" && c.parity != "odd" && c.parity != "even" && c.parity != "mark" && c.parity != "space")
        throw Error(at, "Paridade serial: None, Odd, Even, Mark ou Space.");
    if (c.stopBits != 1 && c.stopBits != 1.5 && c.stopBits != 2)
        throw Error(at, "Stop bits serial: 1, 1.5 ou 2.");
    if ((c.stopBits == 1.5 && c.dataBits != 5) || (c.stopBits == 2 && c.dataBits == 5))
        throw Error(at, "1.5 stop bits requer 5 bits de dados; 2 stop bits requer 6 a 8 bits.");
    if (c.flowControl != "none" && c.flowControl != "rtscts" && c.flowControl != "xonxoff")
        throw Error(at, "Flow control serial: None, RTSCTS ou XONXOFF.");
}

SerialObject::SerialObject(StringCode code) : code_(code) {
    config_.parity = "None";
    config_.flowControl = "None";
}

void SerialObject::requireClosed(std::string_view member, Location at) const {
    if (port_) throw Error(at, "Feche a porta Serial antes de alterar " + std::string(member) + ".", ErrorCode::InvalidArgument);
}

SerialPort& SerialObject::requireOpen(Location at) {
    if (!port_) throw Error(at, "Porta Serial fechada.", ErrorCode::BadHandle);
    return *port_;
}

void SerialObject::closeQuietly() noexcept {
    if (port_) {
        port_->close();
        port_.reset();
    }
}

Value SerialObject::get(std::string_view member, Location at) const {
    if (member == "port") return encodeString(config_.port, code_, at);
    if (member == "baud") return config_.baud;
    if (member == "databits") return config_.dataBits;
    if (member == "parity") return encodeString(config_.parity, code_, at);
    if (member == "stopbits") return config_.stopBits;
    if (member == "flowcontrol") return encodeString(config_.flowControl, code_, at);
    if (member == "dtr") return config_.dtr;
    if (member == "rts") return config_.rts;
    if (member == "isopen") return bool(port_);
    if (member == "connected") return port_ ? port_->connected() : false;
    if (member == "error") return port_ ? int64_t(port_->error()) : int64_t(0);
    if (member == "available") return port_ ? int64_t(deviceLinkIo(*port_,size_t(0),[&]{return port_->available(at);})) : int64_t(0);
    if (member == "pending") return port_ ? int64_t(deviceLinkIo(*port_,size_t(0),[&]{return port_->pending(at);})) : int64_t(0);
    throw Error(at, "Propriedade Serial desconhecida.");
}

Value SerialObject::snapshotProperty(std::string_view member) const noexcept {
    try {
        if (member == "port") return encodeString(config_.port, code_, {});
        if (member == "baud") return config_.baud;
        if (member == "databits") return config_.dataBits;
        if (member == "parity") return encodeString(config_.parity, code_, {});
        if (member == "stopbits") return config_.stopBits;
        if (member == "flowcontrol") return encodeString(config_.flowControl, code_, {});
        if (member == "dtr") return config_.dtr;
        if (member == "rts") return config_.rts;
        if (member == "isopen") return bool(port_);
        if (member == "connected") return port_ ? port_->connected() : false;
        if (member == "error") return port_ ? int64_t(port_->error()) : int64_t(0);
        if (member == "available") return port_ ? int64_t(port_->available({})) : int64_t(0);
        if (member == "pending") return port_ ? int64_t(port_->pending({})) : int64_t(0);
    } catch (...) {
        if (member == "port" || member == "parity" || member == "flowcontrol") return StringValue::bytes("", code_);
        if (member == "dtr" || member == "rts" || member == "isopen" || member == "connected") return false;
        if (member == "stopbits") return config_.stopBits;
        return int64_t(0);
    }
    return int64_t(0);
}

void SerialObject::set(std::string_view member, const Value& value, Location at) {
    if (member == "port") {
        requireClosed(member, at);
        config_.port = requireSerialString(value, code_, at);
        return;
    }
    if (member == "baud") {
        requireClosed(member, at);
        const auto baud = requireSerialInteger(value, at);
        if (baud < 1 || baud > 4000000) throw Error(at, "Serial requer baud de 1 a 4000000.");
        config_.baud = baud;
        return;
    }
    if (member == "databits") {
        requireClosed(member, at);
        const auto bits = requireSerialInteger(value, at);
        if (bits < 5 || bits > 8) throw Error(at, "Serial requer 5 a 8 bits de dados.");
        config_.dataBits = bits;
        return;
    }
    if (member == "parity") {
        requireClosed(member, at);
        config_.parity = canonicalParity(requireSerialString(value, code_, at), at);
        return;
    }
    if (member == "stopbits") {
        requireClosed(member, at);
        const auto stop = number(value, at);
        if (stop != 1 && stop != 1.5 && stop != 2) throw Error(at, "Stop bits serial: 1, 1.5 ou 2.");
        config_.stopBits = stop;
        return;
    }
    if (member == "flowcontrol") {
        requireClosed(member, at);
        config_.flowControl = canonicalFlowControl(requireSerialString(value, code_, at), at);
        return;
    }
    if (member == "dtr") {
        const bool enabled = detail::strictBool(value, at);
        if (port_) deviceLinkIo(*port_,false,[&]{port_->line(true, enabled, at);return true;});
        config_.dtr = enabled;
        return;
    }
    if (member == "rts") {
        const bool enabled = detail::strictBool(value, at);
        if (port_) {
            if (lower(config_.flowControl) == "rtscts")
                throw Error(at, "RTS controlado por handshake RTSCTS.", ErrorCode::InvalidArgument);
            deviceLinkIo(*port_,false,[&]{port_->line(false, enabled, at);return true;});
        }
        config_.rts = enabled;
        return;
    }
    throw Error(at, "Propriedade Serial somente leitura.");
}

void SerialObject::open(SerialConfig candidate, const SerialServices& services, size_t activeOpenCount, Location at) {
    if (port_) throw Error(at, "Porta Serial ja esta aberta.", ErrorCode::InvalidArgument);
    candidate.parity = canonicalParity(candidate.parity, at);
    candidate.flowControl = canonicalFlowControl(candidate.flowControl, at);
    SerialConfig normalized = candidate;
    validateSerialConfig(normalized, at);
    if (!services.open) throw Error(at, "Serial indisponivel neste backend.", ErrorCode::Uninitialized);
    if (activeOpenCount >= MaxSerialHandles)
        throw Error(at, "Limite de 16 portas serial simultaneas excedido.", ErrorCode::ResourceLimit);
    auto opened = services.open(normalized, at);
    if (!opened) throw Error(at, "Backend serial retornou porta invalida.", ErrorCode::Internal);
    config_ = std::move(candidate);
    port_ = std::move(opened);
}

void SerialObject::close() noexcept {
    closeQuietly();
}

int64_t SerialObject::read(uint8_t* destination, size_t count, Location at) {
    auto& link=requireOpen(at);
    return int64_t(deviceLinkIo(link,size_t(0),[&]{return link.read(destination, count, at);}));
}

int64_t SerialObject::write(const uint8_t* source, size_t count, Location at) {
    auto& link=requireOpen(at);
    return int64_t(deviceLinkIo(link,size_t(0),[&]{return link.write(source, count, at);}));
}

StringValue SerialObject::readText(int64_t maxBytes, Location at) {
    if (maxBytes < -1) throw Error(at, "Quantidade maxima invalida em Serial.ReadText.", ErrorCode::Subscript);
    auto& port = requireOpen(at);
    const size_t avail = deviceLinkIo(port,size_t(0),[&]{return port.available(at);});
    size_t toRead = maxBytes == -1 ? avail : std::min(avail, size_t(maxBytes));
    if (toRead > MaxSerialTextBytes) toRead = MaxSerialTextBytes;
    if (code_ == StringCode::Unicode) toRead &= ~size_t(1);
    if (toRead == 0) return StringValue::bytes("", code_);
    std::string buffer(toRead, '\0');
    const size_t received = deviceLinkIo(port,size_t(0),[&]{return port.read(reinterpret_cast<uint8_t*>(buffer.data()), toRead, at);});
    buffer.resize(received);
    return StringValue::bytes(std::move(buffer), code_);
}

SerialInstance Runtime::newSerial(Location at) {
    serials_.erase(std::remove_if(serials_.begin(), serials_.end(), [](const auto& item) { return item.expired(); }), serials_.end());
    if (serials_.size() >= 64) throw Error(at, "Limite de 64 instancias Serial simultaneas.", ErrorCode::ResourceLimit);
    auto state = std::make_shared<SerialObject>(program_.stringCode);
    serials_.push_back(state);
    return state;
}

SerialInstance Runtime::serialState(const std::string& owner, Location at) {
    if (owner == "serial") {
        if (!serial_) serial_ = newSerial(at);
        return serial_;
    }
    auto slot = reference(owner, at);
    if (slot.exists()) {
        auto value = slot.get();
        if (auto state = std::get_if<SerialInstance>(&value); state && *state) return *state;
    }
    throw Error(at, "Instancia Serial ainda nao inicializada: " + owner, ErrorCode::Uninitialized);
}

void Runtime::closeSerialPorts() noexcept {
    if (serial_) serial_->closeQuietly();
    for (const auto& weak : serials_) if (auto state = weak.lock()) state->closeQuietly();
}

Value Runtime::serialGet(const std::string& owner, const std::string& member, Location at) {
    auto state = serialState(owner, at);
    auto result = streamIo([&] { return state->get(member, at); }, at);
    tick(at, true);
    return result;
}

void Runtime::serialSet(const std::string& owner, const std::string& member, const Value& value, Location at) {
    auto state = serialState(owner, at);
    streamIo([&] { state->set(member, value, at); return true; }, at);
    tick(at, true);
}

Value Runtime::serialCall(const std::string& owner, const std::string& member, const std::vector<Expression>& arguments, Location at, ArraySlotPtr* arrayResult) {
    auto state = serialState(owner, at);
    std::vector<std::optional<Value>> args(arguments.size());
    Array buffer;
    for (size_t i = 0; i < arguments.size(); ++i) if (arguments[i]) {
        if (i == 0 && (member == "read" || member == "write")) {
            auto source = arguments[i];
            auto scope = frames_.empty() ? nullptr : frames_.back()->routine;
            if (!detail::wholeArray(source, program_, scope).empty()) buffer = array(source, source->at);
            else args[i] = evaluate(source);
        } else {
            args[i] = evaluate(arguments[i]);
        }
    }
    auto optionalInteger = [&](size_t index, int64_t fallback) -> int64_t {
        if (index >= args.size() || !args[index]) return fallback;
        return requireSerialInteger(*args[index], at);
    };
    auto refreshPorts = [&] {
        if (!program_.serialServices.list)
            throw Error(at, "Enumeracao serial indisponivel neste backend.", ErrorCode::Uninitialized);
        auto candidate = program_.serialServices.list(at);
        serialPorts_ = std::move(candidate);
        serialPortsListed_ = true;
    };
    if (member == "ports") {
        if (!arrayResult) throw Error(at, "Use o array retornado por Serial.Ports.", ErrorCode::TypeMismatch);
        streamIo([&] { refreshPorts(); return true; }, at);
        tick(at, true);
        if (serialPorts_.size() > MaxArrayElements)
            throw Error(at, "Serial.Ports excedeu o limite de elementos do array.", ErrorCode::ResourceLimit);
        VariableInfo definition;
        definition.type = "string";
        definition.dynamic = true;
        definition.at = at;
        auto slot = makeArraySlot(definition);
        if (!serialPorts_.empty()) {
            definition.lower = 0;
            definition.upper = int64_t(serialPorts_.size()) - 1;
            slot->buffer = makeArray(definition);
            for (size_t i = 0; i < serialPorts_.size(); ++i) {
                tick(at);
                slot->buffer->set(i, encodeString(serialPorts_[i].name, program_.stringCode, at), at);
            }
        }
        *arrayResult = std::move(slot);
        return int64_t(0);
    }
    if (member == "portdescription" || member == "portid") {
        const auto query = normalizedPortKey(requireSerialString(*args.at(0), program_.stringCode, at));
        auto result = streamIo([&]() -> Value {
            if (!serialPortsListed_) refreshPorts();
            for (const auto& info : serialPorts_) {
                if (normalizedPortKey(info.name) == query) {
                    return encodeString(member == "portid" ? info.id : info.description, program_.stringCode, at);
                }
            }
            return StringValue::bytes("", program_.stringCode);
        }, at);
        tick(at, true);
        return result;
    }
    if (member == "open") {
        SerialConfig candidate = state->config();
        if (!args.empty() && args[0]) candidate.port = requireSerialString(*args[0], program_.stringCode, at);
        if (args.size() > 1 && args[1]) candidate.baud = requireSerialInteger(*args[1], at);
        auto result = streamIo([&]() -> Value {
            size_t activeOpen = 0;
            serials_.erase(std::remove_if(serials_.begin(), serials_.end(), [](const auto& item) { return item.expired(); }), serials_.end());
            for (const auto& weak : serials_) if (auto item = weak.lock(); item && item->isOpen()) ++activeOpen;
            state->open(std::move(candidate), program_.serialServices, activeOpen, at);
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
    if (member == "readtext") {
        const int64_t maxBytes = optionalInteger(0, -1);
        auto result = streamIo([&]() -> Value { return state->readText(maxBytes, at); }, at);
        tick(at, true);
        return result;
    }
    if (member == "read" || member == "write") {
        std::string textBytes;
        size_t capacity = 0;
        if (buffer) {
            if (buffer->type != "byte") throw Error(at, "Buffer serial requer array Byte.", ErrorCode::TypeMismatch);
            capacity = buffer->size();
        } else {
            if (member == "read") throw Error(at, "Serial.Read requer array Byte gravavel.", ErrorCode::TypeMismatch);
            const auto* text = std::get_if<StringValue>(&*args.at(0));
            if (!text) throw Error(at, "Serial.Write requer array Byte ou String.", ErrorCode::TypeMismatch);
            textBytes = text->str();
            capacity = textBytes.size();
        }
        const int64_t requested = optionalInteger(1, -1);
        const int64_t offset = optionalInteger(2, 0);
        if (offset < 0 || uint64_t(offset) > capacity || requested < -1)
            throw Error(at, "Faixa do buffer serial invalida.", ErrorCode::Subscript);
        const size_t remaining = capacity - size_t(offset);
        if (requested != -1 && uint64_t(requested) > remaining)
            throw Error(at, "Faixa excede o buffer serial.", ErrorCode::Subscript);
        const size_t count = requested == -1 ? remaining : size_t(requested);
        auto result = streamIo([&]() -> Value {
            if (member == "read") return state->read(buffer->data() + size_t(offset), count, at);
            const auto* bytes = buffer ? buffer->data() : reinterpret_cast<const uint8_t*>(textBytes.data());
            return state->write(bytes + size_t(offset), count, at);
        }, at);
        tick(at, true);
        return result;
    }
    throw Error(at, "Metodo Serial desconhecido: " + member);
}
}
