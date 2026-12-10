#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#define SPX_EXPORT extern "C" __declspec(dllexport)

namespace {
constexpr size_t MaxBody = 1024 * 1024;
constexpr size_t MaxHeaders = 16 * 1024;
constexpr size_t MaxInstances = 32;
constexpr unsigned MaxInFlight = 16;

enum class HttpError : int32_t { None = 0, Transport = 1, Timeout = 2, Tls = 3, Cancelled = 4, Limit = 5 };

struct Failure { int32_t code; std::string message; };
thread_local int32_t tlsErrorCode = 0;
thread_local std::string tlsErrorMessage;

inline void clearError() noexcept { tlsErrorCode = 0; tlsErrorMessage.clear(); }

template<class R, class F> R guard(R fallback, F&& op) noexcept {
    clearError();
    try { return op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; return fallback; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria Http insuficiente."; return fallback; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no Http."; return fallback; }
}
template<class F> void guardVoid(F&& op) noexcept {
    clearError();
    try { op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria Http insuficiente."; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no Http."; }
}

const char* errorDescription(HttpError status) noexcept {
    switch (status) {
    case HttpError::None: return "";
    case HttpError::Timeout: return "Tempo limite da requisicao Http excedido.";
    case HttpError::Tls: return "Nao foi possivel estabelecer uma conexao TLS valida.";
    case HttpError::Cancelled: return "Requisicao Http cancelada.";
    case HttpError::Limit: return "Resposta Http excede os limites de tamanho.";
    default: return "Falha de transporte Http.";
    }
}

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

std::string trimOws(std::string_view s) {
    const auto first = s.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return std::string(s.substr(first, s.find_last_not_of(" \t") - first + 1));
}

bool isToken(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               std::string_view("!#$%&'*+-.^_`|~").find(char(c)) != std::string_view::npos;
    });
}

void validateUtf8(std::string_view bytes) {
    size_t i = 0;
    while (i < bytes.size()) {
        const uint8_t b0 = static_cast<uint8_t>(bytes[i]);
        if (b0 < 0x80) { ++i; continue; }
        uint32_t cp = 0;
        size_t need = 0;
        if ((b0 & 0xE0) == 0xC0) { cp = b0 & 0x1F; need = 1; }
        else if ((b0 & 0xF0) == 0xE0) { cp = b0 & 0x0F; need = 2; }
        else if ((b0 & 0xF8) == 0xF0) { cp = b0 & 0x07; need = 3; }
        else throw Failure{1005, "Sequencia UTF-8 invalida."};
        if (i + need >= bytes.size()) throw Failure{1005, "Sequencia UTF-8 truncada."};
        for (size_t k = 1; k <= need; ++k) {
            const uint8_t bk = static_cast<uint8_t>(bytes[i + k]);
            if ((bk & 0xC0) != 0x80) throw Failure{1005, "Sequencia UTF-8 invalida."};
            cp = (cp << 6) | (bk & 0x3F);
        }
        const bool overlong = (need == 1 && cp < 0x80) || (need == 2 && cp < 0x800) || (need == 3 && cp < 0x10000);
        if (overlong || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            throw Failure{1005, "Ponto de codigo UTF-8 invalido."};
        i += need + 1;
    }
}

std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) throw Failure{1005, "Texto UTF-8 invalido."};
    std::wstring out(size_t(n), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), out.data(), n))
        throw Failure{1005, "Falha na conversao UTF-8."};
    return out;
}

std::string wideToUtf8(const wchar_t* ptr, size_t len) {
    if (!ptr || len == 0) return {};
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, ptr, int(len), nullptr, 0, nullptr, nullptr);
    if (n <= 0) throw Failure{1005, "Sequencia UTF-16 invalida."};
    std::string out(size_t(n), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, ptr, int(len), out.data(), n, nullptr, nullptr))
        throw Failure{1005, "Falha na conversao UTF-16 para UTF-8."};
    return out;
}

