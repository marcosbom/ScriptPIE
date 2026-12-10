#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define SPX_EXPORT extern "C" __declspec(dllexport)

namespace {
namespace fs = std::filesystem;

constexpr size_t MaxIniProfileBytes = 1024 * 1024;
constexpr size_t MaxArrayElements = 16384;
constexpr size_t MaxLiveProfiles = 64;

enum class SpxErr : int32_t {
    None = 0,
    InvalidArgument = 5,
    Overflow = 6,
    TypeMismatch = 13,
    StringLimit = 14,
    BadHandle = 52,
    DeviceIo = 57,
    Cancelled = 1002,
    ResourceLimit = 1003,
    Encoding = 1005
};

struct ProfileError : std::runtime_error {
    SpxErr code;
    ProfileError(SpxErr c, const std::string& msg) : std::runtime_error(msg), code(c) {}
};

using SpxPulseCb = int32_t (*)(void*);

thread_local int32_t g_lastErrCode = 0;
thread_local std::string g_lastErrMsg;
thread_local SpxPulseCb g_pulseCb = nullptr;
thread_local void* g_pulseCtx = nullptr;
thread_local std::string g_returnString;
thread_local std::vector<std::string> g_returnArrayStrings;
thread_local std::vector<const char*> g_returnArrayPtrs;

void clearError() noexcept {
    g_lastErrCode = 0;
    g_lastErrMsg.clear();
}
void setError(SpxErr code, const std::string& msg) noexcept {
    g_lastErrCode = static_cast<int32_t>(code);
    g_lastErrMsg = msg;
}
void checkpoint() {
    if (g_pulseCb) {
        int32_t rc = g_pulseCb(g_pulseCtx);
        if (rc != 0) throw ProfileError(static_cast<SpxErr>(rc), "Execucao interrompida.");
    }
}

std::string_view trimSpaces(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

std::string asciiLower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// --- Windows-1252 <-> UTF-8 ---
constexpr uint16_t kCp1252Table[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
};

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(char(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

std::string cp1252ToUtf8(std::string_view src) {
    std::string out;
    out.reserve(src.size() + 16);
    for (unsigned char b : src) {
        if (b < 0x80) out.push_back(char(b));
        else if (b >= 0x80 && b <= 0x9F) appendUtf8(out, kCp1252Table[b - 0x80]);
        else appendUtf8(out, uint32_t(b));
    }
    return out;
}

std::string utf8ToCp1252(std::string_view src) {
    std::string out;
    out.reserve(src.size());
    size_t i = 0;
    while (i < src.size()) {
        unsigned char c = static_cast<unsigned char>(src[i]);
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            ++i;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= src.size() || (static_cast<unsigned char>(src[i + 1]) & 0xC0) != 0x80)
                throw ProfileError(SpxErr::Encoding, "Texto UTF-8 invalido para Profile.");
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(src[i + 1]) & 0x3F);
            if (cp < 0x80) throw ProfileError(SpxErr::Encoding, "Texto UTF-8 invalido para Profile.");
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= src.size() || (static_cast<unsigned char>(src[i + 1]) & 0xC0) != 0x80 ||
                (static_cast<unsigned char>(src[i + 2]) & 0xC0) != 0x80)
                throw ProfileError(SpxErr::Encoding, "Texto UTF-8 invalido para Profile.");
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(src[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(src[i + 2]) & 0x3F);
            if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))
                throw ProfileError(SpxErr::Encoding, "Texto UTF-8 invalido para Profile.");
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            throw ProfileError(SpxErr::Encoding, "Caractere nao representavel em CP1252.");
        } else {
            throw ProfileError(SpxErr::Encoding, "Texto UTF-8 invalido para Profile.");
        }

        if (cp <= 0x7F || (cp >= 0xA0 && cp <= 0xFF)) {
            out.push_back(char(cp));
        } else {
            int mapped = -1;
            for (int k = 0; k < 32; ++k) {
                if (kCp1252Table[k] == cp) {
                    // Reject undefined C1 slots 0x81,0x8D,0x8F,0x90,0x9D unless exact match
                    mapped = 0x80 + k;
                    break;
                }
            }
            if (mapped < 0) throw ProfileError(SpxErr::Encoding, "Caractere nao representavel em CP1252.");
            out.push_back(char(mapped));
        }
    }
    return out;
}

