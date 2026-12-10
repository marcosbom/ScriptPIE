#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#define SPX_EXPORT extern "C" __declspec(dllexport)
#else
#define SPX_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {
using PulseFn = int32_t(*)(void*);
thread_local int32_t tlsErrorCode = 0;
thread_local std::string tlsErrorMessage;
thread_local PulseFn tlsPulse = nullptr;
thread_local void* tlsPulseContext = nullptr;

struct Failure { int32_t code; std::string message; };
inline void clearError() noexcept { tlsErrorCode = 0; tlsErrorMessage.clear(); }
inline void pulse() {
    if (!tlsPulse) return;
    const int32_t code = tlsPulse(tlsPulseContext);
    if (code != 0) throw Failure{code, code == 1001 ? "Limite de instrucoes/tempo do ciclo excedido." : "Execucao interrompida."};
}
template<class R, class F> R guard(R fallback, F&& op) noexcept {
    clearError();
    try { return op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; return fallback; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria Regex insuficiente."; return fallback; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no Regex."; return fallback; }
}
template<class F> void guardVoid(F&& op) noexcept {
    clearError();
    try { op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria Regex insuficiente."; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no Regex."; }
}

struct Work {
    size_t steps = 0;
    Work() { pulse(); }
    void step() { if ((++steps & 63) == 0) pulse(); }
};

uint16_t folded(uint16_t c, bool ignoreCase) {
    return ignoreCase && c >= 'A' && c <= 'Z' ? uint16_t(c + 32) : c;
}
bool isDigit(uint16_t c) { return c >= '0' && c <= '9'; }

[[noreturn]] void invalidPattern(size_t offset, const char* description) {
    throw Failure{5, std::string("Padrao Voodoo invalido na unidade ") + std::to_string(offset + 1) + ": " + description};
}

struct Token {
    enum Kind { Literal, Any, Digit, Class, Star, End } kind = Literal;
    uint16_t value = 0;
    bool inverted = false;
    size_t minimum = 1, maximum = 1;
    std::vector<std::pair<uint16_t, uint16_t>> ranges;
};
struct Alternative {
    bool begin = false;
    std::vector<Token> tokens;
};
struct PatternMatch {
    size_t index = 0, length = 0;
    bool success = false;
};

size_t parseDecimal(const std::u16string& source, size_t& i, Work& work) {
    size_t out = 0, start = i;
    while (i < source.size() && isDigit(source[i])) {
        work.step();
        const auto n = size_t(source[i] - '0');
        if (out > (size_t(UINT32_MAX) - n) / 10) invalidPattern(i, "repeticao excede 32 bits");
        out = out * 10 + n;
        ++i;
    }
    if (i == start) invalidPattern(i, "esperada quantidade inteira positiva");
    return out;
}

void parseRepetition(Token& token, const std::u16string& source, size_t& i, Work& work) {
    if (i == source.size()) return;
    if (source[i] == '+') { token.maximum = std::numeric_limits<size_t>::max(); ++i; return; }
    if (source[i] != '{') return;
    const auto first = i++;
    token.minimum = parseDecimal(source, i, work);
    token.maximum = token.minimum;
    if (i < source.size() && source[i] == ',') {
        ++i;
        token.maximum = i < source.size() && source[i] == '}' ? std::numeric_limits<size_t>::max() : parseDecimal(source, i, work);
    }
    if (i == source.size() || source[i] != '}') invalidPattern(first, "quantificador sem fechamento }");
    ++i;
    if (!token.minimum || token.minimum > token.maximum) invalidPattern(first, "use {m}, {m,n} ou {m,} com 1 <= m <= n");
}

bool accepts(const Token& token, uint16_t unit, bool ignoreCase, Work& work) {
    if (token.kind == Token::Any) return true;
    if (token.kind == Token::Digit) return isDigit(unit);
    const auto c = folded(unit, ignoreCase);
    if (token.kind == Token::Literal) return c == folded(token.value, ignoreCase);
    bool matched = false;
    for (const auto& range : token.ranges) {
        work.step();
        const auto first = folded(range.first, ignoreCase), last = folded(range.second, ignoreCase);
        if (c >= first && c <= last) { matched = true; break; }
    }
    return token.inverted ? !matched : matched;
}

