#pragma once
#include "Common/MiniJson.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <compressapi.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace pie::bundle {
inline constexpr char RuntimeLibraryEntry[] = "Library/pie_runtime_v3.dll";

struct BundleEntryInput {
    std::string relativePath; // Forward-slash relative path inside the extracted app folder
    std::filesystem::path sourceFile;
};

struct BundleManifestEntry {
    std::string path;
    uint64_t offset = 0;
    uint64_t compressedSize = 0;
    uint64_t rawSize = 0;
    bool compressed = false;
};

struct BundleManifest {
    std::string appName;
    std::string entrySpie;
    std::string githubRepo;
    std::vector<BundleManifestEntry> entries;
    uint64_t payloadOffset = 0;
};

struct Footer {
    uint64_t payloadOffset = 0;
    uint64_t manifestOffset = 0;
    uint32_t manifestSize = 0;
    char magic[4] = {'P', 'B', 'N', 'D'};
};

static_assert(sizeof(Footer) == 24, "Footer must stay 24 bytes");

inline bool isSafeRelativePath(const std::string& path) {
    if (path.empty() || path.size() > 260) return false;
    if (path[0] == '/' || path[0] == '\\') return false;
    if (path.find(':') != std::string::npos) return false;
    std::string norm = path;
    for (char& c : norm) if (c == '\\') c = '/';
    size_t start = 0;
    while (start <= norm.size()) {
        size_t slash = norm.find('/', start);
        if (slash == std::string::npos) slash = norm.size();
        const std::string seg = norm.substr(start, slash - start);
        if (seg.empty() || seg == "." || seg == "..") return false;
        if (slash == norm.size()) break;
        start = slash + 1;
    }
    return true;
}

inline std::string normalizeRelativePath(std::string path) {
    for (char& c : path) if (c == '\\') c = '/';
    while (!path.empty() && path.front() == '/') path.erase(path.begin());
    return path;
}

inline bool compressBufferMszip(const std::vector<uint8_t>& raw, std::vector<uint8_t>& out) {
    out.clear();
    if (raw.empty()) return false;
    COMPRESSOR_HANDLE compressor = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &compressor)) return false;

    SIZE_T needed = 0;
    Compress(compressor, const_cast<uint8_t*>(raw.data()), raw.size(), nullptr, 0, &needed);
    if (needed == 0 || needed >= raw.size()) {
        CloseCompressor(compressor);
        return false;
    }
    out.resize(needed);
    SIZE_T written = 0;
    const BOOL ok = Compress(compressor, const_cast<uint8_t*>(raw.data()), raw.size(), out.data(), out.size(), &written);
    CloseCompressor(compressor);
    if (!ok || written == 0 || written >= raw.size()) {
        out.clear();
        return false;
    }
    out.resize(written);
    return true;
}

inline bool decompressBufferMszip(const std::vector<uint8_t>& compressed, uint64_t expectedRawSize, std::vector<uint8_t>& out) {
    out.clear();
    if (expectedRawSize == 0) return true;
    DECOMPRESSOR_HANDLE decompressor = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &decompressor)) return false;

    out.resize(static_cast<size_t>(expectedRawSize));
    SIZE_T written = 0;
    const BOOL ok = Decompress(decompressor, const_cast<uint8_t*>(compressed.data()), compressed.size(), out.data(), out.size(), &written);
    CloseDecompressor(decompressor);
    if (!ok || written != expectedRawSize) {
        out.clear();
        return false;
    }
    return true;
}

