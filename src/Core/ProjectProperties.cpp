#include "ProjectProperties.h"
#include "Common/MiniJson.h"
#include "StringEncoding.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>

namespace pie {
namespace {
bool validFileName(const std::string& name) {
    return !name.empty() && name != "." && name != ".." && name.back() != '.' && name.back() != ' ' &&
           name.find_first_of("/\\:*?<>|\"") == std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32; });
}

bool parseFingerprint(const minijson::Value& value, FileFingerprint& result) {
    const auto* size = value.get("size");
    if (!size || !size->isNumber() || size->number < 0 || size->number > MaximumFingerprintBytes ||
        std::trunc(size->number) != size->number) return false;
    auto hash = lower(value.getString("sha256"));
    if (hash.size() != 64 || hash.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    auto modified = value.getString("modified");
    static const std::regex utc(R"(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z)");
    if (!std::regex_match(modified, utc)) return false;
    result = {uint64_t(size->number), std::move(modified), std::move(hash)};
    return true;
}
}

bool validDependencyName(DependencyKind kind, const std::string& name) {
    if (!validFileName(name) || name.size() <= 4 || name.size() > 1020) return false;
    return lower(name.substr(name.size() - 4)) == (kind == DependencyKind::Library ? ".spx" : ".spi");
}

bool parseProjectProperties(const minijson::Value& properties, std::vector<ProjectDependency>& dependencies,
                            std::string& error) {
    auto fail = [&](std::string message) {
        error = "Propriedades do projeto: " + std::move(message);
        return false;
    };
    if (!properties.isObject()) return fail("properties deve ser um objeto JSON.");
    if (const auto* name = properties.get("name")) {
        if (!name->isString() || name->str.find_first_not_of(" \r\n\t") == std::string::npos ||
            name->str.find_first_of("\r\n") != std::string::npos ||
            std::count_if(name->str.begin(), name->str.end(), [](unsigned char ch) { return (ch & 0xC0) != 0x80; }) > 80) {
            return fail("name deve ter de 1 a 80 caracteres em uma linha.");
        }
    }
    for (const char* key : {"role", "description"}) {
        const auto* field = properties.get(key);
        if (field && !field->isString()) return fail(std::string(key) + " deve ser texto.");
    }

    std::vector<ProjectDependency> parsed;
    if (const auto* entries = properties.get("dependencies")) {
        if (!entries->isArray()) return fail("dependencies deve ser uma lista.");
        std::set<std::string> seen;
        for (const auto& entry : entries->arr) {
            ProjectDependency dependency;
            auto kind = entry.getString("kind");
            if (kind != "spi" && kind != "spx") return fail("kind deve ser spi ou spx.");
            dependency.kind = kind == "spx" ? DependencyKind::Library : DependencyKind::Include;
            dependency.name = entry.getString("name");
            if (!validDependencyName(dependency.kind, dependency.name)) return fail("nome de dependencia invalido ou com caminho.");
            if (!parseFingerprint(entry, dependency.file)) return fail("impressao digital invalida: " + dependency.name);
            if (dependency.kind == DependencyKind::Library) {
                const auto* binary = entry.get("binary");
                if (binary) dependency.binaryName = binary->getString("name");
                if (!binary || !validFileName(dependency.binaryName) || !parseFingerprint(*binary, dependency.binary)) {
                    return fail("impressao digital da DLL invalida: " + dependency.name);
                }
            }
            if (seen.insert(lower(dependency.name)).second) parsed.push_back(std::move(dependency));
        }
    }
    dependencies = std::move(parsed);
    error.clear();
    return true;
}

void applyProjectDependencies(IncludePlan& plan, const std::vector<ProjectDependency>& dependencies) {
    std::vector<std::pair<std::string, Location>> includes, libraries;
    std::set<std::string> seen;
    for (const auto& dependency : dependencies) {
        auto key = lower(dependency.name);
        if (!seen.insert(key).second) continue;
        auto& entries = dependency.kind == DependencyKind::Library ? libraries : includes;
        entries.emplace_back(dependency.name, Location{0, 0, ProjectDependencyDocument});
        plan.inactive.erase(key);
    }
    auto append = [&](auto& target, const auto& directives) {
        for (const auto& entry : directives) {
            if (seen.insert(lower(entry.first)).second) target.push_back(entry);
        }
    };
    append(includes, plan.active);
    append(libraries, plan.libraries);
    if (libraries.size() > 16) throw Error(libraries[16].second, "Limite de 16 bibliotecas SPX por projeto.");
    plan.active = std::move(includes);
    plan.libraries = std::move(libraries);
}

ProjectResources resolveProjectResources(const IncludePlan& plan, const ProjectPaths& paths,
                                         std::string_view main, std::string_view routines) {
    ProjectResources result;
    for (const auto& [name, at] : plan.active) {
        const auto resource = resolveIncludeFile(name, paths);
        if (!resource) throw Error(at, "Include nao encontrado: " + name, ErrorCode::DeviceIo);
        const auto path = std::filesystem::u8path(resource->path);
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        constexpr std::streamoff maximum = 1024 * 1024;
        const auto size = input.tellg();
        if (size < 0 || size > maximum) throw Error(at, "Nao foi possivel ler " + name + " (limite 1 MiB).", ErrorCode::DeviceIo);
        input.seekg(0);
        std::string text(static_cast<size_t>(size), '\0');
        if (!input.read(text.data(), size)) throw Error(at, "Falha ao ler " + name, ErrorCode::DeviceIo);
        if (text.compare(0, 3, "\xef\xbb\xbf") == 0) text.erase(0, 3);
        try {
            validateUtf8(text, at);
        } catch (const Error&) {
            throw Error(at, name + " requer UTF-8 valido.", ErrorCode::Encoding);
        }
        result.includes.push_back({name, std::move(text), at, *resource});
    }
    result.libraries = loadSpxLibraries(plan, paths, &result.manifests);
    if (paths.bundledLibraries.empty()) return result;
    std::set<std::string> identifiers;
    auto scan = [&](std::string_view text) {
        auto word = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_';
        };
        size_t i = 0;
        while (i < text.size()) {
            if (text[i] == '\'' || (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/')) {
                i = text.find('\n', i);
            } else if (text[i] == '"') {
                const auto end = text.find_first_of("\"\n", i + 1);
                i = end == text.npos ? end : end + 1;
            } else if (word(text[i])) {
                const auto start = i++;
                while (i < text.size() && word(text[i])) ++i;
                identifiers.insert(lower(std::string(text.substr(start, i - start))));
            } else ++i;
        }
    };
    scan(main); scan(routines); scan(plan.initialization);
    for (const auto& include : result.includes) scan(include.text);
    for (const auto& library : result.libraries) scan(library.source);
    IncludePlan implicit;
    for (const auto& bundled : paths.bundledLibraries) {
        const auto explicitManifest = std::any_of(plan.libraries.begin(), plan.libraries.end(),
            [&](const auto& item) { return lower(item.first) == lower(bundled.manifest); });
        if (!explicitManifest && std::any_of(bundled.identifiers.begin(), bundled.identifiers.end(),
            [&](const auto& name) { return identifiers.count(lower(name)); }))
            implicit.libraries.emplace_back(bundled.manifest, Location{1,1,2});
    }
    ProjectPaths bundledPaths;
    bundledPaths.globalLibraryDir = paths.globalLibraryDir;
    auto declarations = loadSpxLibraries(implicit, bundledPaths, &result.manifests);
    result.libraries.insert(result.libraries.end(), std::make_move_iterator(declarations.begin()),
                            std::make_move_iterator(declarations.end()));
    return result;
}
}
