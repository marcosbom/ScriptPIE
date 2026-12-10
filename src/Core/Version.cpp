#include "Version.h"
#include "VersionGenerated.h"

namespace pie {

const char* appVersion() noexcept { return SCRIPTPIE_VERSION_STRING; }
int appVersionMajor() noexcept { return SCRIPTPIE_VERSION_MAJOR; }
int appVersionMinor() noexcept { return SCRIPTPIE_VERSION_MINOR; }
int appVersionPatch() noexcept { return SCRIPTPIE_VERSION_PATCH; }

} // namespace pie