std::string cp1252ToUtf8(std::string_view bytes) {
    static constexpr uint16_t kHigh[32] = {
        0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x017D,0x008F,
        0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x017E,0x0178
    };
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char c : bytes) {
        uint32_t cp = c;
        if (c >= 0x80 && c <= 0x9F) cp = kHigh[c - 0x80];
        if (cp < 0x80) out.push_back(char(cp));
        else if (cp < 0x800) {
            out.push_back(char(0xC0 | (cp >> 6)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(char(0xE0 | (cp >> 12)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

struct ParsedUrl {
    bool https = false;
    std::wstring host;
    INTERNET_PORT port = 0;
    std::wstring pathAndQuery;
};

ParsedUrl parseAndValidateUrl(std::string_view raw) {
    if (raw.empty() || raw.size() > 8192)
        throw Failure{5, "URL Http invalida."};
    for (unsigned char c : raw)
        if (c <= 32 || c == 127) throw Failure{5, "URL Http invalida."};
    if (raw.find('#') != std::string_view::npos)
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};

    const auto schemeEnd = raw.find("://");
    if (schemeEnd == std::string_view::npos)
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
    const auto scheme = lowerAscii(raw.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https")
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};

    const auto authStart = schemeEnd + 3;
    const auto authEnd = raw.find_first_of("/?", authStart);
    const auto authority = raw.substr(authStart, authEnd == std::string_view::npos ? raw.size() - authStart : authEnd - authStart);
    if (authority.empty() || authority.find('@') != std::string_view::npos)
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};

    std::string_view hostPart = authority;
    std::string_view portPart;
    if (authority.front() == '[') {
        const auto close = authority.find(']');
        if (close == std::string_view::npos || close <= 1)
            throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
        hostPart = authority.substr(1, close - 1);
        if (close + 1 < authority.size()) {
            if (authority[close + 1] != ':')
                throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
            portPart = authority.substr(close + 2);
        }
    } else {
        const auto colon = authority.rfind(':');
        if (colon != std::string_view::npos) {
            hostPart = authority.substr(0, colon);
            portPart = authority.substr(colon + 1);
        }
    }
    if (hostPart.empty())
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};

    INTERNET_PORT port = (scheme == "https") ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    if (!portPart.empty()) {
        if (portPart.size() > 5 || !std::all_of(portPart.begin(), portPart.end(), [](unsigned char c) { return c >= '0' && c <= '9'; }))
            throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
        const unsigned long parsed = std::stoul(std::string(portPart));
        if (parsed < 1 || parsed > 65535)
            throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
        port = static_cast<INTERNET_PORT>(parsed);
    } else if (authority.back() == ':') {
        throw Failure{5, "Use URL http:// ou https:// absoluta, sem credenciais ou fragmento."};
    }

    std::string path = (authEnd == std::string_view::npos) ? "/" : std::string(raw.substr(authEnd));
    if (path.empty() || path.front() == '?') path.insert(path.begin(), '/');

    ParsedUrl out;
    out.https = (scheme == "https");
    out.host = utf8ToWide(hostPart);
    out.port = port;
    out.pathAndQuery = utf8ToWide(path);
    return out;
}

struct HttpRequest {
    std::string method;
    ParsedUrl url;
    std::string body;
    std::map<std::string, std::string> headers;
    int timeoutMs = 30000;
};

struct HttpResponse {
    int32_t status = 0;
    HttpError error = HttpError::None;
    std::string body;
    std::string description;
    std::map<std::string, std::string> headers;
};

struct Operation {
    std::mutex mutex;
    HINTERNET activeRequest = nullptr;
    HINTERNET activeConnect = nullptr;
    std::atomic_bool cancelled{false};
    std::shared_ptr<const HttpResponse> response;

    void setHandles(HINTERNET conn, HINTERNET req) {
        std::lock_guard lock(mutex);
        activeConnect = conn;
        activeRequest = req;
    }
    void closeHandles() {
        HINTERNET req = nullptr, conn = nullptr;
        {
            std::lock_guard lock(mutex);
            req = activeRequest; activeRequest = nullptr;
            conn = activeConnect; activeConnect = nullptr;
        }
        if (req) WinHttpCloseHandle(req);
        if (conn) WinHttpCloseHandle(conn);
    }
    void cancel() noexcept {
        cancelled.store(true);
        closeHandles();
    }
    std::shared_ptr<const HttpResponse> result() const noexcept {
        return std::atomic_load(&response);
    }
    void complete(HttpResponse value) {
        std::atomic_store(&response, std::make_shared<const HttpResponse>(std::move(value)));
    }
};

std::mutex gSessionMutex;
HINTERNET gSession = nullptr;
size_t gInstanceCount = 0;
std::atomic<unsigned> gInFlight{0};

HINTERNET sharedSession() {
    std::lock_guard lock(gSessionMutex);
    if (!gSession) {
        gSession = WinHttpOpen(L"ScriptPIE/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!gSession) {
            gSession = WinHttpOpen(L"ScriptPIE/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        }
    }
    return gSession;
}

bool isTlsWinHttpError(DWORD err) noexcept {
    switch (err) {
    case ERROR_WINHTTP_SECURE_FAILURE:
    case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
    case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
    case ERROR_WINHTTP_SECURE_INVALID_CA:
    case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
    case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
    case ERROR_WINHTTP_SECURE_INVALID_CERT:
    case ERROR_WINHTTP_SECURE_CERT_REVOKED:
    case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE:
    case ERROR_WINHTTP_CLIENT_AUTH_CERT_NEEDED:
        return true;
    default:
        return false;
    }
}

void runOperation(std::shared_ptr<Operation> op, HttpRequest req) {
    struct TicketGuard {
        ~TicketGuard() { gInFlight.fetch_sub(1); }
    } ticketGuard;
    struct HandleGuard {
        std::shared_ptr<Operation>& op;
        ~HandleGuard() { op->closeHandles(); }
    } handleGuard{op};

    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(req.timeoutMs);
    auto remainingMs = [&]() -> int {
        const auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        return rem > 0 ? int(rem) : 0;
    };

    HttpResponse res;
    auto finishWith = [&](HttpError err) {
        res.error = err;
        res.description = errorDescription(err);
        if (err != HttpError::None) res.body.clear();
        op->complete(std::move(res));
    };

    if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }
    if (remainingMs() <= 0) { finishWith(HttpError::Timeout); return; }

    HINTERNET session = sharedSession();
    if (!session) { finishWith(HttpError::Transport); return; }

    HINTERNET conn = WinHttpConnect(session, req.url.host.c_str(), req.url.port, 0);
    if (!conn) { finishWith(op->cancelled.load() ? HttpError::Cancelled : HttpError::Transport); return; }

    const std::wstring wmethod = utf8ToWide(req.method);
    const DWORD flags = req.url.https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(conn, wmethod.c_str(), req.url.pathAndQuery.c_str(),
                                        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        WinHttpCloseHandle(conn);
        finishWith(op->cancelled.load() ? HttpError::Cancelled : HttpError::Transport);
        return;
    }

    op->setHandles(conn, hReq);
    if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }

    const DWORD disableFlags = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    WinHttpSetOption(hReq, WINHTTP_OPTION_DISABLE_FEATURE, const_cast<DWORD*>(&disableFlags), sizeof(disableFlags));

    const int initTimeout = std::max(1, remainingMs());
    WinHttpSetTimeouts(hReq, initTimeout, initTimeout, initTimeout, initTimeout);

    std::wstring headerBlock;
    for (const auto& [k, v] : req.headers) {
        headerBlock += utf8ToWide(k);
        headerBlock += L": ";
        headerBlock += utf8ToWide(v);
        headerBlock += L"\r\n";
    }

    const LPCWSTR hdrPtr = headerBlock.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headerBlock.c_str();
    const DWORD hdrLen = headerBlock.empty() ? 0 : DWORD(headerBlock.size());
    LPVOID bodyPtr = req.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(req.body.data());
    const DWORD bodyLen = DWORD(req.body.size());

    auto mapWinError = [&](DWORD err) -> HttpError {
        if (op->cancelled.load()) return HttpError::Cancelled;
        if (err == ERROR_WINHTTP_TIMEOUT || remainingMs() <= 0) return HttpError::Timeout;
        if (isTlsWinHttpError(err)) return HttpError::Tls;
        if (err == ERROR_WINHTTP_OPERATION_CANCELLED) return HttpError::Cancelled;
        return HttpError::Transport;
    };

    if (!WinHttpSendRequest(hReq, hdrPtr, hdrLen, bodyPtr, bodyLen, bodyLen, 0)) {
        finishWith(mapWinError(GetLastError()));
        return;
    }
    if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }

    const int recvTimeout = remainingMs();
    if (recvTimeout <= 0) { finishWith(HttpError::Timeout); return; }
    WinHttpSetTimeouts(hReq, recvTimeout, recvTimeout, recvTimeout, recvTimeout);

    if (!WinHttpReceiveResponse(hReq, nullptr)) {
        finishWith(mapWinError(GetLastError()));
        return;
    }
    if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }

    DWORD statusCode = 0, statusSize = sizeof(statusCode);
    if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
        res.status = int32_t(statusCode);
    }

    // Parse raw CRLF headers
    DWORD rawLen = 0;
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                        WINHTTP_NO_OUTPUT_BUFFER, &rawLen, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && rawLen > 0) {
        if (rawLen > (MaxHeaders + 1024) * sizeof(wchar_t)) {
            finishWith(HttpError::Limit);
            return;
        }
        std::wstring rawBuf(rawLen / sizeof(wchar_t), L'\0');
        if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                                rawBuf.data(), &rawLen, WINHTTP_NO_HEADER_INDEX)) {
            const std::string rawUtf8 = wideToUtf8(rawBuf.data(), rawLen / sizeof(wchar_t));
            size_t pos = rawUtf8.find("\r\n"); // skip HTTP status line
            size_t headerBytes = 0;
            while (pos != std::string::npos) {
                pos += 2;
                const size_t next = rawUtf8.find("\r\n", pos);
                const std::string_view line = (next == std::string::npos)
                    ? std::string_view(rawUtf8).substr(pos)
                    : std::string_view(rawUtf8).substr(pos, next - pos);
                if (!line.empty()) {
                    const size_t colon = line.find(':');
                    if (colon != std::string_view::npos) {
                        const std::string key = lowerAscii(trimOws(line.substr(0, colon)));
                        const std::string val = trimOws(line.substr(colon + 1));
                        headerBytes += key.size() + val.size() + 4;
                        if (headerBytes > MaxHeaders) { finishWith(HttpError::Limit); return; }
                        auto it = res.headers.find(key);
                        if (it == res.headers.end()) res.headers.emplace(key, val);
                        else if (key != "set-cookie") it->second += ", " + val;
                    }
                }
                pos = next;
            }
        }
    }

    // Read body with 1 MiB limit + deadline check (HEAD and 204 have no body)
    if (lowerAscii(req.method) != "head" && res.status != 204 && res.status != 304) {
        std::vector<char> chunk(16384);
        for (;;) {
            if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }
            const int rem = remainingMs();
            if (rem <= 0) { finishWith(HttpError::Timeout); return; }
            WinHttpSetTimeouts(hReq, rem, rem, rem, rem);

            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hReq, &avail)) {
                finishWith(mapWinError(GetLastError()));
                return;
            }
            if (avail == 0) break;
            while (avail > 0) {
                if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }
                const DWORD toRead = std::min<DWORD>(avail, DWORD(chunk.size()));
                DWORD got = 0;
                if (!WinHttpReadData(hReq, chunk.data(), toRead, &got)) {
                    finishWith(mapWinError(GetLastError()));
                    return;
                }
                if (got == 0) break;
                if (res.body.size() + got > MaxBody) { finishWith(HttpError::Limit); return; }
                res.body.append(chunk.data(), got);
                avail -= got;
            }
        }
    }

    if (op->cancelled.load()) { finishWith(HttpError::Cancelled); return; }
    if (res.status == 0) { finishWith(HttpError::Transport); return; }
    finishWith(HttpError::None);
}

