#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>

#include "SpeechAbi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#define SPX_EXPORT extern "C" __declspec(dllexport)

namespace {
namespace fs = std::filesystem;

struct Failure {
    int32_t code;
    std::string message;
};

thread_local int32_t tlsErrorCode = 0;
thread_local std::string tlsErrorMessage;

inline void clearError() noexcept {
    tlsErrorCode = 0;
    tlsErrorMessage.clear();
}

template <class R, class F>
R guard(R fallback, F&& op) noexcept {
    clearError();
    try {
        return op();
    } catch (const Failure& e) {
        tlsErrorCode = e.code;
        tlsErrorMessage = e.message;
        return fallback;
    } catch (const std::bad_alloc&) {
        tlsErrorCode = 1003;
        tlsErrorMessage = "Memoria Speech insuficiente.";
        return fallback;
    } catch (...) {
        tlsErrorCode = 5;
        tlsErrorMessage = "Falha interna no Speech.";
        return fallback;
    }
}

template <class F>
void guardVoid(F&& op) noexcept {
    clearError();
    try {
        op();
    } catch (const Failure& e) {
        tlsErrorCode = e.code;
        tlsErrorMessage = e.message;
    } catch (const std::bad_alloc&) {
        tlsErrorCode = 1003;
        tlsErrorMessage = "Memoria Speech insuficiente.";
    } catch (...) {
        tlsErrorCode = 5;
        tlsErrorMessage = "Falha interna no Speech.";
    }
}

std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

std::string wideToUtf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool isPureAscii(std::string_view s) noexcept {
    for (unsigned char c : s) {
        if (c >= 0x80) return false;
    }
    return true;
}

// Converts a path to an ASCII 8.3 short path when it contains non-ASCII characters so
// C/C++ libraries using narrow fopen/ifstream (Kaldi, ONNX Runtime, espeak-ng) open it reliably.
std::string pathForCLib(const fs::path& p) {
    const std::wstring w = p.wstring();
    const std::string utf8 = wideToUtf8(w);
    if (isPureAscii(utf8)) return utf8;
    const DWORD needed = GetShortPathNameW(w.c_str(), nullptr, 0);
    if (needed > 0 && needed < 32768) {
        std::wstring shortBuf(size_t(needed), L'\0');
        const DWORD len = GetShortPathNameW(w.c_str(), shortBuf.data(), needed);
        if (len > 0 && len < needed) {
            shortBuf.resize(len);
            const std::string shortUtf8 = wideToUtf8(shortBuf);
            if (isPureAscii(shortUtf8)) return shortUtf8;
        }
    }
    return utf8;
}

fs::path currentModuleDir() {
    HMODULE hm = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&currentModuleDir), &hm) || !hm) {
        return {};
    }
    std::wstring buf(1024, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(hm, buf.data(), DWORD(buf.size()));
        if (n == 0) return {};
        if (n < buf.size() - 1) {
            buf.resize(n);
            return fs::path(buf).parent_path();
        }
        buf.resize(buf.size() * 2);
    }
}

fs::path resolveSpeechRoot() {
    if (const wchar_t* env = _wgetenv(L"SCRIPTPIE_SPEECH_DIR"); env && env[0]) {
        fs::path p(env);
        std::error_code ec;
        if (fs::is_directory(p, ec)) return p;
    }
    const fs::path dllDir = currentModuleDir();
    if (!dllDir.empty()) {
        std::error_code ec;
        const std::array<fs::path, 3> candidates{
            dllDir / L"speech",
            dllDir / L".." / L".." / L".." / L".deps" / L"speech",
            dllDir / L".." / L".." / L".deps" / L"speech",
        };
        for (const auto& c : candidates) {
            if (fs::is_directory(c, ec) && fs::is_directory(c / L"bin", ec)) {
                return fs::weakly_canonical(c, ec);
            }
        }
    }
    return {};
}

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return out;
}

std::string trimUtf8(std::string_view s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return std::string(s.substr(b, e - b));
}

// Removes standalone Vosk "[unk]" placeholder tokens so Speech.Text / PartialText stay clean.
std::string stripUnkTokens(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        const size_t start = i;
        while (i < s.size() && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') ++i;
        if (i > start) {
            const std::string_view tok = s.substr(start, i - start);
            if (tok == "[unk]") continue;
            if (!out.empty()) out.push_back(' ');
            out.append(tok.data(), tok.size());
        }
    }
    return out;
}