uint8_t foldCp1252(uint8_t value) {
    if ((value >= 'A' && value <= 'Z') || (value >= 0xC0 && value <= 0xD6) || (value >= 0xD8 && value <= 0xDE))
        return uint8_t(value + 32);
    if (value == 0x8A || value == 0x8C || value == 0x8E) return uint8_t(value + 16);
    return value == 0x9F ? 0xFF : value;
}

std::string foldedCp1252(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) out.push_back(char(foldCp1252(uint8_t(c))));
    return out;
}

bool equalName(std::string_view first, std::string_view second) {
    if (first.size() != second.size()) return false;
    return std::equal(first.begin(), first.end(), second.begin(),
                      [](char a, char b) { return foldCp1252(uint8_t(a)) == foldCp1252(uint8_t(b)); });
}

bool unsafeText(std::string_view text) {
    return text.find('\0') != std::string_view::npos || text.find_first_of("\r\n") != std::string_view::npos;
}

std::optional<std::string_view> headingOf(std::string_view line) {
    if (line.empty() || line.front() != '[') return {};
    const auto end = line.find(']', 1);
    if (end == std::string_view::npos) return {};
    const auto suffix = trimSpaces(line.substr(end + 1));
    if (!suffix.empty() && suffix.front() != ';' && suffix.front() != '#') return {};
    return trimSpaces(line.substr(1, end - 1));
}

// --- Windows absolute path validation & atomic I/O ---
bool isSeparator(char value) { return value == '/' || value == '\\'; }
bool isAsciiLetter(char value) { return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z'); }

bool isReservedWinName(std::string_view component) {
    auto name = asciiLower(std::string(component.substr(0, component.find('.'))));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name == "con" || name == "prn" || name == "aux" || name == "nul" || name == "conin$" || name == "conout$")
        return true;
    if (name.rfind("com", 0) == 0 || name.rfind("lpt", 0) == 0) {
        auto suffix = name.substr(3);
        return (suffix.size() == 1 && suffix[0] >= '1' && suffix[0] <= '9') ||
               suffix == u8"¹" || suffix == u8"²" || suffix == u8"³";
    }
    return false;
}

[[noreturn]] void ioError(std::string_view op, const std::error_code& ec = {}) {
    std::string msg = std::string(op) + ": operacao de arquivo falhou";
    if (ec) msg += " (codigo " + std::to_string(ec.value()) + ")";
    msg += ".";
    throw ProfileError(SpxErr::DeviceIo, msg);
}

fs::file_status safeStatus(const fs::path& path) {
    std::error_code ec;
    auto st = fs::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory)
        ioError("Profile", ec);
    return st;
}

fs::path validateProfilePath(std::string input) {
    auto invalid = []() -> void {
        throw ProfileError(SpxErr::InvalidArgument, "Profile requer caminho absoluto valido, sem curingas ou componentes . e ...");
    };
    if (input.empty() || input.find('\0') != std::string::npos) invalid();
    size_t start = 0, required = 0;
    if (input.size() >= 3 && isAsciiLetter(input[0]) && input[1] == ':' && isSeparator(input[2])) {
        start = 3;
    } else if (input.size() >= 2 && isSeparator(input[0]) && isSeparator(input[1])) {
        if (input.size() < 3 || isSeparator(input[2])) invalid();
        start = 2;
        required = 2;
    } else {
        invalid();
    }
    std::replace(input.begin(), input.end(), '/', '\\');
    size_t count = 0;
    for (size_t begin = start; begin < input.size();) {
        auto end = input.find('\\', begin);
        if (end == std::string::npos) end = input.size();
        auto part = std::string_view(input).substr(begin, end - begin);
        if (!part.empty()) {
            ++count;
            if (part == "." || part == ".." || part.find_first_of("*?") != std::string_view::npos) invalid();
            if (part.back() == '.' || part.back() == ' ' || part.find_first_of(":<>\"|") != std::string_view::npos ||
                isReservedWinName(part) || std::any_of(part.begin(), part.end(), [](unsigned char c) { return c < 32; }))
                invalid();
        } else if (count < required) {
            invalid();
        }
        begin = end + 1;
    }
    if (count < required) invalid();
    if (count > required) {
        while (input.size() > start && input.back() == '\\') input.pop_back();
    }
    fs::path p = fs::u8path(input);
    const bool isRoot = (count == required);
    const auto st = safeStatus(p);
    if (isRoot || (fs::exists(st) && !fs::is_regular_file(st)))
        ioError("Profile: arquivo invalido");
    return p;
}

