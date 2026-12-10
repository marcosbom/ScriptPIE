#include "Core/ProjectSource.h"
#include "Platform.Windows/WindowsNative.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace pie;
constexpr size_t HttpMaxBody = 1024 * 1024;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
bool noDevice(const std::string&, PropertyInfo&) { return false; }

std::string asciiLower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}
std::string trimAscii(std::string s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

class Fixture {
    SOCKET listen_ = INVALID_SOCKET;
    uint16_t port_ = 0;
    std::atomic_bool stop_{false};
    std::thread acceptThread_;
    std::mutex clientsMutex_;
    std::vector<SOCKET> activeSockets_;
    std::vector<std::thread> workers_;

    static void sendAll(SOCKET sock, const std::string& data) {
        size_t sent = 0;
        while (sent < data.size()) {
            int chunk = static_cast<int>(std::min<size_t>(data.size() - sent, 65536));
            int n = ::send(sock, data.data() + sent, chunk, 0);
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }
    }

    static void respond(SOCKET sock, int code, const std::string& body, const std::string& headers = {}, bool sendBody = true) {
        std::string head = "HTTP/1.1 " + std::to_string(code) + " Result\r\n"
            + "Content-Length: " + std::to_string(body.size()) + "\r\n"
            + "Connection: close\r\n"
            + headers
            + "\r\n";
        sendAll(sock, head);
        if (sendBody && !body.empty()) sendAll(sock, body);
        ::shutdown(sock, SD_BOTH);
    }

    void handleClient(SOCKET sock) {
        DWORD timeoutMs = 4000;
        ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
        ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

        std::string bytes;
        bytes.reserve(4096);
        size_t headerEnd = std::string::npos;
        size_t contentLength = 0;
        bool parsedHeaders = false;
        std::string method, path, sample;
        bool hasCookie = false;

        char buf[4096];
        while (!stop_.load()) {
            int n = ::recv(sock, buf, sizeof(buf), 0);
            if (n <= 0) break;
            bytes.append(buf, static_cast<size_t>(n));
            if (!parsedHeaders) {
                headerEnd = bytes.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    parsedHeaders = true;
                    std::string headBlock = bytes.substr(0, headerEnd);
                    size_t lineEnd = headBlock.find("\r\n");
                    std::string reqLine = headBlock.substr(0, lineEnd);
                    size_t sp1 = reqLine.find(' ');
                    size_t sp2 = sp1 == std::string::npos ? std::string::npos : reqLine.find(' ', sp1 + 1);
                    if (sp1 == std::string::npos || sp2 == std::string::npos) {
                        ::closesocket(sock);
                        return;
                    }
                    method = reqLine.substr(0, sp1);
                    path = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
                    size_t pos = lineEnd == std::string::npos ? headBlock.size() : lineEnd + 2;
                    while (pos < headBlock.size()) {
                        size_t next = headBlock.find("\r\n", pos);
                        std::string line = headBlock.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
                        size_t colon = line.find(':');
                        if (colon != std::string::npos) {
                            std::string key = asciiLower(trimAscii(line.substr(0, colon)));
                            std::string val = trimAscii(line.substr(colon + 1));
                            if (key == "content-length") contentLength = static_cast<size_t>(std::strtoull(val.c_str(), nullptr, 10));
                            else if (key == "x-sample") sample = val;
                            else if (key == "cookie") hasCookie = true;
                        }
                        if (next == std::string::npos) break;
                        pos = next + 2;
                    }
                }
            }
            if (parsedHeaders && bytes.size() >= headerEnd + 4 + contentLength) break;
        }

        if (parsedHeaders && !stop_.load()) {
            std::string body = bytes.substr(headerEnd + 4, contentLength);
            if (path == "/slow") {
                for (int i = 0; i < 70 && !stop_.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
                if (!stop_.load()) respond(sock, 200, "slow");
            } else if (path == "/large") {
                respond(sock, 200, std::string(HttpMaxBody + 1, 'a'));
            } else if (path == "/401") {
                respond(sock, 401, "denied");
            } else if (path == "/405") {
                respond(sock, 405, "method");
            } else if (path == "/429") {
                respond(sock, 429, "wait", "Retry-After: 7\r\n");
            } else if (path == "/500") {
                respond(sock, 500, "server");
            } else if (path == "/redirect") {
                respond(sock, 302, "redirect", "Location: /fast\r\n");
            } else if (path == "/cookie") {
                respond(sock, 200, "issued", "Set-Cookie: example=secret; Path=/\r\n");
            } else if (path == "/cookie-check") {
                respond(sock, 200, hasCookie ? "leaked" : "isolated");
            } else if (path == "/head") {
                respond(sock, 200, "", "X-Head: ok\r\n", false);
            } else if (path == "/empty") {
                respond(sock, 204, "", "", false);
            } else if (path == "/charset") {
                respond(sock, 200, "a\xe7\xe3o", "Content-Type: text/plain; charset=windows-1252\r\n");
            } else {
                respond(sock, 200, method + "|" + path + "|" + sample + "|" + body, "Content-Type: text/plain; charset=utf-8\r\n");
            }
        }
        ::closesocket(sock);
    }

public:
    Fixture() {
        WSADATA wsa{};
        check(::WSAStartup(MAKEWORD(2, 2), &wsa) == 0, "WSAStartup");
        listen_ = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        check(listen_ != INVALID_SOCKET, "listen socket");
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        check(::bind(listen_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "bind loopback");
        int len = sizeof(addr);
        check(::getsockname(listen_, reinterpret_cast<sockaddr*>(&addr), &len) == 0, "getsockname");
        port_ = ntohs(addr.sin_port);
        check(::listen(listen_, SOMAXCONN) == 0, "listen");

        acceptThread_ = std::thread([this] {
            while (!stop_.load()) {
                fd_set readSet;
                FD_ZERO(&readSet);
                FD_SET(listen_, &readSet);
                timeval tv{0, 15000};
                int ready = ::select(0, &readSet, nullptr, nullptr, &tv);
                if (ready <= 0) continue;
                SOCKET client = ::accept(listen_, nullptr, nullptr);
                if (client == INVALID_SOCKET) continue;
                std::lock_guard lock(clientsMutex_);
                if (stop_.load()) {
                    ::closesocket(client);
                    break;
                }
                activeSockets_.push_back(client);
                workers_.emplace_back(&Fixture::handleClient, this, client);
            }
        });
    }

    ~Fixture() {
        stop_.store(true);
        if (listen_ != INVALID_SOCKET) {
            ::closesocket(listen_);
            listen_ = INVALID_SOCKET;
        }
        if (acceptThread_.joinable()) acceptThread_.join();
        {
            std::lock_guard lock(clientsMutex_);
            for (SOCKET s : activeSockets_) ::shutdown(s, SD_BOTH);
        }
        for (auto& t : workers_) if (t.joinable()) t.join();
        ::WSACleanup();
    }

    std::string url(const char* path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }
};

Program compileHttp(const std::string& main, const std::string& routines = {}, const std::string& initExtra = {}) {
    const auto plan = prepareIncludes("#Library \"Http.spx\"\n" + initExtra);
    const auto decls = loadSpxLibraries(plan, SCRIPTPIE_LIBRARY_DIR);
    auto p = compileSources(main, routines, &plan.initialization, {}, noDevice, decls);
    p.nativeServices = windowsNativeServices();
    return p;
}

int64_t integer(const Runtime& runtime, const std::string& key) {
    return std::get<int64_t>(runtime.variables().at(key));
}
std::string text(const Runtime& runtime, const char* key) {
    return display(runtime.variables().at(key));
}
void waitUntil(const std::function<bool()>& done, int timeoutMs = 8000) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (!done() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    check(done(), "timed out waiting for local fixture");
}

void scriptTest(const Fixture& fixture) {
    const std::string slow = fixture.url("/slow");
    const std::string fast = fixture.url("/x?q=a%20b");
    const auto startup = std::string(R"(Public Lento As New Http
Public Rapido As New Http
Public Rodadas As Long
Public Terminou As Boolean
Public Corpo As String
Public Codigo As Long
Public Ocupado As Long
Rapido.SetHeader("X-Sample", "segundo")
Lento.SetHeader("X-Sample", "primeiro")
Lento.SetHeader("Authorization", "Bearer secreto")
)") + "Lento.Send(\"GET\", \"" + slow + "\")\nRapido.Send(\"PATCH\", \"" + fast + u8"\", \"ação\")\n" + R"(Rapido.SetHeader("X-Sample", "terceiro")
On Error Resume Next
Rapido.Send("GET", "http://127.0.0.1/")
Ocupado = Err.Number
On Error GoTo 0
)";
    Runtime runtime(compileHttp(R"(Rodadas++
If Rapido.Done And Not Terminou Then
    Terminou = True
    Corpo = Rapido.ResponseText
    Codigo = Rapido.Status
End If
)", "", startup));
    runtime.cycle({});
    auto slowBusy = runtime.inspectedVariables();
    check(truth(slowBusy.at("lento.busy")) && !truth(slowBusy.at("lento.done")), "slow request starts off the script cycle");
    waitUntil([&] {
        runtime.cycle({});
        return truth(runtime.variables().at("terminou"));
    });
    auto watch = runtime.inspectedVariables();
    check(integer(runtime, "rodadas") > 1 && integer(runtime, "ocupado") == 52 && truth(watch.at("lento.busy")),
          "independent requests and script cycles while slow request is still active");
    check(integer(runtime, "codigo") == 200 && text(runtime, "corpo") == u8"PATCH|/x?q=a%20b|segundo|ação",
          "query, method, UTF-8 and header snapshot");
    check(!watch.count("lento.authorization") && !watch.count("rapido.authorization"),
          "watch omits sensitive request headers");
    runtime.finishObjects();
}

struct RequestResult {
    int64_t status = 0;
    int64_t errorCode = 0;
    std::string errorText;
    std::string body;
    std::string headerValue;
};

RequestResult runSingle(const Fixture& f, const std::string& method, const std::string& path,
                        const std::string& body = {}, int64_t timeoutMs = 3000,
                        const std::string& queryHeader = {}, const std::string& optionLine = {},
                        bool useDefaultInstance = false, bool cancelAfter50ms = false) {
    std::string obj = useDefaultInstance ? "Http" : "Req";
    std::string init = optionLine;
    if (!useDefaultInstance) init += "Public Req As New Http\n";
    init += "Public Concluido As Boolean\n"
            "Public Cancelou As Boolean\n"
            "Public StatusVal As Long\n"
            "Public ErroVal As Long\n"
            "Public ErroTxt As String\n"
            "Public CorpoVal As String\n"
            "Public CabVal As String\n"
            + obj + ".TimeoutMs = " + std::to_string(timeoutMs) + "\n";
    if (body.empty()) {
        init += obj + ".Send(\"" + method + "\", \"" + f.url(path.c_str()) + "\")\n";
    } else {
        init += obj + ".Send(\"" + method + "\", \"" + f.url(path.c_str()) + "\", \"" + body + "\")\n";
    }
    std::string loop = "If " + obj + ".Done And Not Concluido Then\n"
                       "    Concluido = True\n"
                       "    StatusVal = " + obj + ".Status\n"
                       "    ErroVal = " + obj + ".ErrorCode\n"
                       "    ErroTxt = " + obj + ".ErrorText\n"
                       "    CorpoVal = " + obj + ".ResponseText\n";
    if (!queryHeader.empty()) {
        loop += "    CabVal = " + obj + ".GetResponseHeader(\"" + queryHeader + "\")\n";
    }
    loop += "End If\n";
    if (cancelAfter50ms) {
        loop = "Static Pediu As Boolean\n"
               "If Not Pediu Then\n"
               "    Pediu = True\n"
               "    Cancelou = " + obj + ".Cancel()\n"
               "End If\n" + loop;
    }

    Runtime rt(compileHttp(loop, "", init));
    if (cancelAfter50ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    waitUntil([&] {
        rt.cycle({});
        return truth(rt.variables().at("concluido"));
    });
    if (cancelAfter50ms) {
        check(truth(rt.variables().at("cancelou")), "Cancel() returns True for in-flight request");
    }
    RequestResult r;
    r.status = integer(rt, "statusval");
    r.errorCode = integer(rt, "erroval");
    r.errorText = text(rt, "errotxt");
    r.body = text(rt, "corpoval");
    r.headerValue = text(rt, "cabval");
    rt.finishObjects();
    return r;
}

void transportTests(const Fixture& f) {
    // Methods + body round-trip (both default Http and New Http)
    bool useDefault = true;
    for (const auto* method : {"GET", "POST", "PUT", "PATCH", "DELETE", "OPTIONS", "PROPFIND"}) {
        std::string reqBody = std::string(method) == "GET" ? "" : "body";
        auto answer = runSingle(f, method, "/echo", reqBody, 3000, {}, {}, useDefault);
        useDefault = !useDefault;
        check(answer.status == 200 && answer.errorCode == 0 &&
              answer.body == std::string(method) + "|/echo||" + reqBody,
              "HTTP token and body arrive unchanged");
    }

    // Status codes (401, 405, 429 with Retry-After, 500)
    for (int status : {401, 405, 429, 500}) {
        auto answer = runSingle(f, "GET", "/" + std::to_string(status), {}, 3000, status == 429 ? "Retry-After" : "");
        check(answer.status == status && answer.errorCode == 0 && !answer.body.empty(),
              "HTTP application errors retain status and body");
        if (status == 429) check(answer.headerValue == "7", "response headers");
    }

    // Redirect remains visible
    auto redirect = runSingle(f, "GET", "/redirect", {}, 3000, "location");
    check(redirect.status == 302 && redirect.headerValue == "/fast", "redirect remains visible");

    // Cookie isolation across two requests on the same instance
    {
        std::string init = "Public C As New Http\n"
                           "Public Fase As Long\n"
                           "Public Resultado As String\n"
                           "C.Send(\"GET\", \"" + f.url("/cookie") + "\")\n";
        std::string loop = "If Fase = 0 And C.Done Then\n"
                           "    Fase = 1\n"
                           "    C.Send(\"GET\", \"" + f.url("/cookie-check") + "\")\n"
                           "ElseIf Fase = 1 And C.Done Then\n"
                           "    Fase = 2\n"
                           "    Resultado = C.ResponseText\n"
                           "End If\n";
        Runtime rt(compileHttp(loop, "", init));
        waitUntil([&] {
            rt.cycle({});
            return integer(rt, "fase") == 2;
        });
        check(text(rt, "resultado") == "isolated", "service does not share cookies implicitly");
        rt.finishObjects();
    }

    // ClearHeaders test
    {
        std::string init = "Public C As New Http\n"
                           "Public Pronto As Boolean\n"
                           "Public Corpo As String\n"
                           "C.SetHeader(\"X-Sample\", \"apagar\")\n"
                           "C.ClearHeaders()\n"
                           "C.Send(\"GET\", \"" + f.url("/echo") + "\")\n";
        std::string loop = "If C.Done And Not Pronto Then\n"
                           "    Pronto = True\n"
                           "    Corpo = C.ResponseText\n"
                           "End If\n";
        Runtime rt(compileHttp(loop, "", init));
        waitUntil([&] {
            rt.cycle({});
            return truth(rt.variables().at("pronto"));
        });
        check(text(rt, "corpo") == "GET|/echo||", "ClearHeaders removes pending custom headers");
        rt.finishObjects();
    }

    // HEAD response without body
    auto head = runSingle(f, "HEAD", "/head", {}, 3000, "X-Head");
    check(head.status == 200 && head.errorCode == 0 && head.body.empty() && head.headerValue == "ok",
          "HEAD response without body");

    // 204 empty body is not a transport error
    auto empty = runSingle(f, "GET", "/empty");
    check(empty.status == 204 && empty.errorCode == 0 && empty.body.empty(), "204 is not a transport error");

    // Timeout
    auto timedOut = runSingle(f, "GET", "/slow", {}, 40);
    check(timedOut.errorCode == 2, "deadline covers response wait");

    // In-flight cancel
    auto cancelled = runSingle(f, "GET", "/slow", {}, 3000, {}, {}, false, true);
    check(cancelled.errorCode == 4, "cancel an in-flight request");

    // Oversize response fails with limit (5)
    auto tooLarge = runSingle(f, "GET", "/large");
    check(tooLarge.errorCode == 5, "oversize response fails with limit");

    // ResponseText honors charset in both Unicode and ANSI modes
    for (const char* opt : {"Option String Code Unicode\n", "Option String Code ANSI\n"}) {
        auto cs = runSingle(f, "GET", "/charset", {}, 3000, {}, opt);
        check(cs.status == 200 && cs.errorCode == 0 && cs.body == u8"ação", "ResponseText honors charset");
    }

    // Reject invalid URLs and transport-managed headers synchronously with Error 5
    for (const auto* invalid : {
             "file:///C:/temp/a.txt",
             "https://name:password@example.org/path",
             "http://localhost/a#fragment"
         }) {
        Runtime rt(compileHttp("", "",
            std::string("Public ErrNum As Long\nOn Error Resume Next\nHttp.Send(\"GET\", \"") + invalid + "\")\nErrNum = Err.Number\nOn Error GoTo 0\n"));
        rt.cycle({});
        check(integer(rt, "errnum") == 5, "reject invalid URL before enqueue");
        rt.finishObjects();
    }
    for (const auto* managed : {"Host", "Content-Length", "Transfer-Encoding"}) {
        Runtime rt(compileHttp("", "",
            std::string("Public ErrNum As Long\nOn Error Resume Next\nHttp.SetHeader(\"") + managed + "\", \"abc\")\nErrNum = Err.Number\nOn Error GoTo 0\n"));
        rt.cycle({});
        check(integer(rt, "errnum") == 5, "reject transport-managed header");
        rt.finishObjects();
    }
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--https-smoke") {
            std::string init = "Public Ok As Boolean\nPublic St As Long\nPublic Ec As Long\nPublic Et As String\nPublic BodyLen As Long\n"
                               "Http.TimeoutMs = 7000\n"
                               "Http.Send(\"GET\", \"" + std::string(argv[2]) + "\")\n";
            std::string loop = "If Http.Done And Not Ok Then\n"
                               "    Ok = True\n"
                               "    St = Http.Status\n"
                               "    Ec = Http.ErrorCode\n"
                               "    Et = Http.ErrorText\n"
                               "    BodyLen = LenB(Http.ResponseText)\n"
                               "End If\n";
            Runtime rt(compileHttp(loop, "", init));
            waitUntil([&] {
                rt.cycle({});
                return truth(rt.variables().at("ok"));
            }, 10000);
            int64_t st = integer(rt, "st"), ec = integer(rt, "ec"), bl = integer(rt, "bodylen");
            std::cout << "HTTPS status=" << st << ", error=" << ec << ", bytes=" << bl << '\n';
            rt.finishObjects();
            return ec == 0 && st >= 200 && st < 600 ? 0 : 1;
        }

        // Without #Library "Http.spx", Http must NOT exist in Core.
        for (const auto* missing : {"Dim H As New Http\n", "Http.TimeoutMs = 1000\n", "Http.Send(\"GET\", \"http://127.0.0.1/\")\n"}) {
            bool rejected = false;
            try { compile(missing, noDevice); } catch (const Error&) { rejected = true; }
            check(rejected, missing);
        }

        Fixture fixture;
        scriptTest(fixture);
        transportTests(fixture);

        // With #Library "Http.spx", compiler validates signatures and read-only properties.
        for (const auto* invalid : {"Http.Status=5\n", "Http.Send(\"GET\")\n", "Http.SetHeader(\"X-Test\", 1)\n", "Http.TimeoutMs=2.5\n"}) {
            bool failed = false;
            try { compileHttp(invalid); } catch (const Error&) { failed = true; }
            check(failed, "compiler validates Http signatures and write access");
        }

        std::cout << "PASS: Http SPX library, concurrent loopback requests, method/body/header handling, status, timeout, cancellation and limits\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
