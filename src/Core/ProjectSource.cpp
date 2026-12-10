#include "ProjectSource.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string_view>

namespace pie {
namespace {
std::string trim(std::string_view s){auto first=s.find_first_not_of(" \r\t");if(first==s.npos)return {};return std::string(s.substr(first,s.find_last_not_of(" \r\t")-first+1));}
int64_t atom(const std::string& source,const std::map<std::string,int64_t>& values,Location at){
    auto word=lower(trim(source));
    if(word=="true")return 1;if(word=="false")return 0;
    if(auto entry=values.find(word);entry!=values.end())return entry->second;
    int64_t value=0;const auto* start=word.data();const auto* end=start+word.size();if(start!=end&&*start=='+')++start;
    auto result=std::from_chars(start,end,value);
    if(result.ec==std::errc()&&result.ptr==end)return value;
    throw Error(at,"Expressao de macro requer inteiro ou nome definido: "+word);
}
class Condition {
    std::string text;
    const std::map<std::string,int64_t>& values;
    Location at;
    size_t pos=0;
    static bool wordChar(char c){return c=='_'||std::isalnum(static_cast<unsigned char>(c));}
    void skip(){while(pos<text.size()&&(text[pos]==' '||text[pos]=='\t'))++pos;}
    bool take(std::string_view token){
        skip();
        if(std::string_view(text).substr(pos,token.size())!=token)return false;
        auto end=pos+token.size();
        if(wordChar(token.back())&&end<text.size()&&wordChar(text[end]))return false;
        pos=end;return true;
    }
    int64_t operand(unsigned depth){
        if(take("(")){
            if(depth>=32)throw Error(at,"Limite de 32 parenteses aninhados na condicao de macro.");
            auto value=expression(1,depth+1);
            if(!take(")"))throw Error(at,"Esperado ')' na condicao de macro.");
            return value;
        }
        skip();auto start=pos;
        if(pos<text.size()&&(text[pos]=='+'||text[pos]=='-'))++pos;
        auto word=pos;while(pos<text.size()&&wordChar(text[pos]))++pos;
        if(pos==word)throw Error(at,"Esperado inteiro, macro ou parenteses na condicao.");
        return atom(text.substr(start,pos-start),values,at);
    }
    int64_t comparison(unsigned depth){
        const auto a=operand(depth);
        if(take(">="))return a>=operand(depth);
        if(take("<="))return a<=operand(depth);
        if(take("<>")||take("!="))return a!=operand(depth);
        if(take("==")||take("="))return a==operand(depth);
        if(take(">"))return a>operand(depth);
        if(take("<"))return a<operand(depth);
        return a;
    }
    int64_t expression(int minimum,unsigned depth){
        auto left=comparison(depth);
        for(;;){
            // Order of the logical operators in BASIC: And, Or, Xor.
            const int priority=minimum<=3&&take("and")?3:minimum<=2&&take("or")?2:minimum<=1&&take("xor")?1:0;
            if(!priority)return left;
            const bool right=expression(priority+1,depth)!=0;
            if(priority==3)left=(left!=0)&&right;
            else if(priority==2)left=(left!=0)||right;
            else left=(left!=0)!=right;
        }
    }
public:
    Condition(const std::string& source,const std::map<std::string,int64_t>& names,Location location):text(lower(source)),values(names),at(location){}
    bool evaluate(){
        auto value=expression(1,0);skip();
        if(pos!=text.size())throw Error(at,"Esperado operador ou fim da condicao de macro: "+text.substr(pos));
        return value!=0;
    }
};
std::string withoutThen(std::string argument){
    auto split=argument.find_last_of(" \t");
    if(split!=std::string::npos&&lower(argument.substr(split+1))=="then")argument=trim(std::string_view(argument).substr(0,split));
    return argument;
}
bool safeRelativeFile(const std::string& name){
    if(name.empty()||name.front()=='/'||name.back()=='/')return false;
    if(name.find_first_of("\\:*?<>|\"")!=std::string::npos)return false;
    size_t start=0;
    while(start<name.size()){
        auto slash=name.find('/',start);
        auto seg=name.substr(start,slash==std::string::npos?std::string::npos:slash-start);
        if(seg.empty()||seg=="."||seg=="..")return false;
        if(slash==std::string::npos)break;
        start=slash+1;
    }
    return true;
}
std::optional<ResolvedResource> findExistingFile(const std::vector<std::pair<std::filesystem::path,ResourceOrigin>>& candidates){
    namespace fs=std::filesystem;
    std::error_code ec;
    for(const auto& [candidate,origin]:candidates){
        if(candidate.empty())continue;
        if(fs::is_regular_file(candidate,ec))return ResolvedResource{candidate.generic_u8string(),origin};
    }
    return {};
}
std::vector<std::filesystem::path> systemLibrarySearchDirs(){
    namespace fs=std::filesystem;
    std::vector<fs::path> dirs;
#ifdef _WIN32
    const char* sysRoot=std::getenv("SystemRoot");
    const fs::path root=sysRoot&&*sysRoot?fs::u8path(sysRoot):fs::u8path("C:/Windows");
    dirs.push_back(root/"System32");
    dirs.push_back(root);
    if(const char* pathEnv=std::getenv("PATH")){
        std::string_view sv(pathEnv);
        size_t start=0;
        while(start<sv.size()){
            auto sep=sv.find(';',start);
            auto part=trim(sv.substr(start,sep==sv.npos?sv.npos:sep-start));
            if(part.size()>=2&&part.front()=='"'&&part.back()=='"')part=part.substr(1,part.size()-2);
            if(!part.empty())dirs.push_back(fs::u8path(part));
            if(sep==sv.npos)break;
            start=sep+1;
        }
    }
#else
    dirs.push_back("/usr/lib");
    dirs.push_back("/usr/local/lib");
    dirs.push_back("/lib");
    if(const char* ldEnv=std::getenv("LD_LIBRARY_PATH")){
        std::string_view sv(ldEnv);
        size_t start=0;
        while(start<sv.size()){
            auto sep=sv.find(':',start);
            auto part=trim(sv.substr(start,sep==sv.npos?sv.npos:sep-start));
            if(!part.empty())dirs.push_back(fs::u8path(part));
            if(sep==sv.npos)break;
            start=sep+1;
        }
    }
#endif
    return dirs;
}
std::vector<AvailableResource> listResources(const std::vector<std::pair<std::filesystem::path,ResourceOrigin>>& roots,const std::string& extLower){
    namespace fs=std::filesystem;
    std::vector<AvailableResource> out;
    std::set<std::string> seen;
    std::error_code ec;
    for(const auto& [dir,origin]:roots){
        if(dir.empty()||!fs::is_directory(dir,ec))continue;
        std::vector<AvailableResource> batch;
        for(const auto& entry:fs::directory_iterator(dir,ec)){
            if(ec)break;
            if(!entry.is_regular_file(ec))continue;
            const auto filename=entry.path().filename().u8string();
            if(filename.size()<=extLower.size())continue;
            if(lower(filename.substr(filename.size()-extLower.size()))!=extLower)continue;
            batch.push_back({filename,entry.path().generic_u8string(),origin});
        }
        std::sort(batch.begin(),batch.end(),[](const AvailableResource& a,const AvailableResource& b){return lower(a.name)<lower(b.name);});
        for(auto& item:batch){
            if(seen.insert(lower(item.name)).second)out.push_back(std::move(item));
        }
    }
    std::sort(out.begin(),out.end(),[](const AvailableResource& a,const AvailableResource& b){return lower(a.name)<lower(b.name);});
    return out;
}
}
const char* resourceOriginLabel(ResourceOrigin origin,bool library){
    switch(origin){
    case ResourceOrigin::ProjectRoot:return "[Projeto]";
    case ResourceOrigin::ProjectSubdir:return library?"[Projeto/Library]":"[Projeto/Include]";
    case ResourceOrigin::Global:return "[Global]";
    case ResourceOrigin::System:return "[Sistema]";
    }
    return "[Global]";
}
std::optional<ResolvedResource> resolveIncludeFile(const std::string& name,const ProjectPaths& paths){
    if(!safeRelativeFile(name))return {};
    namespace fs=std::filesystem;
    const auto rel=fs::u8path(name);
    std::vector<std::pair<fs::path,ResourceOrigin>> candidates;
    if(!paths.projectDirectory.empty()){
        const auto proj=fs::u8path(paths.projectDirectory);
        candidates.emplace_back(proj/rel,ResourceOrigin::ProjectRoot);
        candidates.emplace_back(proj/"Include"/rel,ResourceOrigin::ProjectSubdir);
    }
    if(!paths.globalIncludeDir.empty())candidates.emplace_back(fs::u8path(paths.globalIncludeDir)/rel,ResourceOrigin::Global);
    return findExistingFile(candidates);
}
std::optional<ResolvedResource> resolveLibraryManifest(const std::string& name,const ProjectPaths& paths){
    if(!safeRelativeFile(name))return {};
    namespace fs=std::filesystem;
    const auto rel=fs::u8path(name);
    std::vector<std::pair<fs::path,ResourceOrigin>> candidates;
    if(!paths.projectDirectory.empty()){
        const auto proj=fs::u8path(paths.projectDirectory);
        candidates.emplace_back(proj/rel,ResourceOrigin::ProjectRoot);
        candidates.emplace_back(proj/"Library"/rel,ResourceOrigin::ProjectSubdir);
    }
    if(!paths.globalLibraryDir.empty())candidates.emplace_back(fs::u8path(paths.globalLibraryDir)/rel,ResourceOrigin::Global);
    return findExistingFile(candidates);
}
std::optional<ResolvedResource> resolveLibraryBinary(const std::string& binaryName,const ProjectPaths& paths){
    if(!safeRelativeFile(binaryName))return {};
    namespace fs=std::filesystem;
    const auto rel=fs::u8path(binaryName);
    std::vector<std::pair<fs::path,ResourceOrigin>> candidates;
    if(!paths.projectDirectory.empty()){
        const auto proj=fs::u8path(paths.projectDirectory);
        candidates.emplace_back(proj/rel,ResourceOrigin::ProjectRoot);
        candidates.emplace_back(proj/"Library"/rel,ResourceOrigin::ProjectSubdir);
    }
    if(!paths.globalLibraryDir.empty())candidates.emplace_back(fs::u8path(paths.globalLibraryDir)/rel,ResourceOrigin::Global);
    for(const auto& dir:systemLibrarySearchDirs())candidates.emplace_back(dir/rel,ResourceOrigin::System);
    return findExistingFile(candidates);
}
std::vector<AvailableResource> listAvailableIncludes(const ProjectPaths& paths){
    namespace fs=std::filesystem;
    std::vector<std::pair<fs::path,ResourceOrigin>> roots;
    if(!paths.projectDirectory.empty()){
        const auto proj=fs::u8path(paths.projectDirectory);
        roots.emplace_back(proj,ResourceOrigin::ProjectRoot);
        roots.emplace_back(proj/"Include",ResourceOrigin::ProjectSubdir);
    }
    if(!paths.globalIncludeDir.empty())roots.emplace_back(fs::u8path(paths.globalIncludeDir),ResourceOrigin::Global);
    return listResources(roots,".spi");
}
std::vector<AvailableResource> listAvailableLibraries(const ProjectPaths& paths){
    namespace fs=std::filesystem;
    std::vector<std::pair<fs::path,ResourceOrigin>> roots;
    if(!paths.projectDirectory.empty()){
        const auto proj=fs::u8path(paths.projectDirectory);
        roots.emplace_back(proj,ResourceOrigin::ProjectRoot);
        roots.emplace_back(proj/"Library",ResourceOrigin::ProjectSubdir);
    }
    if(!paths.globalLibraryDir.empty())roots.emplace_back(fs::u8path(paths.globalLibraryDir),ResourceOrigin::Global);
    return listResources(roots,".spx");
}
IncludePlan prepareIncludes(const std::string& source){
    if(source.size()>1024*1024)throw Error({1,1,2},"Inicializacao excede 1 MiB.");
    struct Level {bool parent,matched,alternate=false;Location at;};
    std::vector<Level> levels;IncludePlan plan;std::map<std::string,int64_t> values;std::set<std::string> included;
    bool active=true,inComment=false;std::istringstream stream(source);std::string line;int number=0;
    static const std::regex directive(R"(^#([a-z]+)(?:[ \t]+(.*))?$)",std::regex::icase);
    static const std::regex define(R"(^([A-Za-z_][A-Za-z_0-9]*)(?:\s*=\s*(.+))?$)");
    static const std::regex identifier(R"(^[A-Za-z_][A-Za-z_0-9]*$)");
    static const std::regex include(R"inc(^"((?:[^"\\/:*?<>|]+/)*[^"\\/:*?<>|]+\.spi)"$)inc",std::regex::icase);
    static const std::regex spx(R"spx(^"((?:[^"\\/:*?<>|]+/)*[A-Za-z_][A-Za-z_0-9.-]*\.spx)"$)spx",std::regex::icase);
    while(std::getline(stream,line)){
        ++number;Location at{number,1,2};auto content=trim(line);std::smatch found;
        if(!inComment&&!content.empty()&&content.front()=='#'){
            bool quoted=false;for(size_t i=0;i+1<content.size();++i){if(content[i]=='"')quoted=!quoted;if(!quoted&&content[i]=='/'&&content[i+1]=='/'){content=trim(content.substr(0,i));break;}}
            if(!std::regex_match(content,found,directive))throw Error(at,"Diretiva de projeto invalida.");
            auto command=lower(found[1]);auto argument=trim(found[2].str());
            if(command=="if"||command=="ifdef"||command=="ifndef"){
                if(levels.size()>=32)throw Error(at,"Limite de 32 condicionais de macro.");
                argument=withoutThen(std::move(argument));
                bool matched=false;
                if(active){
                    if(command=="if")matched=Condition(argument,values,at).evaluate();
                    else{if(!std::regex_match(argument,identifier))throw Error(at,"#IfDef requer nome de macro.");matched=values.count(lower(argument))>0;if(command=="ifndef")matched=!matched;}
                }
                levels.push_back({active,matched,false,at});active=active&&matched;
            }else if(command=="elseif"){
                if(levels.empty())throw Error(at,"#ElseIf sem #If correspondente.");
                auto& level=levels.back();
                if(level.alternate)throw Error(at,"#ElseIf nao pode vir depois de #Else.");
                active=level.parent&&!level.matched&&Condition(withoutThen(std::move(argument)),values,at).evaluate();
                level.matched=level.matched||active;
            }else if(command=="else"){
                if(!argument.empty()||levels.empty()||levels.back().alternate)throw Error(at,"#Else sem #If correspondente.");
                auto& level=levels.back();level.alternate=true;active=level.parent&&!level.matched;
            }else if(command=="endif"){
                if(!argument.empty()||levels.empty())throw Error(at,"#EndIf sem #If correspondente.");
                active=levels.back().parent;levels.pop_back();
            }else if(command=="include"){
                if(std::regex_match(argument,found,include)&&safeRelativeFile(found[1].str())){
                    auto name=found[1].str(),key=lower(name);
                    if(active){if(included.insert(key).second)plan.active.emplace_back(name,at);}
                    else plan.inactive.insert(key);
                }else if(active)throw Error(at,"#Include requer um arquivo .spi relativo valido.");
            }else if(active&&command=="library"){
                if(!std::regex_match(argument,found,spx)||!safeRelativeFile(found[1].str()))throw Error(at,"#Library requer um arquivo .spx relativo valido.");
                auto name=found[1].str();
                if(included.insert(lower(name)).second){
                    if(plan.libraries.size()>=16)throw Error(at,"Limite de 16 bibliotecas SPX neste prototipo.");
                    plan.libraries.emplace_back(std::move(name),at);
                }
            }else if(active&&command=="define"){
                if(!std::regex_match(argument,found,define))throw Error(at,"Use #Define Nome ou #Define Nome = inteiro.");
                auto key=lower(found[1]);if(key=="true"||key=="false")throw Error(at,"Nome reservado para macro.");
                const auto value=found[2].matched?atom(found[2],values,at):1;values[key]=value;
            }else if(active)throw Error(at,"Diretiva de projeto desconhecida: #"+command);
        }else if(active){
            plan.initialization+=line;
            bool quote=false;
            for(size_t i=0;i<line.size();++i){auto pair=line.substr(i,2);
                if(inComment){if(pair=="*/"){inComment=false;++i;}continue;}
                if(line[i]=='"'){quote=!quote;continue;}
                if(quote)continue;
                if(pair=="//")break;
                if(pair=="/*"){inComment=true;++i;}
            }
        }
        plan.initialization+='\n';
    }
    if(!levels.empty())throw Error(levels.back().at,"Condicional de macro sem #EndIf.");
    for(const auto& entry:plan.active)plan.inactive.erase(lower(entry.first));
    return plan;
}
namespace {
std::vector<std::string> splitSpxParameters(const std::string& params){
    std::vector<std::string> parts;
    if(params.empty())return parts;
    size_t start=0;bool quoted=false;
    for(size_t i=0;i<=params.size();++i){
        if(i<params.size()&&params[i]=='"'){
            if(quoted&&i+1<params.size()&&params[i+1]=='"'){++i;continue;}
            quoted=!quoted;continue;
        }
        if(!quoted&&(i==params.size()||params[i]==',')){
            parts.push_back(trim(std::string_view(params).substr(start,i-start)));
            start=i+1;
        }
    }
    return parts;
}
bool validSpxDefault(const std::string& value,const std::string& ptype){
    if(value.empty())return false;
    if(ptype=="string"){
        if(value.size()<2||value.front()!='"'||value.back()!='"')return false;
        for(size_t i=1;i+1<value.size();++i){
            if(value[i]=='"'){if(i+2<value.size()&&value[i+1]=='"'){++i;continue;}return false;}
        }
        return true;
    }
    if(ptype=="boolean"){
        const auto k=lower(value);
        return k=="true"||k=="false";
    }
    static const std::regex numericLit(R"(^[+-]?(?:0[xX][0-9A-Fa-f]+|0[bB][01]+|[0-9]+(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?|\.[0-9]+(?:[eE][+-]?[0-9]+)?)$)");
    return std::regex_match(value,numericLit);
}
void validateSpxParameters(const std::string& params,SpxStringCode spxCode,bool& usesString,const std::function<Error(const std::string&)>& invalid){
    static const std::regex parameter(R"(^(Optional[ \t]+)?(ByVal|ByRef)[ \t]+([A-Za-z_][A-Za-z_0-9]*)([ \t]*\([ \t]*\))?[ \t]+As[ \t]+(Byte|Short|Integer|Long|Float|Double|Boolean|String)(?:[ \t]*=[ \t]*(.+))?$)",std::regex::icase);
    std::set<std::string> names;
    bool optionalSeen=false;
    for(const auto& part:splitSpxParameters(params)){
        std::smatch param;
        if(!std::regex_match(part,param,parameter)||!names.insert(lower(param[3])).second||names.size()>16)
            throw invalid("Use ate 16 parametros com nomes distintos.");
        const bool isOptional=param[1].matched;
        const bool byRef=lower(param[2])=="byref";
        const bool array=param[4].matched;
        const auto ptype=lower(param[5]);
        const bool hasDefault=param[6].matched;
        if(isOptional){
            if(!hasDefault)throw invalid("Parametro Optional em SPX requer valor padrao explicito.");
            if(byRef||array)throw invalid("Parametro Optional em SPX requer escalar ou String ByVal.");
            if(!validSpxDefault(trim(param[6].str()),ptype))throw invalid("Valor padrao invalido para parametro Optional em SPX: "+trim(param[6].str()));
            optionalSeen=true;
        }else{
            if(hasDefault)throw invalid("Valor padrao em SPX exige Optional.");
            if(optionalSeen)throw invalid("Parametros obrigatorios devem vir antes dos Optional.");
        }
        if(ptype=="string"){
            usesString=true;
            if(array)throw invalid("Array String nao e buffer nativo fixo.");
            if(byRef&&spxCode==SpxStringCode::Utf8)throw invalid("ByRef String nao e suportado com StringCode UTF8; use ByVal String ou retorno As String.");
        }else{
            if((!array&&byRef)||(array&&ptype=="boolean"))
                throw invalid("Use escalar ByVal, String ByVal/ByRef ou array numerico ByVal/ByRef: ByRef Dados() As Long.");
        }
    }
}
const std::regex& spxBinaryRegex(){
    static const std::regex r(R"spx(^Binary[ \t]+"([A-Za-z_][A-Za-z_0-9.-]*\.(?:dll|so|dylib))"$)spx",std::regex::icase);
    return r;
}
const std::regex& spxStringCodeRegex(){
    static const std::regex r(R"spx(^StringCode[ \t]+(ANSI|Unicode|UTF8|SizedUnicode)$)spx",std::regex::icase);
    return r;
}
const std::regex& spxProviderRegex(){
    static const std::regex r(R"spx(^Provider[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"(?:[ \t]+(HostServices))?$)spx",std::regex::icase);
    return r;
}
const std::regex& spxObjectRegex(){
    static const std::regex r(R"spx(^Object[ \t]+([A-Za-z_][A-Za-z_0-9]*)(?:[ \t]+(Default|Singleton))?[ \t]+Create[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"[ \t]+Destroy[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"(?:[ \t]+Cycle[ \t]+"([A-Za-z_][A-Za-z_0-9]*)")?$)spx",std::regex::icase);
    return r;
}
const std::regex& spxModuleRegex(){
    static const std::regex r(R"spx(^Module[ \t]+([A-Za-z_][A-Za-z_0-9]*)$)spx",std::regex::icase);
    return r;
}
const std::regex& spxEnumRegex(){
    static const std::regex r(R"spx(^Enum[ \t]+([A-Za-z_][A-Za-z_0-9]*)$)spx",std::regex::icase);
    return r;
}
const std::regex& spxEnumMemberRegex(){
    static const std::regex r(R"spx(^([A-Za-z_][A-Za-z_0-9]*)(?:[ \t]*=[ \t]*([+-]?(?:0[xX][0-9A-Fa-f]+|0[bB][01]+|[0-9]+)))?$)spx",std::regex::icase);
    return r;
}
const std::regex& spxFunctionRegex(){
    static const std::regex r(R"spx(^Function[ \t]+([A-Za-z_][A-Za-z_0-9]*)\(((?:[^()]|\([ \t]*\))*)\)[ \t]+As[ \t]+(Byte|Short|Integer|Long|Float|Double|Boolean|String)(\([ \t]*\))?[ \t]+Alias[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"$)spx",std::regex::icase);
    return r;
}
const std::regex& spxSubRegex(){
    static const std::regex r(R"spx(^Sub[ \t]+([A-Za-z_][A-Za-z_0-9]*)\(((?:[^()]|\([ \t]*\))*)\)[ \t]+Alias[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"$)spx",std::regex::icase);
    return r;
}
const std::regex& spxPropGetRegex(){
    static const std::regex r(R"spx(^Property[ \t]+Get[ \t]+([A-Za-z_][A-Za-z_0-9]*)\([ \t]*\)[ \t]+As[ \t]+(Byte|Short|Integer|Long|Float|Double|Boolean|String)[ \t]+Alias[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"(?:[ \t]+Button[ \t]+"([A-Za-z_][A-Za-z_0-9]*)")?$)spx",std::regex::icase);
    return r;
}
const std::regex& spxPropLetRegex(){
    static const std::regex r(R"spx(^Property[ \t]+Let[ \t]+([A-Za-z_][A-Za-z_0-9]*)\(((?:[^()]|\([ \t]*\))*)\)[ \t]+Alias[ \t]+"([A-Za-z_][A-Za-z_0-9]*)"$)spx",std::regex::icase);
    return r;
}
const std::regex& spxPropParamRegex(){
    static const std::regex r(R"(^(ByVal|ByRef)[ \t]+([A-Za-z_][A-Za-z_0-9]*)([ \t]*\([ \t]*\))?[ \t]+As[ \t]+(Byte|Short|Integer|Long|Float|Double|Boolean|String)$)",std::regex::icase);
    return r;
}
}
std::vector<SpxDeclaration> loadSpxLibraries(const IncludePlan& plan,const ProjectPaths& paths,std::vector<ResolvedSpx>* resolved){
    namespace fs=std::filesystem;
    std::vector<SpxDeclaration> declarations;
    for(const auto& [name,at]:plan.libraries){
        auto invalid=[&](const std::string& message){return Error(at,name+": "+message);};
        const bool hasGlobal=!paths.globalLibraryDir.empty()&&fs::u8path(paths.globalLibraryDir).is_absolute();
        const bool hasProject=!paths.projectDirectory.empty()&&fs::u8path(paths.projectDirectory).is_absolute();
        if(!hasGlobal&&!hasProject)throw Error(at,"Pasta Library indisponivel para #Library.");
        const auto resolvedManifest=resolveLibraryManifest(name,paths);
        if(!resolvedManifest)throw invalid(hasProject?"manifesto nao encontrado na pasta do projeto, em ./Library ou na pasta Library global.":"manifesto nao encontrado na pasta Library global.");
        const auto manifest=fs::u8path(resolvedManifest->path);
        std::ifstream file(manifest,std::ios::binary);
        if(!file)throw invalid("nao foi possivel abrir o manifesto.");
        std::array<char,16385> bytes{};
        file.read(bytes.data(),bytes.size());
        if(file.bad()||file.gcount()>=std::streamsize(bytes.size()))throw invalid("falha de leitura ou manifesto acima de 16 KiB.");
        std::istringstream text(std::string(bytes.data(),size_t(file.gcount())));
        std::string line;std::smatch fields;
        auto nextSignificant=[&]{
            while(std::getline(text,line)){
                line=trim(line);
                if(line.empty()||line.rfind("//",0)==0)continue;
                return true;
            }
            return false;
        };
        if(!nextSignificant()||line!="SPX/1")throw invalid("versao invalida; esperado SPX/1.");
        if(!nextSignificant())throw invalid("falta a linha Binary.");
        if(!std::regex_match(line,fields,spxBinaryRegex()))throw invalid("esperado Binary seguido do nome de uma biblioteca nativa.");
        const auto binaryName=fields[1].str();
        const auto resolvedBin=resolveLibraryBinary(binaryName,paths);
        if(!resolvedBin)throw invalid("binario nao encontrado: "+binaryName);
        const auto path=resolvedBin->path;
        if(path.find_first_of("\"\r\n")!=std::string::npos)throw invalid("caminho do binario incompativel com Declare.");
        SpxStringCode spxCode=SpxStringCode::None;
        const auto firstDeclaration=declarations.size();
        std::string providerEntry;
        bool providerHostServices=false;
        auto declare=[&](const std::string& name,const std::string& alias,const std::string& parameters,const std::string& result){
            const std::string qual=spxCode==SpxStringCode::Unicode||spxCode==SpxStringCode::SizedUnicode?"Unicode ":"Ansi ";
            SpxDeclaration decl{};
            decl.source="Declare "+qual+std::string(result.empty()?"Sub ":"Function ")+name+" Lib \""+path+"\" Alias \""+alias+"\" ("+parameters+")"+(result.empty()?"":" As "+result)+"\n";decl.at=at;
            decl.routineName=lower(name);decl.stringCode=spxCode;
            decl.manifestOrigin=resolvedManifest->origin;decl.manifestPath=resolvedManifest->path;
            decl.binaryOrigin=resolvedBin->origin;decl.binaryPath=resolvedBin->path;
            declarations.push_back(std::move(decl));
        };
        size_t exports=0,methods=0,enumMembers=0;
        std::string blockSource,enumName;
        std::set<std::string> enumSeen;
        std::optional<SpxObjectBinding> objectBinding;
        std::optional<SpxModuleBinding> moduleBinding;
        auto inBlock=[&]{return objectBinding.has_value()||moduleBinding.has_value()||!enumName.empty();};
        while(std::getline(text,line)){
            line=trim(line);
            if(line.empty()||line.rfind("//",0)==0)continue;
            const auto low=lower(line);
            if(low=="end object"){
                if(!objectBinding||!methods)throw invalid("End Object sem objeto com metodos.");
                blockSource+="End Class\n";
                objectBinding->stringCode=spxCode;
                SpxDeclaration decl{};
                decl.source=std::move(blockSource);decl.at=at;decl.object=std::move(objectBinding);
                decl.stringCode=spxCode;
                decl.manifestOrigin=resolvedManifest->origin;decl.manifestPath=resolvedManifest->path;
                decl.binaryOrigin=resolvedBin->origin;decl.binaryPath=resolvedBin->path;
                declarations.push_back(std::move(decl));
                objectBinding.reset();
                continue;
            }
            if(low=="end module"){
                if(!moduleBinding||!methods)throw invalid("End Module sem modulo com rotinas.");
                blockSource+="End Module\n";
                moduleBinding->stringCode=spxCode;
                SpxDeclaration decl{};
                decl.source=std::move(blockSource);decl.at=at;decl.module=std::move(moduleBinding);
                decl.stringCode=spxCode;
                decl.manifestOrigin=resolvedManifest->origin;decl.manifestPath=resolvedManifest->path;
                decl.binaryOrigin=resolvedBin->origin;decl.binaryPath=resolvedBin->path;
                declarations.push_back(std::move(decl));
                moduleBinding.reset();
                continue;
            }
            if(low=="end enum"){
                if(enumName.empty()||!enumMembers)throw invalid("End Enum sem Enum com membros.");
                blockSource+="End Enum\n";
                SpxDeclaration decl{};
                decl.source=std::move(blockSource);decl.at=at;
                decl.manifestOrigin=resolvedManifest->origin;decl.manifestPath=resolvedManifest->path;
                decl.binaryOrigin=resolvedBin->origin;decl.binaryPath=resolvedBin->path;
                declarations.push_back(std::move(decl));
                enumName.clear();enumSeen.clear();
                continue;
            }
            if(!enumName.empty()){
                if(!std::regex_match(line,fields,spxEnumMemberRegex()))throw invalid("Membro de Enum invalido em SPX: "+line);
                const std::string member=fields[1];
                if(!enumSeen.insert(lower(member)).second)throw invalid("Membro de Enum duplicado em SPX: "+member);
                blockSource+=fields[2].matched?(member+" = "+fields[2].str()+"\n"):(member+"\n");
                ++enumMembers;continue;
            }
            if(std::regex_match(line,fields,spxProviderRegex())){
                if(inBlock()||exports||!providerEntry.empty())throw invalid("Provider deve aparecer uma vez no cabecalho SPX.");
                providerEntry=fields[1];
                providerHostServices=fields[2].matched;
                continue;
            }
            if(std::regex_match(line,fields,spxStringCodeRegex())){
                if(inBlock())throw invalid("StringCode deve ser declarado no cabecalho do manifesto, fora de blocos.");
                if(spxCode!=SpxStringCode::None)throw invalid("StringCode duplicado no manifesto.");
                if(exports>0)throw invalid("StringCode deve vir antes das declaracoes do manifesto.");
                const auto mode=lower(fields[1]);
                spxCode=mode=="sizedunicode"?SpxStringCode::SizedUnicode:mode=="unicode"?SpxStringCode::Unicode:mode=="utf8"?SpxStringCode::Utf8:SpxStringCode::Ansi;
                continue;
            }
            if(++exports>128)throw invalid("Limite de 128 declaracoes.");
            if(std::regex_match(line,fields,spxEnumRegex())){
                if(inBlock())throw invalid("Enum nao pode ser aninhado dentro de outro bloco SPX.");
                enumName=fields[1];enumMembers=0;enumSeen.clear();
                blockSource="Enum "+enumName+"\n";
                continue;
            }
            if(std::regex_match(line,fields,spxModuleRegex())){
                if(inBlock())throw invalid("Module nao pode ser aninhado dentro de outro bloco SPX.");
                moduleBinding=SpxModuleBinding{fields[1],path,{}};
                blockSource="Module "+moduleBinding->name+"\n";
                methods=0;continue;
            }
            if(std::regex_match(line,fields,spxObjectRegex())){
                if(inBlock())throw invalid("Objetos nao podem ser aninhados.");
                SpxObjectMode mode=SpxObjectMode::Instantiable;
                if(fields[2].matched){
                    const auto mod=lower(fields[2]);
                    mode=mod=="default"?SpxObjectMode::Default:SpxObjectMode::Singleton;
                }
                const std::string cycleExport=fields[5].matched?fields[5].str():std::string();
                if(!cycleExport.empty()&&!providerEntry.empty())throw invalid("Use CAPTURE do Provider em vez de Cycle no Object.");
                objectBinding=SpxObjectBinding{fields[1],path,fields[3],cycleExport,{{"terminate",fields[4]}},SpxStringCode::None,mode,{}};
                blockSource="Class "+objectBinding->name+"\nPublic:\nSub Terminate()\nEnd Sub\n";
                methods=0;continue;
            }
            if(std::regex_match(line,fields,spxPropGetRegex())){
                if(!objectBinding)throw invalid("Property Get so pode ser declarada dentro de Object.");
                const std::string publicName=fields[1],returnType=fields[2],alias=fields[3];
                const auto key=lower(publicName);
                if(key=="initialize"||key=="terminate"||key=="new"||key=="destroy")throw invalid("Nome de propriedade reservado para o ciclo de vida.");
                if(lower(returnType)=="string"&&spxCode==SpxStringCode::None)throw invalid("String em SPX requer StringCode ANSI, Unicode ou UTF8 no manifesto.");
                if(fields[4].matched){
                    if(providerEntry.empty()||lower(returnType)!="boolean")throw invalid("Button requer Provider e Property Get As Boolean.");
                    objectBinding->buttons.emplace(key,fields[4].str());
                }
                objectBinding->members.emplace_back("@get."+key,alias);
                blockSource+="Property Get "+publicName+"() As "+returnType+"\nEnd Property\n";
                ++methods;continue;
            }
            if(std::regex_match(line,fields,spxPropLetRegex())){
                if(!objectBinding)throw invalid("Property Let so pode ser declarada dentro de Object.");
                const std::string publicName=fields[1],params=trim(fields[2].str()),alias=fields[3];
                const auto key=lower(publicName);
                if(key=="initialize"||key=="terminate"||key=="new"||key=="destroy")throw invalid("Nome de propriedade reservado para o ciclo de vida.");
                std::smatch param;
                if(!std::regex_match(params,param,spxPropParamRegex()))throw invalid("Property Let requer exatamente um parametro ByVal.");
                const bool isByRef=lower(param[1])=="byref",isArray=param[3].matched;
                const auto ptype=lower(param[4]);
                if(isByRef||isArray)throw invalid("Property Let requer parametro escalar ou String ByVal.");
                if(ptype=="string"&&spxCode==SpxStringCode::None)throw invalid("String em SPX requer StringCode ANSI, Unicode ou UTF8 no manifesto.");
                objectBinding->members.emplace_back("@let."+key,alias);
                blockSource+="Property Let "+publicName+"("+params+")\nEnd Property\n";
                ++methods;continue;
            }
            const bool isFunction=std::regex_match(line,fields,spxFunctionRegex());
            if(!isFunction&&!std::regex_match(line,fields,spxSubRegex()))throw invalid("Esperado Function, Sub, Property, Module, Enum ou Object.");
            const std::string publicName=fields[1],params=trim(fields[2].str());
            const bool returnArray=isFunction&&fields[4].matched;
            const std::string returnBase=isFunction?fields[3].str():std::string(),returnType=returnArray?(returnBase+"()"):returnBase,alias=fields[isFunction?5:3];
            bool usesString=isFunction&&lower(returnBase)=="string";
            validateSpxParameters(params,spxCode,usesString,invalid);
            if(usesString&&spxCode==SpxStringCode::None)throw invalid("String em SPX requer StringCode ANSI, Unicode ou UTF8 no manifesto.");
            if(!objectBinding&&!moduleBinding){declare(publicName,alias,params,returnType);continue;}
            const auto key=lower(publicName);
            if(objectBinding&&(key=="initialize"||key=="terminate"||key=="new"||key=="destroy"))throw invalid("Nome de metodo reservado para o ciclo de vida.");
            if(objectBinding)objectBinding->members.emplace_back(key,alias);
            else moduleBinding->members.emplace_back(key,alias);
            const std::string kind=isFunction?"Function":"Sub";
            blockSource+=kind+" "+publicName+"("+params+")"+(isFunction?" As "+returnType:"")+"\nEnd "+kind+"\n";
            ++methods;
        }
        if(objectBinding)throw invalid("Falta End Object.");
        if(moduleBinding)throw invalid("Falta End Module.");
        if(!enumName.empty())throw invalid("Falta End Enum.");
        if(!exports&&providerEntry.empty())throw invalid("Nenhuma exportacao declarada.");
        if(!providerEntry.empty()){
            SpxDeclaration provider{};
            provider.at=at;provider.manifestPath=resolvedManifest->path;
            provider.binaryPath=resolvedBin->path;provider.providerEntry=providerEntry;
            provider.providerHostServices=providerHostServices;
            declarations.insert(declarations.begin()+firstDeclaration,std::move(provider));
        }
        if(resolved)resolved->push_back({name,binaryName,*resolvedManifest,*resolvedBin});
    }
    return declarations;
}
std::string spxIdeStub(const std::string& manifestText,const std::string& manifestName){
    std::istringstream text(manifestText);
    std::string line;std::smatch fields;
    auto nextSignificant=[&]{
        while(std::getline(text,line)){
            line=trim(line);
            if(line.empty()||line.rfind("//",0)==0)continue;
            return true;
        }
        return false;
    };
    if(!nextSignificant()||line!="SPX/1")return {};
    if(!nextSignificant()||!std::regex_match(line,fields,spxBinaryRegex()))return {};
    std::string out="// @spx-library: "+manifestName+"\n";
    std::string pendingComments;
    enum class Block {None,Object,Module,Enum} block=Block::None;
    SpxStringCode spxCode=SpxStringCode::None;
    auto flushComments=[&]{if(!pendingComments.empty()){out+=pendingComments;pendingComments.clear();}};
    while(std::getline(text,line)){
        auto content=trim(line);
        if(content.empty()){pendingComments.clear();continue;}
        if(content.rfind("//",0)==0){pendingComments+=content+"\n";continue;}
        const auto low=lower(content);
        if(low=="end object"){if(block==Block::Object){out+="End Class\n";block=Block::None;}pendingComments.clear();continue;}
        if(low=="end module"){if(block==Block::Module){out+="End Module\n";block=Block::None;}pendingComments.clear();continue;}
        if(low=="end enum"){if(block==Block::Enum){out+="End Enum\n";block=Block::None;}pendingComments.clear();continue;}
        if(block==Block::Enum){
            if(std::regex_match(content,fields,spxEnumMemberRegex())){
                flushComments();
                out+=fields[2].matched?(fields[1].str()+" = "+fields[2].str()+"\n"):(fields[1].str()+"\n");
            }
            continue;
        }
        if(std::regex_match(content,fields,spxStringCodeRegex())){
            const auto mode=lower(fields[1]);
            spxCode=mode=="sizedunicode"?SpxStringCode::SizedUnicode:mode=="unicode"?SpxStringCode::Unicode:mode=="utf8"?SpxStringCode::Utf8:SpxStringCode::Ansi;
            pendingComments.clear();continue;
        }
        if(std::regex_match(content,fields,spxProviderRegex())){pendingComments.clear();continue;}
        if(std::regex_match(content,fields,spxEnumRegex())){
            flushComments();out+="Enum "+fields[1].str()+"\n";block=Block::Enum;continue;
        }
        if(std::regex_match(content,fields,spxModuleRegex())){
            flushComments();out+="Module "+fields[1].str()+"\n";block=Block::Module;continue;
        }
        if(std::regex_match(content,fields,spxObjectRegex())){
            flushComments();
            if(fields[2].matched){
                const auto mod=lower(fields[2]);
                out+=mod=="default"?"// @spx-default\n":"// @spx-singleton\n";
            }
            out+="Class "+fields[1].str()+"\nPublic:\n";
            block=Block::Object;continue;
        }
        if(block==Block::Object&&std::regex_match(content,fields,spxPropGetRegex())){
            flushComments();out+="Property Get "+fields[1].str()+"() As "+fields[2].str()+"\nEnd Property\n";continue;
        }
        if(block==Block::Object&&std::regex_match(content,fields,spxPropLetRegex())){
            flushComments();out+="Property Let "+fields[1].str()+"("+trim(fields[2].str())+")\nEnd Property\n";continue;
        }
        const bool isFunction=std::regex_match(content,fields,spxFunctionRegex());
        if(isFunction||std::regex_match(content,fields,spxSubRegex())){
            const std::string publicName=fields[1],params=trim(fields[2].str());
            const std::string returnType=isFunction?(fields[3].str()+(fields[4].matched?"()":"")):std::string();
            flushComments();
            if(block==Block::None){
                const std::string qual=spxCode==SpxStringCode::Unicode||spxCode==SpxStringCode::SizedUnicode?"Unicode ":"Ansi ";
                out+="Declare "+qual+std::string(isFunction?"Function ":"Sub ")+publicName+" Lib \"spx\" ("+params+")"+(isFunction?" As "+returnType:"")+"\n";
            }else{
                const std::string kind=isFunction?"Function":"Sub";
                out+=kind+" "+publicName+"("+params+")"+(isFunction?" As "+returnType:"")+"\nEnd "+kind+"\n";
            }
            continue;
        }
        pendingComments.clear();
    }
    return out;
}
std::vector<SpxDeclaration> loadSpxLibraries(const IncludePlan& plan,const std::string& libraryDirectory){
    ProjectPaths paths;
    paths.globalLibraryDir=libraryDirectory;
    return loadSpxLibraries(plan,paths);
}
}