std::mutex& sharedFileMutex() {
    static std::mutex m;
    return m;
}

std::optional<std::string> readProfileFile(const fs::path& path) {
    std::lock_guard lock(sharedFileMutex());
    const auto st = safeStatus(path);
    if (!fs::exists(st)) return std::nullopt;
    if (!fs::is_regular_file(st)) ioError("Profile: arquivo invalido");
    std::error_code ec;
    const auto sz = fs::file_size(path, ec);
    if (ec) ioError("Profile: ler", ec);
    if (sz > MaxIniProfileBytes)
        throw ProfileError(SpxErr::StringLimit, "Arquivo INI excede 1 MiB.");
    std::ifstream file(path, std::ios::binary);
    if (!file) ioError("Profile: ler");
    std::string bytes(size_t(sz) + 1, '\0');
    file.read(bytes.data(), std::streamsize(bytes.size()));
    if (file.bad() || !file.eof() || file.gcount() != std::streamsize(sz))
        ioError("Profile: ler");
    bytes.resize(size_t(sz));
    return bytes;
}

void writePayloadWin32(const fs::path& path, std::string_view payload) {
    HANDLE file = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        ioError("INI: gravar", {int(::GetLastError()), std::system_category()});
    DWORD written = 0;
    const bool ok = payload.empty() || ::WriteFile(file, payload.data(), DWORD(payload.size()), &written, nullptr);
    const DWORD err = ok ? ERROR_SUCCESS : ::GetLastError();
    const bool closed = ::CloseHandle(file) != 0;
    if (!ok || written != payload.size() || !closed)
        ioError("INI: gravar", {int(!closed && ok ? ::GetLastError() : err), std::system_category()});
}

void saveProfileFile(const fs::path& path, const std::string& bytes) {
    std::lock_guard lock(sharedFileMutex());
    const auto st = safeStatus(path);
    const bool exists = fs::exists(st);
    if (exists && !fs::is_regular_file(st)) ioError("Profile: arquivo invalido");

    static std::atomic_uint64_t sequence{0};
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto parent = path.parent_path();
    struct Scratch {
        fs::path dir, file;
        ~Scratch() {
            std::error_code ec;
            if (!file.empty()) fs::remove(file, ec);
            if (!dir.empty()) fs::remove(dir, ec);
        }
    } scratch;

    std::error_code ec;
    for (int attempts = 0; attempts < 32; ++attempts) {
        auto candidate = parent / (".scriptpie-ini-" + std::to_string(now) + "-" + std::to_string(++sequence));
        if (fs::create_directory(candidate, ec)) {
            scratch.dir = std::move(candidate);
            break;
        }
        if (ec && ec != std::errc::file_exists) ioError("INI: preparar gravacao", ec);
    }
    if (scratch.dir.empty()) ioError("INI: preparar gravacao", ec);
    scratch.file = scratch.dir / "profile.tmp";
    writePayloadWin32(scratch.file, bytes);
    if (!::MoveFileExW(scratch.file.c_str(), path.c_str(), exists ? MOVEFILE_REPLACE_EXISTING : 0))
        ioError("INI: gravar", {int(::GetLastError()), std::system_category()});
}

// --- INI parsing & typed value helpers ---
std::string validateSection(std::string_view utf8) {
    auto section = std::string(trimSpaces(utf8ToCp1252(utf8)));
    if (section.empty() || unsafeText(section) || section.find_first_of("[]") != std::string::npos)
        throw ProfileError(SpxErr::InvalidArgument, "Secao INI invalida.");
    return section;
}

std::string validateKey(std::string_view utf8) {
    auto key = std::string(trimSpaces(utf8ToCp1252(utf8)));
    if (key.empty() || unsafeText(key) || key.find_first_of("=[]") != std::string::npos ||
        key.front() == ';' || key.front() == '#')
        throw ProfileError(SpxErr::InvalidArgument, "Chave INI invalida.");
    return key;
}

std::string validateStringValue(std::string_view utf8) {
    auto cp = utf8ToCp1252(utf8);
    if (unsafeText(cp)) throw ProfileError(SpxErr::InvalidArgument, "Valor INI nao aceita CR, LF ou NUL.");
    return cp;
}