bool matchAt(const std::u16string& text, const Alternative& alternative, size_t first, bool full, bool ignoreCase, size_t& end, Work& work) {
    if (alternative.begin && first != 0) return false;
    size_t s = first, p = 0, star = std::numeric_limits<size_t>::max(), retry = first;
    auto backtrack = [&] {
        if (star == std::numeric_limits<size_t>::max() || retry >= text.size()) return false;
        s = ++retry;
        p = star + 1;
        return true;
    };
    for (;;) {
        work.step();
        if (p == alternative.tokens.size()) {
            if (!full || s == text.size()) { end = s; return true; }
            if (backtrack()) continue;
            return false;
        }
        const auto& token = alternative.tokens[p];
        if (token.kind == Token::Star) {
            if (p + 1 == alternative.tokens.size()) { end = text.size(); return true; }
            star = p++;
            retry = s;
            continue;
        }
        if (token.kind == Token::End) {
            if (s == text.size()) { ++p; continue; }
            if (backtrack()) continue;
            return false;
        }
        size_t next = s, count = 0;
        if (token.kind == Token::Digit && next < text.size() && text[next] == '-' && next + 1 < text.size() && isDigit(text[next + 1])) ++next;
        while (next < text.size() && count < token.maximum && accepts(token, text[next], ignoreCase, work)) {
            ++next;
            ++count;
            work.step();
        }
        if (count < token.minimum) { if (backtrack()) continue; return false; }
        s = next;
        ++p;
    }
}

struct Plan {
    bool empty = false;
    std::vector<Alternative> alternatives;
};

std::shared_ptr<const Plan> compilePattern(const std::u16string& source) {
    Work work;
    auto plan = std::make_shared<Plan>();
    plan->empty = source.empty();
    plan->alternatives.emplace_back();
    size_t i = 0;
    while (i < source.size()) {
        work.step();
        auto& alternative = plan->alternatives.back();
        const uint16_t c = source[i];
        if (c == '|') { plan->alternatives.emplace_back(); ++i; continue; }
        if (c == '^' && alternative.tokens.empty() && !alternative.begin) { alternative.begin = true; ++i; continue; }
        Token token;
        if (c == '*') {
            token.kind = Token::Star;
            ++i;
            if (!alternative.tokens.empty() && alternative.tokens.back().kind == Token::Star) continue;
        } else if (c == '?') {
            token.kind = Token::Any;
            ++i;
        } else if (c == '$' && (i + 1 == source.size() || source[i + 1] == '|')) {
            token.kind = Token::End;
            ++i;
        } else if (c == '[') {
            token.kind = Token::Class;
            const auto start = i++;
            if (i < source.size() && (source[i] == '^' || source[i] == '!') && i + 1 < source.size() && source[i + 1] != ']') {
                token.inverted = true;
                ++i;
            }
            if (i < source.size() && (source[i] == ']' || source[i] == '[')) {
                const uint16_t literal = source[i++];
                token.ranges.push_back({literal, literal});
            }
            while (i < source.size() && source[i] != ']') {
                work.step();
                const uint16_t first = source[i++];
                if (i + 1 < source.size() && source[i] == '-' && source[i + 1] != ']') {
                    const uint16_t last = source[i + 1];
                    if (first > last) invalidPattern(i, "intervalo de classe invertido");
                    token.ranges.push_back({first, last});
                    i += 2;
                } else {
                    token.ranges.push_back({first, first});
                }
            }
            if (i == source.size() || token.ranges.empty()) invalidPattern(start, "classe sem fechamento ] ou sem elementos");
            ++i;
            parseRepetition(token, source, i, work);
        } else {
            token.kind = c == '#' ? Token::Digit : Token::Literal;
            token.value = c;
            ++i;
            parseRepetition(token, source, i, work);
        }
        alternative.tokens.push_back(std::move(token));
    }
    return plan;
}

class RegexObject {
    struct Cache {
        std::u16string source;
        std::shared_ptr<const Plan> plan;
    };
    std::u16string text_;
    std::u16string valueBuffer_;
    bool ignoreCase_ = false;
    size_t cursor_ = 0;
    bool exhausted_ = false;
    PatternMatch result_;
    Cache matchCache_, searchCache_;

    Cache prepared(const Cache& cache, const std::u16string& pattern) const {
        if (cache.plan && cache.source == pattern) return cache;
        return {pattern, compilePattern(pattern)};
    }
    void refreshValue() {
        if (!result_.success) valueBuffer_.clear();
        else valueBuffer_.assign(text_, result_.index, result_.length);
    }
public:
    void reset() noexcept { cursor_ = 0; exhausted_ = false; result_ = {}; valueBuffer_.clear(); }
    const char16_t* text() const noexcept { return text_.c_str(); }
    void setText(const char16_t* raw) { text_ = raw ? std::u16string(raw) : std::u16string(); reset(); }
    bool ignoreCase() const noexcept { return ignoreCase_; }
    void setIgnoreCase(bool flag) noexcept { if (ignoreCase_ != flag) { ignoreCase_ = flag; reset(); } }
    int64_t index() const noexcept { return result_.success ? int64_t(result_.index + 1) : 0; }
    int64_t length() const noexcept { return result_.success ? int64_t(result_.length) : 0; }
    bool success() const noexcept { return result_.success; }
    const char16_t* value() const noexcept { return valueBuffer_.c_str(); }