std::string decodeResponseTextUtf8(const HttpResponse& reply) {
    if (reply.body.empty()) return {};
    auto content = reply.headers.find("content-type");
    const std::string mime = lowerAscii(content == reply.headers.end() ? std::string_view{} : std::string_view(content->second));
    const std::string media = trimOws(std::string_view(mime).substr(0, mime.find(';')));
    std::string_view body = reply.body;
    std::string charset = "utf-8";
    if (media != "application/json" && !(media.size() >= 5 && media.substr(media.size() - 5) == "+json")) {
        for (auto pos = mime.find(';'); pos != std::string::npos;) {
            const auto end = mime.find(';', pos + 1);
            const auto part = std::string_view(mime).substr(pos + 1, end == std::string::npos ? end : end - pos - 1);
            pos = end;
            const auto eq = part.find('=');
            if (eq == std::string_view::npos || trimOws(part.substr(0, eq)) != "charset") continue;
            charset = trimOws(part.substr(eq + 1));
            if (charset.size() >= 2 && charset.front() == '"' && charset.back() == '"')
                charset = charset.substr(1, charset.size() - 2);
            break;
        }
    }
    if (charset == "utf-8" || charset == "utf8" || charset == "us-ascii") {
        if (charset != "us-ascii" && body.substr(0, 3) == "\xEF\xBB\xBF") body.remove_prefix(3);
        if (charset == "us-ascii" && std::any_of(body.begin(), body.end(), [](unsigned char c) { return c > 127; }))
            throw Failure{1005, "Resposta Http nao corresponde a US-ASCII."};
        validateUtf8(body);
        return std::string(body);
    }
    if (charset == "windows-1252" || charset == "cp1252")
        return cp1252ToUtf8(body);
    if (charset == "iso-8859-1" || charset == "latin1") {
        std::string decoded;
        decoded.reserve(body.size() * 2);
        for (unsigned char c : body) {
            if (c < 128) decoded.push_back(char(c));
            else {
                decoded.push_back(char(0xC0 | (c >> 6)));
                decoded.push_back(char(0x80 | (c & 0x3F)));
            }
        }
        return decoded;
    }
    if (charset == "utf-16" || charset == "utf-16le" || charset == "utf-16be") {
        const bool le = body.size() >= 2 && uint8_t(body[0]) == 0xFF && uint8_t(body[1]) == 0xFE;
        const bool be = body.size() >= 2 && uint8_t(body[0]) == 0xFE && uint8_t(body[1]) == 0xFF;
        if ((charset == "utf-16le" && be) || (charset == "utf-16be" && le))
            throw Failure{1005, "BOM incompativel com o charset Http."};
        if (le || be) body.remove_prefix(2);
        if (body.size() % 2 != 0)
            throw Failure{1005, "Resposta Http com unidade UTF-16 incompleta."};
        std::wstring units(body.size() / 2, L'\0');
        const bool swapBytes = be || (!le && charset != "utf-16le");
        for (size_t i = 0; i < units.size(); ++i) {
            const uint8_t b0 = static_cast<uint8_t>(body[i * 2]);
            const uint8_t b1 = static_cast<uint8_t>(body[i * 2 + 1]);
            units[i] = swapBytes ? wchar_t((uint16_t(b0) << 8) | b1) : wchar_t((uint16_t(b1) << 8) | b0);
        }
        return wideToUtf8(units.data(), units.size());
    }
    throw Failure{1005, "Charset da resposta Http nao suportado."};
}