int64_t parseLongValue(std::string_view raw) {
    auto trimmed = trimSpaces(raw);
    if (trimmed.empty()) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um inteiro Long valido.");
    size_t pos = 0;
    if (trimmed[0] == '+' || trimmed[0] == '-') pos = 1;
    if (pos == trimmed.size()) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um inteiro Long valido.");
    for (size_t i = pos; i < trimmed.size(); ++i) {
        if (trimmed[i] < '0' || trimmed[i] > '9')
            throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um inteiro Long valido.");
    }
    const char* first = trimmed.data() + (trimmed[0] == '+' ? 1 : 0);
    const char* last = trimmed.data() + trimmed.size();
    int64_t out = 0;
    auto res = std::from_chars(first, last, out);
    if (res.ec == std::errc::result_out_of_range)
        throw ProfileError(SpxErr::Overflow, "Inteiro INI fora dos limites de Long.");
    if (res.ec != std::errc{} || res.ptr != last)
        throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um inteiro Long valido.");
    return out;
}

double parseDoubleValue(std::string_view raw) {
    auto trimmed = trimSpaces(raw);
    if (trimmed.empty()) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Double valido.");
    // Strict decimal syntax: optional sign, digits with optional '.', optional e/E exponent. No commas or hex/inf/nan.
    size_t i = 0;
    if (trimmed[i] == '+' || trimmed[i] == '-') ++i;
    bool hasDigits = false;
    while (i < trimmed.size() && trimmed[i] >= '0' && trimmed[i] <= '9') { hasDigits = true; ++i; }
    if (i < trimmed.size() && trimmed[i] == '.') {
        ++i;
        while (i < trimmed.size() && trimmed[i] >= '0' && trimmed[i] <= '9') { hasDigits = true; ++i; }
    }
    if (!hasDigits) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Double valido.");
    if (i < trimmed.size() && (trimmed[i] == 'e' || trimmed[i] == 'E')) {
        ++i;
        if (i < trimmed.size() && (trimmed[i] == '+' || trimmed[i] == '-')) ++i;
        bool hasExp = false;
        while (i < trimmed.size() && trimmed[i] >= '0' && trimmed[i] <= '9') { hasExp = true; ++i; }
        if (!hasExp) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Double valido.");
    }
    if (i != trimmed.size()) throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Double valido.");
    std::string copy(trimmed);
    errno = 0;
    char* end = nullptr;
    double val = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size())
        throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Double valido.");
    if (errno == ERANGE && (std::isinf(val) || std::fabs(val) > std::numeric_limits<double>::max()))
        throw ProfileError(SpxErr::Overflow, "Numero Double INI fora dos limites.");
    if (!std::isfinite(val))
        throw ProfileError(SpxErr::Overflow, "Numero Double INI fora dos limites.");
    return val == 0.0 ? 0.0 : val;
}

bool parseBooleanValue(std::string_view raw) {
    auto folded = foldedCp1252(trimSpaces(raw));
    if (folded == "true" || folded == "1") return true;
    if (folded == "false" || folded == "0") return false;
    throw ProfileError(SpxErr::TypeMismatch, "Valor INI nao e um Boolean valido (use True/False ou 1/0).");
}

std::string formatDoubleValue(double value) {
    if (!std::isfinite(value)) throw ProfileError(SpxErr::Overflow, "Numero Double nao representavel em Profile.");
    if (value == 0.0) value = 0.0;
    std::array<char, 64> buf{};
    auto res = std::to_chars(buf.data(), buf.data() + buf.size(), value, std::chars_format::general);
    if (res.ec != std::errc{}) throw ProfileError(SpxErr::Overflow, "Numero Double nao representavel em Profile.");
    return std::string(buf.data(), res.ptr);
}

// --- ProfileInstance ---
struct ProfileInstance {
    std::string fileUtf8;
    fs::path path;
    bool autoSave = true;
    bool dirty = false;
    bool hasDiskFile = false;
    std::vector<std::string> lines; // CP1252 lines without CR/LF

    void requireFile() const {
        if (path.empty())
            throw ProfileError(SpxErr::BadHandle, "Profile sem arquivo configurado; defina Profile.File.");
    }

