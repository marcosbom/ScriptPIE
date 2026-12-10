#pragma once
#include "Script.h"
#include <algorithm>
namespace pie::detail {
inline bool containsScope(const std::vector<int>& parent,const std::vector<int>& child){return parent.size()<=child.size()&&std::equal(parent.begin(),parent.end(),child.begin());}
void lowerProgram(Program& program);
void expandLocalDefinitions(Program& program);
}