bool decodeUtf8Codepoint(std::string_view s, size_t& i, uint32_t& cp) noexcept {
    if (i >= s.size()) return false;
    const uint8_t b0 = static_cast<uint8_t>(s[i]);
    if (b0 < 0x80) {
        cp = b0;
        ++i;
        return true;
    }
    if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
        cp = ((b0 & 0x1Fu) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3Fu);
        i += 2;
        return true;
    }
    if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
        cp = ((b0 & 0x0Fu) << 12) | ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 6) |
             (static_cast<uint8_t>(s[i + 2]) & 0x3Fu);
        i += 3;
        return true;
    }
    if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
        cp = ((b0 & 0x07u) << 18) | ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 12) |
             ((static_cast<uint8_t>(s[i + 2]) & 0x3Fu) << 6) | (static_cast<uint8_t>(s[i + 3]) & 0x3Fu);
        i += 4;
        return true;
    }
    cp = b0;
    ++i;
    return true;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(char(cp));
    } else if (cp < 0x800) {
        out.push_back(char(0xC0u | (cp >> 6)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000) {
        out.push_back(char(0xE0u | (cp >> 12)));
        out.push_back(char(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(char(0xF0u | (cp >> 18)));
        out.push_back(char(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(char(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    }
}

// Lowercases ASCII + Portuguese/Latin-1 letters while keeping accents intact (for Vosk grammar).
std::string lowerUtf8Latin(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    uint32_t cp = 0;
    while (decodeUtf8Codepoint(s, i, cp)) {
        if (cp >= 'A' && cp <= 'Z') {
            cp += 32;
        } else if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) {
            cp += 32;
        }
        appendUtf8(out, cp);
    }
    return out;
}

// Normalizes UTF-8 text for accent/case/punctuation-insensitive phrase matching in Speech.Said().
std::string normalizeForMatch(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    bool lastSpace = true;
    auto pushChar = [&](char c) {
        out.push_back(c);
        lastSpace = false;
    };
    auto pushSpace = [&]() {
        if (!lastSpace) {
            out.push_back(' ');
            lastSpace = true;
        }
    };

    size_t i = 0;
    uint32_t cp = 0;
    while (decodeUtf8Codepoint(s, i, cp)) {
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        else if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) cp += 32;

        if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9')) {
            pushChar(char(cp));
            continue;
        }
        switch (cp) {
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5: pushChar('a'); break;
        case 0xE7: pushChar('c'); break;
        case 0xE8: case 0xE9: case 0xEA: case 0xEB: pushChar('e'); break;
        case 0xEC: case 0xED: case 0xEE: case 0xEF: pushChar('i'); break;
        case 0xF1: pushChar('n'); break;
        case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: pushChar('o'); break;
        case 0xF9: case 0xFA: case 0xFB: case 0xFC: pushChar('u'); break;
        case 0xFD: case 0xFF: pushChar('y'); break;
        default: pushSpace(); break;
        }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string canonicalLanguage(std::string_view raw) {
    const std::string low = lowerAscii(trimUtf8(raw));
    if (low == "pt-br" || low == "pt_br" || low == "pt" || low == "portuguese" || low == "portugues") {
        return "pt-BR";
    }
    if (low == "en-us" || low == "en_us" || low == "en" || low == "english" || low == "ingles") {
        return "en-US";
    }
    throw Failure{5, "Idioma nao suportado; use \"pt-BR\" ou \"en-US\"."};
}

std::string escapeJsonString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 0x20) out.push_back(char(c));
    }
    return out;
}

// Extracts the UTF-8 string value of a JSON key (e.g., "text" or "partial") from Vosk output.
std::string extractJsonStringField(std::string_view json, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = 0;
    while ((pos = json.find(needle, pos)) != std::string_view::npos) {
        pos += needle.size();
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
        if (pos >= json.size() || json[pos] != ':') continue;
        ++pos;
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
        if (pos >= json.size() || json[pos] != '"') continue;
        ++pos;
        std::string out;
        while (pos < json.size()) {
            const char ch = json[pos++];
            if (ch == '"') return out;
            if (ch == '\\' && pos < json.size()) {
                const char esc = json[pos++];
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u':
                    if (pos + 4 <= json.size()) {
                        uint32_t cp = 0;
                        bool ok = true;
                        for (int k = 0; k < 4; ++k) {
                            const char h = json[pos + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= uint32_t(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= uint32_t(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= uint32_t(h - 'A' + 10);
                            else ok = false;
                        }
                        if (ok) {
                            pos += 4;
                            appendUtf8(out, cp);
                        }
                    }
                    break;
                default: out.push_back(esc); break;
                }
            } else {
                out.push_back(ch);
            }
        }
        return out;
    }
    return {};
}

// Computes average word confidence from Vosk "result": [{"conf": 0.95, ...}, ...].
double extractVoskConfidence(std::string_view json, bool hasText) {
    if (!hasText) return 0.0;
    const std::string_view needle = "\"conf\"";
    size_t pos = 0;
    double sum = 0.0;
    int count = 0;
    while ((pos = json.find(needle, pos)) != std::string_view::npos) {
        pos += needle.size();
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == ':')) ++pos;
        if (pos >= json.size()) break;
        char* endPtr = nullptr;
        const std::string tmp(json.substr(pos, std::min<size_t>(32, json.size() - pos)));
        const double val = std::strtod(tmp.c_str(), &endPtr);
        if (endPtr != tmp.c_str() && std::isfinite(val)) {
            sum += std::clamp(val, 0.0, 1.0);
            ++count;
        }
    }
    return count > 0 ? (sum / double(count)) : 1.0;
}

bool writeWavPcm16Mono(const fs::path& filePath, const std::vector<int16_t>& samples, int sampleRate) {
    if (sampleRate <= 0) return false;
    const uint32_t dataBytes = uint32_t(samples.size() * sizeof(int16_t));
    const uint32_t riffSize = 36u + dataBytes;
    std::array<uint8_t, 44> hdr{};
    auto put16 = [&](size_t off, uint16_t v) {
        hdr[off] = uint8_t(v & 0xFFu);
        hdr[off + 1] = uint8_t((v >> 8) & 0xFFu);
    };
    auto put32 = [&](size_t off, uint32_t v) {
        hdr[off] = uint8_t(v & 0xFFu);
        hdr[off + 1] = uint8_t((v >> 8) & 0xFFu);
        hdr[off + 2] = uint8_t((v >> 16) & 0xFFu);
        hdr[off + 3] = uint8_t((v >> 24) & 0xFFu);
    };
    std::memcpy(hdr.data(), "RIFF", 4);
    put32(4, riffSize);
    std::memcpy(hdr.data() + 8, "WAVE", 4);
    std::memcpy(hdr.data() + 12, "fmt ", 4);
    put32(16, 16);
    put16(20, 1); // PCM
    put16(22, 1); // mono
    put32(24, uint32_t(sampleRate));
    put32(28, uint32_t(sampleRate * 2));
    put16(32, 2);
    put16(34, 16);
    std::memcpy(hdr.data() + 36, "data", 4);
    put32(40, dataBytes);

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(hdr.data()), std::streamsize(hdr.size()));
    if (!samples.empty()) {
        out.write(reinterpret_cast<const char*>(samples.data()), std::streamsize(dataBytes));
    }
    return bool(out);
}

// Decodes a WAV file (PCM 8/16/24/32 or Float32, mono or stereo) into 16 kHz mono PCM16 for Vosk.
bool loadWavAs16kMono(const fs::path& filePath, std::vector<int16_t>& out16k, std::string& err) {
    out16k.clear();
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        err = "Nao foi possivel abrir o arquivo WAV.";
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff sz = in.tellg();
    if (sz < 44 || sz > 64 * 1024 * 1024) {
        err = "Arquivo WAV invalido ou acima do limite (64 MiB).";
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(raw.data()), sz)) {
        err = "Falha ao ler arquivo WAV.";
        return false;
    }
    if (std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) {
        err = "Cabecalho RIFF/WAVE invalido.";
        return false;
    }
    auto u16 = [&](size_t o) -> uint16_t { return uint16_t(raw[o] | (uint16_t(raw[o + 1]) << 8)); };
    auto u32 = [&](size_t o) -> uint32_t {
        return uint32_t(raw[o]) | (uint32_t(raw[o + 1]) << 8) |
               (uint32_t(raw[o + 2]) << 16) | (uint32_t(raw[o + 3]) << 24);
    };

    uint16_t formatTag = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    size_t dataOffset = 0;
    size_t dataSize = 0;

    size_t pos = 12;
    while (pos + 8 <= raw.size()) {
        const uint32_t chunkSize = u32(pos + 4);
        const size_t body = pos + 8;
        if (body > raw.size()) break;
        const size_t avail = std::min<size_t>(chunkSize, raw.size() - body);
        if (std::memcmp(raw.data() + pos, "fmt ", 4) == 0 && avail >= 16) {
            formatTag = u16(body);
            channels = u16(body + 2);
            sampleRate = u32(body + 4);
            bitsPerSample = u16(body + 14);
            if (formatTag == 0xFFFE && avail >= 40) {
                formatTag = u16(body + 24);
            }
        } else if (std::memcmp(raw.data() + pos, "data", 4) == 0) {
            dataOffset = body;
            dataSize = avail;
        }
        pos = body + size_t(chunkSize) + (chunkSize & 1u);
    }

    if ((formatTag != 1 && formatTag != 3) || (channels != 1 && channels != 2) ||
        sampleRate < 4000 || sampleRate > 192000 || dataSize == 0) {
        err = "Formato WAV nao suportado (esperado PCM/Float32 mono ou estereo).";
        return false;
    }

    const size_t bytesPerSample = bitsPerSample / 8;
    if (bytesPerSample == 0 || bytesPerSample > 4) {
        err = "Profundidade de bits WAV invalida.";
        return false;
    }
    const size_t frameBytes = bytesPerSample * channels;
    const size_t frames = dataSize / frameBytes;
    if (frames == 0) {
        err = "Arquivo WAV sem amostras.";
        return false;
    }

    std::vector<float> mono(frames, 0.0f);
    for (size_t f = 0; f < frames; ++f) {
        double sum = 0.0;
        for (uint16_t ch = 0; ch < channels; ++ch) {
            const size_t off = dataOffset + f * frameBytes + ch * bytesPerSample;
            double v = 0.0;
            if (formatTag == 3 && bitsPerSample == 32) {
                float fl = 0.0f;
                std::memcpy(&fl, raw.data() + off, 4);
                v = double(fl);
            } else if (bitsPerSample == 8) {
                v = (double(raw[off]) - 128.0) / 128.0;
            } else if (bitsPerSample == 16) {
                const int16_t s = int16_t(u16(off));
                v = double(s) / 32768.0;
            } else if (bitsPerSample == 24) {
                int32_t s = int32_t(raw[off]) | (int32_t(raw[off + 1]) << 8) | (int32_t(raw[off + 2]) << 16);
                if (s & 0x800000) s |= ~0xFFFFFF;
                v = double(s) / 8388608.0;
            } else if (bitsPerSample == 32) {
                const int32_t s = int32_t(u32(off));
                v = double(s) / 2147483648.0;
            }
            sum += v;
        }
        mono[f] = float(std::clamp(sum / double(channels), -1.0, 1.0));
    }

    const double ratio = double(sampleRate) / 16000.0;
    const size_t outFrames = std::max<size_t>(1, size_t(std::llround(double(frames) / ratio)));
    out16k.resize(outFrames);
    for (size_t i = 0; i < outFrames; ++i) {
        const double srcPos = double(i) * ratio;
        const size_t i0 = std::min<size_t>(size_t(srcPos), frames - 1);
        const size_t i1 = std::min<size_t>(i0 + 1, frames - 1);
        const double frac = srcPos - double(i0);
        const double sample = double(mono[i0]) + (double(mono[i1]) - double(mono[i0])) * frac;
        out16k[i] = int16_t(std::clamp<long>(std::lround(sample * 32767.0), -32768, 32767));
    }
    return true;
}

// =========================================================================
// Dynamic loaders for sherpa-onnx-c-api.dll and libvosk.dll
// =========================================================================
struct SherpaApi {
    HMODULE mod = nullptr;
    using FnCreate = const SherpaOnnxOfflineTts* (*)(const SherpaOnnxOfflineTtsConfig*);
    using FnDestroy = void (*)(const SherpaOnnxOfflineTts*);
    using FnSampleRate = int32_t (*)(const SherpaOnnxOfflineTts*);
    using FnGenerate = const SherpaOnnxGeneratedAudio* (*)(const SherpaOnnxOfflineTts*, const char*, int32_t, float);
    using FnGenerateCb = const SherpaOnnxGeneratedAudio* (*)(
        const SherpaOnnxOfflineTts*, const char*, int32_t, float, SherpaOnnxGeneratedAudioCallbackWithArg, void*);
    using FnDestroyAudio = void (*)(const SherpaOnnxGeneratedAudio*);

    FnCreate createTts = nullptr;
    FnDestroy destroyTts = nullptr;
    FnSampleRate sampleRate = nullptr;
    FnGenerate generate = nullptr;
    FnGenerateCb generateWithCb = nullptr;
    FnDestroyAudio destroyAudio = nullptr;

    bool loaded() const noexcept {
        return mod && createTts && destroyTts && sampleRate && generate && destroyAudio;
    }

    bool loadFrom(const fs::path& binDir, std::string& err) {
        if (loaded()) return true;
        const fs::path dllPath = binDir / L"sherpa-onnx-c-api.dll";
        std::error_code ec;
        if (!fs::is_regular_file(dllPath, ec)) {
            err = "Pacote de voz ausente: sherpa-onnx-c-api.dll nao encontrado em Library\\speech\\bin.";
            return false;
        }
        mod = LoadLibraryExW(dllPath.c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!mod) {
            err = "Falha ao carregar sherpa-onnx-c-api.dll (erro Win32 " + std::to_string(GetLastError()) + ").";
            return false;
        }
        auto sym = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(mod, name)); };
        createTts = reinterpret_cast<FnCreate>(sym("SherpaOnnxCreateOfflineTts"));
        destroyTts = reinterpret_cast<FnDestroy>(sym("SherpaOnnxDestroyOfflineTts"));
        sampleRate = reinterpret_cast<FnSampleRate>(sym("SherpaOnnxOfflineTtsSampleRate"));
        generate = reinterpret_cast<FnGenerate>(sym("SherpaOnnxOfflineTtsGenerate"));
        generateWithCb = reinterpret_cast<FnGenerateCb>(sym("SherpaOnnxOfflineTtsGenerateWithCallbackWithArg"));
        destroyAudio = reinterpret_cast<FnDestroyAudio>(sym("SherpaOnnxDestroyOfflineTtsGeneratedAudio"));
        if (!loaded()) {
            FreeLibrary(mod);
            mod = nullptr;
            err = "sherpa-onnx-c-api.dll incompativel (simbolos OfflineTts ausentes).";
            return false;
        }
        return true;
    }
};