    static std::vector<std::string> parseLines(const std::string& bytes) {
        if (bytes.size() > MaxIniProfileBytes)
            throw ProfileError(SpxErr::StringLimit, "Arquivo INI excede 1 MiB.");
        if (bytes.find('\0') != std::string::npos ||
            bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ||
            bytes.compare(0, 2, "\xFF\xFE") == 0 ||
            bytes.compare(0, 2, "\xFE\xFF") == 0)
            throw ProfileError(SpxErr::Encoding, "INI deve ser CP1252 sem BOM ou NUL.");
        std::vector<std::string> out;
        for (size_t start = 0; start < bytes.size();) {
            if ((out.size() & 255) == 0) checkpoint();
            const auto end = bytes.find_first_of("\r\n", start);
            if (end == std::string::npos) {
                out.push_back(bytes.substr(start));
                break;
            }
            out.push_back(bytes.substr(start, end - start));
            start = end + 1;
            if (bytes[end] == '\r' && start < bytes.size() && bytes[start] == '\n') ++start;
        }
        return out;
    }

    static std::string renderLines(const std::vector<std::string>& src) {
        std::string out;
        for (size_t i = 0; i < src.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            const auto& line = src[i];
            if (line.size() + 2 > MaxIniProfileBytes - out.size())
                throw ProfileError(SpxErr::StringLimit, "Arquivo INI excede 1 MiB.");
            out += line;
            out += "\r\n";
        }
        return out;
    }

    void persistLines(std::vector<std::string> candidate) {
        const auto rendered = renderLines(candidate);
        if (autoSave) {
            checkpoint();
            saveProfileFile(path, rendered);
            lines = std::move(candidate);
            hasDiskFile = true;
            dirty = false;
        } else {
            lines = std::move(candidate);
            dirty = true;
        }
    }

    std::optional<std::string> findRaw(std::string_view sectionCp, std::string_view keyCp) const {
        bool matching = false;
        for (const auto& line : lines) {
            const auto trimmed = trimSpaces(line);
            if (auto name = headingOf(trimmed)) {
                matching = equalName(*name, sectionCp);
            } else if (matching && !trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
                const auto eq = line.find('=');
                if (eq != std::string::npos && equalName(trimSpaces(std::string_view(line).substr(0, eq)), keyCp))
                    return line.substr(eq + 1);
            }
        }
        return std::nullopt;
    }

    void writeKey(std::string_view sectionCp, std::string_view keyCp, const std::string& valueCp) {
        bool matching = false, insideFirst = false;
        std::optional<size_t> firstSectionEnd;
        for (size_t i = 0; i < lines.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            const auto trimmed = trimSpaces(lines[i]);
            if (auto name = headingOf(trimmed)) {
                matching = equalName(*name, sectionCp);
                insideFirst = matching && !firstSectionEnd;
                if (insideFirst) firstSectionEnd = i + 1;
            } else if (matching && !trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
                const auto eq = lines[i].find('=');
                if (eq != std::string::npos && equalName(trimSpaces(std::string_view(lines[i]).substr(0, eq)), keyCp)) {
                    if (lines[i].substr(eq + 1) == valueCp) {
                        if (autoSave && (!hasDiskFile || dirty)) persistLines(lines);
                        return;
                    }
                    auto candidate = lines;
                    candidate[i].resize(eq + 1);
                    candidate[i] += valueCp;
                    persistLines(std::move(candidate));
                    return;
                }
                if (insideFirst) firstSectionEnd = i + 1;
            } else if (insideFirst && !trimmed.empty()) {
                firstSectionEnd = i + 1;
            }
        }
        auto candidate = lines;
        if (firstSectionEnd) {
            candidate.insert(candidate.begin() + std::ptrdiff_t(*firstSectionEnd), std::string(keyCp) + '=' + valueCp);
        } else {
            if (!candidate.empty() && !trimSpaces(candidate.back()).empty()) candidate.emplace_back();
            candidate.push_back('[' + std::string(sectionCp) + ']');
            candidate.push_back(std::string(keyCp) + '=' + valueCp);
        }
        persistLines(std::move(candidate));
    }

    void setFile(std::string_view utf8) {
        if (utf8.empty()) {
            fileUtf8.clear();
            path.clear();
            lines.clear();
            dirty = false;
            hasDiskFile = false;
            return;
        }
        auto nextPath = validateProfilePath(std::string(utf8));
        checkpoint();
        auto raw = readProfileFile(nextPath);
        std::vector<std::string> nextLines;
        if (raw) nextLines = parseLines(*raw);
        fileUtf8.assign(utf8.data(), utf8.size());
        path = std::move(nextPath);
        lines = std::move(nextLines);
        hasDiskFile = raw.has_value();
        dirty = false;
    }

    bool close() {
        fileUtf8.clear();
        path.clear();
        lines.clear();
        dirty = false;
        hasDiskFile = false;
        return true;
    }

