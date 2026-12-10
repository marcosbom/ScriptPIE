#pragma once
#include "Script.h"
#include <string_view>

namespace pie::detail {
bool workerMethod(std::string_view name);
bool workerEntryShape(const Program&,const Routine*);
void validateWorkers(Program& program);
}

namespace pie {
struct ThreadObject {
    std::string entry;
    Location entryAt;
    int64_t value=0;
    std::shared_ptr<WorkerState> run;
    ~ThreadObject();
    Value get(std::string_view member,StringCode code,Location at)const;
};
bool threadMember(const std::string&,const Program&,const Routine*,std::string& owner,std::string& member);
const char* threadProperty(std::string_view member);
const char* threadMethod(std::string_view member);
}