struct VoskApi {
    HMODULE mod = nullptr;
    using FnSetLogLevel = void (*)(int);
    using FnModelNew = VoskModel* (*)(const char*);
    using FnModelFree = void (*)(VoskModel*);
    using FnRecNew = VoskRecognizer* (*)(VoskModel*, float);
    using FnRecNewGrm = VoskRecognizer* (*)(VoskModel*, float, const char*);
    using FnRecSetWords = void (*)(VoskRecognizer*, int);
    using FnRecAccept = int (*)(VoskRecognizer*, const char*, int);
    using FnRecResult = const char* (*)(VoskRecognizer*);
    using FnRecPartial = const char* (*)(VoskRecognizer*);
    using FnRecFinal = const char* (*)(VoskRecognizer*);
    using FnRecReset = void (*)(VoskRecognizer*);
    using FnRecFree = void (*)(VoskRecognizer*);

    FnSetLogLevel setLogLevel = nullptr;
    FnModelNew modelNew = nullptr;
    FnModelFree modelFree = nullptr;
    FnRecNew recNew = nullptr;
    FnRecNewGrm recNewGrm = nullptr;
    FnRecSetWords recSetWords = nullptr;
    FnRecAccept recAccept = nullptr;
    FnRecResult recResult = nullptr;
    FnRecPartial recPartial = nullptr;
    FnRecFinal recFinal = nullptr;
    FnRecReset recReset = nullptr;
    FnRecFree recFree = nullptr;

    bool loaded() const noexcept {
        return mod && modelNew && modelFree && recNew && recAccept && recResult && recPartial && recFinal && recFree;
    }