inline bool readBundleManifest(const std::filesystem::path& exePath, BundleManifest& out, std::string& error) {
    out = {};
    error.clear();

    std::ifstream in(exePath, std::ios::binary);
    if (!in) {
        error = "Nao foi possivel abrir o executavel para leitura do pacote.";
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff totalSize = in.tellg();
    if (totalSize < static_cast<std::streamoff>(sizeof(Footer))) {
        return false; // No bundle attached
    }

    Footer footer{};
    in.seekg(totalSize - static_cast<std::streamoff>(sizeof(Footer)), std::ios::beg);
    in.read(reinterpret_cast<char*>(&footer), sizeof(Footer));
    if (!in || std::memcmp(footer.magic, "PBND", 4) != 0) {
        return false; // Plain EXE without embedded bundle
    }
    if (footer.manifestSize == 0 || footer.manifestSize > 16u * 1024u * 1024u) {
        error = "Manifesto do pacote corrompido (tamanho invalido).";
        return false;
    }
    if (footer.manifestOffset + footer.manifestSize + sizeof(Footer) > static_cast<uint64_t>(totalSize)
        || footer.payloadOffset > footer.manifestOffset) {
        error = "Offsets do pacote embutido invalidos.";
        return false;
    }

    std::string manifestJson(footer.manifestSize, '\0');
    in.seekg(static_cast<std::streamoff>(footer.manifestOffset), std::ios::beg);
    in.read(manifestJson.data(), static_cast<std::streamsize>(footer.manifestSize));
    if (!in) {
        error = "Falha ao ler manifesto do pacote.";
        return false;
    }

    minijson::Value root;
    if (!minijson::parse(manifestJson, root, error) || !root.isObject()) {
        error = "Manifesto JSON do pacote invalido: " + error;
        return false;
    }
    if (root.getString("format") != "ScriptPIE-AppBundle" || root.getInt("version") != 1) {
        error = "Formato ou versao do pacote nao suportado.";
        return false;
    }

    out.appName = root.getString("appName");
    out.entrySpie = root.getString("entrySpie");
    out.githubRepo = root.getString("githubRepo");
    out.payloadOffset = footer.payloadOffset;

    const auto* entriesVal = root.get("entries");
    if (!entriesVal || !entriesVal->isArray()) {
        error = "Manifesto sem lista de arquivos.";
        return false;
    }
    for (const auto& item : entriesVal->arr) {
        if (!item.isObject()) continue;
        BundleManifestEntry e;
        e.path = normalizeRelativePath(item.getString("path"));
        e.offset = static_cast<uint64_t>(item.getInt("offset", 0));
        e.compressedSize = static_cast<uint64_t>(item.getInt("compressedSize", 0));
        e.rawSize = static_cast<uint64_t>(item.getInt("rawSize", 0));
        e.compressed = item.getBool("compressed", false);
        if (!isSafeRelativePath(e.path)) {
            error = "Caminho inseguro no pacote: " + e.path;
            return false;
        }
        if (footer.payloadOffset + e.offset + e.compressedSize > footer.manifestOffset) {
            error = "Arquivo fora dos limites do pacote: " + e.path;
            return false;
        }
        out.entries.push_back(std::move(e));
    }
    return true;
}

struct ExtractStats {
    size_t extracted = 0;
    size_t skippedExisting = 0;
};

inline bool extractBundleToFolder(const std::filesystem::path& exePath,
                                  const BundleManifest& manifest,
                                  const std::filesystem::path& targetDir,
                                  bool overwriteExisting,
                                  ExtractStats& stats,
                                  std::string& error) {
    stats = {};
    error.clear();
    std::error_code ec;
    std::filesystem::create_directories(targetDir, ec);
    if (ec) {
        error = "Nao foi possivel criar a pasta de destino: " + ec.message();
        return false;
    }

    std::ifstream in(exePath, std::ios::binary);
    if (!in) {
        error = "Nao foi possivel abrir o executavel para extracao.";
        return false;
    }

    for (const auto& entry : manifest.entries) {
        const std::filesystem::path dest = targetDir / std::filesystem::u8path(entry.path);
        if (!overwriteExisting && std::filesystem::exists(dest, ec) && !ec) {
            ++stats.skippedExisting;
            continue;
        }
        std::filesystem::create_directories(dest.parent_path(), ec);
        if (ec) {
            error = "Falha ao criar subpasta para " + entry.path + ": " + ec.message();
            return false;
        }

        std::vector<uint8_t> raw;
        if (entry.compressedSize > 0) {
            std::vector<uint8_t> stored(static_cast<size_t>(entry.compressedSize));
            in.seekg(static_cast<std::streamoff>(manifest.payloadOffset + entry.offset), std::ios::beg);
            in.read(reinterpret_cast<char*>(stored.data()), static_cast<std::streamsize>(stored.size()));
            if (!in) {
                error = "Falha ao ler dados de " + entry.path;
                return false;
            }
            if (entry.compressed) {
                if (!decompressBufferMszip(stored, entry.rawSize, raw)) {
                    error = "Falha ao descompactar " + entry.path;
                    return false;
                }
            } else {
                raw = std::move(stored);
            }
        }

        std::ofstream outFile(dest, std::ios::binary | std::ios::trunc);
        if (!outFile) {
            error = "Nao foi possivel gravar " + entry.path;
            return false;
        }
        if (!raw.empty()) {
            outFile.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
        }
        outFile.close();
        if (!outFile) {
            error = "Erro ao concluir gravacao de " + entry.path;
            return false;
        }
        ++stats.extracted;
    }
    return true;
}

inline bool writeSelfExtractingBundle(const std::filesystem::path& runtimeStubExe,
                                      const std::filesystem::path& outputExe,
                                      const std::string& appName,
                                      const std::string& entrySpie,
                                      const std::string& githubRepo,
                                      const std::vector<BundleEntryInput>& inputs,
                                      std::string& error) {
    error.clear();
    std::ifstream stubIn(runtimeStubExe, std::ios::binary);
    if (!stubIn) {
        error = "ScriptPIERuntime.exe nao encontrado para gerar o pacote.";
        return false;
    }
    std::vector<char> stubBytes((std::istreambuf_iterator<char>(stubIn)), std::istreambuf_iterator<char>());
    stubIn.close();
    if (stubBytes.size() < 1024) {
        error = "Binario ScriptPIERuntime.exe invalido.";
        return false;
    }

    // Strip any pre-existing PBND bundle if stub itself had one
    if (stubBytes.size() >= sizeof(Footer)) {
        Footer existing{};
        std::memcpy(&existing, stubBytes.data() + stubBytes.size() - sizeof(Footer), sizeof(Footer));
        if (std::memcmp(existing.magic, "PBND", 4) == 0 && existing.payloadOffset < stubBytes.size()) {
            stubBytes.resize(static_cast<size_t>(existing.payloadOffset));
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(outputExe.parent_path(), ec);
    std::ofstream out(outputExe, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "Nao foi possivel criar o executavel de saida.";
        return false;
    }

    out.write(stubBytes.data(), static_cast<std::streamsize>(stubBytes.size()));
    const uint64_t payloadOffset = static_cast<uint64_t>(stubBytes.size());

    std::vector<BundleManifestEntry> manifestEntries;
    uint64_t relOffset = 0;

    for (const auto& item : inputs) {
        const std::string rel = normalizeRelativePath(item.relativePath);
        if (!isSafeRelativePath(rel)) {
            error = "Caminho relativo invalido no pacote: " + item.relativePath;
            return false;
        }
        std::ifstream fin(item.sourceFile, std::ios::binary);
        if (!fin) {
            error = "Nao foi possivel ler arquivo para empacotar: " + item.sourceFile.u8string();
            return false;
        }
        std::vector<uint8_t> raw((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
        fin.close();

        std::vector<uint8_t> compressed;
        const bool isCompressed = compressBufferMszip(raw, compressed);
        const auto& toWrite = isCompressed ? compressed : raw;

        if (!toWrite.empty()) {
            out.write(reinterpret_cast<const char*>(toWrite.data()), static_cast<std::streamsize>(toWrite.size()));
        }

        BundleManifestEntry me;
        me.path = rel;
        me.offset = relOffset;
        me.compressedSize = static_cast<uint64_t>(toWrite.size());
        me.rawSize = static_cast<uint64_t>(raw.size());
        me.compressed = isCompressed;
        manifestEntries.push_back(std::move(me));
        relOffset += static_cast<uint64_t>(toWrite.size());
    }

    std::ostringstream json;
    json << "{\n"
         << "  \"format\": \"ScriptPIE-AppBundle\",\n"
         << "  \"version\": 1,\n"
         << "  \"appName\": \"" << minijson::escape(appName) << "\",\n"
         << "  \"entrySpie\": \"" << minijson::escape(entrySpie) << "\",\n"
         << "  \"githubRepo\": \"" << minijson::escape(githubRepo) << "\",\n"
         << "  \"entries\": [\n";
    for (size_t i = 0; i < manifestEntries.size(); ++i) {
        const auto& e = manifestEntries[i];
        json << "    {\"path\":\"" << minijson::escape(e.path)
             << "\",\"offset\":" << e.offset
             << ",\"compressedSize\":" << e.compressedSize
             << ",\"rawSize\":" << e.rawSize
             << ",\"compressed\":" << (e.compressed ? "true" : "false") << "}";
        if (i + 1 < manifestEntries.size()) json << ",";
        json << "\n";
    }
    json << "  ]\n}\n";

    const std::string manifestStr = json.str();
    const uint64_t manifestOffset = payloadOffset + relOffset;
    out.write(manifestStr.data(), static_cast<std::streamsize>(manifestStr.size()));

    Footer footer{};
    footer.payloadOffset = payloadOffset;
    footer.manifestOffset = manifestOffset;
    footer.manifestSize = static_cast<uint32_t>(manifestStr.size());
    out.write(reinterpret_cast<const char*>(&footer), sizeof(Footer));
    out.close();

    if (!out) {
        error = "Erro ao gravar executavel final.";
        return false;
    }
    return true;
}

} // namespace pie::bundle
