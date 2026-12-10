#include "Hid.h"
#include "DeviceLink.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ValueOps.h"
#include <algorithm>

namespace pie {
namespace {
std::string canonicalAccess(const std::string& value, Location at) {
    const auto folded = lower(value);
    if (folded == "read") return "Read";
    if (folded == "write") return "Write";
    if (folded == "readwrite") return "ReadWrite";
    if (folded == "metadata") return "Metadata";
    throw Error(at, "Acesso HID: Read, Write, ReadWrite ou Metadata.");
}

int64_t requireHidInteger(const Value& value, Location at) {
    if (!std::holds_alternative<int64_t>(value) && !std::holds_alternative<uint64_t>(value))
        throw Error(at, "Argumento HID requer inteiro.", ErrorCode::TypeMismatch);
    return std::get<int64_t>(detail::convert(value, "long", at));
}

std::string requireHidString(const Value& value, StringCode code, Location at) {
    const auto* text = std::get_if<StringValue>(&value);
    if (!text) throw Error(at, "Argumento HID requer String.", ErrorCode::TypeMismatch);
    return stringToUtf8(*text, code, at);
}
}

const HidProperty* hidProperty(std::string_view member) {
    static constexpr HidProperty table[] = {
        {"path", "string", true},
        {"access", "string", true},
        {"queuereports", "long", true},
        {"isopen", "boolean", false},
        {"connected", "boolean", false},
        {"error", "long", false},
        {"available", "long", false},
        {"pending", "long", false},
        {"inputreportlength", "long", false},
        {"outputreportlength", "long", false},
        {"featurereportlength", "long", false},
    };
    for (const auto& entry : table) if (member == entry.name) return &entry;
    return nullptr;
}

const HidSignature* hidSignature(std::string_view member) {
    static constexpr HidSignature table[] = {
        {"open", "void", 0, 3},
        {"close", "void", 0, 0},
        {"read", "long", 1, 2},
        {"write", "long", 1, 2},
        {"getfeature", "long", 1, 2},
        {"setfeature", "long", 1, 2},
        {"devices", "string()", 0, 2},
        {"name", "string", 1, 1},
        {"manufacturer", "string", 1, 1},
        {"serialnumber", "string", 1, 1},
        {"vid", "long", 1, 1},
        {"pid", "long", 1, 1},
        {"usagepage", "long", 1, 1},
        {"usage", "long", 1, 1},
    };
    for (const auto& entry : table) if (member == entry.name) return &entry;
    return nullptr;
}

bool hidMember(const std::string& name, const Program& p, const Routine* scope, std::string& owner, std::string& member) {
    const auto dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    owner = name.substr(0, dot);
    member = name.substr(dot + 1);
    return owner == "hid" || detail::symbolType(p, scope, owner) == "hid";
}

void validateHidFilter(int64_t vid, int64_t pid, Location at) {
    if (vid < -1 || vid > 65535 || pid < -1 || pid > 65535)
        throw Error(at, "Filtro HID requer VID/PID de 0 a 65535, ou -1 para qualquer valor.");
}

bool matchesHidFilter(const HidDeviceInfo& device, int64_t vid, int64_t pid) {
    return (vid == -1 || device.vid == vid) && (pid == -1 || device.pid == pid);
}

void validateHidConfig(HidConfig& config, Location at) {
    config.access = lower(config.access);
    if (config.path.empty() || config.path.find('\0') != std::string::npos)
        throw Error(at, "HID.Open requer caminho nao vazio e sem NUL.");
    if (config.access != "read" && config.access != "write" && config.access != "readwrite" && config.access != "metadata")
        throw Error(at, "Acesso HID: Read, Write, ReadWrite ou Metadata.");
    if (config.queueReports < 1 || config.queueReports > 4096)
        throw Error(at, "Fila HID requer de 1 a 4096 relatorios.");
}

HidObject::HidObject(StringCode code) : code_(code) {
    config_.access = "ReadWrite";
    config_.queueReports = 64;
}

void HidObject::requireClosed(std::string_view member, Location at) const {
    if (connection_) throw Error(at, "Feche a conexao HID antes de alterar " + std::string(member) + ".", ErrorCode::InvalidArgument);
}

HidConnection& HidObject::requireOpen(Location at) {
    if (!connection_) throw Error(at, "Conexao HID fechada.", ErrorCode::BadHandle);
    return *connection_;
}

void HidObject::closeQuietly() noexcept {
    if (connection_) {
        connection_->close();
        connection_.reset();
    }
}

Value HidObject::get(std::string_view member, Location at) const {
    if (member == "path") return encodeString(config_.path, code_, at);
    if (member == "access") return encodeString(config_.access, code_, at);
    if (member == "queuereports") return config_.queueReports;
    if (member == "isopen") return bool(connection_);
    if (member == "connected") return connection_ ? connection_->connected() : false;
    if (member == "error") return connection_ ? int64_t(connection_->error()) : int64_t(0);
    if (member == "available") return connection_ ? int64_t(deviceLinkIo(*connection_,size_t(0),[&]{return connection_->available(at);})) : int64_t(0);
    if (member == "pending") return connection_ ? int64_t(deviceLinkIo(*connection_,size_t(0),[&]{return connection_->pending(at);})) : int64_t(0);
    if (member == "inputreportlength") return connection_ ? int64_t(connection_->reports().inputBytes) : int64_t(0);
    if (member == "outputreportlength") return connection_ ? int64_t(connection_->reports().outputBytes) : int64_t(0);
    if (member == "featurereportlength") return connection_ ? int64_t(connection_->reports().featureBytes) : int64_t(0);
    throw Error(at, "Propriedade HID desconhecida.");
}

Value HidObject::snapshotProperty(std::string_view member) const noexcept {
    try {
        if (member == "path") return encodeString(config_.path, code_, {});
        if (member == "access") return encodeString(config_.access, code_, {});
        if (member == "queuereports") return config_.queueReports;
        if (member == "isopen") return bool(connection_);
        if (member == "connected") return connection_ ? connection_->connected() : false;
        if (member == "error") return connection_ ? int64_t(connection_->error()) : int64_t(0);
        if (member == "available") return connection_ ? int64_t(connection_->available({})) : int64_t(0);
        if (member == "pending") return connection_ ? int64_t(connection_->pending({})) : int64_t(0);
        if (member == "inputreportlength") return connection_ ? int64_t(connection_->reports().inputBytes) : int64_t(0);
        if (member == "outputreportlength") return connection_ ? int64_t(connection_->reports().outputBytes) : int64_t(0);
        if (member == "featurereportlength") return connection_ ? int64_t(connection_->reports().featureBytes) : int64_t(0);
    } catch (...) {
        if (member == "path" || member == "access") return StringValue::bytes("", code_);
        if (member == "isopen" || member == "connected") return false;
        return int64_t(0);
    }
    return int64_t(0);
}

void HidObject::set(std::string_view member, const Value& value, Location at) {
    if (member == "path") {
        requireClosed(member, at);
        auto next = requireHidString(value, code_, at);
        if (next.find('\0') != std::string::npos) throw Error(at, "HID.Path nao aceita caractere NUL.");
        config_.path = std::move(next);
        return;
    }
    if (member == "access") {
        requireClosed(member, at);
        config_.access = canonicalAccess(requireHidString(value, code_, at), at);
        return;
    }
    if (member == "queuereports") {
        requireClosed(member, at);
        const auto count = requireHidInteger(value, at);
        if (count < 1 || count > 4096) throw Error(at, "Fila HID requer de 1 a 4096 relatorios.");
        config_.queueReports = count;
        return;
    }
    throw Error(at, "Propriedade HID somente leitura.");
}

void HidObject::open(HidConfig candidate, const HidServices& services, size_t activeOpenCount, Location at) {
    if (connection_) throw Error(at, "Conexao HID ja esta aberta.", ErrorCode::InvalidArgument);
    candidate.access = canonicalAccess(candidate.access, at);
    HidConfig normalized = candidate;
    validateHidConfig(normalized, at);
    if (!services.open) throw Error(at, "Abertura HID indisponivel neste backend.", ErrorCode::Uninitialized);
    if (activeOpenCount >= MaxHidHandles)
        throw Error(at, "Limite de 16 conexoes HID simultaneas excedido.", ErrorCode::ResourceLimit);
    auto opened = services.open(normalized, at);
    if (!opened) throw Error(at, "Backend HID retornou conexao invalida.", ErrorCode::Internal);
    const auto& reports = opened->reports();
    if (reports.inputBytes > 65535 || reports.outputBytes > 65535 || reports.featureBytes > 65535) {
        opened->close();
        throw Error(at, "Tamanho HID excede o limite de 65535 bytes.", ErrorCode::Internal);
    }
    if (((normalized.access == "read" || normalized.access == "readwrite") && reports.inputBytes > MaxHidQueueBytes / size_t(normalized.queueReports)) ||
        ((normalized.access == "write" || normalized.access == "readwrite") && reports.outputBytes > MaxHidQueueBytes / size_t(normalized.queueReports))) {
        opened->close();
        throw Error(at, "Capacidade de fila HID excede 4 MiB por direcao.");
    }
    config_ = std::move(candidate);
    connection_ = std::move(opened);
}

void HidObject::close() noexcept {
    closeQuietly();
}

int64_t HidObject::transfer(std::string_view kind, const ArrayBuffer& buffer, int64_t offset, Location at) {
    auto& conn = requireOpen(at);
    const auto& reports = conn.reports();
    if (buffer.type != "byte") throw Error(at, "Transferencia HID requer array Byte.", ErrorCode::TypeMismatch);
    const bool feature = kind == "getfeature" || kind == "setfeature";
    const size_t bytes = feature ? reports.featureBytes : kind == "read" ? reports.inputBytes : reports.outputBytes;
    if (!bytes) throw Error(at, "Colecao nao oferece este tipo de relatorio HID.");
    if (offset < 0 || uint64_t(offset) > buffer.size() || bytes > buffer.size() - size_t(offset))
        throw Error(at, "Buffer Byte insuficiente para um relatorio HID inteiro.", ErrorCode::Subscript);
    auto* data = const_cast<ArrayBuffer&>(buffer).data() + size_t(offset);
    if (feature) {
        if (!reports.featureIds.empty() && std::find(reports.featureIds.begin(), reports.featureIds.end(), data[0]) == reports.featureIds.end())
            throw Error(at, "Report ID HID Feature nao declarado pelo dispositivo.");
        return int64_t(deviceLinkIo(conn,size_t(0),[&]{return kind == "getfeature" ? conn.getFeature(data, bytes, at) : conn.setFeature(data, bytes, at);}));
    }
    if (kind == "read") return int64_t(deviceLinkIo(conn,size_t(0),[&]{return conn.read(data, bytes, at);}));
    if (!reports.outputIds.empty() && std::find(reports.outputIds.begin(), reports.outputIds.end(), data[0]) == reports.outputIds.end())
        throw Error(at, "Report ID HID de saida nao declarado pelo dispositivo.");
    return int64_t(deviceLinkIo(conn,size_t(0),[&]{return conn.write(data, bytes, at);}));
}
}