    bool existsOnDisk() const {
        if (path.empty()) return false;
        return fs::is_regular_file(safeStatus(path));
    }

    bool reload() {
        requireFile();
        auto raw = readProfileFile(path);
        std::vector<std::string> nextLines;
        if (raw) nextLines = parseLines(*raw);
        lines = std::move(nextLines);
        hasDiskFile = raw.has_value();
        dirty = false;
        return hasDiskFile;
    }

    bool save() {
        requireFile();
        const auto rendered = renderLines(lines);
        checkpoint();
        saveProfileFile(path, rendered);
        hasDiskFile = true;
        dirty = false;
        return true;
    }

    std::vector<std::string> sections() const {
        requireFile();
        std::vector<std::string> result;
        std::set<std::string> seen;
        for (size_t i = 0; i < lines.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            if (auto name = headingOf(trimSpaces(lines[i])); name && !name->empty()) {
                if (seen.insert(foldedCp1252(*name)).second) {
                    if (result.size() == MaxArrayElements)
                        throw ProfileError(SpxErr::ResourceLimit, "Profile.Sections excedeu o limite de elementos do array.");
                    result.push_back(cp1252ToUtf8(*name));
                }
            }
        }
        return result;
    }

    std::vector<std::string> keys(std::string_view sectionUtf8) const {
        requireFile();
        const auto section = validateSection(sectionUtf8);
        std::vector<std::string> result;
        std::set<std::string> seen;
        bool matching = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            const auto trimmed = trimSpaces(lines[i]);
            if (auto name = headingOf(trimmed)) {
                matching = equalName(*name, section);
            } else if (matching && !trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
                const auto eq = lines[i].find('=');
                if (eq != std::string::npos) {
                    const auto keyName = trimSpaces(std::string_view(lines[i]).substr(0, eq));
                    if (!keyName.empty() && seen.insert(foldedCp1252(keyName)).second) {
                        if (result.size() == MaxArrayElements)
                            throw ProfileError(SpxErr::ResourceLimit, "Profile.Keys excedeu o limite de elementos do array.");
                        result.push_back(cp1252ToUtf8(keyName));
                    }
                }
            }
        }
        return result;
    }

    bool hasSection(std::string_view sectionUtf8) const {
        requireFile();
        const auto section = validateSection(sectionUtf8);
        for (const auto& line : lines) {
            if (auto name = headingOf(trimSpaces(line)); name && equalName(*name, section)) return true;
        }
        return false;
    }

    bool hasKey(std::string_view sectionUtf8, std::string_view keyUtf8) const {
        requireFile();
        const auto section = validateSection(sectionUtf8);
        const auto key = validateKey(keyUtf8);
        return findRaw(section, key).has_value();
    }

    bool deleteSection(std::string_view sectionUtf8) {
        requireFile();
        const auto section = validateSection(sectionUtf8);
        std::vector<std::string> candidate;
        candidate.reserve(lines.size());
        bool skipping = false, removed = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            const auto trimmed = trimSpaces(lines[i]);
            if (auto name = headingOf(trimmed)) {
                if (equalName(*name, section)) {
                    skipping = true;
                    removed = true;
                    continue;
                }
                skipping = false;
                if (!candidate.empty() && trimSpaces(candidate.back()).empty() &&
                    candidate.size() >= 2 && trimSpaces(candidate[candidate.size() - 2]).empty())
                    candidate.pop_back();
            }
            if (!skipping) candidate.push_back(lines[i]);
        }
        if (!removed) return false;
        while (!candidate.empty() && trimSpaces(candidate.back()).empty()) candidate.pop_back();
        persistLines(std::move(candidate));
        return true;
    }

    bool deleteKey(std::string_view sectionUtf8, std::string_view keyUtf8) {
        requireFile();
        const auto section = validateSection(sectionUtf8);
        const auto key = validateKey(keyUtf8);
        std::vector<std::string> candidate;
        candidate.reserve(lines.size());
        bool matching = false, removed = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            if ((i & 255) == 0) checkpoint();
            const auto trimmed = trimSpaces(lines[i]);
            if (auto name = headingOf(trimmed)) {
                matching = equalName(*name, section);
            } else if (matching && !trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
                const auto eq = lines[i].find('=');
                if (eq != std::string::npos && equalName(trimSpaces(std::string_view(lines[i]).substr(0, eq)), key)) {
                    removed = true;
                    continue;
                }
            }
            candidate.push_back(lines[i]);
        }
        if (!removed) return false;
        persistLines(std::move(candidate));
        return true;
    }
};

