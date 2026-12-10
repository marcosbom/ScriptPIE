#pragma once

#include "ProjectSource.h"

namespace pie {
namespace minijson { struct Value; }

inline constexpr int ProjectFileVersion = 3;
inline constexpr int ProjectDependencyDocument = -1;
inline constexpr uint64_t MaximumFingerprintBytes = 10'000'000;

enum class DependencyKind { Include, Library };

struct FileFingerprint {
    uint64_t size = 0;
    std::string modified, sha256;
};

struct ProjectDependency {
    DependencyKind kind = DependencyKind::Include;
    std::string name;
    FileFingerprint file;
    std::string binaryName;
    FileFingerprint binary;
};

struct ResolvedInclude {
    std::string name, text;
    Location at;
    ResolvedResource resource;
};

struct ProjectResources {
    std::vector<ResolvedInclude> includes;
    std::vector<SpxDeclaration> libraries;
    std::vector<ResolvedSpx> manifests;
};

bool parseProjectProperties(const minijson::Value& properties, std::vector<ProjectDependency>& dependencies,
                            std::string& error);
bool validDependencyName(DependencyKind kind, const std::string& name);
void applyProjectDependencies(IncludePlan& plan, const std::vector<ProjectDependency>& dependencies);
ProjectResources resolveProjectResources(const IncludePlan& plan, const ProjectPaths& paths,
                                         std::string_view main = {}, std::string_view routines = {});
}
