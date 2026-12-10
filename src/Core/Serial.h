#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
constexpr size_t SerialBufferCapacity = 65536, MaxSerialHandles = 16;

struct SerialProperty {
    const char* name;
    const char* type;
    bool writable;
};
struct SerialSignature {
    std::string_view name;
    std::string_view result;
    size_t minimum;
    size_t maximum;
};

const SerialProperty* serialProperty(std::string_view member);
const SerialSignature* serialSignature(std::string_view member);
bool serialMember(const std::string& name, const Program& program, const Routine* scope, std::string& owner, std::string& member);
void validateSerialConfig(SerialConfig& config, Location at);

class SerialObject {
    const StringCode code_;
    SerialConfig config_;
    std::shared_ptr<SerialPort> port_;

    void requireClosed(std::string_view member, Location at) const;
    SerialPort& requireOpen(Location at);
public:
    explicit SerialObject(StringCode code);
    ~SerialObject() { closeQuietly(); }

    const SerialConfig& config() const noexcept { return config_; }
    bool isOpen() const noexcept { return bool(port_); }
    void closeQuietly() noexcept;

    Value get(std::string_view member, Location at) const;
    Value snapshotProperty(std::string_view member) const noexcept;
    void set(std::string_view member, const Value& value, Location at);

    void open(SerialConfig candidate, const SerialServices& services, size_t activeOpenCount, Location at);
    void close() noexcept;
    int64_t read(uint8_t* destination, size_t count, Location at);
    int64_t write(const uint8_t* source, size_t count, Location at);
    StringValue readText(int64_t maxBytes, Location at);
};
}