    bool loadFrom(const fs::path& binDir, std::string& err) {
        if (loaded()) return true;
        const fs::path dllPath = binDir / L"libvosk.dll";
        std::error_code ec;
        if (!fs::is_regular_file(dllPath, ec)) {
            err = "Pacote de voz ausente: libvosk.dll nao encontrado em Library\\speech\\bin.";
            return false;
        }
        mod = LoadLibraryExW(dllPath.c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!mod) {
            err = "Falha ao carregar libvosk.dll (erro Win32 " + std::to_string(GetLastError()) + ").";
            return false;
        }
        auto sym = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(mod, name)); };
        setLogLevel = reinterpret_cast<FnSetLogLevel>(sym("vosk_set_log_level"));
        modelNew = reinterpret_cast<FnModelNew>(sym("vosk_model_new"));
        modelFree = reinterpret_cast<FnModelFree>(sym("vosk_model_free"));
        recNew = reinterpret_cast<FnRecNew>(sym("vosk_recognizer_new"));
        recNewGrm = reinterpret_cast<FnRecNewGrm>(sym("vosk_recognizer_new_grm"));
        recSetWords = reinterpret_cast<FnRecSetWords>(sym("vosk_recognizer_set_words"));
        recAccept = reinterpret_cast<FnRecAccept>(sym("vosk_recognizer_accept_waveform"));
        recResult = reinterpret_cast<FnRecResult>(sym("vosk_recognizer_result"));
        recPartial = reinterpret_cast<FnRecPartial>(sym("vosk_recognizer_partial_result"));
        recFinal = reinterpret_cast<FnRecFinal>(sym("vosk_recognizer_final_result"));
        recReset = reinterpret_cast<FnRecReset>(sym("vosk_recognizer_reset"));
        recFree = reinterpret_cast<FnRecFree>(sym("vosk_recognizer_free"));
        if (!loaded()) {
            FreeLibrary(mod);
            mod = nullptr;
            err = "libvosk.dll incompativel (simbolos Vosk ausentes).";
            return false;
        }
        if (setLogLevel) setLogLevel(-1);
        return true;
    }
};

// Keep loaded runtimes process-wide so repeated script runs stay fast and safe.
std::mutex gApiMutex;
SherpaApi gSherpa;
VoskApi gVosk;

// =========================================================================
// SpeechObject (Singleton instance owned by ScriptPIE Runtime)
// =========================================================================
class SpeechObject {
public:
    SpeechObject() : speechRoot_(resolveSpeechRoot()) {}

    ~SpeechObject() {
        shutdown();
    }

    const char* language() {
        std::lock_guard lock(stateMutex_);
        cacheLang_ = language_;
        return cacheLang_.c_str();
    }

    void setLanguage(const char* raw) {
        const std::string lang = canonicalLanguage(raw ? std::string_view(raw) : std::string_view{});
        std::lock_guard lock(stateMutex_);
        if (language_ != lang) {
            language_ = lang;
            sttLangDirty_.store(true);
        }
    }

    bool available() {
        const std::string lang = currentLanguage();
        return hasTtsAssets(lang);
    }

    bool recognizerAvailable() {
        const std::string lang = currentLanguage();
        return hasSttAssets(lang);
    }

    double volume() const noexcept { return volume_.load(); }
    void setVolume(double v) noexcept { volume_.store(std::clamp(v, 0.0, 100.0)); }

    double rate() const noexcept { return rate_.load(); }
    void setRate(double r) noexcept { rate_.store(std::clamp(r, 0.5, 2.0)); }

    bool speaking() const noexcept {
        return ttsPending_.load() > 0 || ttsActive_.load();
    }

    bool listening() const noexcept {
        return sttRunning_.load();
    }

    void setListening(bool enabled) {
        if (enabled) (void)startListening();
        else stopListening();
    }

    bool hasNewText() const noexcept {
        std::lock_guard lock(cycleMutex_);
        return cycleHasNewText_;
    }

    const char* text() {
        std::lock_guard lock(cycleMutex_);
        cacheText_ = cycleText_;
        return cacheText_.c_str();
    }

    const char* partialText() {
        std::lock_guard lock(cycleMutex_);
        cachePartial_ = cyclePartial_;
        return cachePartial_.c_str();
    }

    double confidence() const noexcept {
        std::lock_guard lock(cycleMutex_);
        return cycleConfidence_;
    }

    double micLevel() const noexcept {
        std::lock_guard lock(cycleMutex_);
        return cycleMicLevel_;
    }

    const char* lastError() {
        std::lock_guard lock(stateMutex_);
        cacheError_ = lastError_;
        return cacheError_.c_str();
    }

    // Called automatically at the start of every ScriptPIE Loop cycle via SPX Cycle hook.
    void beginCycle() {
        std::lock_guard lock(cycleMutex_);
        if (!pendingUtterances_.empty()) {
            const Utterance u = std::move(pendingUtterances_.front());
            pendingUtterances_.pop_front();
            cycleText_ = u.text;
            cycleNormText_ = u.normalized;
            cycleConfidence_ = u.confidence;
            cycleHasNewText_ = true;
        } else {
            cycleHasNewText_ = false;
        }
        cyclePartial_ = livePartial_;
        cycleMicLevel_ = liveMicLevel_.load();
    }

    bool say(const char* rawText, bool interrupt) {
        const std::string text = trimUtf8(rawText ? std::string_view(rawText) : std::string_view{});
        if (text.empty()) return false;
        const std::string lang = currentLanguage();
        if (!hasTtsAssets(lang)) {
            setLastError("Modelo TTS para " + lang + " nao encontrado em Library\\speech\\tts\\" + lang + ".");
            return false;
        }
        if (interrupt) {
            stopSpeaking();
        }
        ensureTtsThread();
        const uint64_t gen = ttsGen_.load();
        {
            std::lock_guard lock(ttsQueueMutex_);
            if (ttsQueue_.size() >= 32) {
                setLastError("Fila de falas Speech excedeu o limite (32).");
                return false;
            }
            ttsQueue_.push_back(TtsJob{text, lang, rate_.load(), volume_.load(), gen});
            ttsPending_.fetch_add(1);
        }
        ttsCv_.notify_one();
        setLastError({});
        return true;
    }

    void stopSpeaking() {
        ttsGen_.fetch_add(1);
        {
            std::lock_guard lock(ttsQueueMutex_);
            ttsPending_.fetch_sub(int(ttsQueue_.size()));
            if (ttsPending_.load() < 0) ttsPending_.store(0);
            ttsQueue_.clear();
        }
        {
            std::lock_guard lock(waveOutMutex_);
            if (activeWaveOut_) {
                waveOutReset(activeWaveOut_);
            }
        }
    }

    bool saveWav(const char* rawText, const char* rawFile) {
        const std::string text = trimUtf8(rawText ? std::string_view(rawText) : std::string_view{});
        const std::string file = trimUtf8(rawFile ? std::string_view(rawFile) : std::string_view{});
        if (text.empty() || file.empty()) {
            setLastError("Informe o texto e o caminho do arquivo WAV.");
            return false;
        }
        const std::string lang = currentLanguage();
        std::vector<int16_t> pcm;
        int sampleRate = 0;
        std::string err;
        if (!synthesizeToPcm(text, lang, rate_.load(), volume_.load(), 0, false, pcm, sampleRate, err)) {
            setLastError(err);
            return false;
        }
        const fs::path outPath(utf8ToWide(file));
        if (!writeWavPcm16Mono(outPath, pcm, sampleRate)) {
            setLastError("Falha ao gravar arquivo WAV: " + file);
            return false;
        }
        setLastError({});
        return true;
    }

    bool startListening() {
        if (sttRunning_.load()) return true;
        const std::string lang = currentLanguage();
        if (!hasSttAssets(lang)) {
            setLastError("Modelo STT para " + lang + " nao encontrado em Library\\speech\\stt\\" + lang + ".");
            return false;
        }
        if (sttThread_.joinable()) sttThread_.join();
        sttStop_.store(false);
        sttRunning_.store(true);
        sttLangDirty_.store(false);
        grammarDirty_.store(false);
        setLastError({});
        try {
            sttThread_ = std::thread([this] { sttWorkerLoop(); });
        } catch (...) {
            sttRunning_.store(false);
            setLastError("Falha ao iniciar thread de reconhecimento de voz.");
            return false;
        }
        return true;
    }