class HttpObject {
    std::map<std::string, std::string> headers_;
    std::shared_ptr<Operation> operation_;
    std::thread worker_;
    int32_t timeoutMs_ = 30000;
    std::string textCache_;
    std::string errCache_;
    std::string headerCache_;

    void joinFinishedWorker() {
        if (worker_.joinable()) {
            if (operation_) operation_->cancel();
            worker_.join();
        }
    }
public:
    HttpObject() {
        std::lock_guard lock(gSessionMutex);
        if (gInstanceCount >= MaxInstances)
            throw Failure{1003, "Limite de 32 instancias Http simultaneas."};
        ++gInstanceCount;
    }
    ~HttpObject() {
        joinFinishedWorker();
        std::lock_guard lock(gSessionMutex);
        if (gInstanceCount > 0) --gInstanceCount;
    }

    int64_t timeoutMs() const noexcept { return timeoutMs_; }
    void setTimeoutMs(int64_t ms) {
        if (ms < 1 || ms > 600000) throw Failure{5, "Http.TimeoutMs aceita de 1 a 600000 ms."};
        timeoutMs_ = int32_t(ms);
    }

    bool busy() const noexcept { return operation_ && !operation_->result(); }
    bool done() const noexcept { return operation_ && bool(operation_->result()); }
    int64_t status() const noexcept {
        auto r = operation_ ? operation_->result() : nullptr;
        return r ? int64_t(r->status) : 0;
    }
    int64_t errorCode() const noexcept {
        auto r = operation_ ? operation_->result() : nullptr;
        return r ? int64_t(r->error) : 0;
    }
    const char* errorText() {
        auto r = operation_ ? operation_->result() : nullptr;
        errCache_ = r ? r->description : std::string();
        return errCache_.c_str();
    }
    const char* responseText() {
        auto r = operation_ ? operation_->result() : nullptr;
        textCache_ = r ? decodeResponseTextUtf8(*r) : std::string();
        return textCache_.c_str();
    }

