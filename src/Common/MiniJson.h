#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pie::minijson {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string str;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }
    bool isBool() const { return type == Type::Bool; }

    const Value* get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }

    std::string getString(const std::string& key, const std::string& fallback = {}) const {
        if (const auto* v = get(key); v && v->isString()) return v->str;
        return fallback;
    }

    int64_t getInt(const std::string& key, int64_t fallback = 0) const {
        if (const auto* v = get(key); v && v->isNumber() && std::isfinite(v->number)) {
            return static_cast<int64_t>(v->number);
        }
        return fallback;
    }

    bool getBool(const std::string& key, bool fallback = false) const {
        if (const auto* v = get(key); v && v->isBool()) return v->boolean;
        return fallback;
    }
};

inline std::string escape(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static const char hex[] = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[(c >> 4) & 0xF];
                    out += hex[c & 0xF];
                } else {
                    out += static_cast<char>(c);
                }
                break;
        }
    }
    return out;
}

namespace detail {

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

struct Parser {
    std::string_view src;
    size_t pos = 0;
    std::string error;

    void skipWs() {
        while (pos < src.size() && (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n')) {
            ++pos;
        }
    }

    bool fail(const std::string& msg) {
        if (error.empty()) error = msg + " (byte " + std::to_string(pos + 1) + ")";
        return false;
    }

    bool parseHex4(uint32_t& out) {
        if (pos + 4 > src.size()) return fail("escape \\u truncado");
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = src[pos++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') out |= uint32_t(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') out |= uint32_t(10 + c - 'A');
            else return fail("hexadecimal invalido em \\u");
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (pos >= src.size() || src[pos] != '"') return fail("esperado '\"'");
        ++pos;
        out.clear();
        while (pos < src.size()) {
            const char c = src[pos++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return fail("caractere de controle em string JSON");
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos >= src.size()) return fail("escape truncado em string JSON");
            const char e = src[pos++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos + 2 <= src.size() && src[pos] == '\\' && src[pos + 1] == 'u') {
                            pos += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low)) return false;
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return fail("escape desconhecido em string JSON");
            }
        }
        return fail("string JSON nao fechada");
    }

    bool parseValue(Value& out, int depth = 0) {
        if (depth > 64) return fail("JSON aninhado demais");
        skipWs();
        if (pos >= src.size()) return fail("fim inesperado do JSON");
        const char c = src[pos];
        if (c == '{') {
            ++pos;
            out = Value{};
            out.type = Value::Type::Object;
            skipWs();
            if (pos < src.size() && src[pos] == '}') { ++pos; return true; }
            for (;;) {
                skipWs();
                std::string key;
                if (!parseString(key)) return false;
                skipWs();
                if (pos >= src.size() || src[pos] != ':') return fail("esperado ':'");
                ++pos;
                Value val;
                if (!parseValue(val, depth + 1)) return false;
                out.obj[std::move(key)] = std::move(val);
                skipWs();
                if (pos >= src.size()) return fail("objeto JSON nao fechado");
                if (src[pos] == '}') { ++pos; return true; }
                if (src[pos] != ',') return fail("esperado ',' ou '}'");
                ++pos;
            }
        }
        if (c == '[') {
            ++pos;
            out = Value{};
            out.type = Value::Type::Array;
            skipWs();
            if (pos < src.size() && src[pos] == ']') { ++pos; return true; }
            for (;;) {
                Value item;
                if (!parseValue(item, depth + 1)) return false;
                out.arr.push_back(std::move(item));
                skipWs();
                if (pos >= src.size()) return fail("array JSON nao fechado");
                if (src[pos] == ']') { ++pos; return true; }
                if (src[pos] != ',') return fail("esperado ',' ou ']'");
                ++pos;
            }
        }
        if (c == '"') {
            out = Value{};
            out.type = Value::Type::String;
            return parseString(out.str);
        }
        if (src.substr(pos, 4) == "true") {
            pos += 4;
            out = Value{};
            out.type = Value::Type::Bool;
            out.boolean = true;
            return true;
        }
        if (src.substr(pos, 5) == "false") {
            pos += 5;
            out = Value{};
            out.type = Value::Type::Bool;
            out.boolean = false;
            return true;
        }
        if (src.substr(pos, 4) == "null") {
            pos += 4;
            out = Value{};
            out.type = Value::Type::Null;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = pos;
            if (src[pos] == '-') ++pos;
            while (pos < src.size() && std::isdigit(static_cast<unsigned char>(src[pos]))) ++pos;
            if (pos < src.size() && src[pos] == '.') {
                ++pos;
                while (pos < src.size() && std::isdigit(static_cast<unsigned char>(src[pos]))) ++pos;
            }
            if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
                ++pos;
                if (pos < src.size() && (src[pos] == '+' || src[pos] == '-')) ++pos;
                while (pos < src.size() && std::isdigit(static_cast<unsigned char>(src[pos]))) ++pos;
            }
            std::string tok(src.substr(start, pos - start));
            char* endPtr = nullptr;
            const double val = std::strtod(tok.c_str(), &endPtr);
            if (!endPtr || *endPtr != '\0' || !std::isfinite(val)) return fail("numero JSON invalido");
            out = Value{};
            out.type = Value::Type::Number;
            out.number = val;
            return true;
        }
        return fail("token JSON inesperado");
    }
};

} // namespace detail

inline bool parse(std::string_view input, Value& out, std::string& error) {
    // Strip optional UTF-8 BOM
    if (input.size() >= 3 && static_cast<unsigned char>(input[0]) == 0xEF
        && static_cast<unsigned char>(input[1]) == 0xBB && static_cast<unsigned char>(input[2]) == 0xBF) {
        input.remove_prefix(3);
    }
    detail::Parser p{input, 0, {}};
    if (!p.parseValue(out, 0)) {
        error = p.error;
        return false;
    }
    p.skipWs();
    if (p.pos != input.size()) {
        error = "conteudo extra apos raiz JSON";
        return false;
    }
    return true;
}

} // namespace pie::minijson
