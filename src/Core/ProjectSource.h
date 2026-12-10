#pragma once
#include "Script.h"

namespace pie {
enum class ResourceOrigin { ProjectRoot, ProjectSubdir, Global, System };
enum class SpxStringCode { None, Ansi, Unicode, Utf8, SizedUnicode };
struct BundledSpx {
    std::string manifest;
    std::vector<std::string> identifiers;
};
struct ProjectPaths {
    std::string projectDirectory;
    std::string globalIncludeDir;
    std::string globalLibraryDir;
    std::vector<BundledSpx> bundledLibraries = {};
};
struct ResolvedResource {
    std::string path;
    ResourceOrigin origin=ResourceOrigin::Global;
};
struct AvailableResource {
    std::string name,path;
    ResourceOrigin origin=ResourceOrigin::Global;
};
struct SourceUnit {std::string name,text;int document=3;};
struct SpxObjectBinding {
    std::string name, library, createExport, cycleExport;
    std::vector<std::pair<std::string,std::string>> members;
    SpxStringCode stringCode=SpxStringCode::None;
    SpxObjectMode mode=SpxObjectMode::Instantiable;
    std::map<std::string,std::string> buttons;
};
struct SpxModuleBinding {
    std::string name, library;
    std::vector<std::pair<std::string,std::string>> members;
    SpxStringCode stringCode=SpxStringCode::None;
};
struct SpxDeclaration {
    std::string source;
    Location at;
    std::optional<SpxObjectBinding> object={};
    std::optional<SpxModuleBinding> module={};
    std::string routineName;
    SpxStringCode stringCode=SpxStringCode::None;
    ResourceOrigin manifestOrigin=ResourceOrigin::Global;
    std::string manifestPath;
    ResourceOrigin binaryOrigin=ResourceOrigin::Global;
    std::string binaryPath;
    std::string providerEntry;
    bool providerHostServices=false;
};
struct IncludePlan {
    std::string initialization;
    std::vector<std::pair<std::string,Location>> active;
    std::vector<std::pair<std::string,Location>> libraries;
    std::set<std::string> inactive;
};
struct ResolvedSpx {
    std::string name, binaryName;
    ResolvedResource manifest, binary;
};
const char* resourceOriginLabel(ResourceOrigin origin,bool library=false);
std::optional<ResolvedResource> resolveIncludeFile(const std::string& name,const ProjectPaths& paths);
std::optional<ResolvedResource> resolveLibraryManifest(const std::string& name,const ProjectPaths& paths);
std::optional<ResolvedResource> resolveLibraryBinary(const std::string& binaryName,const ProjectPaths& paths);
std::vector<AvailableResource> listAvailableIncludes(const ProjectPaths& paths);
std::vector<AvailableResource> listAvailableLibraries(const ProjectPaths& paths);
IncludePlan prepareIncludes(const std::string& source);
std::vector<SpxDeclaration> loadSpxLibraries(const IncludePlan& plan,const ProjectPaths& paths,
                                             std::vector<ResolvedSpx>* resolved=nullptr);
std::vector<SpxDeclaration> loadSpxLibraries(const IncludePlan& plan,const std::string& libraryDirectory);
std::string spxIdeStub(const std::string& manifestText,const std::string& manifestName={});
Program compileSources(const std::string& main,const std::string& routines,const std::string* initialization,
                       const std::vector<SourceUnit>& units,const ResolveProperty& resolver,const std::vector<SpxDeclaration>& libraries={});
}
