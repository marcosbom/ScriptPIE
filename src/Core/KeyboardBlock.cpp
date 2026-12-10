#include "KeyboardBlock.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <map>

namespace pie {
namespace {

struct KeyEntry {
    const char* canonical;
    uint8_t vk;
};

const std::map<std::string, KeyEntry>& keyCatalog() {
    static const auto table = [] {
        std::map<std::string, KeyEntry> m;
        auto add = [&](const char* canonical, uint8_t vk) {
            m.emplace(lower(canonical), KeyEntry{canonical, vk});
        };
        add("Space", 0x20);
        add("Enter", 0x0D);
        add("Escape", 0x1B);
        add("Tab", 0x09);
        add("Backspace", 0x08);
        add("Left", 0x25);
        add("Up", 0x26);
        add("Right", 0x27);
        add("Down", 0x28);
        add("Insert", 0x2D);
        add("Delete", 0x2E);
        add("Home", 0x24);
        add("End", 0x23);
        add("PageUp", 0x21);
        add("PageDown", 0x22);
        add("LeftShift", 0xA0);
        add("RightShift", 0xA1);
        add("LeftCtrl", 0xA2);
        add("RightCtrl", 0xA3);
        add("LeftAlt", 0xA4);
        add("RightAlt", 0xA5);
        add("LeftWin", 0x5B);
        add("RightWin", 0x5C);
        add("CapsLock", 0x14);
        add("NumLock", 0x90);
        add("ScrollLock", 0x91);
        add("PrintScreen", 0x2C);
        add("Pause", 0x13);
        add("Minus", 0xBD);
        add("Equal", 0xBB);
        add("Comma", 0xBC);
        add("Period", 0xBE);
        add("Slash", 0xBF);
        add("Semicolon", 0xBA);
        add("Quote", 0xDE);
        add("LeftBracket", 0xDB);
        add("RightBracket", 0xDD);
        add("Backslash", 0xDC);
        add("Grave", 0xC0);
        add("NumpadAdd", 0x6B);
        add("NumpadSubtract", 0x6D);
        add("NumpadMultiply", 0x6A);
        add("NumpadDivide", 0x6F);
        add("NumpadDecimal", 0x6E);

        static constexpr const char* letters[26] = {
            "A","B","C","D","E","F","G","H","I","J","K","L","M",
            "N","O","P","Q","R","S","T","U","V","W","X","Y","Z"
        };
        for (int i = 0; i < 26; ++i) add(letters[i], uint8_t('A' + i));

        static constexpr const char* digits[10] = {"0","1","2","3","4","5","6","7","8","9"};
        static constexpr const char* numpads[10] = {
            "Numpad0","Numpad1","Numpad2","Numpad3","Numpad4",
            "Numpad5","Numpad6","Numpad7","Numpad8","Numpad9"
        };
        for (int i = 0; i < 10; ++i) {
            add(digits[i], uint8_t('0' + i));
            add(numpads[i], uint8_t(0x60 + i));
        }

        static constexpr const char* fkeys[24] = {
            "F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12",
            "F13","F14","F15","F16","F17","F18","F19","F20","F21","F22","F23","F24"
        };
        for (int i = 0; i < 24; ++i) add(fkeys[i], uint8_t(0x70 + i));

        return m;
    }();
    return table;
}

const std::array<const char*, 256>& vkToCanonical() {
    static const auto table = [] {
        std::array<const char*, 256> arr{};
        for (const auto& [k, entry] : keyCatalog()) {
            if (!arr[entry.vk]) arr[entry.vk] = entry.canonical;
        }
        return arr;
    }();
    return table;
}

bool isSeparator(char ch) {
    return ch == ',' || ch == ';' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool resolveToken(const std::string& tokenLower, std::vector<uint8_t>& outVks) {
    if (tokenLower == "shift") {
        outVks.push_back(0xA0);
        outVks.push_back(0xA1);
        return true;
    }
    if (tokenLower == "ctrl") {
        outVks.push_back(0xA2);
        outVks.push_back(0xA3);
        return true;
    }
    if (tokenLower == "alt") {
        outVks.push_back(0xA4);
        outVks.push_back(0xA5);
        return true;
    }
    const auto& cat = keyCatalog();
    auto it = cat.find(tokenLower);
    if (it == cat.end()) return false;
    outVks.push_back(it->second.vk);
    return true;
}

} // namespace

const KeyboardBlockSignature* keyboardBlockSignature(std::string_view name) {
    static const KeyboardBlockSignature blockSig{"void", "s"};
    static const KeyboardBlockSignature allSig{"void", ""};
    static const KeyboardBlockSignature querySig{"boolean", "s"};
    if (name == "keyboard.block" || name == "keyboard.unblock") return &blockSig;
    if (name == "keyboard.blockall" || name == "keyboard.unblockall") return &allSig;
    if (name == "keyboard.isblocked") return &querySig;
    return nullptr;
}

const KeyboardBlockPropertyInfo* keyboardBlockProperty(std::string_view name) {
    static const KeyboardBlockPropertyInfo blockedKeys{"string", false};
    if (name == "keyboard.blockedkeys") return &blockedKeys;
    return nullptr;
}

std::string keyboardBlockKeyName(uint8_t vk) {
    const char* name = vkToCanonical()[vk];
    return name ? std::string(name) : std::string();
}

bool keyboardBlockParseKeys(std::string_view input, std::vector<uint8_t>& outVks, std::string& errorMessage, bool forbidF12) {
    outVks.clear();
    errorMessage.clear();
    size_t i = 0;
    while (i < input.size()) {
        while (i < input.size() && isSeparator(input[i])) ++i;
        if (i >= input.size()) break;
        const size_t start = i;
        while (i < input.size() && !isSeparator(input[i])) ++i;
        const std::string raw(input.substr(start, i - start));
        const std::string key = lower(raw);
        std::vector<uint8_t> resolved;
        if (!resolveToken(key, resolved)) {
            errorMessage = "Tecla desconhecida em Keyboard: " + raw;
            return false;
        }
        for (uint8_t vk : resolved) {
            if (forbidF12 && vk == KeyboardVkF12) {
                errorMessage = "F12 e reservada para parar a execucao e nao pode ser bloqueada.";
                return false;
            }
            outVks.push_back(vk);
        }
    }
    if (outVks.empty()) {
        errorMessage = "Informe ao menos uma tecla em Keyboard.";
        return false;
    }
    return true;
}

std::string KeyboardBlockState::blockedKeysString() const {
    if (blockAll) {
        std::vector<std::string> exceptions;
        for (int vk = 0; vk < 256; ++vk) {
            if (vk == KeyboardVkF12) continue;
            if (testBit(exceptBits, uint8_t(vk))) {
                auto name = keyboardBlockKeyName(uint8_t(vk));
                if (!name.empty()) exceptions.push_back(std::move(name));
            }
        }
        if (exceptions.empty()) return "*";
        std::sort(exceptions.begin(), exceptions.end());
        std::string out = "* (";
        for (size_t i = 0; i < exceptions.size(); ++i) {
            if (i > 0) out += ",";
            out += "-";
            out += exceptions[i];
        }
        out += ")";
        return out;
    }

    std::vector<std::string> names;
    for (int vk = 0; vk < 256; ++vk) {
        if (vk == KeyboardVkF12) continue;
        if (testBit(blockedBits, uint8_t(vk))) {
            auto name = keyboardBlockKeyName(uint8_t(vk));
            if (!name.empty()) names.push_back(std::move(name));
        }
    }
    std::sort(names.begin(), names.end());
    std::string out;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) out += ",";
        out += names[i];
    }
    return out;
}