    bool cancel() noexcept {
        if (!operation_ || operation_->result()) return false;
        operation_->cancel();
        return true;
    }

    bool clearHeaders() noexcept {
        headers_.clear();
        return true;
    }

    bool setHeader(const char* rawName, const char* rawValue) {
        const std::string name = lowerAscii(rawName ? std::string_view(rawName) : std::string_view{});
        if (!isToken(name) || name.size() > 128) throw Failure{5, "Nome de cabecalho Http invalido."};
        static const std::set<std::string> managed{
            "host","content-length","transfer-encoding","connection","proxy-connection",
            "proxy-authorization","upgrade","expect","te","trailer"
        };
        if (managed.count(name)) throw Failure{5, "Cabecalho controlado pelo transporte Http."};
        const std::string value = rawValue ? std::string(rawValue) : std::string();
        if (std::any_of(value.begin(), value.end(), [](unsigned char c) { return (c < 32 && c != '\t') || c >= 127; }))
            throw Failure{5, "Valor de cabecalho Http deve ser ASCII sem controles."};
        size_t size = name.size() + value.size() + 4;
        for (const auto& [k, v] : headers_) if (k != name) size += k.size() + v.size() + 4;
        if (size > MaxHeaders || (!headers_.count(name) && headers_.size() >= 64))
            throw Failure{1003, "Limite de cabecalhos Http excedido."};
        headers_[name] = value;
        return true;
    }