    void stopListening() {
        sttStop_.store(true);
        if (sttThread_.joinable()) {
            sttThread_.join();
        }
        sttRunning_.store(false);
        liveMicLevel_.store(0.0);
        std::lock_guard lock(cycleMutex_);
        livePartial_.clear();
    }

    bool setGrammar(const char* rawList) {
        const std::string_view sv = rawList ? std::string_view(rawList) : std::string_view{};
        std::vector<std::string> phrases;
        size_t start = 0;
        for (size_t i = 0; i <= sv.size(); ++i) {
            if (i == sv.size() || sv[i] == '|' || sv[i] == ';' || sv[i] == '\n' || sv[i] == '\r') {
                const std::string item = lowerUtf8Latin(trimUtf8(sv.substr(start, i - start)));
                if (!item.empty() && std::find(phrases.begin(), phrases.end(), item) == phrases.end()) {
                    phrases.push_back(item);
                }
                start = i + 1;
            }
        }
        {
            std::lock_guard lock(grammarMutex_);
            grammar_ = std::move(phrases);
            grammarDirty_.store(true);
        }
        return true;
    }

    bool addCommand(const char* rawPhrase) {
        const std::string item = lowerUtf8Latin(trimUtf8(rawPhrase ? std::string_view(rawPhrase) : std::string_view{}));
        if (item.empty()) return false;
        {
            std::lock_guard lock(grammarMutex_);
            if (std::find(grammar_.begin(), grammar_.end(), item) == grammar_.end()) {
                grammar_.push_back(item);
                grammarDirty_.store(true);
            }
        }
        return true;
    }

    void clearGrammar() {
        std::lock_guard lock(grammarMutex_);
        if (!grammar_.empty()) {
            grammar_.clear();
            grammarDirty_.store(true);
        }
    }

    bool said(const char* rawPhrase, double minConfidence) {
        const std::string wanted = normalizeForMatch(rawPhrase ? std::string_view(rawPhrase) : std::string_view{});
        if (wanted.empty()) return false;
        std::lock_guard lock(cycleMutex_);
        if (!cycleHasNewText_ || cycleNormText_.empty()) return false;
        if (cycleConfidence_ < minConfidence) return false;
        if (cycleNormText_ == wanted) return true;
        const std::string padded = " " + cycleNormText_ + " ";
        const std::string token = " " + wanted + " ";
        return padded.find(token) != std::string::npos;
    }

    const char* recognizeWav(const char* rawFile) {
        const std::string file = trimUtf8(rawFile ? std::string_view(rawFile) : std::string_view{});
        if (file.empty()) {
            setLastError("Informe o caminho do arquivo WAV.");
            cacheRecognize_.clear();
            return cacheRecognize_.c_str();
        }
        std::vector<int16_t> pcm16k;
        std::string err;
        if (!loadWavAs16kMono(fs::path(utf8ToWide(file)), pcm16k, err)) {
            setLastError(err);
            cacheRecognize_.clear();
            return cacheRecognize_.c_str();
        }
        const std::string lang = currentLanguage();
        VoskModel* model = ensureSttModel(lang, err);
        if (!model) {
            setLastError(err);
            cacheRecognize_.clear();
            return cacheRecognize_.c_str();
        }
        const std::string grmJson = buildGrammarJson();
        VoskRecognizer* rec = (!grmJson.empty() && gVosk.recNewGrm)
            ? gVosk.recNewGrm(model, 16000.0f, grmJson.c_str())
            : gVosk.recNew(model, 16000.0f);
        if (!rec) {
            setLastError("Falha ao criar reconhecedor Vosk.");
            cacheRecognize_.clear();
            return cacheRecognize_.c_str();
        }
        if (gVosk.recSetWords) gVosk.recSetWords(rec, 1);

        std::string combined;
        double confSum = 0.0;
        int confCount = 0;
        constexpr size_t ChunkSamples = 4000;
        for (size_t off = 0; off < pcm16k.size(); off += ChunkSamples) {
            const size_t n = std::min(ChunkSamples, pcm16k.size() - off);
            const int done = gVosk.recAccept(
                rec, reinterpret_cast<const char*>(pcm16k.data() + off), int(n * sizeof(int16_t)));
            if (done > 0) {
                const char* res = gVosk.recResult(rec);
                if (res) {
                    const std::string part = stripUnkTokens(extractJsonStringField(res, "text"));
                    if (!part.empty()) {
                        if (!combined.empty()) combined.push_back(' ');
                        combined += part;
                        confSum += extractVoskConfidence(res, true);
                        ++confCount;
                    }
                }
            }
        }
        if (const char* fin = gVosk.recFinal(rec)) {
            const std::string part = stripUnkTokens(extractJsonStringField(fin, "text"));
            if (!part.empty()) {
                if (!combined.empty()) combined.push_back(' ');
                combined += part;
                confSum += extractVoskConfidence(fin, true);
                ++confCount;
            }
        }
        gVosk.recFree(rec);

        const double avgConf = confCount > 0 ? (confSum / double(confCount)) : 0.0;
        {
            std::lock_guard lock(cycleMutex_);
            cycleText_ = combined;
            cycleNormText_ = normalizeForMatch(combined);
            cycleConfidence_ = avgConf;
            cycleHasNewText_ = !combined.empty();
            cyclePartial_.clear();
        }
        setLastError({});
        cacheRecognize_ = combined;
        return cacheRecognize_.c_str();
    }

    void clear() {
        std::lock_guard lock(cycleMutex_);
        pendingUtterances_.clear();
        cycleText_.clear();
        cycleNormText_.clear();
        cyclePartial_.clear();
        livePartial_.clear();
        cycleConfidence_ = 0.0;
        cycleHasNewText_ = false;
    }

private:
    struct TtsJob {
        std::string text;
        std::string lang;
        double rate = 1.0;
        double volume = 100.0;
        uint64_t generation = 0;
    };

    struct Utterance {
        std::string text;
        std::string normalized;
        double confidence = 0.0;
    };

    void shutdown() noexcept {
        stopListening();
        stopSpeaking();
        ttsStop_.store(true);
        ttsCv_.notify_all();
        if (ttsThread_.joinable()) {
            ttsThread_.join();
        }
        {
            std::lock_guard lock(ttsEngineMutex_);
            for (auto& [k, engine] : ttsEngines_) {
                if (engine && gSherpa.destroyTts) gSherpa.destroyTts(engine);
            }
            ttsEngines_.clear();
        }
        {
            std::lock_guard lock(sttModelMutex_);
            for (auto& [k, model] : sttModels_) {
                if (model && gVosk.modelFree) gVosk.modelFree(model);
            }
            sttModels_.clear();
        }
    }

    std::string currentLanguage() const {
        std::lock_guard lock(stateMutex_);
        return language_;
    }

    void setLastError(std::string err) {
        std::lock_guard lock(stateMutex_);
        lastError_ = std::move(err);
    }

