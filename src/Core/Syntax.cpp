#include "Script.h"
#include "ProjectSource.h"
#include "Collections.h"
#include "Common/IntegerLiteral.h"
#include "ValueOps.h"
#include "StringEncoding.h"
#include "Symbols.h"
#include "ControlFlow.h"
#include "BasicStrings.h"
#include "Date.h"
#include "Currency.h"
#include "Math.h"
#include "Sorting.h"
#include "Serial.h"
#include "Hid.h"
#include "Wiimote.h"
#include "Split.h"
#include "Stream.h"
#include "Json.h"
#include "Timer.h"
#include "Udp.h"
#include "Clipboard.h"
#include "WindowsService.h"
#include "Controls.h"
#include "ProcessService.h"
#include "GuiService.h"
#include "DialogService.h"
#include "VirtualJoy.h"
#include "Ffb.h"
#include "Joystick.h"
#include "KeyboardBlock.h"
#include "Bluetooth.h"
#include "Audio.h"
#include "Workers.h"
#include "Temporal.h"
#include "Files.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace pie {
namespace {
struct Token {std::string text;Location at;Value value=int64_t(0);enum Kind{Id,Number,String,Symbol,Newline,End}kind;};
class Lexer {
    const std::string& s;size_t pos=0;int line=1,col=1,document=0;
    char peek(size_t d=0)const{return pos+d<s.size()?s[pos+d]:'\0';}
    char take(){if(pos>=s.size())return '\0';char c=s[pos++];if(c=='\n'){++line;col=1;}else ++col;return c;}
    uint32_t character(Location at){
        uint32_t c=static_cast<unsigned char>(take());
        if(c=='\\'){char e=take();switch(e){case 'n':return 10;case 'r':return 13;case 't':return 9;case '\\':return 92;case '\'':return 39;default:throw Error(at,"Escape de caractere desconhecido.");}}
        if(c<128)return c;
        int count=c>=0xF0?3:c>=0xE0?2:c>=0xC2?1:-1;
        if(count<0)throw Error(at,"Caractere UTF-8 invalido.");
        uint32_t minimum=count==1?0x80:count==2?0x800:0x10000;c&=(1u<<(6-count))-1;
        while(count--){auto b=static_cast<unsigned char>(peek());if((b&0xC0)!=0x80)throw Error(at,"Caractere UTF-8 invalido.");c=(c<<6)|(take()&0x3F);}
        if(c<minimum||c>0x10FFFF||(c>=0xD800&&c<=0xDFFF))throw Error(at,"Caractere Unicode invalido.");
        return c;
    }
public:
    Lexer(const std::string& source,int origin):s(source),document(origin){}
    std::vector<Token> scan(){
        std::vector<Token> out;if(s.size()>1024*1024)throw Error({1,1,document},"O script excede 1 MiB por aba.");
        while(pos<s.size()){
            Location at{line,col,document};char c=peek();
            if(c==' '||c=='\t'||c=='\r'){take();continue;}
            if(c=='\n'){take();out.push_back({"\n",at,{},Token::Newline});continue;}
            if(c=='/'&&peek(1)=='/'){while(peek()&&peek()!='\n')take();continue;}
            if(c=='/'&&peek(1)=='*'){
                take();take();while(peek()&&!(peek()=='*'&&peek(1)=='/')){if(peek()=='\n')out.push_back({"\n",{line,col,document},{},Token::Newline});take();}
                if(peek()){take();take();}continue;
            }
            if(c=='_'&&pos>0&&(s[pos-1]==' '||s[pos-1]=='\t')){
                size_t end=pos+1;while(end<s.size()&&(s[end]==' '||s[end]=='\t'||s[end]=='\r'))++end;
                if(end<s.size()&&s[end]=='\n'){while(pos<=end)take();continue;}
            }
            if(c=='#'){
                std::string name(1,take());while(std::isalpha(static_cast<unsigned char>(peek())))name+=take();
                name=lower(std::move(name));
                if(name!="#defsub"&&name!="#deffunc"&&name!="#enddef")throw Error(at,"Diretiva inesperada: "+name);
                out.push_back({std::move(name),at,{},Token::Symbol});continue;
            }
            if(std::isalpha(static_cast<unsigned char>(c))||c=='_'){
                std::string name;int dots=0;while(std::isalnum(static_cast<unsigned char>(peek()))||peek()=='_'||peek()=='.'){if(peek()=='.'&&++dots>63)throw Error(at,"Cadeia de membros muito profunda.");name+=take();}out.push_back({lower(name),at,name,Token::Id});continue;
            }
            if(c=='0'&&(peek(1)=='x'||peek(1)=='X'||peek(1)=='b'||peek(1)=='B')){
                std::string text;text+=take();text+=take();
                while(std::isalnum(static_cast<unsigned char>(peek()))||peek()=='_'||peek()=='.')text+=take();
                const bool unsign=text.size()>4&&lower(text.substr(text.size()-2))=="ul";
                auto literal=pie::literal::parse(unsign?text.substr(0,text.size()-2):text);
                if(literal.status!=pie::literal::Status::Valid){
                    Location invalid=at;invalid.column+=int(literal.errorOffset);
                    if(literal.status==pie::literal::Status::TooWide)throw Error(invalid,"Literal hexadecimal/binario excede 64 bits (16 digitos hex ou 64 binarios).",ErrorCode::Overflow);
                    throw Error(invalid,literal.status==pie::literal::Status::MissingDigits?"Esperado ao menos um digito apos 0x/0b.":"Digito invalido em literal hexadecimal/binario.");
                }
                out.push_back({text,at,unsign?Value(literal.bits):Value(pie::literal::signedValue(literal.bits)),Token::Number});continue;
            }
            if(std::isdigit(static_cast<unsigned char>(c))||(c=='.'&&std::isdigit(static_cast<unsigned char>(peek(1))))){
                std::string n;while(std::isdigit(static_cast<unsigned char>(peek())))n+=take();
                if(peek()=='.'){n+=take();while(std::isdigit(static_cast<unsigned char>(peek())))n+=take();}
                if(peek()=='e'||peek()=='E'){n+=take();if(peek()=='+'||peek()=='-')n+=take();while(std::isdigit(static_cast<unsigned char>(peek())))n+=take();}
                if((peek()=='u'||peek()=='U')&&(peek(1)=='l'||peek(1)=='L')&&!std::isalnum(static_cast<unsigned char>(peek(2)))&&peek(2)!='_'){
                    try{
                        if(n.find_first_of(".eE")!=std::string::npos)throw std::invalid_argument("UL");
                        size_t used=0;auto value=std::stoull(n,&used);
                        if(used!=n.size())throw std::invalid_argument("UL");
                        n+=take();n+=take();out.push_back({n,at,uint64_t(value),Token::Number});continue;
                    }catch(...){throw Error(at,"Literal ULong invalido ou fora dos limites.",ErrorCode::Overflow);}
                }
                try{size_t used=0;Value value;if(n.find_first_of(".eE")!=std::string::npos){double d=std::stod(n,&used);if(!std::isfinite(d))throw std::out_of_range("number");value=d;}else if(n=="9223372036854775808"){value=int64_t(INT64_MIN);used=n.size();}else value=int64_t(std::stoll(n,&used));if(used!=n.size())throw std::invalid_argument("number");out.push_back({n,at,value,Token::Number});}
                catch(...){throw Error(at,"Literal numerico invalido ou fora dos limites.");}continue;
            }
            if(c=='\''){
                take();if(!peek()||peek()=='\n'||peek()=='\'')throw Error(at,"Esperado um caractere entre aspas simples.");uint32_t cp=character(at);
                if(peek()!='\'')throw Error(at,"O literal deve conter apenas um caractere.");
                take();out.push_back({"caractere",at,int64_t(cp),Token::Number});continue;
            }
            if(c=='"'){
                take();std::string text;bool closed=false;while(peek()&&peek()!='\n'){char ch=take();if(ch=='"'){if(peek()=='"'){take();text+='"';continue;}closed=true;break;}text+=ch;}
                if(!closed)throw Error(at,"String sem fechamento.");
                out.push_back({text,at,text,Token::String});continue;
            }
            std::string op(1,take());
            if((op=="<"&&(peek()=='='||peek()=='>'))||((op==">"||op=="=")&&peek()=='='))op+=take();
            else if((op=="<"&&peek()=='<')||(op==">"&&peek()=='>'))op+=take();
            else if((op=="+"&&peek()=='+')||(op=="-"&&peek()=='-'))op+=take();
            if(peek()=='='&&(op=="+"||op=="-"||op=="*"||op=="/"||op=="&"||op=="<<"||op==">>"))op+=take();
            if(op.find_first_not_of("+-*/()=<>!,&:.")!=std::string::npos)throw Error(at,"Simbolo inesperado: "+op);
            out.push_back({op,at,{},Token::Symbol});
        }
        out.push_back({"",{line,col,document},{},Token::End});return out;
    }
};
Expression makeExpr(Expr::Kind kind,const Token& token){auto e=std::make_shared<Expr>();e->kind=kind;e->at=token.at;e->text=token.text;e->value=token.value;return e;}
class Parser {
    std::vector<Token> tokens;size_t pos=0;int depth=0,withDepth=0;
    Program& result;Routine* current=nullptr;
    bool spxDeclarations=false;
    const Token& token()const{return tokens[std::min(pos,tokens.size()-1)];}
    Token take(){auto t=token();if(t.kind!=Token::End)++pos;return t;}
    bool is(const std::string& s)const{return token().kind!=Token::String&&token().text==s;}
    bool eat(const std::string& s){if(!is(s))return false;++pos;return true;}
    Token need(const std::string& s){if(!is(s))throw Error(token().at,"Esperado '"+s+"'.");return take();}
    bool boundary()const{return token().kind==Token::Newline||token().kind==Token::End||is(":");}
    void newline(){
        if(!boundary())throw Error(token().at,"Esperado fim de linha ou ':'.");
        while(token().kind==Token::Newline||is(":"))++pos;
    }
    static bool reservedName(const std::string& name){
        static const std::set<std::string> reserved{"dim","const","as","if","then","elseif","else","endif","for","each","in","redim","preserve","to","step","next","while","wend","inc","dec","and","or","not","true","false","function","sub","end","return","exit","static","optional","byval","byref","call","option","select","case","is","do","loop","until","goto","on","error","resume","err","split","stream","json","serial","hid","new","set","nothing","this","with"};
        if(name=="lset"||name=="addressof"||detail::objectType(name)||name=="worker"||name=="memorykind"||name=="processaccess"||name=="windowstate"||name=="guialign"||name=="guianchor"||name=="dialog"||name=="dialogbuttons"||name=="dialogicon"||name=="dialogresult"||name=="dialoginputmode"||name=="dialogvalidation"||name=="bluetooth")return true;
        return reserved.count(name)>0||(name=="declare"||name=="lib"||name=="alias"||name=="ansi"||name=="unicode"||name=="any"||name=="public"||name=="private")||name=="type"||name=="enum"||name=="xor"||name=="mod"||detail::supportedType(name)||detail::basicConstantName(name);
    }
    Token identifier(bool qualifiedMember=false){
        auto t=take();
        if(t.kind!=Token::Id||t.text.find('.')!=std::string::npos||(!qualifiedMember&&reservedName(t.text)))throw Error(t.at,"Esperado um nome de identificador valido.");
        return t;
    }
    std::string type(bool allowFixed=false,bool allowCollection=true){
        if(is("wrap")&&tokens[std::min(pos+1,tokens.size()-1)].kind==Token::Id){
            auto start=take();auto base=take();
            if(!detail::integerType(base.text))throw Error(start.at,"Wrap requer um tipo inteiro.",ErrorCode::TypeMismatch);
            return "wrap "+base.text;
        }
        auto t=take();if(t.kind!=Token::Id||t.text.find('.')!=std::string::npos||(!detail::supportedType(t.text)&&!detail::objectType(t.text)&&reservedName(t.text)))throw Error(t.at,"Tipo invalido: "+t.text);
        if((t.text=="list"||t.text=="dictionary")&&eat("(")){
            if(!allowCollection)throw Error(t.at,"Colecao aninhada nao possui formato de valor.");
            need("of");auto value=type(false,false);std::string key;
            if(t.text=="dictionary"){key=std::move(value);need(",");value=type(false,false);}
            if(eat("(")){need(")");value+="()";}
            need(")");return t.text+"<"+(key.empty()?std::string():key+",")+value+">";
        }
        if(t.text!="string"||!eat("*"))return detail::canonicalType(t.text);
        if(!allowFixed)throw Error(t.at,"String fixa requer um campo de Type ou um array.");
        auto count=take();auto n=std::get_if<int64_t>(&count.value);
        if(count.kind!=Token::Number||!n||*n<1||uint64_t(*n)>MaxFixedStringBytes)
            throw Error(count.at,"String * N requer um literal inteiro positivo dentro do limite da String.");
        return "string*"+std::to_string(*n);
    }
    void enumDeclaration(const std::string& owner={},bool visible=true){
        auto start=need("enum"),name=identifier();const auto group=owner.empty()?name.text:owner+"."+name.text;
        auto inserted=result.enums.emplace(group,EnumInfo{start.at,owner,visible,{}});
        if(!inserted.second)throw Error(name.at,"Enum duplicado: "+group);
        auto& ordered=inserted.first->second.members;std::set<std::string> members;
        newline();
        while(!is("end")){
            if(token().kind==Token::End)throw Error(start.at,"Enum sem End Enum.");
            auto member=identifier();const auto key=group+"."+member.text;
            if(!members.insert(member.text).second)throw Error(member.at,"Membro de Enum duplicado: "+member.text);
            ConstantInfo definition;definition.at=member.at;definition.type="long";definition.enumGroup=group;
            if(eat("="))definition.expression=expression();
            else if(ordered.empty())definition.expression=makeExpr(Expr::Literal,Token{"0",member.at,int64_t(0),Token::Number});
            else{
                auto add=makeExpr(Expr::Binary,Token{"+",member.at,{},Token::Symbol});
                add->args={makeExpr(Expr::Name,Token{ordered.back(),member.at,{},Token::Id}),makeExpr(Expr::Literal,Token{"1",member.at,int64_t(1),Token::Number})};
                definition.expression=std::move(add);
            }
            if(!result.constants.emplace(key,std::move(definition)).second)throw Error(member.at,"Nome de Enum ja utilizado: "+key);
            ordered.push_back(key);newline();
        }
        need("end");need("enum");if(ordered.empty())throw Error(start.at,"Enum requer pelo menos um membro.");
        std::function<void(const Expression&)> qualify=[&](const Expression& e){
            if(e->kind==Expr::Name&&members.count(e->text))e->text=group+"."+e->text;
            for(const auto& arg:e->args)if(arg)qualify(arg);
        };
        for(const auto& key:ordered)qualify(result.constants.at(key).expression);
    }
    void typeDeclaration(){
        auto start=need("type");if(current)throw Error(start.at,"Type deve ser declarado no nivel de modulo.");
        auto name=identifier();TypeInfo definition;definition.at=start.at;
        if(eat("pack")){auto value=take();auto integer=std::get_if<int64_t>(&value.value);if(value.kind!=Token::Number||!integer||(*integer!=1&&*integer!=2&&*integer!=4&&*integer!=8))throw Error(value.at,"Pack deve ser 1, 2, 4 ou 8.");definition.pack=size_t(*integer);}
        newline();std::set<std::string> names;
        while(!is("end")){
            if(token().kind==Token::End)throw Error(start.at,"Type sem End Type.");
            if(token().kind==Token::Newline||is(":")){take();continue;}
            auto field=identifier();if(!names.insert(field.text).second)throw Error(field.at,"Campo duplicado: "+field.text);
            BinaryField member;member.name=field.text;member.definition.at=field.at;
            if(eat("(")){
                member.definition.array=true;auto first=expression();
                if(eat("to")){member.definition.lowerExpression=first;member.definition.upperExpression=expression();}
                else{Token zero{"0",field.at,int64_t(0),Token::Number};member.definition.lowerExpression=makeExpr(Expr::Literal,zero);member.definition.upperExpression=first;}
                need(")");
            }
            need("as");member.definition.type=type(true);newline();definition.fields.push_back(std::move(member));
            if(definition.fields.size()>1024)throw Error(start.at,"Limite de 1024 campos por Type excedido.",ErrorCode::ResourceLimit);
        }
        need("end");need("type");if(definition.fields.empty())throw Error(start.at,"Type requer pelo menos um campo.");
        if(!result.types.emplace(name.text,std::move(definition)).second)throw Error(name.at,"Type duplicado: "+name.text);
    }
    static int precedence(const std::string& op){
        if(op=="xor")return 1;
        if(op=="or")return 2;
        if(op=="and")return 3;
        if(op=="is"||op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">=")return 5;
        if(op=="&")return 6;
        if(op=="<<"||op==">>")return 7;
        if(op=="+"||op=="-")return 8;
        if(op=="mod")return 9;
        if(op=="*"||op=="/")return 10;
        return 0;
    }
    std::vector<Expression> arguments(bool parenthesized){
        std::vector<Expression> args;
        if(parenthesized&&eat(")"))return args;
        if(!parenthesized&&(boundary()||is("else")))return args;
        do{
            if(args.size()>=64)throw Error(token().at,"Limite de 64 argumentos excedido.");
            if(is(",")||is(")")||boundary()||is("else"))args.push_back({});else args.push_back(expression());
        }while(eat(","));
        if(parenthesized)need(")");
        return args;
    }
    Expression expression(int minimum=1){
        if(++depth>64)throw Error(token().at,"Expressao muito profunda.");
        Token t=take();Expression left;
        if(t.kind==Token::Number||t.kind==Token::String){
            if(t.kind==Token::Number&&t.text=="9223372036854775808")throw Error(t.at,"Literal inteiro fora dos limites de 64 bits.",ErrorCode::Overflow);
            left=makeExpr(Expr::Literal,t);
        }
        else if(t.text=="addressof"){
            const auto name=take();
            if(name.kind!=Token::Id||reservedName(name.text))throw Error(name.at,"AddressOf requer o nome de uma Function.");
            left=makeExpr(Expr::AddressOf,t);left->text=name.text;
        }
        else if(t.text=="nothing"){left=makeExpr(Expr::Literal,t);left->value=ClassInstance{};}
        else if(t.text=="new"){
            left=makeExpr(Expr::NewObject,t);left->text=type();if(eat("("))left->args=arguments(true);
        }
        else if(t.text=="true"||t.text=="false"){left=makeExpr(Expr::Literal,t);left->value=t.text=="true";}
        else if(t.text=="-"&&token().kind==Token::Number&&token().text=="9223372036854775808"){left=makeExpr(Expr::Literal,take());left->at=t.at;}
        else if(t.text=="-"||t.text=="+"||t.text=="not"){left=makeExpr(Expr::Unary,t);left->args.push_back(expression(t.text=="not"?5:11));}
        else if(t.text=="("){
            const auto& next=tokens[std::min(pos+1,tokens.size()-1)];
            const bool wrapCast=is("wrap")&&detail::integerType(next.text)&&tokens[std::min(pos+2,tokens.size()-1)].text==")";
            if(wrapCast||(token().kind==Token::Id&&detail::supportedType(token().text)&&next.text==")")){
                auto target=type();need(")");left=makeExpr(Expr::Cast,t);left->text=target;left->args.push_back(expression(11));
            }else{left=makeExpr(Expr::Group,t);left->args.push_back(expression());need(")");}
        }
        else if(t.text=="call"){
            if(is(".")){
                auto dot=take();if(withDepth<=0)throw Error(dot.at,"Referencia iniciada por '.' exige um bloco With ativo.");
                auto field=take();if(field.kind!=Token::Id)throw Error(field.at,"Esperado campo ou membro apos '.'.");
                need("(");left=makeExpr(Expr::WithCall,field);left->args=arguments(true);left->explicitCall=true;
            }else{
                auto name=identifier();need("(");left=makeExpr(Expr::Call,name);left->args=arguments(true);left->explicitCall=true;
            }
        }
        else if(t.kind==Token::Symbol&&t.text=="."){
            if(withDepth<=0)throw Error(t.at,"Referencia iniciada por '.' exige um bloco With ativo.");
            auto field=take();if(field.kind!=Token::Id)throw Error(field.at,"Esperado campo ou membro apos '.'.");
            left=makeExpr(Expr::WithMember,field);if(eat("(")){left->kind=Expr::WithCall;left->args=arguments(true);}
        }
        else if(t.kind==Token::Id){left=makeExpr(Expr::Name,t);if(eat("(")){left->kind=Expr::Call;left->args=arguments(true);}}
        else throw Error(t.at,"Esperada uma expressao.");
        for(auto& arg:left->args)if(arg)left->depth=std::max(left->depth,arg->depth+1);
        while(is(".")||is("(")){
            if(is("(")){
                auto element=makeExpr(Expr::Element,take());auto indices=arguments(true);
                if(indices.size()!=1||!indices[0])throw Error(element->at,"Esperado exatamente um indice.");
                element->args={left,indices[0]};element->depth=std::max(left->depth,indices[0]->depth)+1;if(element->depth>64)throw Error(element->at,"Expressao muito profunda.");left=element;continue;
            }
            need(".");
            auto member=take();if(member.kind!=Token::Id)throw Error(member.at,"Esperado campo.");
            if(eat("(")){
                auto callArgs=arguments(true);
                if(callArgs.size()==1&&callArgs[0]){
                    auto property=makeExpr(Expr::Member,member);property->args={left};property->depth=left->depth+1;left=property;
                    auto indexed=makeExpr(Expr::Element,member);indexed->args={left,callArgs[0]};indexed->depth=std::max(left->depth,callArgs[0]->depth)+1;left=indexed;
                }else{
                    auto call=makeExpr(Expr::MethodCall,member);call->args.push_back(left);
                    for(auto& arg:callArgs)call->args.push_back(std::move(arg));
                    for(auto& arg:call->args)if(arg)call->depth=std::max(call->depth,arg->depth+1);
                    left=call;
                }
            }else{
                auto property=makeExpr(Expr::Member,member);property->args={left};property->depth=left->depth+1;left=property;
            }
            if(left->depth>64)throw Error(left->at,"Expressao muito profunda.");
        }
        for(auto& arg:left->args)if(arg)left->depth=std::max(left->depth,arg->depth+1);
        if(left->depth>64)throw Error(left->at,"Expressao muito profunda.");
        while(int p=precedence(token().text)){
            if(p<minimum)break;
            auto op=makeExpr(Expr::Binary,take());if(op->text=="is"&&eat("not"))op->text="is not";op->args={left,expression(p+1)};op->depth=std::max(op->args[0]->depth,op->args[1]->depth)+1;
            if(op->depth>64)throw Error(op->at,"Expressao muito profunda.");
            left=op;
        }
        if(is("++")||is("--"))throw Error(token().at,"++ e -- devem ser usados como instrucoes independentes.");
        --depth;return left;
    }
    void localDefinition(int nesting){
        const bool startsLine=pos==0||tokens[pos-1].kind==Token::Newline;
        const auto declaration=take();
        if(!startsLine||nesting||!current||current->name==Program::Initialization||!current->definitionOwner.empty())
            throw Error(declaration.at,"#DefSub/#DefFunc deve ficar em linha propria no corpo de uma Sub ou Function, fora de blocos.");
        auto* parent=current;
        const auto name=identifier();
        if(name.text==parent->name||name.text==parent->shortName||detail::localName(parent,name.text)||parent->localDefinitions.count(name.text))
            throw Error(name.at,"Nome local ja utilizado: "+name.text);
        if(parent->localDefinitions.size()>=64)throw Error(name.at,"Limite de 64 definicoes locais por rotina.");
        Routine definition;
        definition.name=parent->name+".$def."+name.text;
        definition.shortName=name.text;
        definition.owner=parent->owner;
        definition.definitionOwner=parent->name;
        definition.function=declaration.text=="#deffunc";
        definition.at=declaration.at;
        const auto key=definition.name;
        parent->localDefinitions.emplace(name.text,key);
        current=&result.routines.emplace(key,std::move(definition)).first->second;
        parameters(*current);
        for(const auto& parameter:current->parameters){
            if(parameter.type=="any"||parameter.name==name.text||(parameter.byRef&&parameter.optional))
                throw Error(parameter.at,"Definicao local requer tipo explicito, nome distinto e parametros ByRef obrigatorios.");
        }
        if(current->function){need("as");current->returnType=type();}
        if(token().kind!=Token::Newline)throw Error(token().at,"O corpo da definicao local comeca na linha seguinte.");
        newline();
        current->body=block({"#enddef","end"},0);
        if(!is("#enddef"))throw Error(token().at,"Esperado #EndDef para fechar "+name.text+".");
        if(pos==0||tokens[pos-1].kind!=Token::Newline)throw Error(token().at,"#EndDef deve ficar em linha propria.");
        take();
        if(token().kind!=Token::Newline&&token().kind!=Token::End)throw Error(token().at,"Esperado fim de linha apos #EndDef.");
        newline();current=parent;
    }
    std::vector<Statement> block(const std::set<std::string>& endings,int nesting){
        if(nesting>48)throw Error(token().at,"Blocos muito profundos.");
        std::vector<Statement> body;
        while(token().kind!=Token::End&&!endings.count(token().text)){
            if(token().kind==Token::Newline||is(":")){take();continue;}
            if(is("#defsub")||is("#deffunc")){localDefinition(nesting);continue;}
            if(is("#enddef"))throw Error(token().at,"#EndDef sem #DefSub ou #DefFunc.");
            body.push_back(statement(nesting));newline();
        }
        return body;
    }
    std::vector<Statement> inlineBlock(int nesting){
        std::vector<Statement> body;
        while(true){
            if(is("for")||is("while")||is("do")||is("select")||is("with"))throw Error(token().at,"Use IF em bloco para conter estruturas de controle.");
            int line=token().at.line;
            body.push_back(statement(nesting));
            if(!boundary()&&!is("else"))throw Error(token().at,"Esperado fim de instrucao ou Else.");
            if(!is(":"))break;
            const auto& next=tokens[std::min(pos+1,tokens.size()-1)];
            static const std::set<std::string> endings{"elseif","else","endif","next","wend","loop","case","end"};
            if(next.kind==Token::Newline||next.kind==Token::End||endings.count(next.text))break;
            take();
            // Inline IF controls the remaining instructions on its physical line.
            if(token().at.line!=line)break;
        }
        return body;
    }
    static bool startsWithMember(const Expression& e){
        auto cur=e;
        while(cur&&(cur->kind==Expr::Member||cur->kind==Expr::Element||cur->kind==Expr::MethodCall||cur->kind==Expr::Group))cur=cur->args.empty()?nullptr:cur->args[0];
        return cur&&(cur->kind==Expr::WithMember||cur->kind==Expr::WithCall);
    }
    Expression destination(const Token& name){
        Expression target;
        if(name.kind==Token::Symbol&&name.text=="."){
            if(withDepth<=0)throw Error(name.at,"Referencia iniciada por '.' exige um bloco With ativo.");
            auto field=take();if(field.kind!=Token::Id)throw Error(field.at,"Esperado campo ou membro apos '.'.");
            target=makeExpr(Expr::WithMember,field);
            if(eat("(")){target->kind=Expr::WithCall;target->args=arguments(true);}
        }else{
            if(name.kind!=Token::Id)throw Error(name.at,"Esperado nome de variavel ou array.");
            target=makeExpr(Expr::Name,name);
            if(eat("(")){target->kind=Expr::Call;target->args=arguments(true);}
        }
        while(is(".")||is("(")){
            if(is("(")){
                auto element=makeExpr(Expr::Element,take());auto indices=arguments(true);
                if(indices.size()!=1||!indices[0])throw Error(element->at,"Esperado exatamente um indice.");
                element->args={target,indices[0]};target=element;continue;
            }
            need(".");
            auto field=take();if(field.kind!=Token::Id)throw Error(field.at,"Esperado campo.");
            auto part=field;
            for(size_t start=0;;){
                auto dot=field.text.find('.',start);
                part.text=field.text.substr(start,dot-start);part.at.column=field.at.column+int(start);
                if(part.text.empty())throw Error(part.at,"Esperado campo.");
                auto member=makeExpr(Expr::Member,part);member->args={target};target=member;
                if(dot==std::string::npos)break;
                start=dot+1;
            }
            if(eat("(")){
                auto callArgs=arguments(true);
                if(callArgs.size()==1&&callArgs[0]){
                    auto element=makeExpr(Expr::Element,part);element->args={target,callArgs[0]};target=element;
                }else{
                    auto call=makeExpr(Expr::MethodCall,part);call->args={target->args[0]};
                    for(auto& arg:callArgs)call->args.push_back(std::move(arg));
                    target=call;
                }
            }
        }
        return target;
    }
    Statement increment(const Expression& target,bool increase,Location at){
        if(target->text.find('.')!=std::string::npos&&target->text.rfind("system.",0)==0)throw Error(target->at,"Incremento/decremento requer uma variavel numerica.");
        Statement s;s.kind=Statement::Increment;s.at=at;s.name=startsWithMember(target)?std::string():target->text;s.target=target;
        Token one{"1",at,int64_t(increase?1:-1),Token::Number};s.expression=makeExpr(Expr::Literal,one);return s;
    }
    Statement invocation(const Token& name,Location at){Statement s;s.kind=Statement::Invoke;s.at=at;s.expression=makeExpr(Expr::Call,name);bool parens=eat("(");s.expression->args=arguments(parens);return s;}
    Statement statement(int nesting,const std::string* module=nullptr){
        if(nesting>48)throw Error(token().at,"Blocos muito profundos.");
        bool labelPosition=pos==0||tokens[pos-1].kind==Token::Newline;
        Token t=take();Statement s;s.at=t.at;
        const bool exported=module&&t.text=="public";
        if(module){s.isPublic=true;if(t.text!="dim")eat("dim");t.text="dim";}
        if(t.text=="set"){
            auto name=take();s.target=destination(name);need("=");
            s.kind=Statement::Assign;s.name=startsWithMember(s.target)?std::string():name.text;s.objectAssignment=true;s.expression=expression();return s;
        }
        if(t.text=="lset"){
            auto target=destination(take());need("=");
            s.kind=Statement::Invoke;s.expression=makeExpr(Expr::Call,t);s.expression->text="@lset";
            s.expression->args={target,expression()};return s;
        }
        if(t.text=="enum"||(t.text=="public"&&t.at.document==2&&is("enum"))){
            if(nesting||(current&&current->name!=Program::Initialization))throw Error(t.at,"Enum deve ser declarado no nivel de modulo.");
            if(t.text=="enum")--pos;
            enumDeclaration();s.kind=Statement::Constant;return s;
        }
        if(t.text=="public"&&t.at.document==2){
            if(nesting)throw Error(t.at,"Public deve ficar no nivel principal da Inicializacao.");
            s.isPublic=true;t.text=eat("const")?"const":"dim";
            if(t.text=="dim")eat("dim");
        }
        if(t.text=="static"&&current&&!current->definitionOwner.empty())throw Error(t.at,"Definicao local usa Dim para variaveis por chamada.");
        if(t.text=="static"&&t.at.document==2)throw Error(t.at,"Static nao se aplica a Inicializacao; use Dim ou Public.");
        if(labelPosition&&t.kind==Token::Id&&t.text.find('.')==std::string::npos&&!reservedName(t.text)&&is(":")){
            --pos;s.kind=Statement::Label;s.name=identifier().text;return s;
        }
        if(t.text=="public")throw Error(t.at,"Public para variaveis e constantes so pode ser usado na Inicializacao.");
        if(t.text=="declare"||t.text=="private")throw Error(t.at,"Declare deve ficar na aba Funcoes e Procedimentos.");
        if(t.text=="option")throw Error(t.at,"Option String Code deve vir no inicio da aba, antes das instrucoes/declaracoes.");
        if(t.text=="type"){if(nesting||current)throw Error(t.at,"Type deve ser declarado no nivel de modulo.");--pos;typeDeclaration();s.kind=Statement::Constant;return s;}
        if(t.text=="function"||t.text=="sub")throw Error(t.at,"Declare Sub/Function somente na aba Funcoes e Procedimentos, sem aninhar declaracoes.");
        if(t.text=="dim"||t.text=="static"||t.text=="const"){
            s.kind=t.text=="const"?Statement::Constant:Statement::Declare;s.isStatic=t.text=="static";
            if(s.isStatic&&!current&&!result.scoped)throw Error(t.at,"Static somente e permitido dentro de Sub/Function em projetos legados.");
            auto name=identifier();s.name=name.text;VariableInfo definition;definition.at=s.at;definition.isStatic=s.isStatic;
            if(s.kind!=Statement::Constant&&eat("(")){
                definition.array=s.isArray=true;
                if(eat(")"))definition.dynamic=true;
                else{auto first=expression();if(eat("to")){definition.lowerExpression=first;definition.upperExpression=expression();}
                    else{Token zero{"0",name.at,int64_t(0),Token::Number};definition.lowerExpression=makeExpr(Expr::Literal,zero);definition.upperExpression=first;}need(")");}
            }
            if(s.kind==Statement::Constant){if(eat("as"))s.type=type();need("=");s.expression=expression();}
            else{need("as");bool create=eat("new");s.type=type(!create);
                if(create){if(s.isArray)throw Error(t.at,"As New requer uma instancia escalar.");s.expression=makeExpr(Expr::NewObject,t);s.expression->text=s.type;if(eat("("))s.expression->args=arguments(true);}
                if(s.isArray&&detail::objectType(s.type))throw Error(t.at,"Array de objetos nao possui layout fixo nesta entrega.",ErrorCode::TypeMismatch);
                if(eat("=")){if(create)throw Error(t.at,"As New ja cria a instancia; nao aceita inicializador adicional.");if(s.isArray)throw Error(t.at,"Inicialize os elementos do array por indice.");s.expression=expression();}
            }
            definition.type=s.type;
            if(module){
                s.name=detail::moduleVariableKey(*module,name.at.document,name.text);
                if(!result.moduleVariables.emplace(s.name,ModuleVariable{name.text,*module,name.at,exported}).second)
                    throw Error(name.at,"Variavel de modulo ja declarada: "+name.text);
                if(exported)result.exportedVariables[name.text].push_back(s.name);
            }
            if(current&&!s.isPublic){
                if(detail::localName(current,s.name)||s.name==current->name)throw Error(name.at,"Nome local ja utilizado: "+s.name);
                if(s.kind==Statement::Constant){ConstantInfo constant;constant.type=s.type;constant.expression=s.expression;constant.at=s.at;current->constants.emplace(s.name,std::move(constant));}
                else current->locals.emplace(s.name,std::move(definition));
            }else{
                if(result.variables.count(s.name)||result.arrays.count(s.name)||result.constants.count(s.name))throw Error(name.at,"Variavel/constante ja declarada: "+s.name);
                if(s.isPublic)result.publicNames.insert(s.name);
                if(result.scoped&&t.at.document==0&&s.kind==Statement::Declare&&!s.isStatic)result.loopTemporaries.insert(s.name);
                if(result.scoped&&t.at.document==1&&s.kind==Statement::Constant)result.routineConstants.insert(s.name);
                if(s.kind==Statement::Constant){ConstantInfo constant;constant.type=s.type;constant.expression=s.expression;constant.at=s.at;result.constants.emplace(s.name,std::move(constant));}
                else if(s.isArray)result.arrays.emplace(s.name,std::move(definition));
                else result.variables.emplace(s.name,s.type);
            }
        }else if(t.text=="redim"){
            s.kind=Statement::Resize;s.preserve=eat("preserve");auto name=identifier();s.name=name.text;need("(");auto first=expression();
            if(eat("to")){s.expression=first;s.limit=expression();}else{Token zero{"0",name.at,int64_t(0),Token::Number};s.expression=makeExpr(Expr::Literal,zero);s.limit=first;}need(")");
        }else if(t.text=="if"){
            s.kind=Statement::If;s.expression=expression();need("then");
            if(token().kind==Token::Newline||is(":")){
                static const std::set<std::string> endings{"elseif","else","endif","end"};
                newline();s.body=block(endings,nesting+1);
                while(is("elseif")){
                    IfBranch branch;branch.at=take().at;branch.condition=expression();need("then");
                    newline();branch.body=block(endings,nesting+1);s.elseIfs.push_back(std::move(branch));
                }
                if(eat("else")){
                    newline();s.alternative=block(endings,nesting+1);
                    if(is("elseif")||is("else"))throw Error(token().at,"Else deve ser o ultimo ramo do If.");
                }
                if(!eat("endif")){
                    const auto& next=tokens[std::min(pos+1,tokens.size()-1)];
                    if(!is("end")||next.kind!=Token::Id||next.text!="if")throw Error(token().at,"Esperado End If ou EndIf para fechar o bloco If.");
                    take();take();
                }
            }
            else{s.body=inlineBlock(nesting+1);if(eat("else"))s.alternative=inlineBlock(nesting+1);}
        }else if(t.text=="while"){
            s.kind=Statement::While;s.expression=expression();newline();s.body=block({"wend"},nesting+1);s.endAt=need("wend").at;
        }else if(t.text=="do"){
            s.kind=Statement::Do;
            if(is("while")||is("until")){s.until=take().text=="until";s.expression=expression();}
            newline();s.body=block({"loop"},nesting+1);s.endAt=need("loop").at;
            if(is("while")||is("until")){
                if(s.expression)throw Error(token().at,"Use a condicao no Do ou no Loop, nunca nos dois.");
                s.postTest=true;s.until=take().text=="until";s.expression=expression();
            }
        }else if(t.text=="select"){
            s.kind=Statement::Select;need("case");s.expression=expression();newline();bool otherwise=false;
            while(is("case")){
                auto start=take();CaseBranch branch;branch.at=start.at;
                if(otherwise)throw Error(start.at,"Case Else deve ser o ultimo ramo do Select.");
                if(eat("else")){branch.otherwise=true;otherwise=true;}
                else do{
                    CaseCondition condition;condition.at=token().at;
                    if(eat("is")){
                        static const std::set<std::string> comparisons{"=","==","<>","<",">","<=",">="};
                        if(!comparisons.count(token().text))throw Error(token().at,"Case Is requer um operador de comparacao.");
                        condition.operation=take().text;condition.first=expression();
                    }else{
                        condition.first=expression();
                        if(eat("to"))condition.last=expression();
                    }
                    branch.conditions.push_back(std::move(condition));
                }while(eat(","));
                newline();branch.body=block({"case","end"},nesting+1);s.branches.push_back(std::move(branch));
            }
            need("end");need("select");
        }else if(t.text=="with"){
            s.kind=Statement::With;s.expression=expression();newline();
            ++withDepth;s.body=block({"end"},nesting+1);--withDepth;
            if(!is("end"))throw Error(token().at,"Esperado End With para fechar o bloco With.");
            take();need("with");
        }else if(t.text=="for"){
            if(eat("each")){
                s.kind=Statement::ForEach;auto name=identifier();s.name=name.text;
                if(eat("as")){
                    s.type=type();VariableInfo definition;definition.type=s.type;definition.at=name.at;
                    if(current){if(detail::localName(current,s.name)||s.name==current->name)throw Error(name.at,"Nome local ja utilizado: "+s.name);current->locals.emplace(s.name,std::move(definition));}
                    else{
                        if(result.variables.count(s.name)||result.arrays.count(s.name)||result.constants.count(s.name))throw Error(name.at,"Nome global ja utilizado: "+s.name);
                        result.variables.emplace(s.name,s.type);
                        if(result.scoped)result.loopTemporaries.insert(s.name);
                    }
                }
                need("in");s.expression=expression();
            }else{s.kind=Statement::For;s.name=identifier().text;need("=");s.expression=expression();need("to");s.limit=expression();if(eat("step"))s.step=expression();}
            newline();s.body=block({"next"},nesting+1);s.endAt=need("next").at;if(token().kind==Token::Id){auto name=take();if(name.text!=s.name)throw Error(name.at,"NEXT refere outra variavel.");}
        }else if(t.text=="inc"||t.text=="dec"){auto name=take();return increment(destination(name),t.text=="inc",t.at);}
        else if(t.text=="debug.print"){s.kind=Statement::Print;need("(");s.expression=expression();need(")");}
        else if(t.text=="return"){
            s.kind=Statement::Return;if(!boundary()&&!is("else"))s.expression=expression();
        }else if(t.text=="exit"){
            if(!is("function")&&!is("sub")&&!is("do")&&!is("for"))throw Error(token().at,"Esperado Exit Function, Exit Sub, Exit Do ou Exit For.");
            s.name=take().text;s.kind=s.name=="do"||s.name=="for"?Statement::ExitLoop:Statement::ExitRoutine;
        }else if(t.text=="goto"){
            s.kind=Statement::GoTo;s.name=identifier().text;
        }else if(t.text=="on"){
            s.kind=Statement::OnError;need("error");
            if(eat("goto")){
                if(token().kind==Token::Number&&std::holds_alternative<int64_t>(token().value)&&std::get<int64_t>(token().value)==0){take();s.type="off";}
                else{s.type="goto";s.name=identifier().text;}
            }else{need("resume");need("next");s.type="next";}
        }else if(t.text=="resume"){
            s.kind=Statement::Resume;
            if(eat("next"))s.type="next";
            else if(!boundary()&&!is("else")){s.type="label";s.name=identifier().text;}
        }else if(t.text=="err.clear"){
            s.kind=Statement::ClearError;if(eat("("))need(")");
        }else if(t.text=="call"){
            if(is(".")){
                auto target=destination(take());
                if(target->kind==Expr::WithMember){target->kind=Expr::WithCall;target->args=arguments(false);}
                else if(target->kind!=Expr::WithCall)throw Error(target->at,"Esperada chamada de metodo.");
                s.kind=Statement::Invoke;s.expression=target;return s;
            }
            auto name=take();if(name.kind!=Token::Id)throw Error(name.at,"Esperado nome de rotina.");return invocation(name,t.at);
        }else{
            if(t.text=="elseif")throw Error(t.at,"ElseIf exige um If em bloco, antes de Else.");
            static const std::set<std::string> endings{"else","endif","next","wend","loop","until","case","end","then","to","step","is"};
            if(endings.count(t.text))throw Error(t.at,"Instrucao fora da estrutura correspondente: "+t.text);
            if(t.kind!=Token::Id&&!(t.kind==Token::Symbol&&t.text=="."))throw Error(t.at,"Instrucao inesperada: "+t.text);
            auto target=destination(t);
            const bool fromWith=startsWithMember(target);
            if(is("++")||is("--")){auto op=take();return increment(target,op.text=="++",op.at);}
            static const std::set<std::string> symbols{"+=","-=","*=","/=","&=","<<=",">>="};
            static const std::set<std::string> words{"and","or","xor","mod"};
            if((token().kind==Token::Symbol&&symbols.count(token().text))||
               (token().kind==Token::Id&&words.count(token().text)&&pos+1<tokens.size()&&tokens[pos+1].text=="="&&tokens[pos+1].kind==Token::Symbol)){
                auto op=take();
                if(op.kind==Token::Id)need("=");else op.text.pop_back();
                s.kind=Statement::Assign;s.name=fromWith?std::string():t.text;s.target=target;s.compound=true;
                s.expression=makeExpr(Expr::Binary,op);
                s.expression->args={target,expression()};
            }
            else if(eat("=")){s.kind=Statement::Assign;s.name=fromWith?std::string():t.text;s.target=target;s.expression=expression();}
            else if(target->kind==Expr::Call||target->kind==Expr::WithCall||target->kind==Expr::MethodCall){s.kind=Statement::Invoke;s.expression=target;}
            else if(target->kind==Expr::Element&&target->args.size()==2&&target->args[0]->kind==Expr::Member){
                auto call=makeExpr(Expr::MethodCall,Token{target->args[0]->text,target->at,{},Token::Id});
                call->args={target->args[0]->args[0],target->args[1]};
                s.kind=Statement::Invoke;s.expression=call;
            }
            else if(target->kind==Expr::Member&&target->args.size()==1){
                auto call=makeExpr(Expr::MethodCall,Token{target->text,target->at,{},Token::Id});
                call->args={target->args[0]};for(auto& arg:arguments(false))call->args.push_back(std::move(arg));
                s.kind=Statement::Invoke;s.expression=call;
            }
            else if(target->kind==Expr::WithMember){target->kind=Expr::WithCall;target->args=arguments(false);s.kind=Statement::Invoke;s.expression=target;}
            else if(fromWith)throw Error(t.at,"Instrucao invalida dentro de With.");
            else return invocation(t,t.at);
        }
        return s;
    }
    void parameters(Routine& routine){
        need("(");bool optionalSeen=false;std::set<std::string> names;
        if(eat(")"))return;
        do{
            if(routine.parameters.size()>=64)throw Error(token().at,"Limite de 64 parametros excedido.");
            Parameter p;p.at=token().at;bool modeSeen=false;
            while(is("optional")||is("byref")||is("byval")){
                auto modifier=take();if(modifier.text=="optional"){if(p.optional)throw Error(modifier.at,"Optional duplicado.");p.optional=true;}
                else{if(modeSeen)throw Error(modifier.at,"Use apenas ByVal ou ByRef por parametro.");modeSeen=true;p.byRef=modifier.text=="byref";}
            }
            auto name=identifier();p.name=name.text;if(p.name==routine.name||!names.insert(p.name).second)throw Error(name.at,"Nome de parametro ja utilizado: "+p.name);
            if(eat("(")){need(")");p.array=true;if(p.optional)throw Error(p.at,"Array nao pode ser Optional.");}
            need("as");p.type=is("any")?take().text:type(p.array&&!routine.external);
            if(eat("=")){if(!p.optional)throw Error(p.at,"Valor padrao exige Optional.");p.defaultExpression=expression();}
            if(p.optional&&!p.defaultExpression)throw Error(p.at,"Optional requer um valor padrao explicito.");
            if(!p.optional&&optionalSeen)throw Error(p.at,"Parametros obrigatorios devem vir antes dos Optional.");
            optionalSeen=optionalSeen||p.optional;routine.parameters.push_back(std::move(p));
        }while(eat(","));
        need(")");
    }
    void nativeDeclaration(){
        auto start=need("declare");Routine routine;routine.external=true;routine.fromSpx=spxDeclarations;routine.at=start.at;
        bool qualified=false;
        if(is("ansi")||is("unicode")){routine.unicode=take().text=="unicode";qualified=true;}
        (void)qualified;
        auto kind=take();if(kind.text!="function"&&kind.text!="sub")throw Error(kind.at,"Esperado Declare Function ou Declare Sub.");
        routine.function=kind.text=="function";auto name=identifier();routine.name=name.text;
        routine.entry=std::holds_alternative<pie::StringValue>(name.value)?std::get<pie::StringValue>(name.value).str():name.text;
        need("lib");auto library=take();if(library.kind!=Token::String||std::get<pie::StringValue>(library.value).empty()||std::get<pie::StringValue>(library.value).find('\0')!=std::string::npos)throw Error(library.at,"Lib requer nome de DLL nao vazio.");routine.library=std::get<pie::StringValue>(library.value);
        if(eat("alias")){auto alias=take();if(alias.kind!=Token::String||std::get<pie::StringValue>(alias.value).empty()||std::get<pie::StringValue>(alias.value).find('\0')!=std::string::npos)throw Error(alias.at,"Alias requer export nao vazio.");routine.entry=std::get<pie::StringValue>(alias.value);}
        auto inserted=result.routines.emplace(name.text,std::move(routine));if(!inserted.second)throw Error(name.at,"Sub/Function/Declare ja declarado: "+name.text);
        current=&inserted.first->second;if(is("("))parameters(*current);
        if(current->function){
            need("as");auto at=token().at;current->returnType=type();
            if(spxDeclarations&&eat("(")){
                need(")");
                auto& output=current->arrayResult;output.at=at;output.type=current->returnType;output.array=true;output.dynamic=true;
            }
        }
        current=nullptr;
    }
    void options(){
        while(true){
            while(token().kind==Token::Newline||is(":"))take();
            if(!is("option"))return;
            auto start=take();need("string");need("code");auto name=take();StringCode code;
            if(name.kind!=Token::Id)throw Error(name.at,"Use Option String Code ANSI ou Unicode.");
            if(name.text=="ansi")code=StringCode::Ansi;
            else if(name.text=="unicode")code=StringCode::Unicode;
            else throw Error(name.at,"Use Option String Code ANSI ou Unicode; UTF8/CP1252/ASCII foram substituidos.");
            newline();
            if(result.hasStringCode&&result.stringCode!=code)throw Error(start.at,"Option String Code conflitante entre as abas.");
            result.stringCode=code;result.hasStringCode=true;result.stringCodeAt=start.at;
        }
    }
    void classProperty(const std::string& owner,bool visible){
        auto declaration=need("property"),access=take();
        if(access.text!="get"&&access.text!="let"&&access.text!="set")throw Error(access.at,"Use Property Get, Property Let ou Property Set.");
        auto member=identifier(spxDeclarations);const bool getter=access.text=="get";
        if(member.text=="initialize"||member.text=="terminate")throw Error(member.at,"Nome reservado para ciclo de vida da classe.");
        Routine routine;routine.shortName=member.text;routine.name=owner+".@"+access.text+"."+member.text;
        routine.owner=owner;routine.memberPublic=visible;routine.function=getter;routine.at=declaration.at;
        auto key=routine.name;auto inserted=result.routines.emplace(key,std::move(routine));
        if(!inserted.second)throw Error(member.at,"Acessor duplicado: "+member.text);
        current=&inserted.first->second;parameters(*current);
        std::string valueType;
        if(getter){
            if(!current->parameters.empty())throw Error(member.at,"Property Get nao recebe parametros.");
            need("as");valueType=current->returnType=type();
        }else{
            if(current->parameters.size()!=1||current->parameters[0].array||current->parameters[0].optional)
                throw Error(member.at,"Property Let/Set exige um parametro escalar obrigatorio.");
            valueType=current->parameters[0].type;
        }
        auto& property=result.classes.at(owner).properties[member.text];
        if(!property.type.empty()&&property.type!=valueType)throw Error(member.at,"Acessores da propriedade devem usar o mesmo tipo: "+member.text);
        property.type=valueType;property.at=member.at;
        (getter?property.get:access.text=="set"?property.set:property.let)=key;
        newline();current->body=block({"end"},0);need("end");need("property");newline();current=nullptr;
    }
    bool startsModuleVariable()const{
        if(is("dim"))return true;
        if(!is("public")&&!is("private"))return false;
        const auto& name=tokens[std::min(pos+1,tokens.size()-1)];
        const auto& after=tokens[std::min(pos+2,tokens.size()-1)];
        return name.text=="dim"||(name.kind==Token::Id&&!reservedName(name.text)&&(after.text=="as"||after.text=="("));
    }
    void moduleVariable(const std::string& owner){
        auto s=statement(0,&owner);newline();
        auto defaults=s;defaults.expression.reset();result.moduleDefaults.push_back(std::move(defaults));
        if(!s.expression)return;
        const auto key="@module-init:"+std::to_string(result.moduleInitializers.size());
        auto [it,created]=result.routines.try_emplace(key);
        if(created){it->second.name=key;it->second.owner=owner;it->second.at=s.at;result.moduleInitializers.push_back(key);}
        s.kind=Statement::Assign;s.objectAssignment=s.expression->kind==Expr::NewObject;
        s.target=std::make_shared<Expr>();s.target->kind=Expr::Name;s.target->at=s.at;s.target->text=s.name;
        it->second.body.push_back(std::move(s));
    }
    void group(bool publicClass=true){
        auto start=take(),name=identifier();const bool cls=start.text=="class";
        const auto key=cls&&!publicClass?detail::privateClassKey(name.at.document,name.text):name.text;
        if(result.modules.count(key)||result.classes.count(key))throw Error(name.at,"Modulo ou classe duplicado: "+name.text);
        const std::string display=std::holds_alternative<pie::StringValue>(name.value)?std::get<pie::StringValue>(name.value).str():name.text;
        if(cls)result.classes.emplace(key,ClassInfo{start.at,display,{},{}});else result.modules.emplace(key,ModuleInfo{start.at,{}});
        name.text=key;
        newline();bool visible=!cls;std::set<std::string> fields;
        while(!is("end")){
            if(token().kind==Token::End)throw Error(start.at,"Fim de "+start.text+" ausente.");
            if(!cls&&startsModuleVariable()){moduleVariable(name.text);continue;}
            if(is("public")||is("private")){visible=take().text=="public";if(eat(":")){newline();continue;}}
            if(cls&&is("property")){classProperty(name.text,visible);continue;}
            if(is("sub")||is("function")){
                auto declaration=take(),member=cls&&is("new")?take():identifier();
                const auto method=cls&&member.text=="new"?std::string("initialize"):cls&&member.text=="destroy"?std::string("terminate"):member.text;
                Routine routine;routine.shortName=method;routine.name=name.text+"."+method;
                routine.owner=name.text;routine.memberPublic=visible;routine.function=declaration.text=="function";routine.at=declaration.at;
                auto key=routine.name;auto inserted=result.routines.emplace(key,std::move(routine));
                if(!inserted.second)throw Error(member.at,"Rotina ja declarada: "+key);
                current=&inserted.first->second;parameters(*current);
                if(cls&&(method=="initialize"||method=="terminate")&&(current->function||(method=="terminate"&&!current->parameters.empty())))
                    throw Error(member.at,"Use Sub Initialize(...) e Sub Terminate() sem parametros.");
                if(current->function){
                    need("as");current->returnType=type();
                    if(eat("(")){
                        auto& output=current->arrayResult;output.at=member.at;output.type=current->returnType;output.array=true;
                        if(eat(")"))output.dynamic=true;else{output.lowerExpression=expression();need("to");output.upperExpression=expression();need(")");}
                    }
                }
                newline();current->body=block({"end"},0);need("end");need(current->function?"function":"sub");newline();current=nullptr;continue;
            }
            if(!cls&&eat("const")){
                auto member=identifier();ConstantInfo value;value.at=member.at;if(eat("as"))value.type=type();need("=");value.expression=expression();
                if(!result.modules.at(name.text).constants.emplace(member.text,visible).second)throw Error(member.at,"Const duplicada.");
                result.constants.emplace(name.text+"."+member.text,std::move(value));newline();continue;
            }
            if(!cls&&is("enum")){enumDeclaration(name.text,visible);newline();continue;}
            if(!cls)throw Error(token().at,"Modulo aceita variaveis, Sub, Function, Const e Enum.");
            eat("dim");auto member=identifier();need("as");ClassField field;field.name=member.text;field.at=member.at;field.initial.at=member.at;field.visible=visible;field.type=type();
            field.initial.type=field.type;if(eat("="))field.initial.expression=expression();
            if(!fields.insert(field.name).second)throw Error(member.at,"Campo de classe duplicado.");
            result.classes.at(name.text).fields.push_back(std::move(field));newline();
        }
        need("end");need(start.text);newline();
        for(const auto& field:fields)if(result.routines.count(name.text+"."+field))throw Error(start.at,"Campo e metodo com o mesmo nome: "+field);
        if(cls)for(const auto& [field,property]:result.classes.at(name.text).properties){
            if(fields.count(field)||result.routines.count(name.text+"."+field))
                throw Error(property.at,"Propriedade com o mesmo nome de campo ou metodo: "+field);
        }
    }
public:
    Parser(std::vector<Token> input,Program& program,bool spx=false):tokens(std::move(input)),result(program),spxDeclarations(spx){}
    void main(){options();result.statements=block({},0);}
    void initialization(){
        options();Routine routine;routine.name=Program::Initialization;routine.at={1,1,2};
        current=&result.routines.emplace(routine.name,std::move(routine)).first->second;
        current->body=block({},0);
        for(const auto& name:result.publicNames)if(detail::localName(current,name))throw Error(current->locals.count(name)?current->locals.at(name).at:current->constants.at(name).at,"Nome local ja declarado Public: "+name);
        current=nullptr;
    }
    void routines(){
        options();
        while(token().kind!=Token::End){
            if(token().kind==Token::Newline||is(":")){take();continue;}
            if(is("const")){statement(0);newline();continue;}
            if(is("type")){typeDeclaration();newline();continue;}
            if(is("enum")){enumDeclaration();newline();continue;}
            if(is("module")||is("class")){group();continue;}
            if(startsModuleVariable()){moduleVariable({});continue;}
            if((is("private")||is("public"))&&tokens[std::min(pos+1,tokens.size()-1)].text=="class"){
                const bool visible=take().text=="public";group(visible);continue;
            }
            bool visible=true;
            if(is("public")||is("private")){
                visible=take().text=="public";
                if(!is("declare")&&!is("sub")&&!is("function"))
                    throw Error(token().at,"Public/Private nesta aba requer Sub, Function ou Declare.");
            }
            if(is("declare")){nativeDeclaration();newline();continue;}
            if(is("option"))throw Error(token().at,"Option String Code deve preceder as declaracoes de rotinas.");
            auto declaration=take();if(declaration.text!="function"&&declaration.text!="sub")throw Error(declaration.at,"Esperada uma declaracao, como Sub, Function, Class, Type ou Enum.");
            auto name=identifier();Routine routine;routine.function=declaration.text=="function";routine.at=declaration.at;routine.memberPublic=visible;
            routine.name=visible?name.text:detail::privateRoutineKey(name.at.document,name.text);
            if(!visible)routine.shortName=name.text;
            auto key=routine.name;
            auto inserted=result.routines.emplace(key,std::move(routine));if(!inserted.second)throw Error(name.at,"Sub/Function ja declarada: "+name.text);
            current=&inserted.first->second;parameters(*current);
            if(current->function){
                need("as");auto at=token().at;current->returnType=type(true);
                if(eat("(")){
                    auto& output=current->arrayResult;output.at=at;output.type=current->returnType;output.array=true;
                    if(eat(")"))output.dynamic=true;
                    else{output.lowerExpression=expression();need("to");output.upperExpression=expression();need(")");}
                }
                if(fixedStringUnits(current->returnType)&&!current->arrayResult.array)throw Error(at,"Retorno String fixa requer um array.");
            }
            newline();
            current->body=block({"end"},0);need("end");need(current->function?"function":"sub");newline();current=nullptr;
        }
    }
};
std::string symbolType(const Program& p,const Routine* r,const std::string& name){
    return detail::symbolType(p,r,name);
}
const SplitProperty* splitPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return splitMember(name,p,scope,owner,member)?splitProperty(member):nullptr;}
const SplitSignature* splitMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return splitMember(name,p,scope,owner,member)?splitSignature(member):nullptr;}
const StreamProperty* streamPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return streamMember(name,p,scope,owner,member)?streamProperty(member):nullptr;}
const StreamSignature* streamMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return streamMember(name,p,scope,owner,member)?streamSignature(member):nullptr;}
const SerialProperty* serialPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return serialMember(name,p,scope,owner,member)?serialProperty(member):nullptr;}
const SerialSignature* serialMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return serialMember(name,p,scope,owner,member)?serialSignature(member):nullptr;}
const HidProperty* hidPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return hidMember(name,p,scope,owner,member)?hidProperty(member):nullptr;}
const HidSignature* hidMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return hidMember(name,p,scope,owner,member)?hidSignature(member):nullptr;}
const GuiPropertyInfo* guiPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return guiMember(name,p,scope,owner,member)?guiProperty(member):nullptr;}
const GuiSignature* guiMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;return guiMember(name,p,scope,owner,member)?guiMethod(member):nullptr;}
const GuiPropertyInfo* guiControlPropertyAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;GuiControlKind kind=GuiControlKind::Label;return guiControlMember(name,p,scope,owner,kind,member)?guiControlProperty(kind,member):nullptr;}
const GuiSignature* guiControlMethodAt(const std::string& name,const Program& p,const Routine* scope){std::string owner,member;GuiControlKind kind=GuiControlKind::Label;return guiControlMember(name,p,scope,owner,kind,member)?guiControlMethod(kind,member):nullptr;}
std::string scalarType(const std::string& type){return fixedStringUnits(type)?"string":type;}
bool stringIndexName(const Program& p,const Routine* scope,const std::string& name){return (name=="system.version"||scalarType(symbolType(p,scope,name))=="string"||(detail::objectProperty(p,scope,name).property&&detail::objectProperty(p,scope,name).property->type=="string")||(splitPropertyAt(name,p,scope)&&std::string(splitPropertyAt(name,p,scope)->type)=="string")||(streamPropertyAt(name,p,scope)&&std::string(streamPropertyAt(name,p,scope)->type)=="string")||(serialPropertyAt(name,p,scope)&&std::string(serialPropertyAt(name,p,scope)->type)=="string")||(hidPropertyAt(name,p,scope)&&std::string(hidPropertyAt(name,p,scope)->type)=="string")||(guiPropertyAt(name,p,scope)&&std::string_view(guiPropertyAt(name,p,scope)->type)=="string")||(guiControlPropertyAt(name,p,scope)&&std::string_view(guiControlPropertyAt(name,p,scope)->type)=="string")||(dialogProperty(name)&&std::string_view(dialogProperty(name)->type)=="string")||(keyboardBlockProperty(name)&&std::string_view(keyboardBlockProperty(name)->type)=="string")||(bluetoothProperty(name)&&std::string_view(bluetoothProperty(name)->type)=="string"))&&!detail::functionResultName(scope,name);}
std::string expressionType(const Expression& e,const Program& p,const Routine* scope){
    if(!e)return {};
    if(e->kind==Expr::NewObject)return e->text;
    if(e->kind==Expr::AddressOf)return "addressof";
    if(e->kind==Expr::CollectionItem||e->kind==Expr::CollectionMember)return e->valueType;
    if(e->kind==Expr::StringIndex)return "string";
    if(e->kind==Expr::Cast)return e->text;
    if(e->kind==Expr::Index)return scalarType(detail::arrayType(p,scope,e->text));
    if(e->kind==Expr::ArrayCall){
        if(auto method=detail::filesSignature(e->text);method&&!p.routines.count(e->text))return method->result;
        if(auto method=windowsSignature(e->text))return std::string(method->result);
        if(auto method=controlsSignature(e->text))return std::string(method->result);
        if(auto method=processesSignature(e->text))return std::string(method->result);
        if(auto method=serialMethodAt(e->text,p,scope))return std::string(method->result);
        if(auto method=hidMethodAt(e->text,p,scope))return std::string(method->result);
        auto found=detail::bindRoutine(p,scope,e->text);return found.routine?found.routine->returnType+"()":std::string();
    }
    if(e->kind==Expr::MethodCall){
        if(!e->valueType.empty())return e->valueType;
        if(!e->args.empty())if(const auto kind=guiControlKindFromType(expressionType(e->args[0],p,scope)))
            if(const auto* method=guiControlMethod(*kind,e->text))return std::string(method->result);
        return "void";
    }
    if(e->kind==Expr::Member){
        if(!e->valueType.empty())return scalarType(e->valueType);
        auto owner=expressionType(e->args[0],p,scope);FieldPath field;
        if(binaryField(p,owner,e->text,field))return field.array?field.type+"()":scalarType(field.type);
        if(const auto kind=guiControlKindFromType(owner))
            if(const auto* prop=guiControlProperty(*kind,e->text))return prop->type;
        return "long";
    }
    if(e->kind==Expr::Element){auto owner=expressionType(e->args[0],p,scope);return owner.size()>2?scalarType(owner.substr(0,owner.size()-2)):std::string();}
    if(e->kind==Expr::Literal){
        if(std::holds_alternative<int64_t>(e->value))return "long";
        if(std::holds_alternative<uint64_t>(e->value))return "ulong";
        if(std::holds_alternative<CurrencyValue>(e->value))return "currency";
        if(std::holds_alternative<ClassInstance>(e->value))return "nothing";
        if(std::holds_alternative<double>(e->value))return "double";
        if(std::holds_alternative<bool>(e->value))return "boolean";
        return "string";
    }
    if(e->kind==Expr::Name){
        if(detail::filesProperty(e->text))return "string";
        if(detail::objectType(e->text))return e->text;
        if(e->text=="udp")return "udp";
        std::string udpOwner,udpPart;
        if(udpMember(e->text,p,scope,udpOwner,udpPart))if(auto property=udpProperty(udpPart))return property->type;
        std::string processOwner,processPart;
        if(processMember(e->text,p,scope,processOwner,processPart))if(auto type=processProperty(processPart))return type;
        if(e->text=="timer")return "timer";
        if(e->text=="worker.cancelled")return "boolean";
        std::string timerOwner,timerPart;
        if(timerMember(e->text,p,scope,timerOwner,timerPart))if(auto type=timerProperty(timerPart))return type;
        std::string threadOwner,threadPart;
        if(threadMember(e->text,p,scope,threadOwner,threadPart))if(auto type=threadProperty(threadPart))return type;
        if(auto property=serialPropertyAt(e->text,p,scope))return property->type;
        if(auto property=hidPropertyAt(e->text,p,scope))return property->type;
        if(auto property=streamPropertyAt(e->text,p,scope))return property->type;
        if(auto property=guiPropertyAt(e->text,p,scope))return property->type;
        if(auto property=guiControlPropertyAt(e->text,p,scope))return property->type;
        if(guiAlignConstant(e->text))return "long";
        if(guiAnchorConstant(e->text))return "long";
        if(auto property=dialogProperty(e->text))return property->type;
        if(dialogConstant(e->text))return "long";
        if(auto property=keyboardBlockProperty(e->text))return property->type;
        if(auto property=bluetoothProperty(e->text))return property->type;
        if(auto property=splitPropertyAt(e->text,p,scope))return property->type;
        if(e->text=="system.fps"||detail::cycleBudgetProperty(e->text)!=detail::CycleBudgetProperty::None)return "long";
        if(e->text=="system.version")return "string";
        if(auto type=systemProcessProperty(e->text))return type;
        if(detail::temporalClock(e->text))return e->text=="system.cycle"?"long":"double";
        if(errorProperty(e->text))return e->text=="err.description"||e->text=="err.source"?"string":"long";
        auto type=symbolType(p,scope,e->text);if(!type.empty())return scalarType(type);
        auto routine=detail::bindRoutine(p,scope,e->text);if(routine.allowed)return routine.routine->returnType+(routine.routine->arrayResult.array?"()":"");
        return e->valueType.empty()?"any":e->valueType;
    }
    if(e->kind==Expr::Call){
        if(detail::workerMethod(e->text))return "boolean";
        if(auto signature=clipboardSignature(e->text))return signature->result;
        if(auto signature=windowsSignature(e->text))return std::string(signature->result);
        if(auto signature=controlsSignature(e->text))return std::string(signature->result);
        if(auto signature=processesSignature(e->text))return std::string(signature->result);
        std::string processOwner,processPart;
        if(processMember(e->text,p,scope,processOwner,processPart))if(auto signature=processMethod(processPart))return std::string(signature->result);
        if(auto method=guiMethodAt(e->text,p,scope))return std::string(method->result);
        if(auto method=guiControlMethodAt(e->text,p,scope))return std::string(method->result);
        if(auto signature=dialogSignature(e->text))return std::string(signature->result);
        if(auto signature=keyboardBlockSignature(e->text))return std::string(signature->result);
        if(auto signature=bluetoothSignature(e->text))return std::string(signature->result);
        const auto found=detail::bindRoutine(p,scope,e->text);
        const auto* routine=found.allowed?found.routine:nullptr;
        if(routine&&(!routine->owner.empty()||!routine->definitionOwner.empty()))
            return routine->returnType+(routine->arrayResult.array?"()":"");
        if(auto method=detail::filesSignature(e->text);method&&!routine)return method->result;
        if(routine&&routine->arrayResult.array&&(e->explicitCall||detail::arrayType(p,scope,e->text).empty()))return routine->returnType+"()";
        if(auto method=streamMethodAt(e->text,p,scope))return method->type;
        std::string timerOwner,timerPart;
        if(timerMember(e->text,p,scope,timerOwner,timerPart)&&timerMethod(timerPart))return "void";
        std::string udpOwner,udpPart;
        if(udpMember(e->text,p,scope,udpOwner,udpPart))return udpPart=="available"?"long":"boolean";
        std::string threadOwner,threadPart;
        if(threadMember(e->text,p,scope,threadOwner,threadPart))if(auto type=threadMethod(threadPart))return type;
        if(auto method=serialMethodAt(e->text,p,scope))return std::string(method->result);
        if(auto method=hidMethodAt(e->text,p,scope))return std::string(method->result);
        std::string jsonOwner,jsonPart;
        if(jsonMember(e->text,p,scope,jsonOwner,jsonPart))if(auto method=jsonSignature(jsonPart))return std::string(method->result);
        if(auto method=splitMethodAt(e->text,p,scope))return method->result;
        if(stringIndexName(p,scope,e->text))return "string";auto array=detail::arrayType(p,scope,e->text);if(!array.empty())return array;
        if(!routine&&detail::rotationFunction(e->text)&&!e->args.empty()){
            auto type=expressionType(e->args[0],p,scope);return detail::integerType(type)?type:"any";
        }
        if(!routine&&detail::colorFunction(e->text))return "uinteger";
        if(routine)return routine->returnType;if(detail::sortingFunction(e->text))return "void";if(e->text=="ansiptrtostring"||e->text=="unicodeptrtostring")return "string";if(detail::temporalFunction(e->text))return detail::temporalResult(e->text);if(e->text=="format"||e->text=="typename")return "string";if(e->text=="vartype")return "long";if(auto date=detail::dateSignature(e->text))return date->result;if(auto basic=detail::basicStringSignature(e->text))return basic->result;return e->text=="lbound"||e->text=="ubound"||binaryFunction(e->text)?"long":"double";
    }
    if(e->kind==Expr::Group)return expressionType(e->args[0],p,scope);
    if(e->kind==Expr::Unary){
        auto type=expressionType(e->args[0],p,scope);
        if(e->text=="not")return detail::integerType(type)||type=="boolean"?type:"any";
        if(detail::wrappingInteger(type)||type=="ulong")return type;
        return detail::integerType(type)?"long":type;
    }
    if(e->text=="<<"||e->text==">>")return expressionType(e->args[0],p,scope);
    if(e->text=="is"||e->text=="is not"||e->text=="="||e->text=="=="||e->text=="<>"||e->text=="<"||e->text==">"||e->text=="<="||e->text==">=")return "boolean";
    if(e->text=="&")return "string";
    auto left=expressionType(e->args[0],p,scope),right=expressionType(e->args[1],p,scope);
    if(detail::wrappingInteger(left))return left;
    if(detail::wrappingInteger(right))return right;
    if(e->text=="and"||e->text=="or"||e->text=="xor")return left=="boolean"&&right=="boolean"?"boolean":detail::integerType(left)&&detail::integerType(right)?(detail::integerWidth(left)>=detail::integerWidth(right)?left:right):left=="any"||right=="any"?"any":"long";
    if(left=="currency"||right=="currency")return "currency";
    if(left=="date"||right=="date")return e->text=="-"&&right=="date"?"double":"date";
    if(left=="double"||right=="double"||left=="float"||right=="float")return "double";
    if(left=="ulong"||right=="ulong")return "ulong";
    if(left=="number"||right=="number"||left=="any"||right=="any")return "number";
    return "long";
}
void validateExpr(const Expression&,Program&,const Routine*,const ResolveProperty&,bool value=true);
void validateCall(const Expression&,Program&,const Routine*,const ResolveProperty&,bool,bool=false);

