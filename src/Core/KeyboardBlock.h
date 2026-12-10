#pragma once
#include "Script.h"
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pie {

constexpr uint8_t KeyboardVkF12 = 0x7B;

struct KeyboardBlockSignature {
    const char* result;
    const char* args; // "" or "s"
};

struct KeyboardBlockPropertyInfo {
    const char* type;
    bool writable;
};

struct KeyboardBlockState {
    bool blockAll = false;
    std::array<uint64_t, 4> blockedBits{};
    std::array<uint64_t, 4> exceptBits{};

    static bool testBit(const std::array<uint64_t, 4>& bits, uint8_t vk) noexcept {
        return (bits[vk >> 6] & (uint64_t(1) << (vk & 63))) != 0;
    }
    static void setBit(std::array<uint64_t, 4>& bits, uint8_t vk) noexcept {
        bits[vk >> 6] |= (uint64_t(1) << (vk & 63));
    }
    static void clearBit(std::array<uint64_t, 4>& bits, uint8_t vk) noexcept {
        bits[vk >> 6] &= ~(uint64_t(1) << (vk & 63));
    }

    bool active() const noexcept {
        if (blockAll) return true;
        for (uint64_t w : blockedBits) {
            if (w != 0) return true;
        }
        return false;
    }

    bool isVkBlocked(uint8_t vk) const noexcept {
        if (vk == KeyboardVkF12) return false;
        if (blockAll) return !testBit(exceptBits, vk);
        return testBit(blockedBits, vk);
    }

    void blockVk(uint8_t vk) noexcept {
        if (vk == KeyboardVkF12) return;
        setBit(blockedBits, vk);
        clearBit(exceptBits, vk);
    }

    void unblockVk(uint8_t vk) noexcept {
        clearBit(blockedBits, vk);
        if (blockAll && vk != KeyboardVkF12) setBit(exceptBits, vk);
    }

    void blockAllKeys() noexcept {
        blockAll = true;
        blockedBits = {};
        exceptBits = {};
    }

    void unblockAllKeys() noexcept {
        blockAll = false;
        blockedBits = {};
        exceptBits = {};
    }

    bool operator==(const KeyboardBlockState& o) const noexcept {
        return blockAll == o.blockAll && blockedBits == o.blockedBits && exceptBits == o.exceptBits;
    }
    bool operator!=(const KeyboardBlockState& o) const noexcept { return !(*this == o); }

    std::string blockedKeysString() const;
};

class KeyboardBlockService {
public:
    virtual ~KeyboardBlockService() = default;
    virtual void apply(const KeyboardBlockState& state) noexcept = 0;
    virtual void setExecutionPaused(bool paused) noexcept = 0;
    virtual void releaseAll() noexcept = 0;
};

const KeyboardBlockSignature* keyboardBlockSignature(std::string_view name);
const KeyboardBlockPropertyInfo* keyboardBlockProperty(std::string_view name);
bool keyboardBlockParseKeys(std::string_view input, std::vector<uint8_t>& outVks, std::string& errorMessage, bool forbidF12);
std::string keyboardBlockKeyName(uint8_t vk);

} // namespace pie