Value Runtime::keyboardBlockGet(const std::string& name, Location at) const {
    if (name == "keyboard.blockedkeys") {
        const auto text = keyboardBlock_ ? keyboardBlock_->blockedKeysString() : std::string{};
        return encodeString(text, program_.stringCode, at);
    }
    throw Error(at, "Propriedade Keyboard desconhecida: " + name, ErrorCode::Internal);
}

Value Runtime::keyboardBlockCall(const std::string& name, const std::vector<Expression>& arguments, Location at) {
    if (worker_) throw Error(at, "Bloqueio de teclado pertence ao Loop Principal.");
    tick(at);
    if (!keyboardBlock_) keyboardBlock_ = std::make_shared<KeyboardBlockState>();

    if (name == "keyboard.blockall") {
        keyboardBlock_->blockAllKeys();
        keyboardBlockDirty_ = true;
        return int64_t(0);
    }
    if (name == "keyboard.unblockall") {
        keyboardBlock_->unblockAllKeys();
        keyboardBlockDirty_ = true;
        return int64_t(0);
    }

    const auto argVal = evaluate(arguments[0]);
    const auto text = stringToUtf8(std::get<StringValue>(detail::convert(argVal, "string", arguments[0]->at)), program_.stringCode, arguments[0]->at);

    if (name == "keyboard.block") {
        std::vector<uint8_t> vks;
        std::string err;
        if (!keyboardBlockParseKeys(text, vks, err, true)) {
            throw Error(at, err, ErrorCode::InvalidArgument);
        }
        for (uint8_t vk : vks) keyboardBlock_->blockVk(vk);
        keyboardBlockDirty_ = true;
        return int64_t(0);
    }
    if (name == "keyboard.unblock") {
        std::vector<uint8_t> vks;
        std::string err;
        if (!keyboardBlockParseKeys(text, vks, err, false)) {
            throw Error(at, err, ErrorCode::InvalidArgument);
        }
        for (uint8_t vk : vks) keyboardBlock_->unblockVk(vk);
        keyboardBlockDirty_ = true;
        return int64_t(0);
    }
    if (name == "keyboard.isblocked") {
        std::vector<uint8_t> vks;
        std::string err;
        if (!keyboardBlockParseKeys(text, vks, err, false) || vks.empty()) {
            throw Error(at, err.empty() ? "Keyboard.IsBlocked requer o nome de uma tecla." : err, ErrorCode::InvalidArgument);
        }
        for (uint8_t vk : vks) {
            if (!keyboardBlock_->isVkBlocked(vk)) return false;
        }
        return true;
    }

    throw Error(at, "Metodo Keyboard desconhecido: " + name, ErrorCode::Internal);
}