bool arrayRoutineCall(const Expression& e,const Program& p,const Routine* scope){
    if(!e||e->kind!=Expr::Call)return false;
    if(auto method=detail::filesSignature(e->text);method&&!p.routines.count(e->text))return std::string_view(method->result)=="string()";
    if(auto method=windowsSignature(e->text))return method->result=="long()";
    if(auto method=controlsSignature(e->text))return method->result=="long()";
    if(auto method=processesSignature(e->text))return method->result=="long()";
    if(auto method=serialMethodAt(e->text,p,scope))return std::string_view(method->result)=="string()";
    if(auto method=hidMethodAt(e->text,p,scope))return std::string_view(method->result)=="string()";
    auto binding=detail::bindRoutine(p,scope,e->text);
    return binding.routine&&binding.routine->arrayResult.array&&
        (e->explicitCall||detail::arrayType(p,scope,e->text).empty()||scope==binding.routine);
}
bool resultIndex(const Expression& e,const Program& p,const Routine* scope){
    if(e->explicitCall||!detail::functionResultName(scope,e->text)||!scope->arrayResult.array||e->args.size()!=1||!e->args[0])return false;
    auto arg=e->args[0];auto type=expressionType(arg,p,scope);
    if(!detail::integerType(type)&&type!="any"&&type!="number")return false;
    const auto& parameters=scope->parameters;
    if(parameters.empty()||std::any_of(parameters.begin()+1,parameters.end(),[](const Parameter& par){return !par.optional;}))return true;
    const auto& parameter=parameters.front();
    if(parameter.array||(!detail::integerType(parameter.type)&&parameter.type!="float"&&parameter.type!="double"&&parameter.type!="currency"&&parameter.type!="any"))return true;
    if(parameter.byRef&&parameter.type!="any"&&!detail::constantInfo(p,scope,arg->text)){
        auto storage=detail::storageType(arg,p,scope);
        if(!storage.empty()&&storage!="any"&&storage!=parameter.type)return true;
    }
    throw Error(e->at,"Uso ambiguo de "+e->text+"(indice): use ("+e->text+")(indice) para ler o array de retorno ou Call "+e->text+"(...) para chamar a funcao.");
}
bool validateCollection(const Expression&,Program&,const Routine*,const ResolveProperty&);
std::string validateArrayExpr(const Expression& e,Program& p,const Routine* scope,const ResolveProperty& resolver){
    if(!e)return {};
    if(e->kind==Expr::Group)return validateArrayExpr(e->args[0],p,scope,resolver);
    if(validateCollection(e,p,scope,resolver)){
        const auto& type=e->valueType;return type.size()>2&&type.substr(type.size()-2)=="()"?type:std::string();
    }
    if(e->kind==Expr::ArrayCall)return expressionType(e,p,scope);
    if(arrayRoutineCall(e,p,scope)){
        if(resultIndex(e,p,scope))return {};
        validateCall(e,p,scope,resolver,true);
        e->kind=Expr::ArrayCall;return expressionType(e,p,scope);
    }
    if(detail::wholeArray(e,p,scope).empty())return {};
    if(e->kind==Expr::Member)validateExpr(e->args[0],p,scope,resolver);
    return detail::storageType(e,p,scope);
}
bool isIntLiteral(const Expression& e){
    auto node=e;
    while(node&&(node->kind==Expr::Group||(node->kind==Expr::Unary&&(node->text=="+"||node->text=="-"))))node=node->args[0];
    return node&&node->kind==Expr::Literal&&std::holds_alternative<int64_t>(node->value);
}
bool isEnumValue(const Expression& e,const Program& p,const Routine* scope){
    auto node=e;
    while(node&&(node->kind==Expr::Group||(node->kind==Expr::Unary&&(node->text=="+"||node->text=="-"))))node=node->args[0];
    const auto* constant=node&&node->kind==Expr::Name?detail::constantInfo(p,scope,node->text):nullptr;
    return constant&&!constant->enumGroup.empty();
}
bool isUnsignedLiteral(const Expression& e){
    auto node=e;
    while(node&&(node->kind==Expr::Group||(node->kind==Expr::Unary&&node->text=="+")))node=node->args[0];
    return node&&node->kind==Expr::Literal&&std::holds_alternative<uint64_t>(node->value);
}
bool isRealLiteral(const Expression& e){
    auto node=e;
    while(node&&(node->kind==Expr::Group||(node->kind==Expr::Unary&&(node->text=="+"||node->text=="-"))))node=node->args[0];
    return node&&node->kind==Expr::Literal&&std::holds_alternative<double>(node->value);
}
double realLiteralValue(const Expression& e){
    auto node=e;bool negative=false;
    while(node&&(node->kind==Expr::Group||(node->kind==Expr::Unary&&(node->text=="+"||node->text=="-")))){
        if(node->kind==Expr::Unary&&node->text=="-")negative=!negative;
        node=node->args[0];
    }
    double v=std::get<double>(node->value);
    return negative?-v:v;
}
bool losslessIntegerWidening(const std::string& actual,const std::string& expected){
    if(!detail::integerType(actual)||!detail::integerType(expected))return false;
    if(detail::wrappingInteger(expected))return actual==expected;
    const auto aBase=detail::baseIntegerType(actual),eBase=detail::baseIntegerType(expected);
    if(aBase==eBase)return true;
    const bool aUnsigned=detail::unsignedInteger(aBase),eUnsigned=detail::unsignedInteger(eBase);
    const int aWidth=detail::integerWidth(aBase),eWidth=detail::integerWidth(eBase);
    if(aUnsigned==eUnsigned)return aWidth<=eWidth;
    return aUnsigned&&!eUnsigned&&aWidth<eWidth;
}
std::string commonIntegerType(const std::string& left,const std::string& right){
    if(left==right)return left;
    if(losslessIntegerWidening(left,right))return right;
    if(losslessIntegerWidening(right,left))return left;
    return {};
}
std::string assignmentType(const Expression& e,const Program& p,const Routine* scope){
    if(!e)return {};
    if(e->kind==Expr::Group)return assignmentType(e->args[0],p,scope);
    if(e->kind==Expr::Unary){
        auto inner=assignmentType(e->args[0],p,scope);
        if(e->text=="not")return expressionType(e,p,scope);
        if(detail::wrappingInteger(inner)||inner=="ulong"||inner=="float"||inner=="double"||inner=="currency")return inner;
        if(detail::integerType(inner))return detail::unsignedInteger(inner)?(e->text=="+"?inner:std::string("long")):inner;
        return expressionType(e,p,scope);
    }
    if(e->kind==Expr::Binary){
        const auto& op=e->text;
        if(op=="<<"||op==">>")return assignmentType(e->args[0],p,scope);
        if(op=="is"||op=="is not"||op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">=")return "boolean";
        if(op=="&")return "string";
        auto left=assignmentType(e->args[0],p,scope),right=assignmentType(e->args[1],p,scope);
        if(detail::wrappingInteger(left))return left;
        if(detail::wrappingInteger(right))return right;
        if(op=="and"||op=="or"||op=="xor"){
            if(left=="boolean"&&right=="boolean")return "boolean";
            if(isIntLiteral(e->args[0])&&detail::integerType(right))return right;
            if(isIntLiteral(e->args[1])&&detail::integerType(left))return left;
            if(detail::integerType(left)&&detail::integerType(right)){auto c=commonIntegerType(left,right);return c.empty()?std::string("long"):c;}
            return expressionType(e,p,scope);
        }
        if(left=="currency"||right=="currency")return "currency";
        if(left=="date"||right=="date")return op=="-"&&right=="date"?"double":"date";
        if(left=="any"||right=="any"||left=="number"||right=="number")return "number";
        if((left=="float"&&(right=="float"||isRealLiteral(e->args[1])||isIntLiteral(e->args[1])))||
           (right=="float"&&(left=="float"||isRealLiteral(e->args[0])||isIntLiteral(e->args[0]))))return "float";
        if(left=="double"||right=="double"||left=="float"||right=="float")return "double";
        if(isIntLiteral(e->args[0])&&detail::integerType(right))return right;
        if(isIntLiteral(e->args[1])&&detail::integerType(left))return left;
        if(detail::integerType(left)&&detail::integerType(right)){auto c=commonIntegerType(left,right);return c.empty()?std::string("long"):c;}
        return expressionType(e,p,scope);
    }
    return expressionType(e,p,scope);
}
void validateAssignment(Expression& expr,const std::string& expectedRaw,const Program& p,const Routine* scope,Location at){
    if(!expr||expectedRaw.empty()||expectedRaw=="any")return;
    const auto expected=scalarType(expectedRaw);
    const auto actual=scalarType(assignmentType(expr,p,scope));
    if(actual.empty()||actual=="any"||actual==expected)return;
    if(p.types.count(expected)||p.types.count(actual)||detail::objectType(expected)||detail::objectType(actual)||p.classes.count(expected)||p.classes.count(actual)||actual=="nothing"){
        throw Error(at,"Tipo incompativel: esperado "+expected+", recebido "+actual+".",ErrorCode::TypeMismatch);
    }
    if(expected=="boolean"){
        throw Error(at,"Esperado Boolean, recebido "+actual+". Use comparacao ou cast explicito.",ErrorCode::TypeMismatch);
    }
    if(expected=="string"||expected=="date"){
        throw Error(at,"Tipo incompativel: esperado "+expected+", recebido "+actual+". Use cast explicito se aplicavel.",ErrorCode::TypeMismatch);
    }
    if(expected=="currency"){
        if(isRealLiteral(expr)){
            auto converted=detail::currencyReal(realLiteralValue(expr),expr->at);
            expr=std::make_shared<Expr>();expr->kind=Expr::Literal;expr->at=at;expr->value=converted;
            return;
        }
        if(isIntLiteral(expr))return;
        throw Error(at,"Tipo incompativel para Currency: recebido "+actual+". Use cast explicito (Currency).",ErrorCode::TypeMismatch);
    }
    if(expected=="double"){
        if(actual=="float"||actual=="number"||isIntLiteral(expr)||isRealLiteral(expr))return;
        throw Error(at,"Tipo incompativel para Double: recebido "+actual+". Use cast explicito (Double).",ErrorCode::TypeMismatch);
    }
    if(expected=="float"){
        if(actual=="number"||isIntLiteral(expr)||isRealLiteral(expr))return;
        throw Error(at,"Tipo incompativel para Float: recebido "+actual+". Use cast explicito (Float).",ErrorCode::TypeMismatch);
    }
    if(detail::integerType(expected)){
        // Enum members follow the same checked assignment rules as integer literals.
        if(isIntLiteral(expr)||isEnumValue(expr,p,scope))return;
        if(detail::wrappingInteger(expected)&&detail::baseIntegerType(expected)=="ulong"&&isUnsignedLiteral(expr))return;
        if(actual=="number")return;
        if(losslessIntegerWidening(actual,expected))return;
        throw Error(at,"Tipo incompativel: "+expected+" requer valor numerico inteiro compativel, recebido "+actual+". Use cast explicito.",ErrorCode::TypeMismatch);
    }
    throw Error(at,"Tipo incompativel: esperado "+expected+", recebido "+actual+".",ErrorCode::TypeMismatch);
}
bool compatibleCollectionValue(Expression& expr,const std::string& expected,const Program& p,const Routine* scope){
    try{validateAssignment(expr,expected,p,scope,expr?expr->at:Location{});return true;}
    catch(const Error& e){if(e.code==ErrorCode::TypeMismatch)return false;throw;}
}
bool validateCollection(const Expression& e,Program& p,const Routine* scope,const ResolveProperty& resolver){
    if(!e)return false;
    if(e->kind==Expr::CollectionItem||e->kind==Expr::CollectionMember)return true;
    if(e->kind!=Expr::Call&&e->kind!=Expr::Name)return false;
    auto argCount=[&](size_t n){
        if(e->args.size()!=n||std::any_of(e->args.begin(),e->args.end(),[](const auto& arg){return !arg;}))
            throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
    };
    auto scalar=[&](size_t n,const std::string& expected){
        validateExpr(e->args[n],p,scope,resolver);
        if(!compatibleCollectionValue(e->args[n],expected,p,scope))
            throw Error(e->args[n]->at,"Colecao requer argumento "+expected+".",ErrorCode::TypeMismatch);
    };
    auto key=[&](const detail::CollectionType& type){
        scalar(0,type.key);auto actual=expressionType(e->args[0],p,scope);
        if(type.key=="long"&&actual!="any"&&actual!="number"&&!detail::integerType(actual))
            throw Error(e->args[0]->at,"Indice ou chave inteira requerida.",ErrorCode::TypeMismatch);
    };
    auto item=[&](size_t n,const detail::CollectionType& type){
        if(type.array){
            if(validateArrayExpr(e->args[n],p,scope,resolver)!=type.item())throw Error(e->args[n]->at,"Esperado array inteiro do mesmo tipo.",ErrorCode::TypeMismatch);
        }else scalar(n,type.value);
    };
    if(e->kind==Expr::Call){
        auto type=detail::collectionType(symbolType(p,scope,e->text));
        if(type){argCount(1);key(type);e->kind=Expr::CollectionItem;e->valueType=type.item();return true;}
    }
    auto method=detail::collectionMember(p,scope,e->text);
    if(!method.type)return false;
    auto& name=method.method;auto& type=method.type;std::string result="boolean";
    if(name=="count"){argCount(0);result="long";}
    else if(name=="keys"&&!type.list){argCount(0);result=type.key+"()";}
    else if(name=="@values"&&type.list&&!type.array){argCount(0);result=type.value+"()";}
    else if(name=="clear"){argCount(0);}
    else if(name=="save"||name=="load"){argCount(1);scalar(0,"string");}
    else if((name=="addnew"&&!type.list)||(name=="insert"&&type.list)){argCount(2);key(type);item(1,type);}
    else if(name=="add"&&type.list){argCount(1);item(0,type);}
    else if(((name=="delete"||name=="containskey")&&!type.list)||(name=="removeat"&&type.list)){argCount(1);key(type);}
    else if(name=="tryget"&&!type.list){
        argCount(2);key(type);auto& target=e->args[1];
        if(type.array)item(1,type);else validateExpr(target,p,scope,resolver);
        const bool writable=target->kind==Expr::Name||(!type.array&&(target->kind==Expr::Index||target->kind==Expr::Member||target->kind==Expr::Element));
        if(!writable||detail::storageType(target,p,scope)!=type.item()||detail::constantInfo(p,scope,target->text))
            throw Error(target->at,"TryGet requer variavel gravavel do mesmo tipo.",ErrorCode::TypeMismatch);
    }else throw Error(e->at,"Membro de colecao desconhecido: "+e->text);
    e->kind=Expr::CollectionMember;e->valueType=std::move(result);return true;
}
void bindWorkerEntry(const Expression& argument,Program& p,const Routine* scope){
    if(argument->kind!=Expr::AddressOf)throw Error(argument->at,"Esperado AddressOf Function.",ErrorCode::TypeMismatch);
    const auto binding=detail::bindRoutine(p,scope,argument->text);
    const auto* routine=binding.routine;
    if(!binding.allowed||!binding.receiver.empty()||!detail::workerEntryShape(p,routine))
        throw Error(argument->at,"Worker requer Function Nome(ByVal X As Long) As Long.",ErrorCode::TypeMismatch);
    argument->text=routine->name;p.workerEntries.insert(argument->text);
}
void noteWorkerUse(Program& p,const Routine* scope,Location at){
    if(!detail::workerEntryShape(p,scope))
        throw Error(at,"Worker so pode ser usado em Function de modulo com assinatura Function Nome(ByVal X As Long) As Long.");
    auto& use=p.routines.at(scope->name).workerUse;
    if(!use)use=at;
}
void validateGuiArgs(const GuiSignature* sig,const std::vector<Expression>& args,size_t offset,Location at,const std::string& label,Program& p,const Routine* scope,const ResolveProperty& resolver,bool value){
    if(value&&sig->result=="void")throw Error(at,"Operacao Gui nao produz valor: "+label);
    const size_t count=args.size()>=offset?args.size()-offset:0;
    if(count<sig->required||count>sig->args.size())
        throw Error(at,"Quantidade de argumentos Gui invalida: "+label);
    for(size_t i=0;i<count;++i){
        const auto& arg=args[offset+i];
        if(!arg){if(i<sig->required)throw Error(at,"Argumento Gui obrigatorio ausente: "+label);continue;}
        const char expected=sig->args[i];
        if(expected=='I'){
            auto arrType=validateArrayExpr(arg,p,scope,resolver);
            if(!arrType.empty()){
                if(arrType!="string()")throw Error(arg->at,"SetItems requer String ou array String().",ErrorCode::TypeMismatch);
                continue;
            }
            validateExpr(arg,p,scope,resolver);
            const auto actual=expressionType(arg,p,scope);
            if(actual!="string"&&actual!="any")throw Error(arg->at,"SetItems requer String ou array String().",ErrorCode::TypeMismatch);
            continue;
        }
        validateExpr(arg,p,scope,resolver);
        const auto actual=expressionType(arg,p,scope);
        if(actual=="any")continue;
        const bool ok=expected=='s'?actual=="string":expected=='b'?actual=="boolean":
            expected=='k'?(actual=="string"||detail::integerType(actual)||actual=="number"):
            (detail::integerType(actual)||actual=="number");
        if(!ok)throw Error(arg->at,"Tipo de argumento Gui incompativel: "+label,ErrorCode::TypeMismatch);
    }
}
void validateGuiAssign(Expression& expr,std::string_view expected,const Program& p,const Routine* scope,Location at){
    if(expected=="uinteger"||expected=="byte"){
        const auto actual=expressionType(expr,p,scope);
        if(actual!="any"&&actual!="number"&&!detail::integerType(actual))
            throw Error(at,"Tipo de propriedade Gui incompativel.",ErrorCode::TypeMismatch);
        return;
    }
    validateAssignment(expr,std::string(expected),p,scope,at);
}
void validateCall(const Expression& e,Program& p,const Routine* scope,const ResolveProperty& resolver,bool value,bool construction){
    std::string guiOwner,guiPart;
    if(guiMember(e->text,p,scope,guiOwner,guiPart)){
        const auto* sig=detail::receiverAccessible(p,scope,guiOwner)?guiMethod(guiPart):nullptr;
        if(!sig)throw Error(e->at,"Metodo Gui desconhecido ou inacessivel: "+e->text);
        validateGuiArgs(sig,e->args,0,e->at,e->text,p,scope,resolver,value);return;
    }
    GuiControlKind guiKind=GuiControlKind::Label;
    if(guiControlMember(e->text,p,scope,guiOwner,guiKind,guiPart)){
        const auto* sig=detail::receiverAccessible(p,scope,guiOwner)?guiControlMethod(guiKind,guiPart):nullptr;
        if(!sig)throw Error(e->at,"Metodo de controle Gui desconhecido ou inacessivel: "+e->text);
        validateGuiArgs(sig,e->args,0,e->at,e->text,p,scope,resolver,value);return;
    }
    if(const auto* sig=dialogSignature(e->text)){
        if(value&&sig->result=="void")throw Error(e->at,"Operacao Dialog nao produz valor: "+e->text);
        if(e->args.size()<sig->required||e->args.size()>sig->args.size())
            throw Error(e->at,"Quantidade de argumentos Dialog invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& arg=e->args[i];
            if(!arg){if(i<sig->required)throw Error(e->at,"Argumento Dialog obrigatorio ausente: "+e->text);continue;}
            const char expected=sig->args[i];
            if(expected=='I'){
                auto arrType=validateArrayExpr(arg,p,scope,resolver);
                if(!arrType.empty()){
                    if(arrType!="string()")throw Error(arg->at,"Dialog.SetItems requer String ou array String().",ErrorCode::TypeMismatch);
                    continue;
                }
                validateExpr(arg,p,scope,resolver);
                const auto actual=expressionType(arg,p,scope);
                if(actual!="string"&&actual!="any")throw Error(arg->at,"Dialog.SetItems requer String ou array String().",ErrorCode::TypeMismatch);
                continue;
            }
            validateExpr(arg,p,scope,resolver);
            const auto actual=expressionType(arg,p,scope);
            if(actual=="any")continue;
            const bool ok=expected=='s'?actual=="string":(detail::integerType(actual)||actual=="number");
            if(!ok)throw Error(arg->at,"Tipo de argumento Dialog incompativel: "+e->text,ErrorCode::TypeMismatch);
        }
        return;
    }
    if(const auto* sig=keyboardBlockSignature(e->text)){
        if(value&&std::string_view(sig->result)=="void")
            throw Error(e->at,"Operacao Keyboard nao produz valor: "+e->text);
        const std::string_view expectedArgs(sig->args);
        if(e->args.size()!=expectedArgs.size())
            throw Error(e->at,"Quantidade de argumentos Keyboard invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& arg=e->args[i];
            if(!arg)throw Error(e->at,"Argumento Keyboard obrigatorio ausente: "+e->text);
            validateExpr(arg,p,scope,resolver);
            const auto actual=expressionType(arg,p,scope);
            if(actual!="string"&&actual!="any")
                throw Error(arg->at,"Tipo de argumento Keyboard incompativel: "+e->text,ErrorCode::TypeMismatch);
        }
        p.usesKeyboardBlock=true;
        return;
    }
    if(e->text=="bluetooth"||e->text.rfind("bluetooth.",0)==0){
        const auto* sig=bluetoothSignature(e->text);
        if(!sig)throw Error(e->at,"Metodo Bluetooth desconhecido: "+e->text);
        if(value&&std::string_view(sig->result)=="void")
            throw Error(e->at,"Operacao Bluetooth nao produz valor: "+e->text);
        const std::string_view expectedArgs(sig->args);
        if(e->args.size()<sig->required||e->args.size()>expectedArgs.size())
            throw Error(e->at,"Quantidade de argumentos Bluetooth invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& arg=e->args[i];
            if(!arg){
                if(i<sig->required)throw Error(e->at,"Argumento Bluetooth obrigatorio ausente: "+e->text);
                continue;
            }
            validateExpr(arg,p,scope,resolver);
            const auto actual=expressionType(arg,p,scope);
            if(actual=="any")continue;
            const char expected=expectedArgs[i];
            const bool ok=expected=='s'?actual=="string":(detail::integerType(actual)||actual=="number");
            if(!ok)throw Error(arg->at,"Tipo de argumento Bluetooth incompativel: "+e->text,ErrorCode::TypeMismatch);
        }
        p.usesBluetooth=true;
        return;
    }
    std::string processOwner,processPart;
    const auto* process=processesSignature(e->text);
    if(!process&&processMember(e->text,p,scope,processOwner,processPart)){
        if(!detail::receiverAccessible(p,scope,processOwner)||!(process=processMethod(processPart)))
            throw Error(e->at,"Metodo Process desconhecido ou inacessivel: "+e->text);
    }
    if(const auto* signature=process){
        if(!value&&signature->result=="long()")throw Error(e->at,"Use o array retornado por Processes.List.");
        if(e->args.size()<signature->required||e->args.size()>signature->args.size())throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& argument=e->args[i];
            if(!argument){if(i<signature->required)throw Error(e->at,"Argumento Processes obrigatorio ausente.");continue;}
            const auto expected=signature->args[i];
            if(expected=='a'){
                if(validateArrayExpr(argument,p,scope,resolver)!="string()")
                    throw Error(argument->at,"Process.Start requer array String().",ErrorCode::TypeMismatch);
                continue;
            }
            if(expected=='o'){
                auto type=validateArrayExpr(argument,p,scope,resolver);
                if(type.size()<3||!detail::integerType(type.substr(0,type.size()-2)))
                    throw Error(argument->at,"ResolvePointer requer array inteiro de offsets.",ErrorCode::TypeMismatch);
                continue;
            }
            if(expected=='f'||expected=='F'){
                auto type=validateArrayExpr(argument,p,scope,resolver);
                auto target=argument;while(target->kind==Expr::Group)target=target->args[0];
                if(type.empty()||type=="string()"||(expected=='F'&&target->kind==Expr::ArrayCall))
                    throw Error(argument->at,"Process.Memory requer array inteiro de largura fixa; ReadArray requer destino gravavel.",ErrorCode::TypeMismatch);
                continue;
            }
            validateExpr(argument,p,scope,resolver);
            const auto actual=expressionType(argument,p,scope);
            if(expected=='t'||expected=='T'){
                if(expected=='T'&&(!p.types.count(detail::storageType(argument,p,scope))||detail::constantInfo(p,scope,argument->text)))
                    throw Error(argument->at,"ReadType requer destino Type gravavel.",ErrorCode::TypeMismatch);
                if(!p.types.count(actual)&&actual!="any")throw Error(argument->at,"Process.Memory requer um Type de largura fixa.",ErrorCode::TypeMismatch);
                continue;
            }
            const bool ok=expected=='s'?actual=="string":expected=='b'?actual=="boolean":expected=='n'?(detail::integerType(actual)||actual=="float"||actual=="double"||actual=="number"):(detail::integerType(actual)||actual=="number");
            if(actual!="any"&&!ok)
                throw Error(argument->at,"Tipo de argumento Processes incompativel.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(auto signature=controlsSignature(e->text)){
        if(!value&&signature->result=="long()")throw Error(e->at,"Use o array retornado por Controls.List.");
        if(e->args.size()!=signature->args.size())throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& argument=e->args[i];
            if(!argument)throw Error(e->at,"Argumento Controls obrigatorio ausente.");
            validateExpr(argument,p,scope,resolver);
            const auto actual=expressionType(argument,p,scope);
            if(actual!="any"&&(signature->args[i]=='s'?actual!="string":!detail::integerType(actual)&&actual!="number"))
                throw Error(argument->at,"Tipo de argumento Controls incompativel.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(auto signature=windowsSignature(e->text)){
        if(!value&&signature->result=="long()")throw Error(e->at,"Use o array retornado pela funcao Windows.");
        if(e->args.size()<signature->required||e->args.size()>signature->args.size())throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        for(size_t i=0;i<e->args.size();++i){
            const auto& argument=e->args[i];
            if(!argument){if(i<signature->required)throw Error(e->at,"Argumento Windows obrigatorio ausente.");continue;}
            validateExpr(argument,p,scope,resolver);
            const auto expected=signature->args[i];
            const auto actual=expressionType(argument,p,scope);
            if(expected=='r'){
                const bool writable=argument->kind==Expr::Name||argument->kind==Expr::Member||argument->kind==Expr::Index||argument->kind==Expr::Element;
                if(!writable||detail::storageType(argument,p,scope)!="long"||detail::constantInfo(p,scope,argument->text))
                    throw Error(argument->at,"GetRect requer Long gravavel.",ErrorCode::TypeMismatch);
            }else if(actual!="any"&&(expected=='s'?actual!="string":expected=='b'?actual!="boolean":!detail::integerType(actual)&&actual!="number"))
                throw Error(argument->at,"Tipo de argumento Windows incompativel.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(auto signature=clipboardSignature(e->text)){
        const std::string_view parameters=signature->args;
        if(e->args.size()!=parameters.size())throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        if(!parameters.empty()){
            const auto& argument=e->args[0];
            if(!argument)throw Error(e->at,"Argumento Clipboard obrigatorio.");
            validateExpr(argument,p,scope,resolver);
            const auto actual=expressionType(argument,p,scope);
            if(actual!="any"&&(parameters[0]=='l'?!detail::integerType(actual)&&actual!="number":actual!="string"))
                throw Error(argument->at,"Tipo de argumento Clipboard incompativel.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(detail::workerMethod(e->text)){
        noteWorkerUse(p,scope,e->at);
        const bool receive=e->text=="worker.receive";
        if(e->args.empty()||e->args.size()>(receive?2u:1u)||!e->args[0])throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        const auto& text=e->args[0];validateExpr(text,p,scope,resolver);
        const auto actual=expressionType(text,p,scope);
        if(receive){
            if((text->kind!=Expr::Name&&text->kind!=Expr::Index&&text->kind!=Expr::Member&&text->kind!=Expr::Element)||
               detail::storageType(text,p,scope)!="string"||detail::constantInfo(p,scope,text->text))
                throw Error(text->at,"Worker.Receive requer String gravavel.",ErrorCode::TypeMismatch);
            if(e->args.size()==2&&e->args[1]){
                const auto& timeout=e->args[1];validateExpr(timeout,p,scope,resolver);
                const auto type=expressionType(timeout,p,scope);
                if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(timeout->at,"Worker.Receive requer timeout inteiro.",ErrorCode::TypeMismatch);
            }
        }else if(actual!="string"&&actual!="any"){
            throw Error(text->at,"Worker.Reply requer String.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(e->text=="@lset"){
        const auto& target=e->args[0];const auto& source=e->args[1];
        auto supported=[&](const std::string& type){
            return (detail::supportedType(type)&&type!="string")||p.types.count(type)||fixedStringUnits(type);
        };
        for(size_t i=0;i<2;++i){
            const auto& operand=e->args[i];auto whole=validateArrayExpr(operand,p,scope,resolver);
            if(!whole.empty()){
                if(i==0&&(operand->kind==Expr::ArrayCall||detail::wholeArray(operand,p,scope).empty()))
                    throw Error(operand->at,"LSet requer um array gravavel como destino.",ErrorCode::TypeMismatch);
                if(!supported(whole.substr(0,whole.size()-2)))throw Error(operand->at,"LSet requer elementos de largura fixa.",ErrorCode::TypeMismatch);
                continue;
            }
            validateExpr(operand,p,scope,resolver);
            auto storage=detail::storageType(operand,p,scope);
            auto type=i==0?storage:(fixedStringUnits(storage)?storage:expressionType(source,p,scope));
            if(i==0&&((target->kind!=Expr::Name&&target->kind!=Expr::Index&&target->kind!=Expr::Member&&target->kind!=Expr::Element)||
                     detail::constantInfo(p,scope,target->text)||type.empty()))
                throw Error(target->at,"LSet requer um destino gravavel.",ErrorCode::TypeMismatch);
            if(!supported(type)&&!(i==1&&(type=="any"||type=="number")))
                throw Error(operand->at,"LSet requer numero, String * N, array de largura fixa ou Type.",ErrorCode::TypeMismatch);
        }
        return;
    }
    if(auto method=detail::filesSignature(e->text);method&&!p.routines.count(e->text)){
        std::string_view types=method->arguments;
        if(e->args.size()<method->required||e->args.size()>types.size())throw Error(e->at,"Quantidade de argumentos Files invalida: "+e->text);
        if(!value&&std::string_view(method->result)=="string()")throw Error(e->at,"Use o array retornado por "+e->text+".");
        for(size_t i=0;i<e->args.size();++i){
            const auto& argument=e->args[i];
            if(!argument){if(i<method->required)throw Error(e->at,"Argumento Files obrigatorio ausente.");continue;}
            const char expected=types[i];
            if(expected=='a'||expected=='A'){
                auto type=validateArrayExpr(argument,p,scope,resolver);
                auto target=argument;while(target->kind==Expr::Group)target=target->args[0];
                if(type.empty()||type=="string()"||(expected=='A'&&target->kind==Expr::ArrayCall))
                    throw Error(argument->at,"Files requer array inteiro de largura fixa; ReadArray requer destino gravavel.",ErrorCode::TypeMismatch);
                continue;
            }
            validateExpr(argument,p,scope,resolver);
            auto type=expressionType(argument,p,scope);
            if(expected=='t'||expected=='T'){
                if(expected=='T'&&(!p.types.count(detail::storageType(argument,p,scope))||detail::constantInfo(p,scope,argument->text)))
                    throw Error(argument->at,"ReadType requer destino Type gravavel.",ErrorCode::TypeMismatch);
                if(!p.types.count(type)&&type!="any")throw Error(argument->at,"Files requer um Type de largura fixa.",ErrorCode::TypeMismatch);
                continue;
            }
            const bool valid=expected=='i'?(detail::integerType(type)||type=="number"):type==(expected=='s'?"string":"boolean");
            if(type!="any"&&!valid)
                throw Error(argument->at,"Tipo de argumento incompativel em "+e->text+".",ErrorCode::TypeMismatch);
        }
        return;
    }
    auto binding=detail::bindRoutine(p,scope,e->text);
    if(binding.routine){
        if(!binding.allowed&&!construction)throw Error(e->at,"Metodo ou rotina inacessivel: "+e->text);
        const auto& routine=*binding.routine;
        auto& invocation=p.routines.at(routine.name).ordinaryInvocation;
        if(!invocation)invocation=e->at;
        if(value&&!routine.function)throw Error(e->at,"Sub nao produz valor: "+e->text);
        if(!value&&routine.fromSpx&&routine.arrayResult.array)throw Error(e->at,"Use o array retornado por "+e->text+".");
        if(!routine.definitionOwner.empty()){
            if(!value&&routine.function)throw Error(e->at,"Use o valor de #DefFunc em uma expressao: "+e->text);
            e->definitionKey=routine.name;
            e->kind=Expr::Call; // Also handles a parameterless #DefFunc written without parentheses.
        }
        if(e->args.size()>routine.parameters.size())throw Error(e->at,"Argumentos em excesso: "+e->text);
        for(size_t i=0;i<routine.parameters.size();++i){
            const auto& param=routine.parameters[i];Expression arg=i<e->args.size()?e->args[i]:Expression();
            if(!arg){if(!param.optional)throw Error(e->at,"Argumento obrigatorio ausente: "+param.name+" em "+e->text);continue;}
            if(!routine.external&&param.type=="any"){if(!detail::wholeArray(arg,p,scope).empty())throw Error(arg->at,"Any BASIC recebe valor escalar; arrays inteiros requerem parametro tipado.",ErrorCode::TypeMismatch);validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);if(p.classes.count(actual)||actual=="nothing")throw Error(arg->at,"Referencia requer parametro de classe tipado.",ErrorCode::TypeMismatch);continue;}
            if(routine.external&&param.type=="any"){
                auto whole=detail::wholeArray(arg,p,scope);
                if(param.array&&whole.empty())throw Error(arg->at,"Any() requer array inteiro.");
                if(whole.empty()){validateExpr(arg,p,scope,resolver);arg->valueType=expressionType(arg,p,scope);if(arg->valueType=="string"||detail::objectType(arg->valueType)||p.classes.count(arg->valueType)||arg->valueType=="nothing")throw Error(arg->at,"Any nativo requer armazenamento fixo; declare String explicitamente para texto.",ErrorCode::TypeMismatch);}
                else if(detail::storageType(arg,p,scope)=="string()")throw Error(arg->at,"Array String nao e buffer nativo fixo.",ErrorCode::TypeMismatch);
                continue;
            }
            if(param.array){
                if((!routine.external||routine.fromSpx)&&!param.byRef){
                    auto actual=validateArrayExpr(arg,p,scope,resolver);
                    if(actual!=param.type+"()")throw Error(arg->at,"Parametro array requer array inteiro do mesmo tipo: "+param.name,ErrorCode::TypeMismatch);
                    continue;
                }
                if(arrayRoutineCall(arg,p,scope)){
                    if(!resultIndex(arg,p,scope))throw Error(arg->at,"Array retornado e temporario; use uma variavel para passar ByRef.",ErrorCode::TypeMismatch);
                }
                auto name=detail::wholeArray(arg,p,scope);
                auto actual=detail::storageType(arg,p,scope);
                if(name.empty()||actual!=param.type+"()")throw Error(arg->at,"Parametro array requer array inteiro do mesmo tipo: "+param.name,
                    routine.wiimote?ErrorCode::TypeMismatch:ErrorCode::InvalidArgument);
                continue;
            }
            validateExpr(arg,p,scope,resolver);
            auto valueType=expressionType(arg,p,scope);
            if((p.classes.count(param.type)||p.classes.count(valueType)||valueType=="nothing")&&
               !(p.classes.count(param.type)&&(valueType==param.type||valueType=="nothing")))
                throw Error(arg->at,"Tipo de referencia incompativel para "+param.name,ErrorCode::TypeMismatch);
            const bool addressable=(arg->kind==Expr::Name||arg->kind==Expr::Index||arg->kind==Expr::Member||arg->kind==Expr::Element)&&!detail::constantInfo(p,scope,arg->text);
            if(param.byRef&&!routine.definitionOwner.empty()&&(!addressable||detail::storageType(arg,p,scope)!=param.type))
                throw Error(arg->at,"ByRef de definicao local requer destino gravavel do tipo "+param.type+".",ErrorCode::TypeMismatch);
            if(param.byRef&&addressable){
                auto actual=detail::storageType(arg,p,scope);
                if(!actual.empty()&&actual!="any"&&actual!=param.type)throw Error(arg->at,"Tipo ByRef incompativel para "+param.name+": esperado "+param.type+", recebido "+actual+". Use ByVal ou uma expressao entre parenteses para converter uma copia.");
            }else if((!routine.external||routine.fromSpx)&&!p.classes.count(param.type)){
                validateAssignment(e->args[i],param.type,p,scope,arg->at);
            }
        }
    }else{
        std::string udpOwner,udpPart;
        if(udpMember(e->text,p,scope,udpOwner,udpPart)){
            if(!detail::receiverAccessible(p,scope,udpOwner))throw Error(e->at,"Instancia UDP inacessivel: "+udpOwner);
            if(udpPart=="available"){
                if(!e->args.empty())throw Error(e->at,"UDP.Available nao recebe argumentos.");
                return;
            }
            const bool receive=udpPart=="receive"||udpPart=="receivetext";
            const bool text=udpPart=="sendtext"||udpPart=="receivetext";
            if(!receive&&udpPart!="send"&&udpPart!="sendtext")throw Error(e->at,"Metodo UDP desconhecido: "+udpPart);
            if(e->args.size()!=1||!e->args[0])throw Error(e->at,"Metodo UDP requer um argumento.");
            auto& arg=e->args[0];
            const auto writable=[&]{return (arg->kind==Expr::Name||arg->kind==Expr::Index||arg->kind==Expr::Member||arg->kind==Expr::Element)&&
                !detail::constantInfo(p,scope,arg->text)&&detail::receiverAccessible(p,scope,arg->text);};
            if(!text){
                const auto array=validateArrayExpr(arg,p,scope,resolver);
                if(!array.empty()){
                    auto storage=arg;
                    while(storage->kind==Expr::Group)storage=storage->args[0];
                    if(array=="string()"||(receive&&(storage->kind==Expr::ArrayCall||storage->kind==Expr::CollectionMember||storage->kind==Expr::CollectionItem)))
                        throw Error(arg->at,"UDP requer array de largura fixa e destino gravavel.",ErrorCode::TypeMismatch);
                    return;
                }
            }
            validateExpr(arg,p,scope,resolver);
            const auto stored=detail::storageType(arg,p,scope);
            const auto actual=expressionType(arg,p,scope);
            if(receive&&!writable())throw Error(arg->at,"UDP requer destino gravavel.",ErrorCode::TypeMismatch);
            if(text){
                if(receive?stored!="string":actual!="string"&&actual!="any")throw Error(arg->at,"UDP requer String.",ErrorCode::TypeMismatch);
            }else{
                const auto& type=receive?stored:actual;
                if(!fixedStringUnits(stored)&&!p.types.count(type)&&!(detail::supportedType(type)&&type!="string")&&!(type=="any"&&!receive))
                    throw Error(arg->at,"UDP requer valor com layout binario fixo; use SendText/ReceiveText para String.",ErrorCode::TypeMismatch);
            }
            return;
        }
        std::string threadOwner,threadPart;
        if(threadMember(e->text,p,scope,threadOwner,threadPart)){
            const auto type=threadMethod(threadPart);
            if(!type||!detail::receiverAccessible(p,scope,threadOwner))throw Error(e->at,"Metodo Thread desconhecido ou inacessivel: "+e->text);
            const bool message=threadPart=="post"||threadPart=="poll";
            if(e->args.size()!=size_t(message)||(message&&!e->args[0]))throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
            if(!message&&value)throw Error(e->at,"Metodo Thread nao produz valor: "+e->text);
            if(message){
                const auto& argument=e->args[0];validateExpr(argument,p,scope,resolver);
                if(threadPart=="poll"){
                    const bool writable=argument->kind==Expr::Name||argument->kind==Expr::Index||argument->kind==Expr::Member||argument->kind==Expr::Element;
                    if(!writable||detail::storageType(argument,p,scope)!="string"||detail::constantInfo(p,scope,argument->text))
                        throw Error(argument->at,"Thread.Poll requer String gravavel.",ErrorCode::TypeMismatch);
                }else validateAssignment(e->args[0],"string",p,scope,argument->at);
            }
            return;
        }
        std::string timerOwner,timerPart;
        if(timerMember(e->text,p,scope,timerOwner,timerPart)){
            if(!detail::receiverAccessible(p,scope,timerOwner)||!timerMethod(timerPart))
                throw Error(e->at,"Metodo Timer desconhecido ou inacessivel: "+e->text);
            if(value||!e->args.empty())throw Error(e->at,"Metodo Timer sem argumentos e sem valor de retorno: "+e->text);
            return;
        }
        std::string serialOwner,serialPart;
        if(serialMember(e->text,p,scope,serialOwner,serialPart)){
            auto method=serialSignature(serialPart);if(!method)throw Error(e->at,"Metodo Serial desconhecido: "+e->text);
            if(value&&std::string_view(method->result)=="void")throw Error(e->at,"Operacao serial nao produz valor: "+e->text);
            if(!value&&std::string_view(method->result)=="string()")throw Error(e->at,"Use o array retornado por "+e->text+".");
            if(e->args.size()<method->minimum||e->args.size()>method->maximum)
                throw Error(e->at,"Quantidade de argumentos serial invalida: "+e->text);
            for(size_t i=0;i<e->args.size();++i){
                const auto& arg=e->args[i];
                if(!arg){if(i<method->minimum)throw Error(e->at,"Argumento serial obrigatorio ausente: "+e->text);continue;}
                if(i==0&&(serialPart=="read"||serialPart=="write")){
                    if(arg->kind==Expr::Member)validateExpr(arg->args[0],p,scope,resolver);
                    if(!detail::wholeArray(arg,p,scope).empty()){
                        if(detail::storageType(arg,p,scope)!="byte()")throw Error(arg->at,"Buffer serial requer array Byte.",ErrorCode::TypeMismatch);
                        continue;
                    }
                    if(serialPart=="read")throw Error(arg->at,"Serial.Read requer array Byte inteiro e gravavel.",ErrorCode::TypeMismatch);
                    validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);
                    if(actual!="any"&&actual!="string")throw Error(arg->at,"Serial.Write requer array Byte ou String.",ErrorCode::TypeMismatch);
                    continue;
                }
                validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);
                if(actual=="any")continue;
                const bool expectString=(serialPart=="open"&&i==0)||serialPart=="portdescription"||serialPart=="portid";
                if(expectString){
                    if(actual!="string")throw Error(arg->at,"Tipo de argumento serial incompativel.",ErrorCode::TypeMismatch);
                }else{
                    if(!detail::integerType(actual)&&actual!="number")throw Error(arg->at,"Tipo de argumento serial incompativel.",ErrorCode::TypeMismatch);
                }
            }
            return;
        }
        std::string hidOwner,hidPart;
        if(hidMember(e->text,p,scope,hidOwner,hidPart)){
            auto method=hidSignature(hidPart);if(!method)throw Error(e->at,"Metodo HID desconhecido: "+e->text);
            if(value&&std::string_view(method->result)=="void")throw Error(e->at,"Operacao HID nao produz valor: "+e->text);
            if(!value&&std::string_view(method->result)=="string()")throw Error(e->at,"Use o array retornado por "+e->text+".");
            if(e->args.size()<size_t(method->minimum)||e->args.size()>size_t(method->maximum))
                throw Error(e->at,"Quantidade de argumentos HID invalida: "+e->text);
            for(size_t i=0;i<e->args.size();++i){
                const auto& arg=e->args[i];
                if(!arg){if(i<size_t(method->minimum))throw Error(e->at,"Argumento HID obrigatorio ausente: "+e->text);continue;}
                if(i==0&&(hidPart=="read"||hidPart=="write"||hidPart=="getfeature"||hidPart=="setfeature")){
                    if(arg->kind==Expr::Member)validateExpr(arg->args[0],p,scope,resolver);
                    if(detail::wholeArray(arg,p,scope).empty()||detail::storageType(arg,p,scope)!="byte()")
                        throw Error(arg->at,"Transferencia HID requer array Byte inteiro.",ErrorCode::TypeMismatch);
                    continue;
                }
                validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);
                if(actual=="any")continue;
                const bool expectString=(hidPart=="open"&&(i==0||i==1))||hidPart=="name"||hidPart=="manufacturer"||hidPart=="serialnumber"||hidPart=="vid"||hidPart=="pid"||hidPart=="usagepage"||hidPart=="usage";
                if(expectString){
                    if(actual!="string")throw Error(arg->at,"Tipo de argumento HID incompativel.",ErrorCode::TypeMismatch);
                }else{
                    if(!detail::integerType(actual)&&actual!="number")throw Error(arg->at,"Tipo de argumento HID incompativel.",ErrorCode::TypeMismatch);
                }
            }
            return;
        }
        std::string jsonOwner,jsonPart;
        if(jsonMember(e->text,p,scope,jsonOwner,jsonPart)){
            auto method=jsonSignature(jsonPart);if(!method)throw Error(e->at,"Metodo Json desconhecido: "+e->text);
            if(e->args.size()<method->required||e->args.size()>method->args.size()||
               std::any_of(e->args.begin(),e->args.end(),[](const auto& arg){return !arg;}))
                throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
            for(size_t i=0;i<e->args.size();++i){
                const auto& arg=e->args[i];validateExpr(arg,p,scope,resolver);auto type=expressionType(arg,p,scope);
                if(type=="any")continue;
                const bool integer=detail::integerType(type);
                const char expected=method->args[i];
                const bool valid=expected=='s'?type=="string":expected=='b'?type=="boolean":expected=='l'?integer||type=="number":
                    integer||type=="number"||type=="float"||type=="double";
                if(!valid)throw Error(arg->at,"Tipo de argumento incompativel: "+e->text,ErrorCode::TypeMismatch);
            }
            return;
        }
        std::string streamOwner,streamPart;
        if(streamMember(e->text,p,scope,streamOwner,streamPart)){
            auto method=streamSignature(streamPart);if(!method)throw Error(e->at,"Metodo Stream desconhecido: "+e->text);
            if(e->args.size()<method->minimum||e->args.size()>method->maximum||
               std::any_of(e->args.begin(),e->args.end(),[](const auto& arg){return !arg;}))
                throw Error(e->at,"Quantidade de argumentos invalida para Stream.");
            if(streamPart=="readbytes"||streamPart=="writebytes"){
                if(validateArrayExpr(e->args[0],p,scope,resolver)!="byte()"||
                   (streamPart=="readbytes"&&detail::storageType(e->args[0],p,scope)!="byte()"))
                    throw Error(e->at,"Stream requer array Byte inteiro; para leitura, o buffer deve ser gravavel.",ErrorCode::TypeMismatch);
            }else if(!e->args.empty()){
                auto arg=e->args[0];validateExpr(arg,p,scope,resolver);
                auto type=expressionType(arg,p,scope),storage=detail::storageType(arg,p,scope);
                if(streamPart=="writeline"&&type!="string"&&type!="any")throw Error(arg->at,"WriteLine requer String.",ErrorCode::TypeMismatch);
                if(streamPart=="writetype"&&!p.types.count(type))throw Error(arg->at,"WriteType requer Type.",ErrorCode::TypeMismatch);
                if(streamPart=="readtype"&&(!p.types.count(storage)||detail::constantInfo(p,scope,arg->text)))
                    throw Error(arg->at,"Stream requer destino gravavel do tipo correto.",ErrorCode::TypeMismatch);
            }
            if(streamPart=="seek"||e->args.size()==2){
                const auto arg=e->args.back();validateExpr(arg,p,scope,resolver);const auto type=expressionType(arg,p,scope);
                if(!detail::integerType(type)&&type!="any"&&type!="number")throw Error(arg->at,"Posicao ou quantidade de bytes deve ser inteira.",ErrorCode::TypeMismatch);
            }
            return;
        }
        std::string splitOwner,splitPart;
        if(splitMember(e->text,p,scope,splitOwner,splitPart)){
            auto method=splitSignature(splitPart);if(!method)throw Error(e->at,"Metodo Split desconhecido: "+e->text);
            if(value&&std::string(method->result)=="void")throw Error(e->at,"Split.Reset nao produz valor.");
            if(e->args.size()!=size_t(method->arguments))throw Error(e->at,"Quantidade de argumentos Split invalida: "+e->text);
            if(method->arguments){if(!e->args[0])throw Error(e->at,"Split.Token requer indice.");validateExpr(e->args[0],p,scope,resolver);auto type=expressionType(e->args[0],p,scope);if(!detail::integerType(type)&&type!="any"&&type!="number")throw Error(e->args[0]->at,"Split.Token requer inteiro.",ErrorCode::TypeMismatch);}
            return;
        }
        if(e->text=="ansiptrtostring"||e->text=="unicodeptrtostring"){
            if((e->text=="unicodeptrtostring")!=(p.stringCode==StringCode::Unicode))throw Error(e->at,"Conversor ANSI/Unicode incompativel com Option String Code.",ErrorCode::Encoding);
            if(e->args.size()!=1||!e->args[0])throw Error(e->at,"Conversao de ponteiro requer um argumento.");
            validateExpr(e->args[0],p,scope,resolver);auto type=expressionType(e->args[0],p,scope);
            if(!detail::integerType(type)&&type!="any"&&type!="number")throw Error(e->at,"Ponteiro requer inteiro Long.",ErrorCode::TypeMismatch);
            return;
        }
        if(detail::sortingFunction(e->text)){
            if(value)throw Error(e->at,"Ordenacao altera o array e nao produz valor: "+e->text);
            if(e->args.empty()||e->args.size()>3||!e->args[0])throw Error(e->at,"Ordenacao requer array e limites opcionais inicio/final.");
            auto source=e->args[0];if(source->kind==Expr::Member)validateExpr(source->args[0],p,scope,resolver);
            auto type=detail::storageType(source,p,scope);auto whole=detail::wholeArray(source,p,scope);
            if(whole.empty()||type.size()<2||!detail::sortableType(type.substr(0,type.size()-2)))throw Error(source->at,"Ordenacao requer array inteiro de Byte, Short, Integer, Long, Float ou Double.",ErrorCode::TypeMismatch);
            for(size_t i=1;i<e->args.size();++i)if(e->args[i]){
                validateExpr(e->args[i],p,scope,resolver);auto actual=expressionType(e->args[i],p,scope);
                if(!detail::integerType(actual)&&actual!="any"&&actual!="number")throw Error(e->args[i]->at,"Limite de ordenacao deve ser inteiro.",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(binaryFunction(e->text)){
            size_t minimum=e->text=="sizeof"?1:2,maximum=e->text=="writebytes"||e->text=="readbytes"?3:minimum;
            if(e->args.size()<minimum||e->args.size()>maximum)throw Error(e->at,"Quantidade de argumentos binarios invalida.");
            for(size_t i=0;i<minimum;++i)if(!e->args[i])throw Error(e->at,"Argumento binario obrigatorio ausente.");
            auto inspect=[&](const Expression& arg){
                if(arg->kind==Expr::Name&&(detail::supportedType(arg->text)||p.types.count(arg->text)))return arg->text;
                auto whole=detail::wholeArray(arg,p,scope);if(!whole.empty())return detail::storageType(arg,p,scope);
                validateExpr(arg,p,scope,resolver);auto storage=detail::storageType(arg,p,scope);
                arg->valueType=fixedStringUnits(storage)?storage:expressionType(arg,p,scope);return arg->valueType;
            };
            if(e->text=="sizeof"){auto type=inspect(e->args[0]);if(type=="string")throw Error(e->at,"String dinamica nao tem layout binario fixo.",ErrorCode::TypeMismatch);return;}
            if(e->text=="offsetof"){
                auto type=inspect(e->args[0]);auto field=e->args[1];FieldPath path;
                auto text=field->kind==Expr::Literal?std::get_if<pie::StringValue>(&field->value):nullptr;
                if(!text||!binaryField(p,type,lower(stringToUtf8(*text,p.stringCode,field->at)),path))throw Error(e->at,"OffsetOf requer Type e nome literal de campo valido.");
                return;
            }
            size_t byteIndex=e->text=="writebytes"?1:0;
            if(detail::storageType(e->args[byteIndex],p,scope)!="byte()")throw Error(e->at,"Buffer binario requer array Byte.",ErrorCode::TypeMismatch);
            auto payload=e->args[1-byteIndex];auto type=inspect(payload);
            if(type=="string")throw Error(e->at,"String dinamica nao pertence ao layout binario.",ErrorCode::TypeMismatch);
            if(e->text=="readbytes"&&detail::constantInfo(p,scope,payload->text))throw Error(e->at,"ReadBytes nao pode alterar Const.");
            if(e->text=="readbytes"&&payload->kind!=Expr::Name&&payload->kind!=Expr::Index&&payload->kind!=Expr::Call&&payload->kind!=Expr::Member&&payload->kind!=Expr::Element)throw Error(e->at,"ReadBytes requer destino gravavel.");
            if(e->args.size()==3&&e->args[2]){validateExpr(e->args[2],p,scope,resolver);auto type=expressionType(e->args[2],p,scope);if(type!="boolean"&&type!="any")throw Error(e->at,"BigEndian requer Boolean.",ErrorCode::TypeMismatch);}
            return;
        }
        if(detail::temporalFunction(e->text)){
            size_t count=e->text=="helddown"?2:1;
            if(e->args.size()!=count||std::any_of(e->args.begin(),e->args.end(),[](const auto& arg){return !arg;}))throw Error(e->at,"Quantidade de argumentos temporal invalida: "+e->text);
            if(detail::temporalInputFunction(e->text)){
                auto source=e->args[0];while(source->kind==Expr::Group)source=source->args[0];
                int joyBtn=0;
                if(source->kind==Expr::Name){
                    if(auto prop=detail::objectProperty(p,scope,source->text);prop.property&&prop.getter&&!prop.property->spxButton.empty()){
                        e->args[0]=source;
                    }else if(prop.getter&&prop.getter->wiimote){
                        if(!isWiimoteButton(prop.getter->shortName.substr(5)))
                            throw Error(source->at,"Funcao temporal requer tecla/botao Boolean de entrada.",ErrorCode::TypeMismatch);
                        e->args[0]=source;
                    }else if(prop.property&&prop.getter&&prop.getter->owner=="joystick"){
                        if(!isJoystickButtonMember(prop.getter->shortName.substr(5),joyBtn))
                            throw Error(source->at,"Funcao temporal requer tecla/botao Boolean de entrada.",ErrorCode::TypeMismatch);
                        e->args[0]=source;
                    }else{
                        if(!symbolType(p,scope,source->text).empty())throw Error(source->at,"Use referencia direta a uma tecla/botao de entrada.",ErrorCode::TypeMismatch);
                        PropertyInfo info;if(!resolver(source->text,info))throw Error(source->at,"Entrada desconhecida: "+source->text);
                        if(info.type!=PropertyInfo::Boolean||!info.temporal)throw Error(source->at,"Funcao temporal requer tecla/botao Boolean de entrada.",ErrorCode::TypeMismatch);
                        e->args[0]=source;p.inputs.emplace(source->text,source->at);p.temporalInputs.emplace(source->text,source->at);
                    }
                }else if(source->kind==Expr::Member&&!source->args.empty()){
                    validateExpr(source->args[0],p,scope,resolver);
                    const auto recvType=expressionType(source->args[0],p,scope);
                    const auto access=detail::classAccess(p,scope,source->text,recvType);
                    if(access.property.getter&&!access.property.property->spxButton.empty()){
                        // The DLL supplies the button key for this instance at runtime.
                    }else if(access.property.getter&&access.property.getter->wiimote){
                        if(!isWiimoteButton(access.property.getter->shortName.substr(5)))
                            throw Error(source->at,"Funcao temporal requer tecla/botao Boolean de entrada.",ErrorCode::TypeMismatch);
                    }else if(recvType=="joystick"){
                        if(!isJoystickButtonMember(source->text,joyBtn))throw Error(source->at,"Funcao temporal requer tecla/botao Boolean de entrada.",ErrorCode::TypeMismatch);
                    }else{
                        throw Error(source->at,"Use referencia direta a uma tecla/botao de entrada.",ErrorCode::TypeMismatch);
                    }
                    e->args[0]=source;
                }else{
                    throw Error(source->at,"Use referencia direta a uma tecla/botao de entrada.",ErrorCode::TypeMismatch);
                }
            }
            if(e->text=="every"||e->text=="helddown"){
                auto duration=e->args[e->text=="every"?0:1];validateExpr(duration,p,scope,resolver);auto type=expressionType(duration,p,scope);
                if(type!="any"&&type!="number"&&!detail::integerType(type)&&type!="float"&&type!="double")throw Error(duration->at,"Duracao temporal deve ser numerica em segundos.",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(detail::colorFunction(e->text)){
            if((e->args.size()!=3&&e->args.size()!=4)||!e->args[0]||!e->args[1]||!e->args[2]||(e->args.size()==4&&!e->args[3]))
                throw Error(e->at,"RGB requer 3 ou 4 componentes inteiros (R, G, B [, A]).");
            for(const auto& arg:e->args){
                validateExpr(arg,p,scope,resolver);auto type=expressionType(arg,p,scope);
                if(!detail::integerType(type)&&type!="any"&&type!="number")
                    throw Error(arg->at,"RGB requer componentes inteiros (0 a 255).",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(detail::rotationFunction(e->text)){
            if(e->args.size()!=2||!e->args[0]||!e->args[1])throw Error(e->at,"RotL/RotR requerem valor e quantidade.");
            for(const auto& arg:e->args){
                validateExpr(arg,p,scope,resolver);auto type=expressionType(arg,p,scope);
                if(!detail::integerType(type)&&type!="any"&&type!="number")
                    throw Error(arg->at,"RotL/RotR requerem argumentos inteiros.",ErrorCode::TypeMismatch);
            }
            const auto type=expressionType(e->args[0],p,scope);
            auto width=detail::integerWidth(type);e->integerWidth=width?width:64;e->unsignedShift=detail::unsignedInteger(type);
            return;
        }
        if(auto math=detail::mathSignature(e->text)){
            if(e->args.size()<size_t(math->minimum)||e->args.size()>size_t(math->maximum))throw Error(e->at,"Quantidade de argumentos matematica invalida: "+e->text);
            for(size_t i=0;i<e->args.size();++i){
                const auto& arg=e->args[i];
                if(!arg){if(!detail::mathOptional(e->text,i))throw Error(e->at,"Argumento matematico obrigatorio ausente: "+e->text);continue;}
                validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);
                bool realArg=actual=="float"||actual=="double"||actual=="number"||isIntLiteral(arg);
                if(actual!="any"&&(detail::mathBooleanArgument(e->text,i)?actual!="boolean":!realArg))throw Error(arg->at,"Tipo de argumento incompativel em "+e->text+".",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(e->text=="format"||e->text=="vartype"||e->text=="typename"){
            size_t count=e->text=="format"?2:1;if(e->args.size()!=count)throw Error(e->at,"Quantidade de argumentos Format/VarType/TypeName invalida.");
            for(auto& arg:e->args){if(!arg)throw Error(e->at,"Argumento obrigatorio ausente.");if(!detail::wholeArray(arg,p,scope).empty())throw Error(arg->at,"Operacao requer valor escalar.",ErrorCode::TypeMismatch);validateExpr(arg,p,scope,resolver);}
            if(e->text=="format"){auto type=expressionType(e->args[0],p,scope),mask=expressionType(e->args[1],p,scope);if((type!="any"&&type!="number"&&type!="date"&&type!="currency"&&type!="float"&&type!="double"&&!detail::integerType(type))||(mask!="any"&&mask!="string"))throw Error(e->at,"Format requer Date/numero e mascara String.",ErrorCode::TypeMismatch);}return;
        }
        if(auto date=detail::dateSignature(e->text)){
            if(e->args.size()<size_t(date->minimum)||e->args.size()>size_t(date->maximum))throw Error(e->at,"Quantidade de argumentos Date invalida.");
            for(size_t i=0;i<e->args.size();++i){auto arg=e->args[i];if(!arg){if(e->text=="timeserial"&&i==3)continue;throw Error(e->at,"Argumento Date obrigatorio ausente.");}validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);std::string expected=detail::dateArgument(e->text,i);if(actual!="any"&&(expected=="integer"?!detail::integerType(actual)&&actual!="number":actual!=expected))throw Error(arg->at,"Tipo de argumento Date incompativel.",ErrorCode::TypeMismatch);}
            return;
        }
        if(auto basic=detail::basicStringSignature(e->text)){
            if(e->args.size()<size_t(basic->minimum)||e->args.size()>size_t(basic->maximum))throw Error(e->at,"Quantidade de argumentos BASIC invalida: "+e->text);
            for(size_t i=0;i<e->args.size();++i){
                auto arg=e->args[i];if(!arg){if(!detail::basicStringOptional(e->text,i,e->args.size()))throw Error(e->at,"Argumento BASIC obrigatorio ausente: "+e->text);continue;}
                validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);if(actual=="any")continue;
                bool numeric=detail::integerType(actual)||actual=="float"||actual=="double"||actual=="number";
                std::string expected=detail::basicStringArgument(e->text,i,e->args.size());
                if((expected=="string"&&actual!="string")||(expected=="number"&&!numeric)||(expected=="character"&&actual!="string"&&!numeric))throw Error(arg->at,"Tipo de argumento incompativel em "+e->text+".",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(e->text=="lbound"||e->text=="ubound"){
            if(e->args.size()!=1||validateArrayExpr(e->args[0],p,scope,resolver).empty())throw Error(e->at,"LBound/UBound requer um array inteiro como argumento.");
            return;
        }
        int arity=detail::builtinArity(e->text);if(arity<0)throw Error(e->at,"Sub/Function desconhecida: "+e->text);
        if(e->args.size()!=size_t(arity))throw Error(e->at,"Quantidade de argumentos invalida: "+e->text);
        for(auto& arg:e->args){
            if(!arg)throw Error(e->at,"Argumentos nativos nao podem ser omitidos.");
            validateExpr(arg,p,scope,resolver);auto actual=expressionType(arg,p,scope);
            if(actual!="any"&&actual!="number"&&actual!="float"&&actual!="double"&&!isIntLiteral(arg))
                throw Error(arg->at,"Tipo de argumento incompativel em "+e->text+". Use cast explicito para Double.",ErrorCode::TypeMismatch);
        }
    }
}
void validateExpr(const Expression& e,Program& p,const Routine* scope,const ResolveProperty& resolver,bool value){
    if(!e)return;
    if(e->kind==Expr::AddressOf)throw Error(e->at,"Use AddressOf em Timer.Execute ou Thread.Execute.");
    if(e->kind==Expr::Call||e->kind==Expr::Name){
        if(e->text=="worker.cancelled"){
            if(e->kind!=Expr::Name||!value)throw Error(e->at,"Worker.Cancelled e uma propriedade somente leitura.");
            noteWorkerUse(p,scope,e->at);return;
        }
        if(detail::workerMethod(e->text)){
            if(e->kind!=Expr::Call)throw Error(e->at,"Use parenteses para chamar "+e->text+".");
            validateCall(e,p,scope,resolver,value);return;
        }
        if(e->text=="worker"||e->text.rfind("worker.",0)==0)throw Error(e->at,"Membro Worker desconhecido: "+e->text);
    }
    if(validateCollection(e,p,scope,resolver))return;
    if(e->kind==Expr::Call&&arrayRoutineCall(e,p,scope)){
        if(!value||!resultIndex(e,p,scope)){
            validateCall(e,p,scope,resolver,value);
            if(value)throw Error(e->at,"Array inteiro nao e um valor escalar.",ErrorCode::TypeMismatch);
            return;
        }
        e->kind=Expr::Index;
    }
    if(e->explicitCall&&!detail::localDefinition(p,scope,e->text))throw Error(e->at,"Call em expressao requer uma Function que retorne array ou #DefFunc local.");
    if(e->kind==Expr::NewObject){
        if(auto type=detail::collectionType(e->text)){
            detail::checkCollectionType(type,p,e->at);
            if(!e->args.empty()){
                if(type.list||type.key!="string"||e->args.size()!=1||!e->args[0])throw Error(e->at,"Somente Dictionary de chave String aceita modo de comparacao.");
                validateExpr(e->args[0],p,scope,resolver);
                const auto actual=expressionType(e->args[0],p,scope);
                if(!detail::integerType(actual)&&actual!="any")throw Error(e->at,"Modo de comparacao deve ser inteiro.",ErrorCode::TypeMismatch);
            }
            return;
        }
        if(guiControlType(e->text))throw Error(e->at,"Controles Gui devem ser criados via Gui.Create.<Tipo>(...).");
        if(detail::objectType(e->text)){if(!e->args.empty())throw Error(e->at,"As New interno nao recebe argumentos.");return;}
        if(!p.classes.count(e->text))throw Error(e->at,"Classe nao disponivel para As New: "+e->text);
        if(!p.classes.at(e->text).instantiable())throw Error(e->at,"Objeto Singleton nao permite New: "+e->text);
        if(p.classes.at(e->text).viewOnly)throw Error(e->at,"Subobjeto nao permite New: "+e->text);
        auto ctor=p.routines.find(e->text+".initialize");
        if(ctor==p.routines.end()){if(!e->args.empty())throw Error(e->at,"Classe sem Sub Initialize nao recebe argumentos.");return;}
        if(!ctor->second.memberPublic&&(!scope||scope->owner!=e->text))throw Error(e->at,"Sub Initialize privado.");
        auto call=std::make_shared<Expr>(*e);call->text=ctor->first;call->kind=Expr::Call;
        validateCall(call,p,scope,resolver,false,true);return;
    }
    if(e->kind==Expr::Name){
        if(auto property=detail::objectProperty(p,scope,e->text);property.property){
            if(!property.getter)throw Error(e->at,"Property Get nao disponivel: "+e->text);
            return;
        }
        if(auto field=detail::objectMember(p,scope,e->text);field.field&&!field.allowed)throw Error(e->at,"Campo privado: "+e->text);
    }
    if(e->kind==Expr::Call){
        bool text=stringIndexName(p,scope,e->text)||symbolType(p,scope,e->text)=="any"||
            detail::filesProperty(e->text)||e->text=="err.description"||e->text=="err.source";
        if(!text&&e->text.find('.')!=std::string::npos&&!detail::bindRoutine(p,scope,e->text).routine&&
           !detail::filesSignature(e->text)&&!splitMethodAt(e->text,p,scope)&&!serialMethodAt(e->text,p,scope)&&!hidMethodAt(e->text,p,scope)&&!guiMethodAt(e->text,p,scope)&&!guiControlMethodAt(e->text,p,scope)&&!dialogSignature(e->text)&&!keyboardBlockSignature(e->text)&&!bluetoothSignature(e->text)){
            PropertyInfo property;
            if(symbolType(p,scope,e->text).empty()&&resolver(e->text,property)&&property.type==PropertyInfo::String)text=true;
        }
        if(text){
            if(!value)throw Error(e->at,"Use o caractere da String em uma expressao.");
            e->kind=Expr::StringIndex;
        }
    }
    if(e->kind==Expr::StringIndex){
        if(e->args.size()!=(e->text.empty()?2u:1u)||!e->args[0])throw Error(e->at,"String requer exatamente um indice base 1.");
        if(e->args.size()==2)validateExpr(e->args[1],p,scope,resolver);
        else validateExpr(makeExpr(Expr::Name,Token{e->text,e->at,{},Token::Id}),p,scope,resolver);
        validateExpr(e->args[0],p,scope,resolver);auto type=expressionType(e->args[0],p,scope);
        if(!detail::integerType(type)&&type!="any"&&type!="number")throw Error(e->args[0]->at,"Indice de String requer inteiro.",ErrorCode::TypeMismatch);
        return;
    }
    if(e->kind==Expr::Call&&!detail::arrayType(p,scope,e->text).empty()){
        if(!value)throw Error(e->at,"Acesso ao array requer atribuicao ou uso em expressao.");
        e->kind=Expr::Index;
    }
    if(e->kind==Expr::Index){
        if(detail::arrayType(p,scope,e->text).empty()||e->args.size()!=1||!e->args[0])throw Error(e->at,"Array unidimensional requer exatamente um indice.");
        validateExpr(e->args[0],p,scope,resolver);return;
    }
    if(e->kind==Expr::MethodCall){
        if(e->args.empty())throw Error(e->at,"Chamada de metodo requer receptor.");
        validateExpr(e->args[0],p,scope,resolver);
        const auto ownerType=expressionType(e->args[0],p,scope);
        auto method=p.routines.find(ownerType+"."+e->text);
        if(method!=p.routines.end()&&(method->second.virtualJoy||method->second.ffbOutput||method->second.joystick)&&method->second.memberPublic){
            const auto& routine=method->second;
            if((value&&!routine.function)||e->args.size()>routine.parameters.size()+1)throw Error(e->at,"Uso ou quantidade de argumentos invalida: "+e->text);
            for(size_t i=0;i<routine.parameters.size();++i){
                auto arg=i+1<e->args.size()?e->args[i+1]:nullptr;
                const auto& param=routine.parameters[i];
                if(!arg){if(!param.optional)throw Error(e->at,"Argumento obrigatorio: "+param.name);continue;}
                validateExpr(arg,p,scope,resolver);
                validateAssignment(arg,param.type,p,scope,arg->at);
            }
            e->valueType=routine.returnType;return;
        }
        const auto ctrlKind=guiControlKindFromType(ownerType);
        const auto* sig=ctrlKind?guiControlMethod(*ctrlKind,e->text):nullptr;
        if(!sig)throw Error(e->at,"Metodo desconhecido: "+e->text);
        validateGuiArgs(sig,e->args,1,e->at,e->text,p,scope,resolver,value);
        e->valueType=std::string(sig->result);return;
    }
    if(e->kind==Expr::Member){
        auto owner=e->args[0];
        while(owner->kind==Expr::Group)owner=owner->args[0];
        if(arrayRoutineCall(owner,p,scope)&&(e->text=="length"||e->text=="lowerbound"||e->text=="upperbound"||e->text=="bytelength")&&!validateArrayExpr(owner,p,scope,resolver).empty()){e->args[0]=owner;return;}
        validateExpr(e->args[0],p,scope,resolver);
        auto ownerType=expressionType(e->args[0],p,scope);FieldPath field;
        if(ownerType.size()>2&&ownerType.substr(ownerType.size()-2)=="()"&&(e->text=="length"||e->text=="lowerbound"||e->text=="upperbound"||e->text=="bytelength"))return;
        if(p.types.count(ownerType)){
            if(!binaryField(p,ownerType,e->text,field))throw Error(e->at,"Campo de Type desconhecido: "+e->text);
            return;
        }
        if(const auto ctrlKind=guiControlKindFromType(ownerType)){
            const auto* prop=guiControlProperty(*ctrlKind,e->text);
            if(!prop)throw Error(e->at,"Propriedade de controle Gui desconhecida: "+e->text);
            e->valueType=prop->type;return;
        }
        if(p.classes.count(ownerType)){
            if(const auto dot=e->text.rfind('.');dot!=std::string::npos){
                // Each postfix class accessor needs its own receiver at runtime.
                auto prefix=makeExpr(Expr::Member,Token{e->text.substr(0,dot),e->at,{},Token::Id});
                prefix->args={e->args[0]};
                e->args[0]=std::move(prefix);
                e->text.erase(0,dot+1);
                e->at.column+=int(dot+1);
                validateExpr(e,p,scope,resolver,value);
                return;
            }
            auto access=detail::classAccess(p,scope,e->text,ownerType);
            if(access.property.property){
                if(!access.property.getter)throw Error(e->at,"Property Get nao disponivel: "+e->text);
                e->valueType=access.property.property->type;
            }else if(access.field.field&&access.field.allowed&&access.field.tail.empty()){
                e->valueType=access.field.field->type;
            }else throw Error(e->at,"Membro de classe desconhecido ou privado: "+e->text);
            return;
        }
        throw Error(e->at,"String nao possui propriedades com ponto; use Len/LenB e Texto(indice).");
    }
    if(e->kind==Expr::Name&&!detail::arrayType(p,scope,e->text).empty())throw Error(e->at,"Use um indice; array inteiro somente em parametro ou LBound/UBound.");
    if(e->kind==Expr::Element){
        auto owner=e->args[0];
        while(owner->kind==Expr::Group)owner=owner->args[0];
        if(owner!=e->args[0]&&owner->kind==Expr::Name&&!detail::arrayType(p,scope,owner->text).empty()){
            // (Nome)(N) explicitly selects array storage, including the result variable of a Function.
            e->kind=Expr::Index;e->text=owner->text;e->args={e->args[1]};
            validateExpr(e,p,scope,resolver,value);return;
        }
        if(owner->kind==Expr::Member&&!owner->args.empty()){
            auto recv=owner->args[0];
            validateExpr(recv,p,scope,resolver);
            auto method=p.routines.find(expressionType(recv,p,scope)+"."+owner->text);
            if(method!=p.routines.end()&&(method->second.virtualJoy||method->second.ffbOutput||method->second.joystick)&&method->second.memberPublic){
                e->kind=Expr::MethodCall;e->text=owner->text;e->args={recv,e->args[1]};
                validateExpr(e,p,scope,resolver,value);return;
            }
            if(const auto ctrlKind=guiControlKindFromType(expressionType(recv,p,scope))){
                if(guiControlMethod(*ctrlKind,owner->text)){
                    e->kind=Expr::MethodCall;e->text=owner->text;e->args={recv,e->args[1]};
                    validateExpr(e,p,scope,resolver,value);return;
                }
            }
        }
        if(arrayRoutineCall(owner,p,scope)&&!validateArrayExpr(owner,p,scope,resolver).empty())e->args[0]=owner;
        else validateExpr(e->args[0],p,scope,resolver);
        validateExpr(e->args[1],p,scope,resolver);
        auto type=expressionType(e->args[0],p,scope);
        if(type=="string"||type=="any"){
            auto indexType=expressionType(e->args[1],p,scope);
            if(!detail::integerType(indexType)&&indexType!="any"&&indexType!="number")throw Error(e->args[1]->at,"Indice de String requer inteiro.",ErrorCode::TypeMismatch);
            e->kind=Expr::StringIndex;e->text.clear();std::swap(e->args[0],e->args[1]);return;
        }
        if(type.size()<2||type.substr(type.size()-2)!="()")throw Error(e->at,"Campo nao e um array.");
        if(owner->kind==Expr::CollectionItem||owner->kind==Expr::CollectionMember)e->args[0]=owner;
        return;
    }
    if(e->kind==Expr::Name&&symbolType(p,scope,e->text).empty()){
        if(auto member=detail::enumConstant(p,scope,e->text);member.group)
            throw Error(e->at,"Membro de Enum desconhecido ou privado: "+e->text);
        if(detail::filesProperty(e->text))return;
        if(detail::objectType(e->text))return;
        std::string threadOwner,threadPart;
        if(threadMember(e->text,p,scope,threadOwner,threadPart)){
            if(!detail::receiverAccessible(p,scope,threadOwner)||!threadProperty(threadPart))
                throw Error(e->at,"Propriedade Thread nao legivel: "+e->text);
            return;
        }
        if(e->text=="udp")return;
        std::string processOwner,processPart;
        if(processMember(e->text,p,scope,processOwner,processPart)){
            if(!detail::receiverAccessible(p,scope,processOwner)||!processProperty(processPart))
                throw Error(e->at,"Propriedade Process desconhecida ou inacessivel: "+e->text);
            return;
        }
        std::string guiOwner,guiPart;
        if(guiMember(e->text,p,scope,guiOwner,guiPart)){
            const auto* prop=detail::receiverAccessible(p,scope,guiOwner)?guiProperty(guiPart):nullptr;
            if(!prop)throw Error(e->at,"Propriedade Gui desconhecida ou inacessivel: "+e->text);
            e->valueType=prop->type;return;
        }
        GuiControlKind guiKind=GuiControlKind::Label;
        if(guiControlMember(e->text,p,scope,guiOwner,guiKind,guiPart)){
            const auto* prop=detail::receiverAccessible(p,scope,guiOwner)?guiControlProperty(guiKind,guiPart):nullptr;
            if(!prop)throw Error(e->at,"Propriedade de controle Gui desconhecida ou inacessivel: "+e->text);
            e->valueType=prop->type;return;
        }
        if(e->text=="dialog"||e->text.rfind("dialog.",0)==0){
            const auto* prop=dialogProperty(e->text);
            if(!prop)throw Error(e->at,"Propriedade Dialog desconhecida: "+e->text);
            e->valueType=prop->type;return;
        }
        if(const auto* prop=keyboardBlockProperty(e->text)){
            e->valueType=prop->type;
            p.usesKeyboardBlock=true;
            return;
        }
        if(keyboardBlockSignature(e->text))
            throw Error(e->at,"Use chamada de metodo para "+e->text);
        if(e->text=="bluetooth"||e->text.rfind("bluetooth.",0)==0){
            const auto* prop=bluetoothProperty(e->text);
            if(!prop){
                if(bluetoothSignature(e->text))throw Error(e->at,"Use chamada de metodo para "+e->text);
                throw Error(e->at,"Propriedade Bluetooth desconhecida: "+e->text);
            }
            e->valueType=prop->type;p.usesBluetooth=true;return;
        }
        std::string udpOwner,udpPart;
        if(udpMember(e->text,p,scope,udpOwner,udpPart)){
            if(!detail::receiverAccessible(p,scope,udpOwner)||!udpProperty(udpPart))throw Error(e->at,"Propriedade UDP desconhecida ou inacessivel: "+e->text);
            return;
        }
        if(e->text=="timer")return;
        std::string timerOwner,timerPart;
        if(timerMember(e->text,p,scope,timerOwner,timerPart)){
            if(!detail::receiverAccessible(p,scope,timerOwner)||!timerProperty(timerPart))
                throw Error(e->at,"Propriedade Timer nao legivel: "+e->text);
            return;
        }
        std::string serialOwner,serialPart;
        if(serialMember(e->text,p,scope,serialOwner,serialPart)){
            if(!serialProperty(serialPart))throw Error(e->at,"Propriedade Serial desconhecida: "+e->text);
            return;
        }
        std::string hidOwner,hidPart;
        if(hidMember(e->text,p,scope,hidOwner,hidPart)){
            if(!hidProperty(hidPart))throw Error(e->at,"Propriedade HID desconhecida: "+e->text);
            return;
        }
        std::string streamOwner,streamPart;
        if(streamMember(e->text,p,scope,streamOwner,streamPart)){
            if(!streamProperty(streamPart))throw Error(e->at,"Propriedade Stream desconhecida: "+e->text);
            return;
        }
        std::string splitOwner,splitPart;if(splitMember(e->text,p,scope,splitOwner,splitPart)){auto property=splitProperty(splitPart);if(!property)throw Error(e->at,"Propriedade Split desconhecida: "+e->text);e->valueType=property->type;return;}
        if(e->text=="system.version"){e->valueType="string";return;}
        if(detail::temporalClock(e->text)||e->text=="system.fps"||systemProcessProperty(e->text)||
           detail::cycleBudgetProperty(e->text)!=detail::CycleBudgetProperty::None)return;
        if(errorProperty(e->text))return;
        std::string owner,member;if(detail::arrayProperty(e->text,owner,member)&&!detail::arrayType(p,scope,owner).empty()){e->valueType="long";return;}
        if(auto found=detail::bindRoutine(p,scope,e->text);found.routine){if(found.routine->arrayResult.array)throw Error(e->at,"Use parenteses para chamar Function que retorna array.");validateCall(e,p,scope,resolver,true);e->valueType=found.routine->returnType;}
        else{
            if(auto dot=e->text.find('.');dot!=std::string::npos){auto module=p.modules.find(e->text.substr(0,dot));if(module!=p.modules.end()&&module->second.constants.count(e->text.substr(dot+1)))throw Error(e->at,"Const privada.");}
            auto dot=e->text.find('.');if(dot!=std::string::npos&&symbolType(p,scope,e->text.substr(0,dot))=="string")throw Error(e->at,"String nao possui propriedades com ponto; use Len/LenB e Texto(indice).");
            PropertyInfo info;if(!resolver(e->text,info))throw Error(e->at,"Nome desconhecido: "+e->text);e->valueType=info.type==PropertyInfo::Boolean?"boolean":info.type==PropertyInfo::String?"string":info.type==PropertyInfo::Integer?"long":info.type==PropertyInfo::Number?"number":"any";p.inputs.emplace(e->text,e->at);
        }
    }
    if(e->kind==Expr::Call){validateCall(e,p,scope,resolver,value);return;}
    for(auto& arg:e->args)validateExpr(arg,p,scope,resolver);
    auto integer=[](const std::string& type){return detail::integerType(type);};
    auto numeric=[&](const std::string& type){return integer(type)||type=="float"||type=="double"||type=="number";};
    auto reject=[&]{throw Error(e->at,"Tipos incompativeis em '"+e->text+"'. Use comparacao ou cast explicito.",ErrorCode::TypeMismatch);};
    if(e->kind==Expr::Cast){
        auto source=expressionType(e->args[0],p,scope);
        if(e->text=="currency"){if(source!="currency"&&source!="string"&&source!="any"&&!numeric(source))reject();}
        else if(e->text=="date"){if(source!="date"&&source!="any"&&!numeric(source))reject();}
        else if(e->text!="string"&&source!="any"&&((e->text=="boolean"&&source!="boolean"&&!numeric(source)&&source!="currency")||(e->text!="boolean"&&!numeric(source)&&source!="string"&&source!="date"&&source!="currency"&&source!="boolean")))reject();
    }
    if(e->kind==Expr::Unary){
        auto source=expressionType(e->args[0],p,scope);e->integerWidth=detail::integerType(source)?detail::integerWidth(source):64;
        e->unsignedShift=detail::unsignedInteger(source);
        if(detail::wrappingInteger(source))e->wrapType=source;
        if(source!="any"&&!(source=="currency"&&e->text!="not")&&(e->text=="not"?source!="boolean"&&!integer(source)&&source!="number":!numeric(source)))reject();
    }
    if(e->kind==Expr::Binary){
        auto left=expressionType(e->args[0],p,scope),right=expressionType(e->args[1],p,scope);
        const auto& op=e->text;bool known=left!="any"&&right!="any";
        const auto object=[&](const std::string& type){return p.classes.count(type)||type=="nothing";};
        if(op=="is"||op=="is not"){
            const auto reference=[&](const std::string& t){return object(t)||detail::objectType(t)||bool(detail::collectionType(t));};
            if(!reference(left)||!reference(right))reject();
            return;
        }
        if(object(left)||object(right))reject();
        const bool wordOperation=op=="+"||op=="-"||op=="*"||op=="/"||op=="mod"||op=="and"||op=="or"||op=="xor";
        if(wordOperation&&(detail::wrappingInteger(left)||detail::wrappingInteger(right))){
            const auto literal=[](Expression arg){
                while(arg->kind==Expr::Group||(arg->kind==Expr::Unary&&(arg->text=="-"||arg->text=="+")))arg=arg->args[0];
                return arg->kind==Expr::Literal&&(std::holds_alternative<int64_t>(arg->value)||std::holds_alternative<uint64_t>(arg->value));
            };
            const auto type=detail::wrappingInteger(left)?left:right;
            if((left!=type&&!literal(e->args[0]))||(right!=type&&!literal(e->args[1])))
                throw Error(e->at,"Operacao Wrap requer o mesmo tipo nos operandos ou um literal inteiro; use cast explicito.",ErrorCode::TypeMismatch);
            e->wrapType=type;
            return;
        }
        if(left=="currency"||right=="currency"){
            bool comparison=op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">=";
            auto other=left=="currency"?right:left;auto otherArg=left=="currency"?e->args[1]:e->args[0];
            if(other!="currency"&&other!="any"&&other!="number"&&!isIntLiteral(otherArg)&&!losslessIntegerWidening(other,"long"))reject();
            if(!comparison&&op!="+"&&op!="-"&&op!="*"&&op!="/")reject();
            return;
        }
        if(left=="date"||right=="date"){
            bool comparison=op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">=";
            if(comparison){if(known&&(left!="date"||right!="date"))reject();}
            else if(op=="+"){auto other=left=="date"?right:left;if(other!="date"&&other!="any"&&!numeric(other))reject();}
            else if(op=="-"){if(left!="date"&&left!="any")reject();if(right!="date"&&right!="any"&&!numeric(right))reject();}
            else reject();
            return;
        }
        if(op=="&"){if((left!="any"&&left!="string")||(right!="any"&&right!="string"))reject();}
        else if(op=="and"||op=="or"||op=="xor"){
            if(known&&!((left=="boolean"&&right=="boolean")||((integer(left)||left=="number")&&(integer(right)||right=="number"))))reject();
            if(integer(left)&&integer(right)&&!isIntLiteral(e->args[0])&&!isIntLiteral(e->args[1])&&commonIntegerType(left,right).empty())reject();
            e->integerWidth=detail::integerType(left)&&detail::integerType(right)?std::max(detail::integerWidth(left),detail::integerWidth(right)):64;
            e->unsignedShift=detail::unsignedInteger(expressionType(e,p,scope));
        }else if(op=="<<"||op==">>"||op=="mod"){
            if((left!="any"&&!integer(left)&&left!="number")||(right!="any"&&!integer(right)&&right!="number"))reject();
            if(op=="mod"&&integer(left)&&integer(right)&&!isIntLiteral(e->args[0])&&!isIntLiteral(e->args[1])&&commonIntegerType(left,right).empty())reject();
            e->integerWidth=detail::integerType(left)?detail::integerWidth(left):64;e->unsignedShift=detail::unsignedInteger(left);
        }else if(op=="="||op=="=="||op=="<>"||op=="<"||op==">"||op=="<="||op==">="){
            if(p.types.count(left)||p.types.count(right))reject();
            if((detail::objectType(left)||detail::objectType(right))&&(left!=right||(op!="="&&op!="=="&&op!="<>")))reject();
            if(known&&!((numeric(left)&&numeric(right))||left==right))reject();
            if(known&&numeric(left)&&numeric(right)&&left!="number"&&right!="number"){
                const bool leftReal=left=="float"||left=="double",rightReal=right=="float"||right=="double";
                if(leftReal!=rightReal&&!(leftReal?isIntLiteral(e->args[1]):isIntLiteral(e->args[0])))reject();
                if(!leftReal&&!rightReal&&!isIntLiteral(e->args[0])&&!isIntLiteral(e->args[1])&&commonIntegerType(left,right).empty())reject();
            }
        }else{
            if((left!="any"&&!numeric(left))||(right!="any"&&!numeric(right)))reject();
            if(known&&left!="number"&&right!="number"){
                const bool leftReal=left=="float"||left=="double",rightReal=right=="float"||right=="double";
                if(leftReal!=rightReal&&!(leftReal?isIntLiteral(e->args[1]):isIntLiteral(e->args[0])))reject();
                if(!leftReal&&!rightReal&&!isIntLiteral(e->args[0])&&!isIntLiteral(e->args[1])&&commonIntegerType(left,right).empty())reject();
            }
        }
    }
}
Value resolveConstant(ConstantInfo&,Program&,Routine*,const ResolveProperty&,int);
Routine* enumScope(Program& p,const EnumInfo& group,Routine& scratch){
    if(group.owner.empty()&&p.scoped&&group.at.document==2)return &p.routines.at(Program::Initialization);
    if(group.owner.empty()&&group.at.document==0)return nullptr;
    scratch.owner=group.owner;scratch.at=group.at;
    return &scratch;
}
void requireConstant(const Expression& e,Program& p,Routine* scope,const ResolveProperty& resolver,int depth=0){
    if(!e)throw Error({},"Esperada uma expressao constante.");
    if(e->kind==Expr::Name){
        auto definition=detail::constantInfo(p,scope,e->text);
        if(!definition)throw Error(e->at,"Esperada uma expressao constante; nome nao constante: "+e->text);
        auto owner=scope&&scope->constants.count(e->text)?scope:nullptr;
        Routine module;
        if(!definition->enumGroup.empty())owner=enumScope(p,p.enums.at(definition->enumGroup),module);
        else for(const auto& [key,value]:p.constants)if(&value==definition){
            auto dot=key.find('.');if(dot!=std::string::npos&&p.modules.count(key.substr(0,dot))){module.owner=key.substr(0,dot);module.at=value.at;owner=&module;}
            break;
        }
        if(p.scoped&&!owner&&p.routineConstants.count(e->text)){module.at.document=1;owner=&module;}
        else if(p.scoped&&!owner&&p.publicNames.count(e->text))owner=&p.routines.at(Program::Initialization);
        resolveConstant(*const_cast<ConstantInfo*>(definition),p,owner,resolver,depth+1);
    }else if((e->kind==Expr::Call&&!((detail::rotationFunction(e->text)||detail::colorFunction(e->text))&&!detail::bindRoutine(p,scope,e->text).routine))||
             e->kind==Expr::Index||e->kind==Expr::StringIndex||e->kind==Expr::NewObject||e->kind==Expr::Member||e->kind==Expr::MethodCall||e->kind==Expr::WithMember||e->kind==Expr::WithCall)throw Error(e->at,"Chamadas e propriedades nao fazem parte de uma expressao constante.");
    for(auto& arg:e->args)requireConstant(arg,p,scope,resolver,depth);
}
Value constantValue(const Expression& e,const Program& p,const Routine* scope){
    return detail::constant(e,[&](const std::string& name,Location at){
        auto definition=detail::constantInfo(p,scope,name);
        if(!definition||definition->state!=2)throw Error(at,"Nome nao constante: "+name);
        return definition->value;
    },p.stringCode);
}
Value resolveConstant(ConstantInfo& definition,Program& p,Routine* scope,const ResolveProperty& resolver,int depth){
    if(definition.state==2)return definition.value;
    if(definition.state==1)throw Error(definition.at,"Dependencia circular de Const.");
    if(depth>64)throw Error(definition.at,"Limite de 64 dependencias de Const excedido.");
    if(detail::objectType(definition.type))throw Error(definition.at,"Instancia de objeto nao pode ser Const.");
    definition.state=1;requireConstant(definition.expression,p,scope,resolver,depth);
    validateExpr(definition.expression,p,scope,resolver);
    if(!definition.type.empty())validateAssignment(definition.expression,definition.type,p,scope,definition.at);
    auto value=constantValue(definition.expression,p,scope);
    if(!definition.enumGroup.empty()&&!std::holds_alternative<int64_t>(value))
        throw Error(definition.at,"Membro de Enum deve ser uma constante inteira.",ErrorCode::TypeMismatch);
    if(definition.type.empty())definition.type=std::holds_alternative<bool>(value)?"boolean":std::holds_alternative<int64_t>(value)?"long":std::holds_alternative<uint64_t>(value)?"ulong":std::holds_alternative<double>(value)?"double":std::holds_alternative<DateValue>(value)?"date":std::holds_alternative<CurrencyValue>(value)?"currency":"string";
    definition.value=detail::convert(std::move(value),definition.type,definition.at);definition.state=2;return definition.value;
}
void resolveBounds(VariableInfo& definition,Program& p,Routine* scope,const ResolveProperty& resolver){
    if(!definition.array||definition.dynamic)return;
    requireConstant(definition.lowerExpression,p,scope,resolver);requireConstant(definition.upperExpression,p,scope,resolver);
    validateExpr(definition.lowerExpression,p,scope,resolver);validateExpr(definition.upperExpression,p,scope,resolver);
    auto first=constantValue(definition.lowerExpression,p,scope),last=constantValue(definition.upperExpression,p,scope);
    auto low=std::get_if<int64_t>(&first),high=std::get_if<int64_t>(&last);
    if(!low||!high)throw Error(definition.at,"Limites do array devem ser expressoes constantes inteiras.");
    if(*low>*high||uint64_t(*high)-uint64_t(*low)>=MaxArrayElements)throw Error(definition.at,"Limites do array invalidos; use de 1 a "+std::to_string(MaxArrayElements)+" elementos.");
    definition.lower=*low;definition.upper=*high;
}
void resolveType(const std::string& name,Program& p,const ResolveProperty& resolver,int depth=0){
    auto found=p.types.find(name);if(found==p.types.end())throw Error({},"Tipo desconhecido: "+name);
    auto& type=found->second;if(type.state==2)return;
    if(type.state==1)throw Error(type.at,"Dependencia circular de Type.");
    if(depth>32)throw Error(type.at,"Limite de 32 niveis de Type excedido.",ErrorCode::ResourceLimit);
    type.state=1;size_t offset=0;
    Routine module;module.at.document=1;
    for(auto& field:type.fields){
        auto& d=field.definition;resolveBounds(d,p,p.scoped&&type.at.document==1?&module:nullptr,resolver);
        if(!detail::supportedType(d.type)&&!fixedStringUnits(d.type)){if(!p.types.count(d.type))throw Error(d.at,"Tipo de campo desconhecido: "+d.type);resolveType(d.type,p,resolver,depth+1);}
        size_t size=binarySize(d.type,p,d.at),count=d.array?size_t(uint64_t(d.upper)-uint64_t(d.lower))+1:1;
        auto nested=p.types.find(d.type);size_t natural=fixedStringUnits(d.type)?fixedStringWidth(p):nested==p.types.end()?size:nested->second.alignment;
        size_t alignment=std::min(type.pack,natural);type.alignment=std::max(type.alignment,alignment);
        offset=(offset+alignment-1)/alignment*alignment;
        if(count>MaxBinaryBytes/size||count*size>MaxBinaryBytes-offset)throw Error(d.at,"Type excede 16 MiB.",ErrorCode::ResourceLimit);
        field.offset=offset;field.size=count*size;offset+=field.size;
    }
    type.size=(offset+type.alignment-1)/type.alignment*type.alignment;type.state=2;
}
const VariableInfo* arrayDefinition(const Program& program,const Routine* scope,const std::string& name){
    if(scope&&detail::localName(scope,name)){
        if(detail::functionResultName(scope,name)&&scope->arrayResult.array)return &scope->arrayResult;
        auto local=scope->locals.find(name);return local!=scope->locals.end()&&local->second.array?&local->second:nullptr;
    }
    auto global=program.arrays.find(name);return global==program.arrays.end()||!detail::visibleGlobal(program,scope,name)?nullptr:&global->second;
}
void validateArrayBounds(const VariableInfo* target,const Expression& value,const Program& p,const Routine* scope){
    if(!target||target->dynamic)return;
    auto source=value;while(source->kind==Expr::Group)source=source->args[0];
    const VariableInfo* definition=nullptr;
    if(source->kind==Expr::ArrayCall){
        if(auto routine=detail::bindRoutine(p,scope,source->text);routine.routine)definition=&routine.routine->arrayResult;
    }
    else if(source->kind==Expr::Name||source->kind==Expr::Call)definition=arrayDefinition(p,scope,source->text);
    if(definition&&!definition->dynamic&&(definition->lower!=target->lower||definition->upper!=target->upper))
        throw Error(source->at,"Limites do array nao correspondem aos limites fixos do destino.",ErrorCode::Subscript);
}
bool constantStringWrite(const Expression& e,const Program& p,const Routine* scope){
    if(!e)return false;
    if(e->kind==Expr::Literal)return true;
    if(e->kind==Expr::Name)return detail::constantInfo(p,scope,e->text)!=nullptr;
    if(e->kind!=Expr::Group&&e->kind!=Expr::Unary&&e->kind!=Expr::Binary&&e->kind!=Expr::Cast)return false;
    return std::all_of(e->args.begin(),e->args.end(),[&](const auto& arg){return constantStringWrite(arg,p,scope);});
}
void validateStatements(std::vector<Statement>& body,Program& p,const Routine* scope,const ResolveProperty& resolver,int doDepth=0,int forDepth=0){
    for(auto& s:body){
        if(s.kind==Statement::Assign||s.kind==Statement::Increment||s.kind==Statement::For){
            if(detail::objectType(s.name))throw Error(s.at,"A instancia padrao nao pode ser reatribuida: "+s.name);
            if(auto cls=p.classes.find(s.name);cls!=p.classes.end()&&cls->second.hasDefaultInstance())throw Error(s.at,"A instancia padrao nao pode ser reatribuida: "+s.name);
            if(s.name=="worker"||s.name.rfind("worker.",0)==0)
                throw Error(s.at,"Worker nao possui propriedades gravaveis.");
            std::string owner,member;
            if(detail::cycleBudgetProperty(s.name)!=detail::CycleBudgetProperty::None){
                if(s.kind!=Statement::Assign||s.objectAssignment||s.compound||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Limites do Loop requerem atribuicao inteira simples.");
                validateExpr(s.expression,p,scope,resolver);
                const auto type=expressionType(s.expression,p,scope);
                if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(s.expression->at,"Limite do Loop requer inteiro.",ErrorCode::TypeMismatch);
                continue;
            }
            if(s.name=="system.version"){
                throw Error(s.at,"Propriedade System.Version e somente leitura.");
            }
            if(systemProcessProperty(s.name)){
                if(s.name!="system.affinity"||s.kind!=Statement::Assign||s.objectAssignment||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Apenas System.Affinity pode receber uma mascara de afinidade.");
                validateExpr(s.expression,p,scope,resolver);
                const auto type=expressionType(s.expression,p,scope);
                if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(s.expression->at,"System.Affinity requer inteiro.",ErrorCode::TypeMismatch);
                continue;
            }
            if(processMember(s.name,p,scope,owner,member)){
                if(s.kind!=Statement::Assign||s.objectAssignment||!s.target||s.target->kind!=Expr::Name||
                   !detail::receiverAccessible(p,scope,owner)||!processPropertyWritable(member))
                    throw Error(s.at,"Atribua apenas propriedades Process gravaveis.");
                validateExpr(s.expression,p,scope,resolver);
                const auto type=expressionType(s.expression,p,scope);
                if(member=="affinity"||member=="launchaccess"){
                    if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(s.expression->at,"Propriedade Process requer inteiro.",ErrorCode::TypeMismatch);
                }else if(type!="string"&&type!="any")throw Error(s.expression->at,"Process requer String.",ErrorCode::TypeMismatch);
                continue;
            }
            if((!s.target||s.target->kind==Expr::Name)&&guiMember(s.name,p,scope,owner,member)){
                const auto* property=guiProperty(member);
                if(!property||!property->writable||s.kind!=Statement::Assign||s.objectAssignment||
                   !s.target||s.target->kind!=Expr::Name||!detail::receiverAccessible(p,scope,owner))
                    throw Error(s.at,"Atribua apenas propriedades Gui gravaveis: "+s.name);
                validateExpr(s.expression,p,scope,resolver);
                validateGuiAssign(s.expression,property->type,p,scope,s.expression->at);
                continue;
            }
            GuiControlKind guiKind=GuiControlKind::Label;
            if((!s.target||s.target->kind==Expr::Name)&&guiControlMember(s.name,p,scope,owner,guiKind,member)){
                const auto* property=guiControlProperty(guiKind,member);
                if(!property||!property->writable||s.kind!=Statement::Assign||s.objectAssignment||
                   !s.target||s.target->kind!=Expr::Name||!detail::receiverAccessible(p,scope,owner))
                    throw Error(s.at,"Atribua apenas propriedades de controle Gui gravaveis: "+s.name);
                validateExpr(s.expression,p,scope,resolver);
                validateGuiAssign(s.expression,property->type,p,scope,s.expression->at);
                continue;
            }
            if(s.name=="dialog"||s.name.rfind("dialog.",0)==0){
                const auto* property=dialogProperty(s.name);
                if(!property||!property->writable||s.kind!=Statement::Assign||s.objectAssignment||
                   !s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Atribua apenas propriedades Dialog gravaveis: "+s.name);
                validateExpr(s.expression,p,scope,resolver);
                validateAssignment(s.expression,property->type,p,scope,s.expression->at);
                continue;
            }
            if(keyboardBlockProperty(s.name)){
                throw Error(s.at,"Propriedade Keyboard somente leitura: "+s.name);
            }
            if(keyboardBlockSignature(s.name)){
                throw Error(s.at,"Use chamada de metodo em vez de atribuicao para "+s.name);
            }
            if(s.name=="bluetooth"||s.name.rfind("bluetooth.",0)==0){
                throw Error(s.at,"Propriedades Bluetooth sao somente leitura: "+s.name);
            }
            if(udpMember(s.name,p,scope,owner,member)){
                const auto property=udpProperty(member);
                if(!property||!property->writable||s.kind!=Statement::Assign||s.objectAssignment||
                   !s.target||s.target->kind!=Expr::Name||!detail::receiverAccessible(p,scope,owner))
                    throw Error(s.at,"Atribua apenas propriedades UDP gravaveis: "+s.name);
                validateExpr(s.expression,p,scope,resolver);
                validateAssignment(s.expression,property->type,p,scope,s.expression->at);
                continue;
            }
            if(threadMember(s.name,p,scope,owner,member)){
                if(s.kind!=Statement::Assign||s.objectAssignment||!s.target||s.target->kind!=Expr::Name||
                   !detail::receiverAccessible(p,scope,owner)||(member!="value"&&member!="execute"))
                    throw Error(s.at,"Atribua apenas Thread.Value ou Thread.Execute: "+s.name);
                if(member=="value"){
                    validateExpr(s.expression,p,scope,resolver);
                    const auto actual=expressionType(s.expression,p,scope);
                    if(!detail::integerType(actual)&&actual!="number"&&actual!="any")
                        throw Error(s.expression->at,"Thread.Value requer Long.",ErrorCode::TypeMismatch);
                }else if(s.expression->kind==Expr::AddressOf)bindWorkerEntry(s.expression,p,scope);
                else if(s.expression->kind!=Expr::Literal||!std::holds_alternative<ClassInstance>(s.expression->value))
                    throw Error(s.expression->at,"Thread.Execute aceita AddressOf Function ou Nothing.",ErrorCode::TypeMismatch);
                continue;
            }
            if(timerMember(s.name,p,scope,owner,member)){
                if(s.kind!=Statement::Assign||s.objectAssignment||!s.target||s.target->kind!=Expr::Name||
                   !detail::receiverAccessible(p,scope,owner)||(member!="interval"&&member!="execute"))
                    throw Error(s.at,"Atribua apenas Timer.Interval ou Timer.Execute: "+s.name);
                if(member=="interval"){
                    validateExpr(s.expression,p,scope,resolver);
                    const auto actual=expressionType(s.expression,p,scope);
                    if(!detail::integerType(actual)&&actual!="number"&&actual!="any")
                        throw Error(s.expression->at,"Timer.Interval requer inteiro em milissegundos.",ErrorCode::TypeMismatch);
                }else if(s.expression->kind==Expr::AddressOf){
                    const auto binding=detail::bindRoutine(p,scope,s.expression->text);
                    const auto* target=binding.routine;
                    if(!target||!binding.allowed||!binding.receiver.empty()||!target->definitionOwner.empty()||target->external||
                       !target->function||target->returnType!="long"||target->arrayResult.array||target->parameters.size()!=1)
                        throw Error(s.expression->at,"Timer.Execute requer Function Nome(ByVal Id As Long) As Long.",ErrorCode::TypeMismatch);
                    const auto& param=target->parameters[0];
                    if(param.byRef||param.type!="long"||param.optional||param.array)
                        throw Error(s.expression->at,"Timer.Execute requer Function Nome(ByVal Id As Long) As Long.",ErrorCode::TypeMismatch);
                    s.expression->text=target->name;
                    auto& invocation=p.routines.at(target->name).ordinaryInvocation;
                    if(!invocation)invocation=s.expression->at;
                }else if(s.expression->kind!=Expr::Literal||!std::holds_alternative<ClassInstance>(s.expression->value))
                    throw Error(s.expression->at,"Timer.Execute aceita AddressOf Function ou Nothing.",ErrorCode::TypeMismatch);
                continue;
            }
        }
        auto collection=detail::collectionType(s.type);
        if(s.kind==Statement::Declare&&collection){
            detail::checkCollectionType(collection,p,s.at);
            if(s.isArray||(s.expression&&(s.expression->kind!=Expr::NewObject||s.expression->text!=s.type)))
                throw Error(s.at,"Use As New ou atribua a referencia da colecao com Set.",ErrorCode::TypeMismatch);
            validateExpr(s.expression,p,scope,resolver);continue;
        }
        if(s.kind==Statement::Assign&&s.target&&s.target->kind==Expr::Call&&validateCollection(s.target,p,scope,resolver)){
            if(s.target->kind!=Expr::CollectionItem)throw Error(s.at,"Membro da colecao nao pode ser atribuido.");
            auto type=detail::collectionType(symbolType(p,scope,s.target->text));
            if(s.compound&&type.array)throw Error(s.at,"Atribuicao composta requer um elemento escalar.");
            if(type.array){if(validateArrayExpr(s.expression,p,scope,resolver)!=type.item())throw Error(s.at,"Esperado array inteiro do mesmo tipo.",ErrorCode::TypeMismatch);}
            else{
                validateExpr(s.expression,p,scope,resolver);
                if(!compatibleCollectionValue(s.expression,type.value,p,scope))throw Error(s.at,"Tipo do valor incompativel com a colecao.",ErrorCode::TypeMismatch);
            }
            continue;
        }
        if(s.kind==Statement::Declare&&!detail::supportedType(s.type)&&!fixedStringUnits(s.type)&&!detail::objectType(s.type)&&!p.types.count(s.type)&&!p.classes.count(s.type))throw Error(s.at,"Tipo desconhecido: "+s.type);
        if(s.kind==Statement::Declare&&p.classes.count(s.type)&&!p.classes.at(s.type).instantiable())
            throw Error(s.at,"Objeto Singleton nao pode ser instanciado nem usado como tipo de variavel: "+s.type);
        if(s.kind==Statement::Declare&&p.classes.count(s.type)&&
           (s.isArray||(s.expression&&(s.expression->kind!=Expr::NewObject||s.expression->text!=s.type))))
            throw Error(s.at,"Use Dim ... As Classe ou As New Classe; atribua referencias com Set.",ErrorCode::TypeMismatch);
        if(s.objectAssignment){
            const auto type=symbolType(p,scope,s.name);
            if(!s.target||s.target->kind!=Expr::Name||s.name=="this"||!(p.classes.count(type)||detail::objectType(type)||detail::collectionType(type)))
                throw Error(s.at,"Set requer um destino de referencia de objeto.",ErrorCode::TypeMismatch);
            if(auto property=detail::objectProperty(p,scope,s.name);property.property&&!property.objectSetter)
                throw Error(s.at,"Property Set nao disponivel: "+s.name);
            if(auto field=detail::objectMember(p,scope,s.name);field.field&&!field.allowed)
                throw Error(s.at,"Campo privado ou receptor inacessivel: "+s.name);
            validateExpr(s.expression,p,scope,resolver);
            auto actual=expressionType(s.expression,p,scope);
            if(actual!=type&&actual!="nothing")throw Error(s.expression->at,"Tipo de referencia incompativel: esperado "+(p.classes.count(type)?p.classes.at(type).name:type)+", recebido "+(p.classes.count(actual)?p.classes.at(actual).name:actual),ErrorCode::TypeMismatch);
            continue;
        }
        if(s.kind==Statement::Resize){
            auto definition=arrayDefinition(p,scope,s.name);
            bool parameter=scope&&std::any_of(scope->parameters.begin(),scope->parameters.end(),[&](const Parameter& par){return par.name==s.name&&par.array;});
            if(!parameter&&(!definition||!definition->array||!definition->dynamic))throw Error(s.at,"ReDim requer array dinamico declarado com ().");
            for(const auto& bound:{s.expression,s.limit}){validateExpr(bound,p,scope,resolver);auto type=expressionType(bound,p,scope);if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(bound->at,"Limite ReDim requer inteiro.",ErrorCode::TypeMismatch);}
        }
        if(s.kind==Statement::ForEach){
            if(!s.type.empty()&&!detail::supportedType(s.type)&&!p.types.count(s.type))throw Error(s.at,"Tipo For Each desconhecido: "+s.type);
            if(s.expression->kind==Expr::Name){
                auto list=detail::collectionType(symbolType(p,scope,s.expression->text));
                if(list&&list.list&&!list.array)s.expression->text+=".@values";
            }
            auto collection=validateArrayExpr(s.expression,p,scope,resolver),element=symbolType(p,scope,s.name);
            if(collection.empty())throw Error(s.at,"For Each requer array inteiro.",ErrorCode::TypeMismatch);
            collection.resize(collection.size()-2);if(element!=scalarType(collection))throw Error(s.at,"Variavel For Each deve ter o mesmo tipo dos elementos.",ErrorCode::TypeMismatch);
            if(detail::constantInfo(p,scope,s.name))throw Error(s.at,"For Each nao pode alterar Const.");
        }
        if(s.kind==Statement::ExitLoop){
            if(s.name=="do"&&!doDepth)throw Error(s.at,"Exit Do exige um laco Do na mesma rotina.");
            if(s.name=="for"&&!forDepth)throw Error(s.at,"Exit For exige um laco For na mesma rotina.");
        }
        if(s.kind==Statement::Return||s.kind==Statement::ExitRoutine){
            if(!scope)throw Error(s.at,"Return e Exit Sub/Function exigem um procedimento ou funcao.");
            if(s.kind==Statement::ExitRoutine&&((s.name=="function")!=scope->function))throw Error(s.at,"Exit nao corresponde ao tipo do procedimento atual.");
            if(s.expression&&!scope->function)throw Error(s.at,"Sub nao pode retornar um valor.");
            if(s.expression&&scope->arrayResult.array){
                if(validateArrayExpr(s.expression,p,scope,resolver)!=scope->returnType+"()")throw Error(s.expression->at,"Return requer array inteiro do mesmo tipo declarado.",ErrorCode::TypeMismatch);
                validateArrayBounds(&scope->arrayResult,s.expression,p,scope);
                continue;
            }
        }
        if(s.kind==Statement::Assign&&s.target&&s.target->kind==Expr::Name&&!detail::arrayType(p,scope,s.name).empty()&&s.name.find('.')==std::string::npos){
            if(s.compound)throw Error(s.at,"Atribuicao composta requer um elemento escalar.");
            if(validateArrayExpr(s.expression,p,scope,resolver)!=detail::arrayType(p,scope,s.name)+"()")throw Error(s.expression->at,"Atribua array inteiro do mesmo tipo ou um elemento por indice.",ErrorCode::TypeMismatch);
            validateArrayBounds(arrayDefinition(p,scope,s.name),s.expression,p,scope);
            s.isArray=true;continue;
        }
        if(s.kind==Statement::Assign||s.kind==Statement::Increment||s.kind==Statement::For){
            if(auto property=detail::objectProperty(p,scope,s.name);property.property){
                if(!property.setter)throw Error(s.at,"Property Let nao disponivel: "+s.name);
                if(s.kind!=Statement::Assign||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Atribua o valor inteiro da propriedade com '=': "+s.name);
            }
            if(auto field=detail::objectMember(p,scope,s.name);field.field&&!field.allowed)throw Error(s.at,"Campo privado: "+s.name);
            if(p.classes.count(symbolType(p,scope,s.name)))throw Error(s.at,"Use Set para atribuir uma referencia de objeto.");
            if(detail::collectionType(symbolType(p,scope,s.name))&&(!s.target||s.target->kind==Expr::Name))throw Error(s.at,"Atribua um item da colecao pelo indice ou chave.");
            if(detail::filesProperty(s.name))throw Error(s.at,"Propriedade Files somente leitura: "+s.name);
            std::string splitOwner,splitPart;if(s.name=="split"||s.name=="stream"||s.name=="json"||s.name=="serial"||s.name=="hid")throw Error(s.at,"A instancia padrao nao pode ser reatribuida.");
            std::string serialOwner,serialPart;if(serialMember(s.name,p,scope,serialOwner,serialPart)){
                auto property=serialProperty(serialPart);
                if(!property||!property->writable||s.kind!=Statement::Assign||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Atribua apenas propriedades Serial gravaveis: "+s.name);
            }
            std::string hidOwner,hidPart;if(hidMember(s.name,p,scope,hidOwner,hidPart)){
                auto property=hidProperty(hidPart);
                if(!property||!property->writable||s.kind!=Statement::Assign||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Atribua apenas propriedades HID gravaveis: "+s.name);
            }
            std::string streamOwner,streamPart;if(streamMember(s.name,p,scope,streamOwner,streamPart)){
                auto property=streamProperty(streamPart);
                if(!property||!property->writable||s.kind!=Statement::Assign||!s.target||s.target->kind!=Expr::Name)
                    throw Error(s.at,"Atribua apenas propriedades Stream gravaveis: "+s.name);
            }
            if(splitMember(s.name,p,scope,splitOwner,splitPart)){auto property=splitProperty(splitPart);if(!property||!property->writable)throw Error(s.at,"Propriedade Split somente leitura ou desconhecida: "+s.name);}
            if(s.target&&(s.target->kind==Expr::Member||s.target->kind==Expr::Element)){
                validateExpr(s.target,p,scope,resolver);
                if(s.target->kind==Expr::Member){
                    const auto ownerType=expressionType(s.target->args[0],p,scope);
                    if(const auto ctrlKind=guiControlKindFromType(ownerType)){
                        const auto* prop=guiControlProperty(*ctrlKind,s.target->text);
                        if(!prop||!prop->writable||s.objectAssignment)
                            throw Error(s.at,"Atribua apenas propriedades de controle Gui gravaveis: "+s.target->text);
                        if(s.kind==Statement::Increment&&std::string_view(prop->type)!="long"&&std::string_view(prop->type)!="uinteger")
                            throw Error(s.at,"Incremento/decremento requer propriedade numerica: "+s.target->text);
                    }else if(p.classes.count(ownerType)){
                        const auto member=detail::classAccess(p,scope,s.target->text,ownerType);
                        if(member.property.property&&!member.property.setter)throw Error(s.at,"Property Let nao disponivel: "+s.target->text);
                        if(!member.property.property&&(!member.field.field||!member.field.allowed))throw Error(s.at,"Propriedade somente leitura.");
                        if(s.compound&&(p.classes.count(s.target->valueType)||detail::objectType(s.target->valueType)))throw Error(s.at,"Atribuicao composta requer um valor escalar.");
                    }else if(!p.types.count(ownerType))throw Error(s.at,"Propriedade somente leitura.");
                }
            }
            if(s.target&&s.target->kind==Expr::Element&&s.target->args[0]->kind==Expr::ArrayCall)
                throw Error(s.at,"Resultado de Function e temporario; atribua primeiro a um array gravavel.",ErrorCode::TypeMismatch);
            if(detail::temporalClock(s.name))throw Error(s.at,"Relogio do sistema somente leitura: "+s.name);
            if(s.name.rfind("err.",0)==0)throw Error(s.at,"Propriedade Err somente leitura: "+s.name);
            if(detail::constantInfo(p,scope,s.name))throw Error(s.at,"Const nao pode ser alterada: "+s.name);
            if(s.target&&s.target->kind==Expr::Call&&stringIndexName(p,scope,s.name)){
                if(s.kind!=Statement::Assign)throw Error(s.at,"Incremento/decremento nao se aplica a unidade String.");
                if(scalarType(symbolType(p,scope,s.name))!="string"||detail::objectProperty(p,scope,s.name).property)throw Error(s.at,"Escrita indexada requer variavel String gravavel.");
                validateExpr(s.target,p,scope,resolver);
            }
            if(s.target&&s.target->kind==Expr::Call){
                if(detail::arrayType(p,scope,s.name).empty())throw Error(s.at,"Destino indexado nao e um array: "+s.name);
                s.target->kind=Expr::Index;
                validateExpr(s.target,p,scope,resolver);
            }else if(!detail::arrayType(p,scope,s.name).empty()&&(!s.target||s.target->kind==Expr::Name))throw Error(s.at,"Atribua um elemento do array por indice: "+s.name);
            if(s.kind==Statement::Increment){
                auto type=s.target?expressionType(s.target,p,scope):symbolType(p,scope,s.name);
                if(type.empty()||(s.target&&s.target->kind==Expr::Name&&symbolType(p,scope,s.name).empty()))throw Error(s.at,"Variavel nao declarada: "+s.name);
                if(type=="boolean"||type=="string")throw Error(s.at,"Incremento/decremento requer uma variavel numerica: "+s.name);
            }
        }
        if(s.kind==Statement::Assign||s.kind==Statement::For){
            auto type=s.target&&(s.target->kind==Expr::Member||s.target->kind==Expr::Element)?expressionType(s.target,p,scope):symbolType(p,scope,s.name);
            if(auto property=splitPropertyAt(s.name,p,scope))type=property->type;
            if(auto property=streamPropertyAt(s.name,p,scope))type=property->type;
            if(auto property=serialPropertyAt(s.name,p,scope))type=property->type;
            if(auto property=hidPropertyAt(s.name,p,scope))type=property->type;
            auto dot=s.name.find('.');if(type.empty()&&dot!=std::string::npos&&symbolType(p,scope,s.name.substr(0,dot))=="string")throw Error(s.at,"String nao possui propriedades com ponto; use Len/LenB.");
            std::string object,member;
            if(type.empty()&&detail::arrayProperty(s.name,object,member)&&!detail::arrayType(p,scope,object).empty())throw Error(s.at,"Propriedade de array somente leitura: "+s.name);
            if(type.empty()&&s.name!="system.fps"){PropertyInfo info;if(s.kind==Statement::For||!resolver(s.name,info))throw Error(s.at,"Destino desconhecido: "+s.name);if(!info.writable)throw Error(s.at,"Propriedade somente leitura: "+s.name);p.outputTypes[s.name]=info;}
            if(s.kind==Statement::For&&type!="long"&&type!="integer"&&type!="short")throw Error(s.at,"FOR requer variavel Long, Integer ou Short.");
        }
        if(s.kind!=Statement::Constant&&s.kind!=Statement::ForEach)validateExpr(s.expression,p,scope,resolver,s.kind!=Statement::Invoke);
        if(s.expression&&(s.kind==Statement::Assign||s.kind==Statement::Declare||s.kind==Statement::Return)){
            auto actual=expressionType(s.expression,p,scope);
            const bool object=p.classes.count(actual)||actual=="nothing"||bool(detail::collectionType(actual));
            if(s.kind==Statement::Return&&scope&&p.classes.count(scope->returnType)){
                if(actual!=scope->returnType&&actual!="nothing")throw Error(s.at,"Return requer referencia da classe "+scope->returnType,ErrorCode::TypeMismatch);
            }else if(object&&!(s.kind==Statement::Declare&&p.classes.count(s.type)&&s.expression->kind==Expr::NewObject))
                throw Error(s.at,"Referencia de objeto requer destino de classe e atribuicao Set.",ErrorCode::TypeMismatch);
        }
        if(s.kind==Statement::Assign&&s.target&&s.target->kind==Expr::StringIndex){
            if(s.compound)throw Error(s.at,"Atribuicao composta nao se aplica a uma unidade String.");
            if(s.target->args.size()==2&&scalarType(detail::storageType(s.target->args[1],p,scope))!="string")
                throw Error(s.at,"Escrita indexada requer variavel String gravavel.");
            auto type=expressionType(s.expression,p,scope);
            if(type!="string"&&type!="any")throw Error(s.expression->at,"Escrita indexada requer String de uma unidade.",ErrorCode::TypeMismatch);
            if(constantStringWrite(s.expression,p,scope)){
                auto value=constantValue(s.expression,p,scope);auto text=std::get_if<StringValue>(&value);
                if(!text)throw Error(s.expression->at,"Escrita indexada requer String.",ErrorCode::TypeMismatch);
                if(text->length()!=1)throw Error(s.expression->at,"Escrita indexada requer exatamente uma unidade ANSI/UTF-16.");
            }
        }
        if(s.kind==Statement::Assign&&detail::objectType(symbolType(p,scope,s.name))){auto actual=expressionType(s.expression,p,scope);if(actual!="any"&&actual!=symbolType(p,scope,s.name))throw Error(s.expression->at,"Tipo de objeto incompativel.",ErrorCode::TypeMismatch);}
        if(s.kind==Statement::Assign&&streamPropertyAt(s.name,p,scope)){auto actual=expressionType(s.expression,p,scope);if(actual!="string"&&actual!="any")throw Error(s.at,"Propriedade Stream requer String.",ErrorCode::TypeMismatch);}
        if(s.kind==Statement::Assign)if(auto property=splitPropertyAt(s.name,p,scope)){auto actual=expressionType(s.expression,p,scope);bool compatible=actual=="any"||actual==property->type||(std::string(property->type)=="long"&&(detail::integerType(actual)||actual=="number"));if(!compatible)throw Error(s.expression->at,"Tipo incompativel para "+s.name+".",ErrorCode::TypeMismatch);}
        if(s.kind==Statement::Assign)if(auto property=serialPropertyAt(s.name,p,scope)){validateAssignment(s.expression,property->type,p,scope,s.at);}
        if(s.kind==Statement::Assign)if(auto property=hidPropertyAt(s.name,p,scope)){validateAssignment(s.expression,property->type,p,scope,s.at);}
        if(s.kind==Statement::Assign&&s.name=="system.fps"){
            auto type=expressionType(s.expression,p,scope);
            if(type!="any"&&type!="number"&&!detail::integerType(type))throw Error(s.expression->at,"System.FPS requer numero inteiro.",ErrorCode::TypeMismatch);
        }
        validateExpr(s.limit,p,scope,resolver);validateExpr(s.step,p,scope,resolver);
        if(s.kind==Statement::Declare&&s.expression&&!s.isArray&&!p.classes.count(s.type)&&!detail::collectionType(s.type)){
            if(s.expression->kind!=Expr::NewObject)validateAssignment(s.expression,s.type,p,scope,s.at);
        }
        if(s.kind==Statement::Return&&s.expression&&scope&&scope->function&&!scope->arrayResult.array&&!p.classes.count(scope->returnType)){
            validateAssignment(s.expression,scope->returnType,p,scope,s.at);
        }
        if(s.kind==Statement::Assign&&!(s.target&&s.target->kind==Expr::StringIndex)&&s.name!="system.fps"&&
           !streamPropertyAt(s.name,p,scope)&&!splitPropertyAt(s.name,p,scope)&&!serialPropertyAt(s.name,p,scope)&&!hidPropertyAt(s.name,p,scope)){
            std::string targetType;
            if(s.target&&(s.target->kind==Expr::Index||s.target->kind==Expr::Member||s.target->kind==Expr::Element))targetType=expressionType(s.target,p,scope);
            else if(auto prop=detail::objectProperty(p,scope,s.name);prop.property)targetType=prop.property->type;
            else targetType=symbolType(p,scope,s.name);
            if(targetType.empty()){
                if(auto out=p.outputTypes.find(s.name);out!=p.outputTypes.end()){
                    targetType=out->second.type==PropertyInfo::Boolean?"boolean":out->second.type==PropertyInfo::String?"string":out->second.type==PropertyInfo::Integer?"long":out->second.type==PropertyInfo::Number?"double":"any";
                }
            }
            if(s.target&&s.target->kind==Expr::Member&&guiControlKindFromType(expressionType(s.target->args[0],p,scope)))
                validateGuiAssign(s.expression,targetType,p,scope,s.at);
            else validateAssignment(s.expression,targetType,p,scope,s.at);
        }
        if(s.kind==Statement::For){
            auto forType=symbolType(p,scope,s.name);
            validateAssignment(s.expression,forType,p,scope,s.at);
            validateAssignment(s.limit,"long",p,scope,s.at);
            if(s.step)validateAssignment(s.step,"long",p,scope,s.at);
        }
        int nestedDo=doDepth+(s.kind==Statement::Do),nestedFor=forDepth+(s.kind==Statement::For||s.kind==Statement::ForEach);
        validateStatements(s.body,p,scope,resolver,nestedDo,nestedFor);validateStatements(s.alternative,p,scope,resolver,nestedDo,nestedFor);
        for(auto& branch:s.elseIfs){
            validateExpr(branch.condition,p,scope,resolver);
            validateStatements(branch.body,p,scope,resolver,nestedDo,nestedFor);
        }
        for(auto& branch:s.branches){
            for(const auto& condition:branch.conditions){
                validateExpr(condition.first,p,scope,resolver);validateExpr(condition.last,p,scope,resolver);
            }
            validateStatements(branch.body,p,scope,resolver,nestedDo,nestedFor);
        }
    }
}
}
namespace {
std::string classType(const Program& p,const std::string& name,Location at){
    auto local=detail::privateClassKey(at.document,name);
    return p.classes.count(local)?local:name;
}
std::string variableName(const Program& p,const Routine* scope,const std::string& name,Location at){
    if(name.empty()||name.front()=='@')return name;
    const bool included=at.document>=3;
    if(!included&&p.moduleVariables.empty())return name;
    auto external=[&]{return Error(at,"Variavel externa em .spi: "+name+". Declare no mesmo arquivo ou passe por parametro.");};
    const auto dot=name.find('.');
    const auto head=name.substr(0,dot);
    if(detail::localName(scope,head)||detail::objectMember(p,scope,head).field||detail::objectProperty(p,scope,head).property)return name;
    auto suffix=dot==std::string::npos?std::string():name.substr(dot);
    if(scope&&!scope->owner.empty()){
        const auto key=detail::moduleVariableKey(scope->owner,0,head);
        if(p.moduleVariables.count(key))return key+suffix;
    }
    const auto local=detail::moduleVariableKey({},at.document,head);
    if(p.moduleVariables.count(local))return local+suffix;
    if(dot!=std::string::npos&&p.modules.count(head)){
        const auto end=name.find('.',dot+1);
        const auto member=name.substr(dot+1,end==std::string::npos?end:end-dot-1);
        auto key=detail::moduleVariableKey(head,0,member);
        auto found=p.moduleVariables.find(key);
        if(found!=p.moduleVariables.end()){
            if(included&&found->second.at.document!=at.document)throw external();
            if(!found->second.exported&&(!scope||scope->owner!=head))throw Error(at,"Variavel privada de modulo: "+head+"."+member);
            return key+(end==std::string::npos?std::string():name.substr(end));
        }
        return name;
    }
    if(!included&&(p.publicNames.count(head)||(!scope&&p.variables.count(head))))return name;
    if(included&&detail::constantInfo(p,scope,name))return name;
    const auto candidates=p.exportedVariables.find(head);
    const std::string* matching=nullptr;
    if(candidates!=p.exportedVariables.end())for(const auto& key:candidates->second){
        if(included&&p.moduleVariables.at(key).at.document!=at.document)continue;
        if(matching)throw Error(at,"Nome publico ambiguo; qualifique com o nome do modulo: "+head);
        matching=&key;
    }
    if(matching)return *matching+suffix;
    if(included&&(candidates!=p.exportedVariables.end()||p.variables.count(head)||p.arrays.count(head)))throw external();
    return name;
}
void bindSourceDeclarations(Program& p){
    auto type=[&](std::string& name,Location at){name=classType(p,name,at);};
    for(const auto& value:p.moduleDefaults)if(!value.isArray)type(p.variables.at(value.name),value.at);
    for(auto& [name,cls]:p.classes){
        const bool exported=!detail::privateClass(name);
        if(!exported){auto other=p.classes.find(lower(cls.name));if(other!=p.classes.end()&&other->second.at.document==cls.at.document)
            throw Error(cls.at,"Classe ja declarada neste fonte: "+cls.name);}
        for(auto& field:cls.fields){type(field.type,field.at);field.initial.type=field.type;
            if(exported&&field.visible&&detail::privateClass(field.type))throw Error(field.at,"Campo publico nao pode expor classe privada.");}
        for(auto& [unused,property]:cls.properties){type(property.type,property.at);}
    }
    for(auto& [name,routine]:p.routines){
        const bool exported=routine.memberPublic&&routine.definitionOwner.empty()&&!detail::privateClass(routine.owner)&&name.front()!='@';
        auto signatureType=[&](std::string& value,Location at){type(value,at);if(exported&&detail::privateClass(value))throw Error(at,"Assinatura publica nao pode expor classe privada.");};
        signatureType(routine.returnType,routine.at);
        if(routine.arrayResult.array)routine.arrayResult.type=routine.returnType;
        for(auto& param:routine.parameters)signatureType(param.type,param.at);
        for(auto& [unused,local]:routine.locals)type(local.type,local.at);
    }
    std::function<void(const Expression&,const Routine*)> expr;
    std::set<const Expr*> visited;
    expr=[&](const Expression& e,const Routine* scope){
        if(!e||!visited.insert(e.get()).second)return;
        if(e->kind==Expr::NewObject)type(e->text,e->at);
        if(e->kind==Expr::Name||e->kind==Expr::Index||(e->kind==Expr::Call&&!e->explicitCall)){
            if(e->kind!=Expr::Call||!detail::bindRoutine(p,scope,e->text).allowed)e->text=variableName(p,scope,e->text,e->at);
        }
        for(const auto& child:e->args)expr(child,scope);
    };
    std::function<void(std::vector<Statement>&,const Routine*)> body;
    body=[&](std::vector<Statement>& list,const Routine* scope){
        for(auto& s:list){
            type(s.type,s.at);
            if(s.kind==Statement::Declare){
                if(!s.isArray&&(!scope||s.isPublic))p.variables.at(s.name)=s.type;
            }else if(s.kind==Statement::Assign||s.kind==Statement::Increment||s.kind==Statement::For||s.kind==Statement::ForEach||s.kind==Statement::Resize)
                s.name=variableName(p,scope,s.name,s.at);
            expr(s.expression,scope);expr(s.target,scope);expr(s.limit,scope);expr(s.step,scope);
            body(s.body,scope);body(s.alternative,scope);
            for(auto& b:s.elseIfs){expr(b.condition,scope);body(b.body,scope);}
            for(auto& b:s.branches){for(auto& c:b.conditions){expr(c.first,scope);expr(c.last,scope);}body(b.body,scope);}
        }
    };
    auto bounds=[&](VariableInfo& d,const Routine* scope){type(d.type,d.at);expr(d.lowerExpression,scope);expr(d.upperExpression,scope);};
    body(p.statements,nullptr);
    body(p.moduleDefaults,nullptr);
    for(auto& [key,routine]:p.routines){
        body(routine.body,&routine);
        for(auto& [unused,d]:routine.locals)bounds(d,&routine);
        bounds(routine.arrayResult,&routine);
        for(auto& param:routine.parameters)expr(param.defaultExpression,&routine);
    }
    for(auto& [key,d]:p.arrays)bounds(d,nullptr);
    for(const auto& [key,v]:p.moduleVariables){
        const auto& declared=p.variables.count(key)?p.variables.at(key):p.arrays.at(key).type;
        if(v.exported&&detail::privateClass(declared))throw Error(v.at,"Variavel publica nao pode expor classe privada.");
        const auto qualified=v.owner.empty()?v.name:v.owner+"."+v.name;
        if((!v.owner.empty()&&(p.constants.count(qualified)||p.routines.count(qualified)||p.enums.count(qualified)))||
           (v.owner.empty()&&(p.routines.count(detail::privateRoutineKey(v.at.document,v.name))||
            (p.routines.count(qualified)&&p.routines.at(qualified).at.document==v.at.document)))||
           (v.exported&&(p.types.count(v.name)||p.classes.count(v.name)||p.modules.count(v.name)||
              (v.owner.empty()&&(p.variables.count(v.name)||p.arrays.count(v.name)||p.constants.count(v.name)||p.routines.count(v.name))))))
            throw Error(v.at,"Nome de variavel de modulo ja utilizado: "+qualified);
    }
}
void basicNames(const Expression& expression,Program& program){
    if(!expression)return;
    if(expression->kind==Expr::Name){
        const auto& qualified=expression->text;
        auto name=detail::basicConstantName(qualified)?qualified:qualified.substr(0,qualified.find('.'));
        if(detail::basicConstantName(name)){
            if(!program.constants.count(name))program.constants.emplace(name,detail::basicConstant(name,program.stringCode,expression->at));
            program.publicNames.insert(name);
        }
    }
    for(const auto& argument:expression->args)basicNames(argument,program);
}
void basicNames(const std::vector<Statement>& statements,Program& program){
    for(const auto& statement:statements){
        basicNames(statement.expression,program);basicNames(statement.limit,program);basicNames(statement.step,program);basicNames(statement.target,program);
        basicNames(statement.body,program);basicNames(statement.alternative,program);
        for(const auto& branch:statement.elseIfs){basicNames(branch.condition,program);basicNames(branch.body,program);}
        for(const auto& branch:statement.branches){for(const auto& condition:branch.conditions){basicNames(condition.first,program);basicNames(condition.last,program);}basicNames(branch.body,program);}
    }
}
void encodeLiterals(const Expression& e,StringCode code,std::set<const Expr*>& visited){
    if(!e||!visited.insert(e.get()).second)return;
    if(e->kind==Expr::Literal)if(auto text=std::get_if<pie::StringValue>(&e->value))e->value=encodeString(*text,code,e->at);
    for(auto& arg:e->args)encodeLiterals(arg,code,visited);
}
void encodeLiterals(const std::vector<Statement>& statements,StringCode code,std::set<const Expr*>& visited){
    for(auto& statement:statements){
        encodeLiterals(statement.expression,code,visited);encodeLiterals(statement.limit,code,visited);encodeLiterals(statement.step,code,visited);
        encodeLiterals(statement.target,code,visited);
        encodeLiterals(statement.body,code,visited);encodeLiterals(statement.alternative,code,visited);
        for(const auto& branch:statement.elseIfs){
            encodeLiterals(branch.condition,code,visited);
            encodeLiterals(branch.body,code,visited);
        }
        for(const auto& branch:statement.branches){
            for(const auto& condition:branch.conditions){encodeLiterals(condition.first,code,visited);encodeLiterals(condition.last,code,visited);}
            encodeLiterals(branch.body,code,visited);
        }
    }
}
Expression cloneExpr(const Expression& e){
    if(!e)return {};
    auto copy=std::make_shared<Expr>(*e);
    for(auto& arg:copy->args)arg=cloneExpr(arg);
    return copy;
}
Expression makeNameExpr(const std::string& name,Location at){
    auto e=std::make_shared<Expr>();e->kind=Expr::Name;e->at=at;e->text=name;return e;
}
std::string rootTargetName(const Expression& e){
    auto cur=e;
    while(cur&&(cur->kind==Expr::Member||cur->kind==Expr::Element||cur->kind==Expr::Group))cur=cur->args.empty()?nullptr:cur->args[0];
    return cur?cur->text:std::string();
}
std::string withTargetType(const Expression& e,const Program& p,const Routine* scope){
    if(!e)return {};
    if(e->kind==Expr::Group)return withTargetType(e->args[0],p,scope);
    if(e->kind==Expr::Call){
        if(auto ct=detail::collectionType(symbolType(p,scope,e->text)))return ct.item();
        if(auto arr=detail::arrayType(p,scope,e->text);!arr.empty())return arr;
        return expressionType(e,p,scope);
    }
    if(e->kind==Expr::Member){
        const auto owner=withTargetType(e->args[0],p,scope);
        if(p.classes.count(owner)){
            const auto access=detail::classAccess(p,scope,e->text,owner);
            if(access.property.property)return access.property.property->type;
            if(access.field.field)return access.field.tail.empty()?access.field.field->type:std::string();
        }
        FieldPath field;
        if(binaryField(p,owner,e->text,field))return field.type+(field.array?"()":"");
        return {};
    }
    if(e->kind==Expr::Element){
        const auto owner=withTargetType(e->args[0],p,scope);
        return owner.size()>2&&owner.substr(owner.size()-2)=="()"?owner.substr(0,owner.size()-2):std::string();
    }
    return expressionType(e,p,scope);
}
bool isStaticWithNamespace(const std::string& name,const Program& p,const Routine* scope){
    static const std::set<std::string> fixed{"windows","processes","controls","clipboard","files","keyboard","mouse","system","debug","err","worker","memorykind","processaccess","windowstate","guialign","guianchor","gui.create","dialog","dialogbuttons","dialogicon","dialogresult","dialoginputmode","dialogvalidation","bluetooth"};
    if(detail::objectType(name)||fixed.count(name)>0)return true;
    if(auto cls=p.classes.find(name);cls!=p.classes.end()&&cls->second.hasDefaultInstance())return true;
    if(name=="this"&&scope&&p.classes.count(scope->owner))return true;
    if(p.modules.count(name)||p.enums.count(name))return true;
    if(scope&&!scope->owner.empty()&&p.enums.count(scope->owner+"."+name))return true;
    if(name.rfind("process.",0)==0&&pie::processBranch(name.substr(8)))return true;
    return false;
}
struct WithBinding {
    Expression base;
    bool isModule=false;
};
std::string addWithTemp(const std::string& type,Location at,Program& p,Routine* scope,size_t& counter){
    auto temp="@with$"+std::to_string(counter++);
    if(scope){VariableInfo info;info.type=type;info.at=at;scope->locals.emplace(temp,std::move(info));}
    else{p.variables.emplace(temp,type);if(p.scoped)p.loopTemporaries.insert(temp);}
    return temp;
}
void emitWithTempInit(const std::string& temp,const std::string& type,const Expression& value,Location at,bool isObject,std::vector<Statement>& setup){
    Statement decl;decl.kind=Statement::Declare;decl.at=at;decl.name=temp;decl.type=type;
    Statement init;init.kind=Statement::Assign;init.at=at;init.name=temp;init.objectAssignment=isObject;
    init.target=makeNameExpr(temp,at);init.expression=value;
    setup.push_back(std::move(decl));setup.push_back(std::move(init));
}
Expression rewriteWithExpr(const Expression& e,const WithBinding* active,const Program& p,const Routine* scope){
    if(!e)return {};
    if(e->kind==Expr::WithMember||e->kind==Expr::WithCall){
        if(!active||!active->base)throw Error(e->at,"Referencia iniciada por '.' exige um bloco With ativo.");
        std::vector<Expression> args;args.reserve(e->args.size());
        for(const auto& arg:e->args)args.push_back(rewriteWithExpr(arg,active,p,scope));
        if(active->base->kind==Expr::Name){
            auto qualified=active->base->text+"."+e->text;
            if(active->isModule)qualified=variableName(p,scope,qualified,e->at);
            auto result=std::make_shared<Expr>();
            result->kind=e->kind==Expr::WithCall?Expr::Call:Expr::Name;
            result->at=e->at;result->text=std::move(qualified);
            result->explicitCall=e->explicitCall;
            result->args=std::move(args);
            return result;
        }
        auto cur=cloneExpr(active->base);
        for(size_t start=0;;){
            auto dot=e->text.find('.',start);
            auto seg=e->text.substr(start,dot-start);
            if(seg.empty())throw Error(e->at,"Esperado campo ou membro apos '.'.");
            auto member=std::make_shared<Expr>();member->kind=Expr::Member;member->at=e->at;member->text=std::move(seg);member->args={cur};
            cur=std::move(member);
            if(dot==std::string::npos)break;
            start=dot+1;
        }
        if(e->kind==Expr::WithCall){
            if(args.size()!=1||!args[0])throw Error(e->at,"Campo array requer exatamente um indice.");
            auto element=std::make_shared<Expr>();element->kind=Expr::Element;element->at=e->at;element->text="(";element->args={cur,args[0]};
            return element;
        }
        return cur;
    }
    auto copy=std::make_shared<Expr>(*e);
    for(auto& arg:copy->args)arg=rewriteWithExpr(arg,active,p,scope);
    return copy;
}
WithBinding bindWithTarget(Expression target,Location withAt,Program& p,Routine* scope,size_t& counter,std::vector<Statement>& setup,std::string& cleanupName,std::string& cleanupType){
    while(target&&target->kind==Expr::Group)target=target->args[0];
    if(!target)throw Error(withAt,"With requer um alvo valido.");
    if(target->kind==Expr::Name&&isStaticWithNamespace(target->text,p,scope))return {target,p.modules.count(target->text)>0};
    if(target->kind==Expr::Name){
        if(auto dot=target->text.rfind('.');dot!=std::string::npos){
            const auto suffix=target->text.substr(dot+1);
            const auto owner=target->text.substr(0,dot);
            if(pie::processBranch(suffix)&&symbolType(p,scope,owner)=="process"){
                auto temp=addWithTemp("process",withAt,p,scope,counter);
                emitWithTempInit(temp,"process",makeNameExpr(owner,target->at),withAt,true,setup);
                cleanupName=temp;cleanupType="process";
                return {makeNameExpr(temp+"."+suffix,target->at),false};
            }
            if(suffix=="create"&&symbolType(p,scope,owner)=="gui"){
                auto temp=addWithTemp("gui",withAt,p,scope,counter);
                emitWithTempInit(temp,"gui",makeNameExpr(owner,target->at),withAt,true,setup);
                cleanupName=temp;cleanupType="gui";
                return {makeNameExpr(temp+".create",target->at),false};
            }
        }
    }
    const auto type=withTargetType(target,p,scope);
    const bool isRef=p.classes.count(type)>0||detail::objectType(type)||bool(detail::collectionType(type));
    if(isRef){
        auto temp=addWithTemp(type,withAt,p,scope,counter);
        emitWithTempInit(temp,type,target,withAt,true,setup);
        cleanupName=temp;cleanupType=type;
        return {makeNameExpr(temp,target->at),false};
    }
    if(p.types.count(type)){
        if(target->kind==Expr::Name){
            if(auto member=detail::objectMember(p,scope,target->text);member.field){
                if(member.object!="this"){
                    auto temp=addWithTemp(member.className,withAt,p,scope,counter);
                    emitWithTempInit(temp,member.className,makeNameExpr(member.object,target->at),withAt,true,setup);
                    cleanupName=temp;cleanupType=member.className;
                    auto tail=member.field->name+(member.tail.empty()?std::string():"."+member.tail);
                    return {makeNameExpr(temp+"."+tail,target->at),false};
                }
                return {target,false};
            }
            if(detail::objectProperty(p,scope,target->text).property){
                auto temp=addWithTemp(type,withAt,p,scope,counter);
                emitWithTempInit(temp,type,target,withAt,false,setup);
                return {makeNameExpr(temp,target->at),false};
            }
            return {target,false};
        }
        bool isLvalue=false;
        std::function<Expression(const Expression&)> freeze;
        freeze=[&](const Expression& node)->Expression{
            if(!node)return {};
            if(node->kind==Expr::Group)return freeze(node->args[0]);
            if(node->kind==Expr::Call){
                if(!detail::arrayType(p,scope,node->text).empty()){
                    if(node->args.size()!=1||!node->args[0])throw Error(node->at,"Indice de array invalido em With.");
                    isLvalue=true;
                    auto idxTemp=addWithTemp("long",withAt,p,scope,counter);
                    emitWithTempInit(idxTemp,"long",node->args[0],withAt,false,setup);
                    auto copy=std::make_shared<Expr>(*node);copy->args={makeNameExpr(idxTemp,node->args[0]->at)};
                    return copy;
                }
                if(auto ct=detail::collectionType(symbolType(p,scope,node->text))){
                    if(node->args.size()!=1||!node->args[0])throw Error(node->at,"Indice de colecao invalido em With.");
                    isLvalue=true;
                    auto colType=symbolType(p,scope,node->text);
                    auto colTemp=addWithTemp(colType,withAt,p,scope,counter);
                    emitWithTempInit(colTemp,colType,makeNameExpr(node->text,node->at),withAt,true,setup);
                    if(cleanupName.empty()){cleanupName=colTemp;cleanupType=colType;}
                    auto keyType=ct.key.empty()?std::string("long"):ct.key;
                    auto keyTemp=addWithTemp(keyType,withAt,p,scope,counter);
                    emitWithTempInit(keyTemp,keyType,node->args[0],withAt,false,setup);
                    auto copy=std::make_shared<Expr>(*node);copy->text=colTemp;copy->args={makeNameExpr(keyTemp,node->args[0]->at)};
                    return copy;
                }
                return {};
            }
            if(node->kind==Expr::Element){
                auto owner=freeze(node->args[0]);if(!owner)return {};
                auto idxTemp=addWithTemp("long",withAt,p,scope,counter);
                emitWithTempInit(idxTemp,"long",node->args[1],withAt,false,setup);
                auto copy=std::make_shared<Expr>(*node);copy->args={owner,makeNameExpr(idxTemp,node->args[1]->at)};
                return copy;
            }
            if(node->kind==Expr::Member){
                auto ownerType=withTargetType(node->args[0],p,scope);
                if(p.classes.count(ownerType)){
                    isLvalue=true;
                    auto objTemp=addWithTemp(ownerType,withAt,p,scope,counter);
                    emitWithTempInit(objTemp,ownerType,node->args[0],withAt,true,setup);
                    if(cleanupName.empty()){cleanupName=objTemp;cleanupType=ownerType;}
                    auto copy=std::make_shared<Expr>(*node);copy->args={makeNameExpr(objTemp,node->args[0]->at)};
                    return copy;
                }
                auto owner=freeze(node->args[0]);if(!owner)return {};
                auto copy=std::make_shared<Expr>(*node);copy->args={owner};
                return copy;
            }
            if(node->kind==Expr::Name){isLvalue=true;return node;}
            return {};
        };
        auto frozen=freeze(target);
        if(frozen&&isLvalue)return {frozen,false};
        setup.clear();cleanupName.clear();cleanupType.clear();
        auto temp=addWithTemp(type,withAt,p,scope,counter);
        emitWithTempInit(temp,type,target,withAt,false,setup);
        return {makeNameExpr(temp,target->at),false};
    }
    if(target->kind==Expr::Name&&type.size()>2&&type.substr(type.size()-2)=="()")return {target,false};
    throw Error(target->at,"With requer um objeto, Type, array, modulo ou enum.");
}
void expandWithStatements(std::vector<Statement>& list,Program& p,Routine* scope,size_t& counter,const WithBinding* active=nullptr){
    for(auto& s:list){
        if(s.kind==Statement::With){
            s.expression=rewriteWithExpr(s.expression,active,p,scope);
            auto inner=bindWithTarget(s.expression,s.at,p,scope,counter,s.alternative,s.name,s.type);
            s.expression.reset();
            expandWithStatements(s.body,p,scope,counter,&inner);
            continue;
        }
        s.expression=rewriteWithExpr(s.expression,active,p,scope);
        s.target=rewriteWithExpr(s.target,active,p,scope);
        s.limit=rewriteWithExpr(s.limit,active,p,scope);
        s.step=rewriteWithExpr(s.step,active,p,scope);
        if((s.kind==Statement::Assign||s.kind==Statement::Increment)&&s.name.empty()&&s.target)s.name=rootTargetName(s.target);
        expandWithStatements(s.body,p,scope,counter,active);
        expandWithStatements(s.alternative,p,scope,counter,active);
        for(auto& b:s.elseIfs){b.condition=rewriteWithExpr(b.condition,active,p,scope);expandWithStatements(b.body,p,scope,counter,active);}
        for(auto& b:s.branches){
            for(auto& c:b.conditions){c.first=rewriteWithExpr(c.first,active,p,scope);c.last=rewriteWithExpr(c.last,active,p,scope);}
            expandWithStatements(b.body,p,scope,counter,active);
        }
    }
}
}
Program compileSources(const std::string& main,const std::string& routines,const std::string* startup,const std::vector<SourceUnit>& units,const ResolveProperty& resolver,const std::vector<SpxDeclaration>& libraries){
    Program program;program.scoped=startup!=nullptr;
    const auto mentionsVirtualJoy=[](const std::string& text){
        const auto folded=lower(text);
        return folded.find("virtualjoy")!=std::string::npos||folded.find("ffbaxis")!=std::string::npos||folded.find("ffbeffectkind")!=std::string::npos;
    };
    if(mentionsVirtualJoy(main)||mentionsVirtualJoy(routines)||(startup&&mentionsVirtualJoy(*startup))||
       std::any_of(units.begin(),units.end(),[&](const auto& unit){return mentionsVirtualJoy(unit.text);} )||
       std::any_of(libraries.begin(),libraries.end(),[&](const auto& library){return mentionsVirtualJoy(library.source);} )){
        installVirtualJoy(program);program.usesVirtualJoy=true;
    }
    const auto mentionsJoystick=[](const std::string& text){
        const auto folded=lower(text);
        return folded.find("joystick")!=std::string::npos;
    };
    if(mentionsJoystick(main)||mentionsJoystick(routines)||(startup&&mentionsJoystick(*startup))||
       std::any_of(units.begin(),units.end(),[&](const auto& unit){return mentionsJoystick(unit.text);} )||
       std::any_of(libraries.begin(),libraries.end(),[&](const auto& library){return mentionsJoystick(library.source);} )){
        installJoystick(program);program.usesJoystick=true;program.usesFfbOutput=true;
    }
    const auto mentionsWiimote=[](const std::string& text){return lower(text).find("wiimote")!=std::string::npos;};
    if(mentionsWiimote(main)||mentionsWiimote(routines)||(startup&&mentionsWiimote(*startup))||
       std::any_of(units.begin(),units.end(),[&](const auto& unit){return mentionsWiimote(unit.text);})||
       std::any_of(libraries.begin(),libraries.end(),[&](const auto& library){return mentionsWiimote(library.source);}))
        installWiimote(program);
    const auto mentionsAudio=[](const std::string& text){
        const auto folded=lower(text);
        return folded.find("audio")!=std::string::npos||folded.find("sound")!=std::string::npos;
    };
    if(mentionsAudio(main)||mentionsAudio(routines)||(startup&&mentionsAudio(*startup))||
       std::any_of(units.begin(),units.end(),[&](const auto& unit){return mentionsAudio(unit.text);} )||
       std::any_of(libraries.begin(),libraries.end(),[&](const auto& library){return mentionsAudio(library.source);} )){
        installAudio(program);program.usesAudio=true;
    }
    const auto mentionsFfb=[](const std::string& text){
        const auto folded=lower(text);
        return folded.find(".ffb")!=std::string::npos||folded.find("ffbaxis")!=std::string::npos||folded.find("ffbeffectkind")!=std::string::npos;
    };
    if(mentionsFfb(main)||mentionsFfb(routines)||(startup&&mentionsFfb(*startup))||
       std::any_of(units.begin(),units.end(),[&](const auto& unit){return mentionsFfb(unit.text);} )||
       std::any_of(libraries.begin(),libraries.end(),[&](const auto& library){return mentionsFfb(library.source);} )){
        installFfbOutput(program);program.usesFfbOutput=true;
    }
    if(startup)Parser(Lexer(*startup,2).scan(),program).initialization();
    Parser(Lexer(main,0).scan(),program).main();Parser(Lexer(routines,1).scan(),program).routines();
    for(const auto& unit:units)Parser(Lexer(unit.text,unit.document).scan(),program).routines();
    std::map<std::string,int> providersByManifest;
    for(const auto& library:libraries){
        if(!library.providerEntry.empty()){
            auto existing=std::find_if(program.spxProviders.begin(),program.spxProviders.end(),
                [&](const auto& provider){return provider.binary==library.binaryPath&&provider.entry==library.providerEntry;});
            const auto index=int(existing-program.spxProviders.begin());
            if(existing==program.spxProviders.end())
                program.spxProviders.push_back({library.binaryPath,library.providerEntry,library.at,library.providerHostServices});
            else if(existing->hostServices!=library.providerHostServices)
                throw Error(library.at,"Manifestos para o mesmo Provider SPX discordam sobre HostServices.");
            providersByManifest.emplace(library.manifestPath,index);
            continue;
        }
        const auto provider=providersByManifest.find(library.manifestPath);
        const int providerIndex=provider==providersByManifest.end()?-1:provider->second;
        auto tokens=Lexer(library.source,library.at.document).scan();
        for(auto& token:tokens)token.at=library.at;
        Parser(std::move(tokens),program,true).routines();
        if(const auto& object=library.object){
            const auto name=lower(object->name);
            auto& cls=program.classes.at(name);
            cls.spxFactory="@spx-create:"+name;
            cls.spxMode=object->mode;
            Routine factory;factory.name=cls.spxFactory;factory.at=library.at;
            factory.function=factory.external=factory.fromSpx=true;
            factory.spxProvider=providerIndex;factory.spxProviderFactory=providerIndex>=0;
            factory.returnType="long";factory.library=object->library;factory.entry=object->createExport;
            program.routines.emplace(cls.spxFactory,std::move(factory));
            if(!object->cycleExport.empty()){
                cls.spxCycle="@spx-cycle:"+name;
                Routine cyc;cyc.name=cls.spxCycle;cyc.at=library.at;
                cyc.external=cyc.fromSpx=true;
                cyc.library=object->library;cyc.entry=object->cycleExport;
                Parameter selfParam;
                selfParam.name="self";
                selfParam.type="long";
                selfParam.byRef=false;
                cyc.parameters.push_back(std::move(selfParam));
                program.routines.emplace(cls.spxCycle,std::move(cyc));
            }
            for(const auto& [member,entry]:object->members){
                auto& routine=program.routines.at(name+"."+member);
                routine.external=routine.fromSpx=true;
                routine.spxProvider=providerIndex;
                routine.spxSizedStrings=object->stringCode==SpxStringCode::SizedUnicode;
                routine.unicode=routine.spxSizedStrings||object->stringCode==SpxStringCode::Unicode;
                routine.utf8=object->stringCode==SpxStringCode::Utf8;
                routine.library=object->library;routine.entry=entry;
            }
            for(const auto& [member,entry]:object->buttons){
                auto& property=cls.properties.at(member);
                if(!property.let.empty()||!property.set.empty())throw Error(library.at,"Button SPX deve ser somente leitura: "+member);
                property.spxButton="@spx-button:"+name+"."+member;
                Routine key;key.name=property.spxButton;key.at=library.at;
                key.function=key.external=key.fromSpx=true;
                key.returnType="long";key.library=object->library;key.entry=entry;key.spxProvider=providerIndex;
                program.routines.emplace(key.name,std::move(key));
            }
        }else if(const auto& mod=library.module){
            const auto name=lower(mod->name);
            for(const auto& [member,entry]:mod->members){
                auto& routine=program.routines.at(name+"."+member);
                routine.external=routine.fromSpx=true;
                routine.spxProvider=providerIndex;
                routine.spxSizedStrings=mod->stringCode==SpxStringCode::SizedUnicode;
                routine.unicode=routine.spxSizedStrings||mod->stringCode==SpxStringCode::Unicode;
                routine.utf8=mod->stringCode==SpxStringCode::Utf8;
                routine.library=mod->library;routine.entry=entry;
            }
        }else if(!library.routineName.empty()){
            auto& routine=program.routines.at(library.routineName);
            routine.spxProvider=providerIndex;
            routine.spxSizedStrings=library.stringCode==SpxStringCode::SizedUnicode;
            routine.unicode=routine.spxSizedStrings||library.stringCode==SpxStringCode::Unicode;
            routine.utf8=library.stringCode==SpxStringCode::Utf8;
        }
    }
    bindSourceDeclarations(program);
    std::set<const Expr*> visited;encodeLiterals(program.statements,program.stringCode,visited);
    basicNames(program.statements,program);
    for(auto& [name,routine]:program.routines){
        encodeLiterals(routine.body,program.stringCode,visited);
        basicNames(routine.body,program);
        for(const auto& bound:{routine.arrayResult.lowerExpression,routine.arrayResult.upperExpression}){
            encodeLiterals(bound,program.stringCode,visited);basicNames(bound,program);
        }
        for(auto& parameter:routine.parameters){encodeLiterals(parameter.defaultExpression,program.stringCode,visited);basicNames(parameter.defaultExpression,program);}
    }
    auto encodeDefinitions=[&](auto& definitions){for(auto& [name,definition]:definitions){encodeLiterals(definition.lowerExpression,program.stringCode,visited);encodeLiterals(definition.upperExpression,program.stringCode,visited);basicNames(definition.lowerExpression,program);basicNames(definition.upperExpression,program);}};
    encodeDefinitions(program.arrays);
    for(auto& [name,type]:program.types)for(auto& field:type.fields){auto& d=field.definition;encodeLiterals(d.lowerExpression,program.stringCode,visited);encodeLiterals(d.upperExpression,program.stringCode,visited);basicNames(d.lowerExpression,program);basicNames(d.upperExpression,program);}
    for(auto& [name,cls]:program.classes)for(auto& field:cls.fields){
        encodeLiterals(field.initial.expression,program.stringCode,visited);basicNames(field.initial.expression,program);
    }
    for(auto& [name,definition]:program.constants){encodeLiterals(definition.expression,program.stringCode,visited);basicNames(definition.expression,program);}
    for(auto& [name,routine]:program.routines){
        encodeDefinitions(routine.locals);
        for(auto& [local,definition]:routine.constants){encodeLiterals(definition.expression,program.stringCode,visited);basicNames(definition.expression,program);}
        if(program.variables.count(name)||program.arrays.count(name)||program.constants.count(name))throw Error(routine.at,"Nome usado por variavel/Const global e Sub/Function: "+name);
        for(const auto& [local,key]:routine.localDefinitions)if(detail::localName(&routine,local))
            throw Error(program.routines.at(key).at,"Nome local ja utilizado: "+local);
    }
    Routine moduleScope;moduleScope.at.document=1;
    auto startupScope=program.scoped?&program.routines.at(Program::Initialization):nullptr;
    for(const auto& [key,routine]:program.routines)if(detail::filePrivate(routine)){
        auto exported=program.routines.find(routine.shortName);
        if(exported!=program.routines.end()&&exported->second.at.document==routine.at.document)
            throw Error(routine.at,"Sub/Function ja declarada neste fonte: "+routine.shortName);
    }
    for(const auto& [name,group]:program.enums){
        if(program.types.count(name)||program.classes.count(name)||program.modules.count(name)||program.variables.count(name)||
           program.arrays.count(name)||program.constants.count(name)||program.routines.count(name))
            throw Error(group.at,"Nome de Enum ja utilizado: "+name);
        Routine owner;
        auto scope=enumScope(program,group,owner);
        for(const auto& member:group.members)resolveConstant(program.constants.at(member),program,scope,resolver,0);
    }
    for(auto& [name,definition]:program.constants){
        if(!definition.enumGroup.empty())continue;
        auto qualified=name.find('.');if(qualified!=std::string::npos&&program.modules.count(name.substr(0,qualified))){
            Routine owner;owner.owner=name.substr(0,qualified);owner.at=definition.at;resolveConstant(definition,program,&owner,resolver,0);continue;
        }
        auto scope=!program.scoped?nullptr:program.routineConstants.count(name)?&moduleScope:program.publicNames.count(name)?startupScope:nullptr;
        resolveConstant(definition,program,scope,resolver,0);
    }
    for(auto& [name,routine]:program.routines)for(auto& [local,definition]:routine.constants)resolveConstant(definition,program,&routine,resolver,0);
    for(auto& [name,type]:program.types){if(program.variables.count(name)||program.arrays.count(name)||program.constants.count(name)||program.routines.count(name))throw Error(type.at,"Nome de Type ja utilizado: "+name);resolveType(name,program,resolver);}
    for(auto& [name,cls]:program.classes){
        if(program.types.count(name)||program.variables.count(name)||program.arrays.count(name)||program.constants.count(name)||program.routines.count(name))throw Error(cls.at,"Nome de classe ja utilizado: "+name);
        Routine owner;owner.owner=name;owner.at=cls.at;
        for(const auto& [propertyName,property]:cls.properties){
            if(program.classes.count(property.type)){
                if(!program.classes.at(property.type).instantiable())throw Error(property.at,"Objeto Singleton nao pode ser usado como tipo de propriedade: "+property.type);
                if(!property.let.empty())throw Error(property.at,"Use Property Set para receber um objeto.");
            }else if(!property.set.empty()||(!detail::supportedType(property.type)&&!program.types.count(property.type)))
                throw Error(property.at,"Property Set requer uma classe; Get/Let de valor requerem um tipo de valor.");
        }
        for(auto& field:cls.fields){
            if(program.classes.count(field.type)){
                if(!program.classes.at(field.type).instantiable())throw Error(field.at,"Objeto Singleton nao pode ser usado como tipo de campo: "+field.type);
                if(field.initial.expression)throw Error(field.at,"Inicialize o campo de objeto com Set em Initialize.");
            }else if(!detail::supportedType(field.type)&&!program.types.count(field.type))throw Error(field.at,"Tipo de campo de classe desconhecido: "+field.type);
            if(field.initial.expression)resolveConstant(field.initial,program,&owner,resolver,0);
        }
    }
    for(const auto& [name,module]:program.modules)if(program.types.count(name)||program.variables.count(name)||program.arrays.count(name)||program.constants.count(name)||program.routines.count(name))throw Error(module.at,"Nome de modulo ja utilizado: "+name);
    auto requireType=[&](const std::string& type,Location at){
        if(fixedStringUnits(type)){binarySize(type,program,at);return;}
        if(auto it=program.classes.find(type);it!=program.classes.end()&&!it->second.instantiable())throw Error(at,"Objeto Singleton nao pode ser usado como tipo: "+type);
        if(!detail::supportedType(type)&&!detail::objectType(type)&&!program.types.count(type)&&!program.classes.count(type))throw Error(at,"Tipo desconhecido: "+type);
    };
    for(auto& [name,definition]:program.arrays){
        if(program.classes.count(definition.type))throw Error(definition.at,"Array de referencias nao suportado.");
        requireType(definition.type,definition.at);
        Routine module;Routine* scope=program.scoped&&program.publicNames.count(name)?startupScope:nullptr;
        if(auto found=program.moduleVariables.find(name);found!=program.moduleVariables.end()){module.at=found->second.at;module.owner=found->second.owner;scope=&module;}
        resolveBounds(definition,program,scope,resolver);
    }
    for(auto& [name,routine]:program.routines){
        if(routine.function)requireType(routine.returnType,routine.at);
        if(routine.arrayResult.array){
            if(detail::objectType(routine.returnType)||program.classes.count(routine.returnType))throw Error(routine.at,"Retorno array de objetos nao e suportado.",ErrorCode::TypeMismatch);
            resolveBounds(routine.arrayResult,program,program.scoped?&moduleScope:nullptr,resolver);
        }
        bool hasText=routine.returnType=="string"||std::any_of(routine.parameters.begin(),routine.parameters.end(),[](const Parameter& parameter){return parameter.type=="string";});
        if(routine.external&&hasText){
            if(routine.fromSpx){
                const bool hasByRefText=std::any_of(routine.parameters.begin(),routine.parameters.end(),[](const Parameter& p){return p.type=="string"&&p.byRef;});
                if(hasByRefText&&(routine.utf8||routine.unicode!=(program.stringCode==StringCode::Unicode)))
                    throw Error(routine.at,"Parametro ByRef String em SPX requer StringCode igual a Option String Code "+std::string(stringCodeName(program.stringCode))+".",ErrorCode::Encoding);
            }else if(routine.unicode!=(program.stringCode==StringCode::Unicode)){
                throw Error(routine.at,"Declare ANSI/Unicode incompativel com Option String Code "+std::string(stringCodeName(program.stringCode))+".",ErrorCode::Encoding);
            }
        }
        if(routine.external&&routine.function&&!detail::supportedType(routine.returnType))throw Error(routine.at,"Retorno Declare requer tipo escalar ou String.",ErrorCode::TypeMismatch);
        for(const auto& parameter:routine.parameters){
            if(routine.external&&parameter.type=="any"){
                if(!parameter.byRef)throw Error(parameter.at,"Any com ByVal e proibido.");
                if(parameter.optional)throw Error(parameter.at,"Any nao aceita Optional.");
                continue;
            }
            if(parameter.type=="any"){if(parameter.array||parameter.optional)throw Error(parameter.at,"Any BASIC requer parametro escalar obrigatorio.",ErrorCode::TypeMismatch);continue;}
            requireType(parameter.type,parameter.at);
            if((detail::objectType(parameter.type)||program.classes.count(parameter.type))&&(routine.external||parameter.array||parameter.optional))throw Error(parameter.at,"Objeto em parametro requer referencia escalar BASIC obrigatoria.",ErrorCode::TypeMismatch);
            if(routine.external&&parameter.array&&((!routine.fromSpx&&!parameter.byRef)||parameter.type=="string"))throw Error(parameter.at,"Array Declare requer ByRef e elementos de largura fixa.",ErrorCode::TypeMismatch);
            if(routine.external&&!parameter.byRef&&program.types.count(parameter.type))throw Error(parameter.at,"Type na interface DLL deve ser ByRef.",ErrorCode::TypeMismatch);
        }
        for(const auto& [local,definition]:routine.locals)if((!program.classes.count(definition.type)&&!detail::collectionType(definition.type))||definition.array)requireType(definition.type,definition.at);
        for(auto& [local,definition]:routine.locals)resolveBounds(definition,program,&routine,resolver);
        for(auto& param:routine.parameters)if(param.optional){requireConstant(param.defaultExpression,program,&routine,resolver);validateExpr(param.defaultExpression,program,&routine,resolver);validateAssignment(param.defaultExpression,param.type,program,&routine,param.at);param.defaultValue=detail::convert(constantValue(param.defaultExpression,program,&routine),param.type,param.at);}
    }
    size_t withCounter=0;
    expandWithStatements(program.statements,program,nullptr,withCounter);
    for(auto& [name,routine]:program.routines)expandWithStatements(routine.body,program,&routine,withCounter);
    validateStatements(program.statements,program,nullptr,resolver);
    validateStatements(program.moduleDefaults,program,nullptr,resolver);
    for(auto& [name,routine]:program.routines)validateStatements(routine.body,program,&routine,resolver);
    std::function<void(const Expression&,const Routine*)> annotate;
    annotate=[&](const Expression& e,const Routine* scope){if(!e)return;for(const auto& arg:e->args)annotate(arg,scope);e->valueType=expressionType(e,program,scope);};
    std::function<void(const std::vector<Statement>&,const Routine*)> statements;
    statements=[&](const std::vector<Statement>& body,const Routine* scope){
        for(const auto& s:body){
            annotate(s.expression,scope);annotate(s.target,scope);annotate(s.limit,scope);annotate(s.step,scope);
            statements(s.body,scope);statements(s.alternative,scope);
            for(const auto& branch:s.elseIfs){annotate(branch.condition,scope);statements(branch.body,scope);}
            for(const auto& branch:s.branches){for(const auto& c:branch.conditions){annotate(c.first,scope);annotate(c.last,scope);}statements(branch.body,scope);}
        }
    };
    statements(program.statements,nullptr);for(const auto& entry:program.routines)statements(entry.second.body,&entry.second);
    detail::lowerProgram(program);
    detail::expandLocalDefinitions(program);
    detail::validateWorkers(program);
    return program;
}
Program compile(const std::string& source,const ResolveProperty& resolver){return compile(source,std::string(),resolver);}
Program compile(const std::string& main,const std::string& routines,const ResolveProperty& resolver){return compileSources(main,routines,nullptr,{},resolver);}
Program compile(const std::string& main,const std::string& routines,const std::string& initialization,const ResolveProperty& resolver){return compileSources(main,routines,&initialization,{},resolver);}
}