struct Registry {
    std::mutex mutex;
    std::map<int64_t, std::shared_ptr<ProfileInstance>> instances;
    int64_t nextId = 1;
};

Registry& registry() {
    static Registry r;
    return r;
}

std::shared_ptr<ProfileInstance> getInstance(int64_t handle) {
    std::lock_guard lock(registry().mutex);
    auto it = registry().instances.find(handle);
    if (it == registry().instances.end())
        throw ProfileError(SpxErr::BadHandle, "Instancia Profile invalida ou encerrada.");
    return it->second;
}

std::string_view cstr(const char* p) {
    return p ? std::string_view(p) : std::string_view{};
}

template <class Fn, class Fallback>
auto guarded(Fn&& fn, Fallback fallback) noexcept -> decltype(fn()) {
    clearError();
    try {
        checkpoint();
        return fn();
    } catch (const ProfileError& e) {
        setError(e.code, e.what());
    } catch (const std::exception& e) {
        setError(SpxErr::DeviceIo, e.what());
    } catch (...) {
        setError(SpxErr::DeviceIo, "Erro interno em profile.dll.");
    }
    return fallback;
}

void guardedVoid(const std::function<void()>& fn) noexcept {
    clearError();
    try {
        checkpoint();
        fn();
    } catch (const ProfileError& e) {
        setError(e.code, e.what());
    } catch (const std::exception& e) {
        setError(SpxErr::DeviceIo, e.what());
    } catch (...) {
        setError(SpxErr::DeviceIo, "Erro interno em profile.dll.");
    }
}

void publishStringArray(std::vector<std::string> items, const char* const** outItems, int64_t* outCount) {
    g_returnArrayStrings = std::move(items);
    g_returnArrayPtrs.clear();
    g_returnArrayPtrs.reserve(g_returnArrayStrings.size());
    for (const auto& s : g_returnArrayStrings) g_returnArrayPtrs.push_back(s.c_str());
    if (outItems) *outItems = g_returnArrayPtrs.empty() ? nullptr : g_returnArrayPtrs.data();
    if (outCount) *outCount = static_cast<int64_t>(g_returnArrayPtrs.size());
}
} // namespace

// --- SPX hooks ---
SPX_EXPORT int32_t spx_last_error(const char** message) {
    if (message) *message = g_lastErrMsg.empty() ? nullptr : g_lastErrMsg.c_str();
    return g_lastErrCode;
}

SPX_EXPORT void spx_set_pulse(SpxPulseCb cb, void* ctx) {
    g_pulseCb = cb;
    g_pulseCtx = ctx;
}

// --- Lifecycle ---
SPX_EXPORT int64_t profile_create() {
    return guarded([&]() -> int64_t {
        std::lock_guard lock(registry().mutex);
        if (registry().instances.size() >= MaxLiveProfiles)
            throw ProfileError(SpxErr::ResourceLimit, "Limite de 64 instancias Profile simultaneas.");
        int64_t id = registry().nextId++;
        registry().instances.emplace(id, std::make_shared<ProfileInstance>());
        return id;
    }, int64_t(0));
}

SPX_EXPORT void profile_destroy(int64_t handle) {
    clearError();
    std::lock_guard lock(registry().mutex);
    registry().instances.erase(handle);
}

// --- Properties ---
SPX_EXPORT const char* profile_get_file(int64_t handle) {
    return guarded([&]() -> const char* {
        auto inst = getInstance(handle);
        g_returnString = inst->fileUtf8;
        return g_returnString.c_str();
    }, "");
}

SPX_EXPORT void profile_set_file(int64_t handle, const char* value) {
    guardedVoid([&] {
        getInstance(handle)->setFile(cstr(value));
    });
}

SPX_EXPORT uint8_t profile_get_auto_save(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->autoSave ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT void profile_set_auto_save(int64_t handle, uint8_t value) {
    guardedVoid([&] {
        getInstance(handle)->autoSave = (value != 0);
    });
}

SPX_EXPORT uint8_t profile_get_dirty(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->dirty ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_get_exists(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->existsOnDisk() ? 1 : 0;
    }, uint8_t(0));
}

