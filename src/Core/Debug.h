#pragma once
#include "Script.h"
#include <optional>
namespace pie {
std::optional<Location> debugLocation(const Instruction& instruction);
std::vector<Location> debugLocations(const Program& program);
}
