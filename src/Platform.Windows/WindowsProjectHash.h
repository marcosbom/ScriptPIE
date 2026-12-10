#pragma once

#include "Core/ProjectProperties.h"

namespace pie {
FileFingerprint projectFingerprint(const std::string& path);
std::vector<std::string> projectDependencyNotices(const std::vector<ProjectDependency>& dependencies,
                                                  const ProjectResources& resources);
}
