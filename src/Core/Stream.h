#pragma once
#include "Script.h"
#include <fstream>

namespace pie {
struct StreamProperty {const char* name;const char* type;bool writable;};
struct StreamSignature {const char* name;const char* type;size_t minimum,maximum;};
const StreamProperty* streamProperty(const std::string& member);
const StreamSignature* streamSignature(const std::string& member);
bool streamMember(const std::string& name,const Program& program,const Routine* scope,std::string& owner,std::string& member);

class StreamState {
    enum class Mode {Read,Write,Append};
    enum class Encoding {Utf8,Ansi,Utf16};
    const StringCode code_;
    Mode mode_=Mode::Read,activeMode_=Mode::Read;
    Encoding encoding_=Encoding::Utf8,activeEncoding_=Encoding::Utf8;
    StringValue path_;
    std::string newline_="\r\n";
    std::fstream file_;
    int64_t position_=0;
    bool bomChecked_=false;
    void require(bool writing,Location at) const;
    int unit(Location at);
    bool eof(Location at);
    void checkBom(Location at);
public:
    explicit StreamState(StringCode code):code_(code),path_(StringValue::bytes("",code)){}
    void set(const std::string& member,const Value&,Location);
    Value get(const std::string& member,Location);
    void close(Location);
    void closeQuietly() noexcept;
    void flush(Location);
    void seek(int64_t pos,Location);
    std::optional<StringValue> line(Location,const std::function<void()>& checkpoint);
    void writeLine(const StringValue&,Location);
    std::string read(size_t count,Location);
    void write(std::string_view bytes,Location);
};
}