std::shared_ptr<KeyboardBlockState> Runtime::saveKeyboardBlock() const {
    if (!keyboardBlock_) return {};
    return std::make_shared<KeyboardBlockState>(*keyboardBlock_);
}

void Runtime::restoreKeyboardBlock(const std::shared_ptr<KeyboardBlockState>& saved, bool savedDirty) {
    if (!saved) {
        keyboardBlock_.reset();
        keyboardBlockDirty_ = savedDirty;
        return;
    }
    if (!keyboardBlock_) keyboardBlock_ = std::make_shared<KeyboardBlockState>();
    *keyboardBlock_ = *saved;
    keyboardBlockDirty_ = savedDirty;
}

void Runtime::extractKeyboardBlock() {
    if (!keyboardBlock_ || !keyboardBlockDirty_) return;
    pending_.keyboardBlock = std::make_shared<KeyboardBlockState>(*keyboardBlock_);
    keyboardBlockDirty_ = false;
}

void Runtime::publishKeyboardBlock(const CycleResult& result) {
    if (!result.keyboardBlock || !program_.keyboardBlockService) return;
    program_.keyboardBlockService->apply(*result.keyboardBlock);
}

void Runtime::closeKeyboardBlock() noexcept {
    if (auto svc = program_.keyboardBlockService) {
        try { svc->releaseAll(); } catch (...) {}
    }
    keyboardBlock_.reset();
    keyboardBlockDirty_ = false;
}

} // namespace pie