    const char* getResponseHeader(const char* rawName) {
        const std::string name = lowerAscii(rawName ? std::string_view(rawName) : std::string_view{});
        if (!isToken(name) || name.size() > 128) throw Failure{5, "Nome de cabecalho Http invalido."};
        auto r = operation_ ? operation_->result() : nullptr;
        if (r) {
            if (auto found = r->headers.find(name); found != r->headers.end()) {
                headerCache_ = found->second;
                return headerCache_.c_str();
            }
        }
        headerCache_.clear();
        return headerCache_.c_str();
    }

    bool send(const char* rawMethod, const char* rawUrl, const char* rawBody) {
        if (busy()) throw Failure{52, "Http ja tem uma requisicao em andamento."};
        if (worker_.joinable()) worker_.join();

        HttpRequest req;
        req.method = rawMethod ? std::string(rawMethod) : std::string();
        if (!isToken(req.method) || req.method.size() > 32) throw Failure{5, "Metodo Http invalido."};
        req.url = parseAndValidateUrl(rawUrl ? std::string_view(rawUrl) : std::string_view{});
        req.body = rawBody ? std::string(rawBody) : std::string();
        if (req.body.size() > MaxBody) throw Failure{14, "Corpo Http excede 1 MiB."};
        validateUtf8(req.body);
        req.headers = headers_;
        req.timeoutMs = timeoutMs_;

        if (gInFlight.fetch_add(1) >= MaxInFlight) {
            gInFlight.fetch_sub(1);
            throw Failure{1003, "Limite de 16 requisicoes Http simultaneas."};
        }

        auto op = std::make_shared<Operation>();
        operation_ = op;
        try {
            worker_ = std::thread(runOperation, op, std::move(req));
        } catch (...) {
            gInFlight.fetch_sub(1);
            operation_.reset();
            throw Failure{57, "Falha ao agendar requisicao Http."};
        }
        return true;
    }
};