    fs::path findOnnxModel(const fs::path& dir) const {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return {};
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == L".onnx") {
                return entry.path();
            }
        }
        return {};
    }

    bool hasTtsAssets(const std::string& lang) const {
        if (speechRoot_.empty()) return false;
        std::error_code ec;
        const fs::path binDir = speechRoot_ / L"bin";
        const fs::path langDir = speechRoot_ / L"tts" / utf8ToWide(lang);
        return fs::is_regular_file(binDir / L"sherpa-onnx-c-api.dll", ec) &&
               fs::is_directory(binDir / L"espeak-ng-data", ec) &&
               !findOnnxModel(langDir).empty() &&
               fs::is_regular_file(langDir / L"tokens.txt", ec);
    }

    bool hasSttAssets(const std::string& lang) const {
        if (speechRoot_.empty()) return false;
        std::error_code ec;
        const fs::path binDir = speechRoot_ / L"bin";
        const fs::path langDir = speechRoot_ / L"stt" / utf8ToWide(lang);
        return fs::is_regular_file(binDir / L"libvosk.dll", ec) &&
               fs::is_directory(langDir, ec);
    }

    const SherpaOnnxOfflineTts* ensureTtsEngine(const std::string& lang, std::string& err) {
        std::lock_guard lock(ttsEngineMutex_);
        if (auto it = ttsEngines_.find(lang); it != ttsEngines_.end() && it->second) {
            return it->second;
        }
        if (speechRoot_.empty()) {
            err = "Pasta Library\\speech nao encontrada. Instale o pacote Speech.";
            return nullptr;
        }
        const fs::path binDir = speechRoot_ / L"bin";
        {
            std::lock_guard apiLock(gApiMutex);
            if (!gSherpa.loadFrom(binDir, err)) return nullptr;
        }
        const fs::path langDir = speechRoot_ / L"tts" / utf8ToWide(lang);
        const fs::path modelPath = findOnnxModel(langDir);
        const fs::path tokensPath = langDir / L"tokens.txt";
        const fs::path espeakDir = binDir / L"espeak-ng-data";
        std::error_code ec;
        if (modelPath.empty() || !fs::is_regular_file(tokensPath, ec) || !fs::is_directory(espeakDir, ec)) {
            err = "Arquivos do modelo TTS ausentes para " + lang + ".";
            return nullptr;
        }
        const std::string modelStr = pathForCLib(modelPath);
        const std::string tokensStr = pathForCLib(tokensPath);
        const std::string espeakStr = pathForCLib(espeakDir);

        SherpaOnnxOfflineTtsConfig cfg{};
        cfg.model.vits.model = modelStr.c_str();
        cfg.model.vits.tokens = tokensStr.c_str();
        cfg.model.vits.data_dir = espeakStr.c_str();
        cfg.model.vits.noise_scale = 0.667f;
        cfg.model.vits.noise_scale_w = 0.8f;
        cfg.model.vits.length_scale = 1.0f;
        cfg.model.num_threads = 2;
        cfg.model.debug = 0;
        cfg.model.provider = "cpu";
        cfg.max_num_sentences = 1;
        cfg.silence_scale = 0.2f;

        const SherpaOnnxOfflineTts* engine = gSherpa.createTts(&cfg);
        if (!engine) {
            err = "Falha ao inicializar modelo TTS Piper (" + lang + ").";
            return nullptr;
        }
        ttsEngines_[lang] = engine;
        return engine;
    }

    VoskModel* ensureSttModel(const std::string& lang, std::string& err) {
        std::lock_guard lock(sttModelMutex_);
        if (auto it = sttModels_.find(lang); it != sttModels_.end() && it->second) {
            return it->second;
        }
        if (speechRoot_.empty()) {
            err = "Pasta Library\\speech nao encontrada. Instale o pacote Speech.";
            return nullptr;
        }
        const fs::path binDir = speechRoot_ / L"bin";
        {
            std::lock_guard apiLock(gApiMutex);
            if (!gVosk.loadFrom(binDir, err)) return nullptr;
        }
        const fs::path langDir = speechRoot_ / L"stt" / utf8ToWide(lang);
        std::error_code ec;
        if (!fs::is_directory(langDir, ec)) {
            err = "Modelo STT Vosk ausente para " + lang + ".";
            return nullptr;
        }
        const std::string dirStr = pathForCLib(langDir);
        VoskModel* model = gVosk.modelNew(dirStr.c_str());
        if (!model) {
            err = "Falha ao carregar modelo STT Vosk (" + lang + ").";
            return nullptr;
        }
        sttModels_[lang] = model;
        return model;
    }

    std::string buildGrammarJson() const {
        std::lock_guard lock(grammarMutex_);
        if (grammar_.empty()) return {};
        std::string json = "[";
        for (size_t i = 0; i < grammar_.size(); ++i) {
            if (i > 0) json += ", ";
            json += "\"" + escapeJsonString(grammar_[i]) + "\"";
        }
        json += ", \"[unk]\"]";
        return json;
    }

    bool synthesizeToPcm(const std::string& text, const std::string& lang,
                         double rate, double volume, uint64_t expectedGen, bool checkCancel,
                         std::vector<int16_t>& outPcm, int& outSampleRate, std::string& err) {
        outPcm.clear();
        outSampleRate = 0;
        const SherpaOnnxOfflineTts* engine = ensureTtsEngine(lang, err);
        if (!engine) return false;

        struct CancelCtx {
            const SpeechObject* self;
            uint64_t gen;
        } ctx{this, expectedGen};

        auto cb = [](const float*, int32_t, void* arg) -> int32_t {
            const auto* c = static_cast<const CancelCtx*>(arg);
            if (c->self->ttsStop_.load() || c->self->ttsGen_.load() != c->gen) return 0;
            return 1;
        };

        const float speed = float(std::clamp(rate, 0.5, 2.0));
        const SherpaOnnxGeneratedAudio* audio = (checkCancel && gSherpa.generateWithCb)
            ? gSherpa.generateWithCb(engine, text.c_str(), 0, speed, cb, &ctx)
            : gSherpa.generate(engine, text.c_str(), 0, speed);
        if (!audio) {
            err = "Falha ao sintetizar fala.";
            return false;
        }
        struct AudioGuard {
            const SherpaOnnxGeneratedAudio* ptr;
            ~AudioGuard() {
                if (ptr && gSherpa.destroyAudio) gSherpa.destroyAudio(ptr);
            }
        } guardAudio{audio};

        if (checkCancel && (ttsStop_.load() || ttsGen_.load() != expectedGen)) {
            return false;
        }
        if (!audio->samples || audio->n <= 0 || audio->sample_rate <= 0) {
            err = "Sintese TTS nao produziu amostras de audio.";
            return false;
        }
        const double gain = std::clamp(volume, 0.0, 100.0) / 100.0;
        outSampleRate = int(audio->sample_rate);
        outPcm.resize(size_t(audio->n));
        for (int32_t i = 0; i < audio->n; ++i) {
            const double scaled = std::clamp(double(audio->samples[i]) * gain, -1.0, 1.0);
            outPcm[size_t(i)] = int16_t(std::clamp<long>(std::lround(scaled * 32767.0), -32768, 32767));
        }
        return true;
    }

    void playPcmInterruptible(const std::vector<int16_t>& pcm, int sampleRate, uint64_t expectedGen) {
        if (pcm.empty() || sampleRate <= 0) return;

        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 1;
        wf.nSamplesPerSec = DWORD(sampleRate);
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2;
        wf.nAvgBytesPerSec = DWORD(sampleRate * 2);

        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HWAVEOUT hwo = nullptr;
        const MMRESULT res = ev
            ? waveOutOpen(&hwo, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(ev), 0, CALLBACK_EVENT)
            : MMSYSERR_ERROR;
        if (res != MMSYSERR_NOERROR || !hwo) {
            if (ev) CloseHandle(ev);
            return;
        }
        {
            std::lock_guard lock(waveOutMutex_);
            activeWaveOut_ = hwo;
        }

        WAVEHDR hdr{};
        hdr.lpData = reinterpret_cast<LPSTR>(const_cast<int16_t*>(pcm.data()));
        hdr.dwBufferLength = DWORD(pcm.size() * sizeof(int16_t));
        waveOutPrepareHeader(hwo, &hdr, sizeof(WAVEHDR));
        waveOutWrite(hwo, &hdr, sizeof(WAVEHDR));

        while (!(hdr.dwFlags & WHDR_DONE)) {
            if (ttsStop_.load() || ttsGen_.load() != expectedGen) {
                waveOutReset(hwo);
                break;
            }
            WaitForSingleObject(ev, 25);
        }

        waveOutUnprepareHeader(hwo, &hdr, sizeof(WAVEHDR));
        {
            std::lock_guard lock(waveOutMutex_);
            if (activeWaveOut_ == hwo) activeWaveOut_ = nullptr;
        }
        waveOutClose(hwo);
        CloseHandle(ev);
    }

    void ensureTtsThread() {
        std::lock_guard lock(ttsThreadMutex_);
        if (ttsThreadStarted_) return;
        ttsStop_.store(false);
        ttsThread_ = std::thread([this] { ttsWorkerLoop(); });
        ttsThreadStarted_ = true;
    }

    void ttsWorkerLoop() {
        while (!ttsStop_.load()) {
            TtsJob job;
            {
                std::unique_lock lock(ttsQueueMutex_);
                ttsCv_.wait(lock, [&] { return ttsStop_.load() || !ttsQueue_.empty(); });
                if (ttsStop_.load()) break;
                job = std::move(ttsQueue_.front());
                ttsQueue_.pop_front();
            }
            ttsActive_.store(true);
            if (job.generation == ttsGen_.load()) {
                std::vector<int16_t> pcm;
                int sr = 0;
                std::string err;
                if (synthesizeToPcm(job.text, job.lang, job.rate, job.volume, job.generation, true, pcm, sr, err)) {
                    if (!ttsStop_.load() && job.generation == ttsGen_.load()) {
                        playPcmInterruptible(pcm, sr, job.generation);
                    }
                } else if (!err.empty() && job.generation == ttsGen_.load()) {
                    setLastError(err);
                }
            }
            ttsActive_.store(false);
            if (ttsPending_.fetch_sub(1) <= 1) {
                ttsPending_.store(0);
            }
        }
    }

    void sttWorkerLoop() {
        std::string activeLang = currentLanguage();
        std::string err;
        VoskModel* model = ensureSttModel(activeLang, err);
        if (!model) {
            setLastError(err);
            sttRunning_.store(false);
            return;
        }

        auto makeRecognizer = [&](VoskModel* m) -> VoskRecognizer* {
            const std::string grm = buildGrammarJson();
            VoskRecognizer* r = (!grm.empty() && gVosk.recNewGrm)
                ? gVosk.recNewGrm(m, 16000.0f, grm.c_str())
                : gVosk.recNew(m, 16000.0f);
            if (r && gVosk.recSetWords) gVosk.recSetWords(r, 1);
            return r;
        };

        VoskRecognizer* rec = makeRecognizer(model);
        if (!rec) {
            setLastError("Falha ao inicializar reconhecedor Vosk.");
            sttRunning_.store(false);
            return;
        }

        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 1;
        wf.nSamplesPerSec = 16000;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2;
        wf.nAvgBytesPerSec = 32000;

        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HWAVEIN hwi = nullptr;
        const MMRESULT openRes = ev
            ? waveInOpen(&hwi, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(ev), 0, CALLBACK_EVENT)
            : MMSYSERR_ERROR;
        if (openRes != MMSYSERR_NOERROR || !hwi) {
            if (ev) CloseHandle(ev);
            gVosk.recFree(rec);
            setLastError("Nenhum microfone disponivel para reconhecimento de voz.");
            sttRunning_.store(false);
            return;
        }

        constexpr size_t BufCount = 4;
        constexpr size_t BufSamples = 1600; // 100 ms @ 16 kHz
        std::array<std::array<int16_t, BufSamples>, BufCount> bufs{};
        std::array<WAVEHDR, BufCount> hdrs{};

        for (size_t i = 0; i < BufCount; ++i) {
            hdrs[i].lpData = reinterpret_cast<LPSTR>(bufs[i].data());
            hdrs[i].dwBufferLength = DWORD(BufSamples * sizeof(int16_t));
            waveInPrepareHeader(hwi, &hdrs[i], sizeof(WAVEHDR));
            waveInAddBuffer(hwi, &hdrs[i], sizeof(WAVEHDR));
        }
        waveInStart(hwi);

        while (!sttStop_.load()) {
            if (sttLangDirty_.exchange(false)) {
                const std::string nextLang = currentLanguage();
                if (nextLang != activeLang) {
                    std::string loadErr;
                    VoskModel* nextModel = ensureSttModel(nextLang, loadErr);
                    if (nextModel) {
                        gVosk.recFree(rec);
                        model = nextModel;
                        activeLang = nextLang;
                        rec = makeRecognizer(model);
                        grammarDirty_.store(false);
                    } else {
                        setLastError(loadErr);
                    }
                }
            }
            if (grammarDirty_.exchange(false) && rec) {
                gVosk.recFree(rec);
                rec = makeRecognizer(model);
            }

            WaitForSingleObject(ev, 40);
            if (sttStop_.load()) break;

            for (size_t i = 0; i < BufCount; ++i) {
                if (!(hdrs[i].dwFlags & WHDR_DONE)) continue;
                const DWORD bytesRecorded = hdrs[i].dwBytesRecorded;
                if (bytesRecorded >= 2 && rec) {
                    const size_t nSamples = bytesRecorded / sizeof(int16_t);
                    int peak = 0;
                    for (size_t k = 0; k < nSamples; ++k) {
                        const int a = std::abs(int(bufs[i][k]));
                        if (a > peak) peak = a;
                    }
                    liveMicLevel_.store(std::clamp(double(peak) / 32768.0, 0.0, 1.0));

                    const int done = gVosk.recAccept(rec, hdrs[i].lpData, int(bytesRecorded));
                    if (done > 0) {
                        const char* res = gVosk.recResult(rec);
                        if (res) {
                            const std::string txt = stripUnkTokens(extractJsonStringField(res, "text"));
                            if (!txt.empty()) {
                                const double conf = extractVoskConfidence(res, true);
                                std::lock_guard lock(cycleMutex_);
                                if (pendingUtterances_.size() < 64) {
                                    pendingUtterances_.push_back(Utterance{txt, normalizeForMatch(txt), conf});
                                }
                                livePartial_.clear();
                            }
                        }
                    } else if (done == 0) {
                        const char* part = gVosk.recPartial(rec);
                        if (part) {
                            const std::string ptxt = stripUnkTokens(extractJsonStringField(part, "partial"));
                            std::lock_guard lock(cycleMutex_);
                            livePartial_ = ptxt;
                        }
                    }
                }
                if (!sttStop_.load()) {
                    waveInAddBuffer(hwi, &hdrs[i], sizeof(WAVEHDR));
                }
            }
        }

        waveInStop(hwi);
        waveInReset(hwi);
        for (size_t i = 0; i < BufCount; ++i) {
            waveInUnprepareHeader(hwi, &hdrs[i], sizeof(WAVEHDR));
        }
        waveInClose(hwi);
        CloseHandle(ev);
        if (rec) gVosk.recFree(rec);
        liveMicLevel_.store(0.0);
        sttRunning_.store(false);
    }

    fs::path speechRoot_;

    mutable std::mutex stateMutex_;
    std::string language_ = "pt-BR";
    std::string lastError_;
    std::string cacheLang_;
    std::string cacheError_;
    std::string cacheRecognize_;

    std::atomic<double> volume_{100.0};
    std::atomic<double> rate_{1.0};

    // TTS state
    std::mutex ttsEngineMutex_;
    std::map<std::string, const SherpaOnnxOfflineTts*> ttsEngines_;
    std::mutex ttsThreadMutex_;
    bool ttsThreadStarted_ = false;
    std::atomic<bool> ttsStop_{false};
    std::atomic<uint64_t> ttsGen_{0};
    std::atomic<int> ttsPending_{0};
    std::atomic<bool> ttsActive_{false};
    std::mutex ttsQueueMutex_;
    std::condition_variable ttsCv_;
    std::deque<TtsJob> ttsQueue_;
    std::thread ttsThread_;
    std::mutex waveOutMutex_;
    HWAVEOUT activeWaveOut_ = nullptr;

    // STT state
    std::mutex sttModelMutex_;
    std::map<std::string, VoskModel*> sttModels_;
    mutable std::mutex grammarMutex_;
    std::vector<std::string> grammar_;
    std::atomic<bool> grammarDirty_{false};
    std::atomic<bool> sttLangDirty_{false};
    std::atomic<bool> sttRunning_{false};
    std::atomic<bool> sttStop_{false};
    std::atomic<double> liveMicLevel_{0.0};
    std::thread sttThread_;

    // Cycle snapshot state
    mutable std::mutex cycleMutex_;
    std::deque<Utterance> pendingUtterances_;
    std::string livePartial_;
    std::string cycleText_;
    std::string cycleNormText_;
    std::string cyclePartial_;
    double cycleConfidence_ = 0.0;
    double cycleMicLevel_ = 0.0;
    bool cycleHasNewText_ = false;
    std::string cacheText_;
    std::string cachePartial_;
};

