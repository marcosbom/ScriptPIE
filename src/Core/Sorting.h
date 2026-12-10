#pragma once
#include <string>
#include <cstddef>
namespace pie {class ArrayBuffer;struct Location;}
namespace pie::detail {
enum class SortAlgorithm {Heap,Shell};
bool sortingFunction(const std::string& name);
bool sortableType(const std::string& type);
// The caller validates the inclusive BASIC bounds before entering this native operation.
void sortNumeric(ArrayBuffer& array,size_t first,size_t count,SortAlgorithm algorithm,Location at);
}