// --- Methods ---
SPX_EXPORT uint8_t profile_reload(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->reload() ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_save(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->save() ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_close(int64_t handle) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->close() ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT const char* profile_get_string(int64_t handle, const char* section, const char* key, const char* fallback) {
    return guarded([&]() -> const char* {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) {
            g_returnString = cp1252ToUtf8(*found);
        } else {
            g_returnString = std::string(cstr(fallback));
        }
        return g_returnString.c_str();
    }, "");
}

SPX_EXPORT int64_t profile_get_long(int64_t handle, const char* section, const char* key, int64_t fallback) {
    return guarded([&]() -> int64_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseLongValue(*found);
        return fallback;
    }, int64_t(0));
}

SPX_EXPORT double profile_get_double(int64_t handle, const char* section, const char* key, double fallback) {
    return guarded([&]() -> double {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseDoubleValue(*found);
        return fallback;
    }, 0.0);
}

SPX_EXPORT uint8_t profile_get_boolean(int64_t handle, const char* section, const char* key, uint8_t fallback) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseBooleanValue(*found) ? 1 : 0;
        return fallback ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT const char* profile_get_or_create_string(int64_t handle, const char* section, const char* key, const char* fallback) {
    return guarded([&]() -> const char* {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) {
            g_returnString = cp1252ToUtf8(*found);
        } else {
            auto rawVal = validateStringValue(cstr(fallback));
            inst->writeKey(sec, k, rawVal);
            g_returnString = cp1252ToUtf8(rawVal);
        }
        return g_returnString.c_str();
    }, "");
}

SPX_EXPORT int64_t profile_get_or_create_long(int64_t handle, const char* section, const char* key, int64_t fallback) {
    return guarded([&]() -> int64_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseLongValue(*found);
        inst->writeKey(sec, k, std::to_string(fallback));
        return fallback;
    }, int64_t(0));
}

SPX_EXPORT double profile_get_or_create_double(int64_t handle, const char* section, const char* key, double fallback) {
    return guarded([&]() -> double {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseDoubleValue(*found);
        inst->writeKey(sec, k, formatDoubleValue(fallback));
        return fallback == 0.0 ? 0.0 : fallback;
    }, 0.0);
}

SPX_EXPORT uint8_t profile_get_or_create_boolean(int64_t handle, const char* section, const char* key, uint8_t fallback) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        if (auto found = inst->findRaw(sec, k)) return parseBooleanValue(*found) ? 1 : 0;
        const bool flag = (fallback != 0);
        inst->writeKey(sec, k, flag ? "True" : "False");
        return flag ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_set_string(int64_t handle, const char* section, const char* key, const char* value) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        inst->writeKey(sec, k, validateStringValue(cstr(value)));
        return 1;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_set_long(int64_t handle, const char* section, const char* key, int64_t value) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        inst->writeKey(sec, k, std::to_string(value));
        return 1;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_set_double(int64_t handle, const char* section, const char* key, double value) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        inst->writeKey(sec, k, formatDoubleValue(value));
        return 1;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_set_boolean(int64_t handle, const char* section, const char* key, uint8_t value) {
    return guarded([&]() -> uint8_t {
        auto inst = getInstance(handle);
        inst->requireFile();
        auto sec = validateSection(cstr(section));
        auto k = validateKey(cstr(key));
        inst->writeKey(sec, k, value ? "True" : "False");
        return 1;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_has_section(int64_t handle, const char* section) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->hasSection(cstr(section)) ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_has_key(int64_t handle, const char* section, const char* key) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->hasKey(cstr(section), cstr(key)) ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT void profile_sections(int64_t handle, const char* const** outItems, int64_t* outCount) {
    if (outItems) *outItems = nullptr;
    if (outCount) *outCount = 0;
    guardedVoid([&] {
        publishStringArray(getInstance(handle)->sections(), outItems, outCount);
    });
}

SPX_EXPORT void profile_keys(int64_t handle, const char* section, const char* const** outItems, int64_t* outCount) {
    if (outItems) *outItems = nullptr;
    if (outCount) *outCount = 0;
    guardedVoid([&] {
        publishStringArray(getInstance(handle)->keys(cstr(section)), outItems, outCount);
    });
}

SPX_EXPORT uint8_t profile_delete_key(int64_t handle, const char* section, const char* key) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->deleteKey(cstr(section), cstr(key)) ? 1 : 0;
    }, uint8_t(0));
}

SPX_EXPORT uint8_t profile_delete_section(int64_t handle, const char* section) {
    return guarded([&]() -> uint8_t {
        return getInstance(handle)->deleteSection(cstr(section)) ? 1 : 0;
    }, uint8_t(0));
}
