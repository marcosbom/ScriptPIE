#pragma once
#include "Script.h"
#include <string_view>

namespace pie {
constexpr size_t MaxHidHandles = 16, MaxHidQueueBytes = 4 * 1024 * 1024;

struct HidProperty {
    const char* name;
    const char* type;
    bool writable;
};
struct HidSignature {
    std::string_view name;
    std::string_view result;
    size_t minimum;
    size_t maximum;
};

const HidProperty* hidProperty(std::string_view member);
const HidSignature* hidSignature(std::string_view member);
bool hidMember(const std::string& name, const Program& program, const Routine* scope, std::string& owner, std::string& member);

void validateHidConfig(HidConfig& config, Location at);
void validateHidFilter(int64_t vid, int64_t pid, Location at);
bool matchesHidFilter(const HidDeviceInfo& device, int64_t vid, int64_t pid);

class HidObject {
    const StringCode code_;
    HidConfig config_;
    std::shared_ptr<HidConnection> connection_;

    void requireClosed(std::string_view member, Location at) const;
    HidConnection& requireOpen(Location at);
public:
    explicit HidObject(StringCode code);
    ~HidObject() { closeQuietly(); }

    const HidConfig& config() const noexcept { return config_; }
    bool isOpen() const noexcept { return bool(connection_); }
    void closeQuietly() noexcept;

    Value get(std::string_view member, Location at) const;
    Value snapshotProperty(std::string_view member) const noexcept;
    void set(std::string_view member, const Value& value, Location at);

    void open(HidConfig candidate, const HidServices& services, size_t activeOpenCount, Location at);
    void close() noexcept;
    int64_t transfer(std::string_view kind, const ArrayBuffer& buffer, int64_t offset, Location at);
};
}
