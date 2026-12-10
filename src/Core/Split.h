#pragma once
#include "Script.h"
namespace pie {
struct SplitProperty {const char* name;const char* type;bool writable;};
struct SplitSignature {const char* name;const char* result;int arguments;};
const SplitProperty* splitProperty(const std::string& member);
const SplitSignature* splitSignature(const std::string& member);
bool splitMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member);
class SplitState {
public:
    using Pulse=std::function<void()>;
private:
    struct Span {size_t index,length;};
    StringValue text_,delimiter_;
    int64_t compare_=0;
    std::vector<Span> tokens_;
    std::vector<size_t> failure_;
    size_t scan_=0,next_=0;
    bool scanned_=false,prepared_=false,exhausted_=false,success_=false;
    Span result_{};
    void invalidate();
    void prepare(const Pulse&);
    TextMatch find(size_t,const TextServices&,Location,const Pulse&);
    bool ensure(size_t,const TextServices&,Location,const Pulse&);
public:
    explicit SplitState(StringCode code);
    void reset()noexcept;
    void set(const std::string& member,const Value&,Location);
    Value get(const std::string& member,Location at={})const;
    bool next(const TextServices& services={},Location at={},const Pulse& pulse={});
    StringValue token(int64_t index,const TextServices& services={},Location at={},const Pulse& pulse={});
    Properties snapshot(const std::string& owner)const;
};
}