SpeechObject& asSpeech(int64_t h) {
    if (!h) throw Failure{91, "Instancia Speech ainda nao inicializada."};
    return *reinterpret_cast<SpeechObject*>(static_cast<uintptr_t>(h));
}

} // namespace

SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {
    const int32_t code = tlsErrorCode;
    if (message) *message = code ? tlsErrorMessage.c_str() : nullptr;
    tlsErrorCode = 0;
    return code;
}

SPX_EXPORT int64_t speech_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new SpeechObject())); });
}

SPX_EXPORT void speech_destroy(int64_t h) noexcept {
    clearError();
    delete reinterpret_cast<SpeechObject*>(static_cast<uintptr_t>(h));
}

SPX_EXPORT void speech_cycle(int64_t h) noexcept {
    guardVoid([&] { asSpeech(h).beginCycle(); });
}

SPX_EXPORT const char* speech_get_language(int64_t h) noexcept {
    return guard<const char*>("", [&] { return asSpeech(h).language(); });
}

SPX_EXPORT void speech_set_language(int64_t h, const char* lang) noexcept {
    guardVoid([&] { asSpeech(h).setLanguage(lang); });
}

SPX_EXPORT uint8_t speech_get_available(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).available() ? 1 : 0; });
}

SPX_EXPORT uint8_t speech_get_recognizer_available(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).recognizerAvailable() ? 1 : 0; });
}