    bool matches(const char16_t* rawPattern) {
        const std::u16string pattern = rawPattern ? std::u16string(rawPattern) : std::u16string();
        auto candidate = prepared(matchCache_, pattern);
        Work work;
        PatternMatch found{};
        size_t end = 0;
        for (const auto& alt : candidate.plan->alternatives) {
            if (matchAt(text_, alt, 0, true, ignoreCase_, end, work)) { found = {0, end, true}; break; }
        }
        matchCache_ = std::move(candidate);
        result_ = found;
        refreshValue();
        return result_.success;
    }

    bool search(const char16_t* rawPattern) {
        pulse();
        const std::u16string pattern = rawPattern ? std::u16string(rawPattern) : std::u16string();
        const bool same = searchCache_.plan && searchCache_.source == pattern;
        if (same && exhausted_) { result_ = {}; refreshValue(); return false; }
        auto candidate = prepared(searchCache_, pattern);
        Work work;
        PatternMatch found{};
        const size_t start = same ? cursor_ : 0;
        if (!candidate.plan->empty && start <= text_.size()) {
            for (size_t first = start; first <= text_.size(); ++first) {
                work.step();
                size_t end = first;
                bool hit = false;
                for (const auto& alt : candidate.plan->alternatives) {
                    if (matchAt(text_, alt, first, false, ignoreCase_, end, work)) { found = {first, end - first, true}; hit = true; break; }
                }
                if (hit) break;
            }
        }
        size_t next = 0;
        bool ended = false;
        if (!found.success) ended = true;
        else if (found.length) next = found.index + found.length;
        else if (found.index < text_.size()) next = found.index + 1;
        else ended = true;
        searchCache_ = std::move(candidate);
        result_ = found;
        cursor_ = next;
        exhausted_ = ended;
        refreshValue();
        return result_.success;
    }
};

RegexObject& asRegex(int64_t h) {
    if (!h) throw Failure{91, "Instancia Regex nao inicializada."};
    return *reinterpret_cast<RegexObject*>(static_cast<uintptr_t>(h));
}
} // namespace

SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {
    const int32_t code = tlsErrorCode;
    if (message) *message = code ? tlsErrorMessage.c_str() : nullptr;
    tlsErrorCode = 0;
    return code;
}
SPX_EXPORT void spx_set_pulse(PulseFn fn, void* context) noexcept {
    tlsPulse = fn;
    tlsPulseContext = context;
}

SPX_EXPORT int64_t regex_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new RegexObject())); });
}
SPX_EXPORT void regex_destroy(int64_t h) noexcept {
    clearError();
    delete reinterpret_cast<RegexObject*>(static_cast<uintptr_t>(h));
}
SPX_EXPORT void regex_reset(int64_t h) noexcept { guardVoid([&] { asRegex(h).reset(); }); }
SPX_EXPORT const char16_t* regex_get_text(int64_t h) noexcept { return guard<const char16_t*>(u"", [&] { return asRegex(h).text(); }); }
SPX_EXPORT void regex_set_text(int64_t h, const char16_t* v) noexcept { guardVoid([&] { asRegex(h).setText(v); }); }
SPX_EXPORT uint8_t regex_get_ignorecase(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asRegex(h).ignoreCase() ? 1 : 0; }); }
SPX_EXPORT void regex_set_ignorecase(int64_t h, uint8_t v) noexcept { guardVoid([&] { asRegex(h).setIgnoreCase(v != 0); }); }
SPX_EXPORT int64_t regex_get_index(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asRegex(h).index(); }); }
SPX_EXPORT int64_t regex_get_length(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asRegex(h).length(); }); }
SPX_EXPORT const char16_t* regex_get_value(int64_t h) noexcept { return guard<const char16_t*>(u"", [&] { return asRegex(h).value(); }); }
SPX_EXPORT uint8_t regex_get_success(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asRegex(h).success() ? 1 : 0; }); }
SPX_EXPORT uint8_t regex_matches(int64_t h, const char16_t* p) noexcept { return guard<uint8_t>(0, [&] { return asRegex(h).matches(p) ? 1 : 0; }); }
SPX_EXPORT uint8_t regex_search(int64_t h, const char16_t* p) noexcept { return guard<uint8_t>(0, [&] { return asRegex(h).search(p) ? 1 : 0; }); }
