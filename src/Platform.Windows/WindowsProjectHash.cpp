#include "WindowsProjectHash.h"

#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace pie {
FileFingerprint projectFingerprint(const std::string& path) {
    const auto filename = std::filesystem::u8path(path);
    const auto handle = CreateFileW(filename.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("não foi possível abrir o arquivo");
    struct File { HANDLE handle; ~File() { CloseHandle(handle); } } file{handle};
    LARGE_INTEGER size{};
    FILETIME modified{};
    SYSTEMTIME utc{};
    if (!GetFileSizeEx(handle, &size) || !GetFileTime(handle, nullptr, nullptr, &modified) ||
        !FileTimeToSystemTime(&modified, &utc)) throw std::runtime_error("não foi possível ler os metadados");
    if (uint64_t(size.QuadPart) > MaximumFingerprintBytes) throw std::runtime_error("excede 10 MB");

    struct Algorithm {
        BCRYPT_ALG_HANDLE handle{};
        ~Algorithm() { if (handle) BCryptCloseAlgorithmProvider(handle, 0); }
    } algorithm;
    struct Hash {
        BCRYPT_HASH_HANDLE handle{};
        ~Hash() { if (handle) BCryptDestroyHash(handle); }
    } hash;
    if (BCryptOpenAlgorithmProvider(&algorithm.handle, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
        BCryptCreateHash(algorithm.handle, &hash.handle, nullptr, 0, nullptr, 0, 0) < 0) {
        throw std::runtime_error("não foi possível iniciar SHA-256");
    }
    std::array<unsigned char, 64 * 1024> buffer;
    uint64_t remaining = size.QuadPart;
    while (remaining > 0) {
        const auto count = static_cast<DWORD>(std::min<uint64_t>(remaining, buffer.size()));
        DWORD read = 0;
        if (!ReadFile(handle, buffer.data(), count, &read, nullptr) || read != count) {
            throw std::runtime_error("leitura incompleta");
        }
        if (BCryptHashData(hash.handle, buffer.data(), read, 0) < 0) {
            throw std::runtime_error("falha no SHA-256");
        }
        remaining -= read;
    }
    std::array<unsigned char, 32> digest;
    if (BCryptFinishHash(hash.handle, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0) {
        throw std::runtime_error("falha ao concluir SHA-256");
    }
    FileFingerprint result;
    result.size = size.QuadPart;
    char timestamp[32];
    std::snprintf(timestamp, sizeof(timestamp), "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  unsigned(utc.wYear), unsigned(utc.wMonth), unsigned(utc.wDay),
                  unsigned(utc.wHour), unsigned(utc.wMinute), unsigned(utc.wSecond));
    result.modified = timestamp;
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned char byte : digest) {
        result.sha256 += hex[byte >> 4];
        result.sha256 += hex[byte & 15];
    }
    return result;
}

std::vector<std::string> projectDependencyNotices(const std::vector<ProjectDependency>& dependencies,
                                                  const ProjectResources& resources) {
    std::vector<std::string> notices;
    for (const auto& dependency : dependencies) {
        std::string detail;
        auto compare = [&](const std::string& label, const std::string& path, const FileFingerprint& expected) {
            std::string message;
            try {
                const auto found = projectFingerprint(path);
                if (found.sha256 != expected.sha256) {
                    message = label + " com conteúdo diferente do esperado (data esperada: " +
                              expected.modified + "; atual: " + found.modified + ")";
                }
            } catch (const std::exception& error) {
                message = label + " não verificado (" + error.what() + ")";
            }
            if (!message.empty()) {
                if (!detail.empty()) detail += "; ";
                detail += message;
            }
        };
        auto matches = [&](const auto& file) { return lower(file.name) == lower(dependency.name); };
        if (dependency.kind == DependencyKind::Include) {
            const auto found = std::find_if(resources.includes.begin(), resources.includes.end(), matches);
            if (found != resources.includes.end()) compare("include", found->resource.path, dependency.file);
        } else {
            const auto found = std::find_if(resources.manifests.begin(), resources.manifests.end(), matches);
            if (found != resources.manifests.end()) {
                compare("manifesto", found->manifest.path, dependency.file);
                compare("DLL " + found->binaryName, found->binary.path, dependency.binary);
            }
        }
        if (!detail.empty()) notices.push_back("Dependência " + dependency.name + ": " + detail + ".");
    }
    return notices;
}
}