SPX_EXPORT double speech_get_volume(int64_t h) noexcept {
    return guard<double>(100.0, [&] { return asSpeech(h).volume(); });
}

SPX_EXPORT void speech_set_volume(int64_t h, double v) noexcept {
    guardVoid([&] { asSpeech(h).setVolume(v); });
}

SPX_EXPORT double speech_get_rate(int64_t h) noexcept {
    return guard<double>(1.0, [&] { return asSpeech(h).rate(); });
}

SPX_EXPORT void speech_set_rate(int64_t h, double r) noexcept {
    guardVoid([&] { asSpeech(h).setRate(r); });
}

SPX_EXPORT uint8_t speech_get_speaking(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).speaking() ? 1 : 0; });
}

SPX_EXPORT uint8_t speech_get_listening(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).listening() ? 1 : 0; });
}

SPX_EXPORT void speech_set_listening(int64_t h, uint8_t on) noexcept {
    guardVoid([&] { asSpeech(h).setListening(on != 0); });
}

SPX_EXPORT uint8_t speech_get_has_new_text(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).hasNewText() ? 1 : 0; });
}

SPX_EXPORT const char* speech_get_text(int64_t h) noexcept {
    return guard<const char*>("", [&] { return asSpeech(h).text(); });
}

SPX_EXPORT const char* speech_get_partial_text(int64_t h) noexcept {
    return guard<const char*>("", [&] { return asSpeech(h).partialText(); });
}

SPX_EXPORT double speech_get_confidence(int64_t h) noexcept {
    return guard<double>(0.0, [&] { return asSpeech(h).confidence(); });
}

SPX_EXPORT double speech_get_mic_level(int64_t h) noexcept {
    return guard<double>(0.0, [&] { return asSpeech(h).micLevel(); });
}

SPX_EXPORT const char* speech_get_last_error(int64_t h) noexcept {
    return guard<const char*>("", [&] { return asSpeech(h).lastError(); });
}

SPX_EXPORT uint8_t speech_say(int64_t h, const char* text, uint8_t interrupt) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).say(text, interrupt != 0) ? 1 : 0; });
}

SPX_EXPORT void speech_stop_speaking(int64_t h) noexcept {
    guardVoid([&] { asSpeech(h).stopSpeaking(); });
}

SPX_EXPORT uint8_t speech_save_wav(int64_t h, const char* text, const char* file) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).saveWav(text, file) ? 1 : 0; });
}

SPX_EXPORT uint8_t speech_start_listening(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).startListening() ? 1 : 0; });
}

SPX_EXPORT void speech_stop_listening(int64_t h) noexcept {
    guardVoid([&] { asSpeech(h).stopListening(); });
}

SPX_EXPORT uint8_t speech_set_grammar(int64_t h, const char* cmds) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).setGrammar(cmds) ? 1 : 0; });
}

SPX_EXPORT uint8_t speech_add_command(int64_t h, const char* phrase) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).addCommand(phrase) ? 1 : 0; });
}

SPX_EXPORT void speech_clear_grammar(int64_t h) noexcept {
    guardVoid([&] { asSpeech(h).clearGrammar(); });
}

SPX_EXPORT uint8_t speech_said(int64_t h, const char* phrase, double minConf) noexcept {
    return guard<uint8_t>(0, [&] { return asSpeech(h).said(phrase, minConf) ? 1 : 0; });
}

SPX_EXPORT const char* speech_recognize_wav(int64_t h, const char* file) noexcept {
    return guard<const char*>("", [&] { return asSpeech(h).recognizeWav(file); });
}

SPX_EXPORT void speech_clear(int64_t h) noexcept {
    guardVoid([&] { asSpeech(h).clear(); });
}