HttpObject& asHttp(int64_t h) {
    if (!h) throw Failure{91, "Instancia Http ainda nao inicializada."};
    return *reinterpret_cast<HttpObject*>(static_cast<uintptr_t>(h));
}
} // namespace

SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {
    const int32_t code = tlsErrorCode;
    if (message) *message = code ? tlsErrorMessage.c_str() : nullptr;
    tlsErrorCode = 0;
    return code;
}

SPX_EXPORT int64_t http_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new HttpObject())); });
}
SPX_EXPORT void http_destroy(int64_t h) noexcept {
    clearError();
    delete reinterpret_cast<HttpObject*>(static_cast<uintptr_t>(h));
}
SPX_EXPORT int64_t http_get_timeout(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asHttp(h).timeoutMs(); }); }
SPX_EXPORT void http_set_timeout(int64_t h, int64_t v) noexcept { guardVoid([&] { asHttp(h).setTimeoutMs(v); }); }
SPX_EXPORT uint8_t http_get_busy(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asHttp(h).busy() ? 1 : 0; }); }
SPX_EXPORT uint8_t http_get_done(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asHttp(h).done() ? 1 : 0; }); }
SPX_EXPORT int64_t http_get_status(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asHttp(h).status(); }); }
SPX_EXPORT int64_t http_get_error_code(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asHttp(h).errorCode(); }); }
SPX_EXPORT const char* http_get_error_text(int64_t h) noexcept { return guard<const char*>("", [&] { return asHttp(h).errorText(); }); }
SPX_EXPORT const char* http_get_response_text(int64_t h) noexcept { return guard<const char*>("", [&] { return asHttp(h).responseText(); }); }
SPX_EXPORT uint8_t http_send(int64_t h, const char* method, const char* url, const char* body) noexcept {
    return guard<uint8_t>(0, [&] { return asHttp(h).send(method, url, body) ? 1 : 0; });
}
SPX_EXPORT uint8_t http_set_header(int64_t h, const char* name, const char* value) noexcept {
    return guard<uint8_t>(0, [&] { return asHttp(h).setHeader(name, value) ? 1 : 0; });
}
SPX_EXPORT uint8_t http_clear_headers(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asHttp(h).clearHeaders() ? 1 : 0; });
}
SPX_EXPORT uint8_t http_cancel(int64_t h) noexcept {
    return guard<uint8_t>(0, [&] { return asHttp(h).cancel() ? 1 : 0; });
}
SPX_EXPORT const char* http_get_response_header(int64_t h, const char* name) noexcept {
    return guard<const char*>("", [&] { return asHttp(h).getResponseHeader(name); });
}
