#include "Core/Script.h"
#include "Core/Date.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
namespace fs=std::filesystem;
void check(bool value,const char* detail){if(!value)throw std::runtime_error(detail);}
struct Temp {
    fs::path path;
    Temp(){
        auto parent=fs::temp_directory_path();const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(int i=0;i<100&&!path.has_filename();++i){auto candidate=parent/("scriptpie-files-"+std::to_string(stamp)+"-"+std::to_string(i));if(fs::create_directory(candidate))path=candidate;}
        check(!path.empty(),"exclusive temporary directory");
    }
    ~Temp(){if(!path.empty()){std::error_code error;fs::remove_all(path,error);}}
};
std::string quoted(const fs::path& path){return "\""+path.u8string()+"\"";}
std::string contents(const fs::path& path){std::ifstream file(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(file),{});}
pie::Program compile(const std::string& source){return pie::compile(source,[](auto&,auto&){return false;});}
void run(const std::string& source){pie::Runtime runtime(compile(source));runtime.cycle({});}
void expectScriptRuntime(const std::string& source,pie::ErrorCode expected){
    try{run(source);}catch(const pie::Error& error){
        if(error.code!=expected)throw std::runtime_error("expected error "+std::to_string(int(expected))+", got "+std::to_string(int(error.code))+": "+error.what());
        return;
    }
    throw std::runtime_error("expected runtime error: "+source);
}
void expectRuntime(const std::string& source,pie::ErrorCode expected){expectScriptRuntime("Dim ok As Boolean\nok = "+source+"\n",expected);}
void expectCompile(const std::string& source){
    try{compile(source);}catch(const pie::Error&){return;}
    throw std::runtime_error("expected compile error: "+source);
}
void writeFixture(const fs::path& path,const std::string& bytes){
    std::ofstream file(path,std::ios::binary);
    check(bool(file.write(bytes.data(),std::streamsize(bytes.size()))),"prepare byte fixture");
}
void testJson(const fs::path& directory){
    const auto config=directory/fs::u8path(u8"perfil de ação.json"),bad=directory/"bad-json.txt", wide=directory/"json-wide.txt", ansi=directory/"json-ansi.txt";
    writeFixture(bad,std::string("\xc3\x28",2));
    writeFixture(wide,std::string("\xff\xfe" "X\0\r\0\n\0",8));
    writeFixture(ansi,"a\xe7\xe3o");
    const auto script=std::string(R"(Dim Dados As New Json
Dados.Parse("{""nome"":""Controle"",""sensibilidade"":1.5,""id"":9007199254740993,""arvore"":[null,{""n"":true}],""a.b"":""\uD83D\uDE00""}")
Dim Original As Double = Dados.GetDouble("sensibilidade")
Dim Emoji As String = Dados.GetString("a.b")
Dados.SetDouble("sensibilidade", 2.0)
Dados.SetString("mensagem", "Olá" & Chr(0) & vbCrLf)
Dados.SetBoolean("ativo", True)
Dados.SetNull("nulo")
Dados.SetLong("minimo", -9223372036854775808)
Dim TemNulo As Boolean = Dados.Has("nulo") And Dados.IsNull("nulo")
Dim CaixaExata As Boolean = Not Dados.Has("Nome")
Dados.SetString("temporario", "apagar")
Dim Apagou As Boolean = Dados.Remove("temporario") And Not Dados.Remove("temporario")
Dim Compacto As String = Dados.Stringify()
Dim Recuado As String = Dados.Stringify(True)
Json.Parse("[true,null,1e+3]")
Dim GlobalIndependente As String = Json.Stringify()
)")+"Files.WriteText("+quoted(config)+", Recuado)\n"+
        "Files.WriteText("+quoted(config)+", Compacto, \"UTF-8\", True)\n"+
        "Dim Relido As New Json\nRelido.Parse(Files.ReadText("+quoted(config)+"))\n"+R"(Dim Exato As Long = Relido.GetLong("id")
Dim Minimo As Long = Relido.GetLong("minimo")
Dim Alterado As Double = Relido.GetDouble("sensibilidade")
Dim Ativo As Boolean = Relido.GetBoolean("ativo")
Dim Controle As String = Relido.GetString("nome")
Dim Nul As Boolean = Relido.GetString("mensagem")(4) = Chr(0)
Dim ErroParse As Long
Dim ErroTipo As Long
Dim ErroChave As Long
Dim ErroUtf As Long
On Error Resume Next
Relido.Parse("{""id"":1,}")
ErroParse = Err.Number
Dim Preservado As Long = Relido.GetLong("id")
Dim Errado As String = Relido.GetString("nulo")
ErroTipo = Err.Number
Dim Ausente As Long = Relido.GetLong("ID")
ErroChave = Err.Number
)"+"Dim Invalido As String = Files.ReadText("+quoted(bad)+")\nErroUtf = Err.Number\n"+
        "Dim TextoWide As String = Files.ReadText("+quoted(wide)+", \"UTF-16LE\")\n"+
        "Dim TextoAnsi As String = Files.ReadText("+quoted(ansi)+", \"ANSI\")\n";
    pie::Runtime runtime(compile(script));runtime.cycle({});
    const auto& values=runtime.variables();
    auto n=[&](const char* name){return std::get<int64_t>(values.at(name));};
    auto t=[&](const char* name){return pie::display(values.at(name));};
    auto b=[&](const char* name){return pie::truth(values.at(name));};
    check(t("controle")=="Controle"&&t("emoji")==u8"😀"&&std::get<double>(values.at("original"))==1.5&&std::get<double>(values.at("alterado"))==2.0,"Json parses, edits and reloads UTF-8, float and escaped surrogate pair");
    check(n("exato")==9007199254740993LL&&n("preservado")==n("exato")&&n("minimo")==INT64_MIN&&b("nul")&&b("temnulo")&&b("caixaexata")&&b("ativo")&&b("apagou"),"exact integers, atomic Parse, exact key names, NUL, null, Boolean and removal");
    check(n("erroparse")==5&&n("errotipo")==13&&n("errochave")==9&&n("erroutf")==1005,"bad syntax, wrong kind, missing key and invalid UTF-8 are distinct");
    check(t("globalindependente")=="[true,null,1e+3]"&&t("recuado").find('\n')!=std::string::npos&&contents(config)==t("compacto")&&t("compacto").find("[null,{\"n\":true}]")!=std::string::npos,"global array, nested values, optional formatting and exact UTF-8 bytes");
    check(t("textowide")=="X\r\n"&&t("textoansi")==u8"ação","text file converts encodings and keeps line endings");
    expectRuntime("Files.WriteText("+quoted(config)+", \"novo\")",pie::ErrorCode::DeviceIo);
    check(contents(config)==t("compacto"),"WriteText without overwrite leaves existing file intact");
    expectCompile("Json.SetLong(\"id\", \"123\")\n");
    expectCompile("Json.GetString()\n");
    expectCompile("Json.Stringify(1)\n");
    for(const auto* invalid:{"[01]","[1.]","[true,]","[null] texto","{\"x\":1,\"x\":2}","\"\\uD800\""}){
        auto literal=std::string("\"");for(char c:std::string(invalid)){literal+=c;if(c=='\"')literal+=c;}literal+='\"';
        expectRuntime("Json.Parse("+literal+")",pie::ErrorCode::InvalidArgument);
    }
    writeFixture(config,"\xef\xbb\xbf{}\r\n");
    pie::Runtime textReader(compile("Dim Lido As String = Files.ReadText("+quoted(config)+")\n"));textReader.cycle({});
    check(pie::display(textReader.variables().at("lido"))=="{}\r\n","UTF-8 BOM is removed without normalizing CRLF");
}
void testStreams(const fs::path& directory){
    const auto text=directory/fs::u8path(u8"linhas ação.csv"),utf16=directory/"wide.txt",bad=directory/"bad-utf8.txt";
    const auto output=directory/"stream-log.txt",data=directory/"stream-binary.dat",onlyBom=directory/"only-bom.txt";
    writeFixture(onlyBom,"\xef\xbb\xbf");
    writeFixture(text,"\xef\xbb\xbf" u8"ação\r\n\nA\rB\nfinal");
    writeFixture(utf16,std::string("\xff\xfe" "A\0\r\0\n\0B\0",10));
    writeFixture(bad,std::string("\xc3\n",2));
    const auto source=std::string(R"(Dim Padrao As Boolean = Stream.Mode = "Read" And Stream.Encoding = "UTF-8" And Stream.NewLine = vbCrLf And Not Stream.IsOpen
Dim Linha As String
)")+"Stream.File = "+quoted(text)+"\n"+R"(Dim Inicio As String = Stream.ReadLine()
Dim Pos As Long = Stream.Position
Dim Vazia As Boolean = Not Stream.Eof And Len(Stream.ReadLine()) = 0
Dim Outro As New Stream
Outro.Encoding = "UTF-16LE"
)"+"Outro.File = "+quoted(utf16)+"\n"+R"(Dim Independente As String = Outro.ReadLine() & Outro.ReadLine()
Dim Resto As String
While Not Stream.Eof
    Linha = Stream.ReadLine()
    Resto = Resto & Linha & "|"
Wend
Dim Fim As Boolean = Stream.Eof
Dim Mantida As String = Linha
Stream.Seek(0)
Dim Rebobinou As String = Stream.ReadLine()
)"+"Stream.File = "+quoted(text)+"\n"+R"(Dim Reabriu As String = Stream.ReadLine()
Stream.File = ""
Dim Fechou As Boolean = Not Stream.IsOpen And Stream.File = ""
Stream.Mode = "Write"
)"+"Stream.File = "+quoted(output)+"\n"+R"(Stream.WriteLine("Olá")
Stream.Flush()
Stream.Close()
Stream.Mode = "Append"
)"+"Stream.File = "+quoted(output)+"\n"+R"(Stream.NewLine = vbLf
Stream.WriteLine("LF")
Stream.NewLine = vbCr
Stream.WriteLine("CR")
Stream.Close()
Stream.Mode = "Read"
)"+"Stream.File = "+quoted(bad)+"\n"+R"(Dim Codec As Long
Dim Excedeu As Long
On Error Resume Next
Linha = Stream.ReadLine()
Codec = Err.Number
Dim OutraLinha As String = Stream.ReadLine()
Excedeu = Err.Number
)"+"Stream.File = "+quoted(onlyBom)+"\n"+R"(Dim SemLinha As Boolean = Stream.Eof And Stream.Position = 0
Dim Marcador(0 To 2) As Byte
Dim BytesDoBom As Long = Stream.ReadBytes(Marcador())
Dim FalhaQuebra As Long
Stream.NewLine = "invalida"
FalhaQuebra = Err.Number
)";
    pie::Runtime rt(compile(source));rt.cycle({});
    auto s=[&](const char* key){return pie::display(rt.variables().at(key));};
    auto n=[&](const char* key){return std::get<int64_t>(rt.variables().at(key));};
    auto b=[&](const char* key){return std::get<bool>(rt.variables().at(key));};
    check(b("padrao")&&s("inicio")==u8"ação"&&n("pos")==11&&b("vazia")&&s("independente")=="AB","default UTF-8, BOM and byte position, empty line, isolated UTF-16 stream");
    check(s("resto")=="A|B|final|"&&b("fim")&&s("mantida")=="final"&&s("reabriu")==u8"ação"&&s("rebobinou")==u8"ação"&&b("fechou"),"mixed line endings, final line without newline, EOF, reset by File and Seek");
    check(contents(output)==u8"Olá\r\nLF\nCR\r"&&n("codec")==1005&&n("excedeu")==62,"exact default and configurable separators, append, invalid UTF-8 and ReadLine EOF error");
    check(b("semlinha")&&n("bytesdobom")==3,"BOM-only text is EOF without consuming the bytes");
    check(n("falhaquebra")==5&&pie::display(rt.inspectedVariables().at("stream.newline"))=="\r","invalid separator leaves the current NewLine configured");
    const auto binary=std::string(R"(Type Registro
    Id As Long
End Type
Dim R As Registro
Dim Buffer(-2 To 0) As Byte
Buffer(-2) = 17
Stream.Mode = "Write"
)")+"Stream.File = "+quoted(data)+"\n"+R"(R.Id = 4000000000
Stream.WriteType(R)
Stream.WriteBytes(Buffer(), 1)
Stream.Close()
Stream.Mode = "Read"
)"+"Stream.File = "+quoted(data)+"\n"+R"(R.Id = 0
Dim RegistroLido As Boolean = Stream.ReadType(R)
Dim IdLido As Long = R.Id
Dim Qt As Long = Stream.ReadBytes(Buffer())
Dim Ultimo As Long = Buffer(-2)
Dim SemMais As Boolean = Not Stream.ReadType(R)
Dim SemBytes As Long = Stream.ReadBytes(Buffer())
Stream.Seek(8)
Dim Truncado As Long
On Error Resume Next
Stream.ReadType(R)
Truncado = Err.Number
Dim Intacto As Long = R.Id
)";
    pie::Runtime rb(compile(binary));rb.cycle({});auto v=rb.variables();
    check(pie::truth(v.at("registrolido"))&&std::get<int64_t>(v.at("idlido"))==4000000000LL&&std::get<int64_t>(v.at("qt"))==1&&std::get<int64_t>(v.at("ultimo"))==17,"stream Type and partial Byte chunks preserve layout and array base");
    check(pie::truth(v.at("semmais"))&&std::get<int64_t>(v.at("sembytes"))==0&&std::get<int64_t>(v.at("truncado"))==57&&std::get<int64_t>(v.at("intacto"))==4000000000LL,"binary EOF is distinct from a truncated record; invalid read does not mutate target");
    rb.finishObjects();check(!pie::truth(rb.inspectedVariables().at("stream.isopen")),"finishObjects closes the global stream promptly");
    expectCompile("Stream.Position = 4\n");
    expectCompile("Stream.File = 4\n");
    expectCompile("Dim L As String\nStream.TryReadLine(L)\n");
    expectCompile("Dim L As String = Stream.ReadLine(1)\n");
    expectCompile("Dim B(1) As Long\nStream.ReadBytes(B())\n");
}
void testFixedStrings(const fs::path& directory){
    const auto record=directory/"fixed-record.bin",array=directory/"fixed-array.bin",bad=directory/"fixed-bad.bin";
    const std::string exact("\x2A" "AX\0\0\0\0\0\x78\x56\x34\x12",12);
    const std::string slots("ABCD\0x\0\0Z\0",10);
    auto corrupt=exact;corrupt[4]=1;writeFixture(bad,corrupt);
    pie::Runtime runtime(compile("Option String Code ANSI\nType ConfigFixa Pack 4\n"
        "    Tag As Byte\n    Nome As String * 3\n    Valor As Integer\nEnd Type\n"
        "Dim Perfil As ConfigFixa\nDim Lido As ConfigFixa\nDim Tabela(0 To 1) As String * 4\nDim Carregada() As String * 4\n"
        "Dim Vazio As Boolean\nDim Tam As Long\nDim Bytes As Long\nDim Espaco As Long\nDim NomeBytes As Long\nDim Origem As Long\nDim ErroTerm As Long\nDim ErroLeitura As Long\nDim Simbolo As String\nDim Total As Long\n"
        "Vazio = Perfil.Nome = Chr(0) & Chr(0) & Chr(0)\n"
        "Perfil.Tag = 42\nPerfil.Valor = 0x12345678\nPerfil.Nome = \"abcde\"\nPerfil.Nome = \"A\"\nPerfil.Nome(2) = \"X\"\n"
        "Simbolo = Perfil.Nome(2)\nTam = Len(Perfil.Nome)\nBytes = LenB(Perfil.Nome)\nNomeBytes = SizeOf(Perfil.Nome)\n"
        "Tabela(0) = \"ABCDE\"\nTabela(1) = \"x\"\nTabela(1)(4) = \"Z\"\n"
        "Espaco = SizeOf(Tabela())\n"
        "Files.WriteType("+quoted(record)+", Perfil)\nFiles.ReadType("+quoted(record)+", Lido)\n"
        "ReDim Carregada(4 To 4)\nFiles.WriteArray("+quoted(array)+", Tabela())\nFiles.ReadArray("+quoted(array)+", Carregada())\n"
        "Origem = LBound(Carregada)\nFor Each Item As String In Carregada\n    Total = Total + Len(Item)\nNext Item\n"
        "On Error Resume Next\nPerfil.Nome(4) = \"z\"\nErroTerm = Err.Number\n"
        "Files.ReadType("+quoted(bad)+", Lido)\nErroLeitura = Err.Number\n"));
    runtime.cycle({});const auto& vars=runtime.variables();
    auto number=[&](const char* key){return std::get<int64_t>(vars.at(key));};
    check(contents(record)==exact,"ANSI Type with explicit Pack preserves terminator and alignment");
    check(contents(array)==slots,"fixed strings contiguous, protected NUL in each element");
    check(pie::truth(vars.at("vazio"))&&pie::display(vars.at("simbolo"))=="X","zero initialization and direct field indexing");
    check(number("tam")==3&&number("bytes")==3&&number("nomebytes")==4&&number("espaco")==10,"Length excludes terminator, layout includes it");
    check(number("origem")==4&&number("total")==8,"dynamic array persistence retains lower bound and supports For Each");
    auto loaded=runtime.arraySnapshots().at("carregada");
    check(std::get<pie::StringValue>(loaded.elements[1]).str()==std::string("x\0\0Z",4),"fixed array bytes survive load");
    const auto& after=std::get<pie::RecordValue>(vars.at("lido")).bytes;
    check(std::string(after.begin(),after.end())==exact&&number("erroterm")==9&&number("erroleitura")==1005,"immutable terminator and rejected malformed read without modifying record");

    const auto unicode=directory/"fixed-unicode.bin",invalid=directory/"fixed-unicode-bad.bin";
    const std::string utf16("A\0\0\0\0\0\x3D\xD8\0\xDE\0\0",12);
    auto invalidData=utf16;invalidData[5]=1;writeFixture(invalid,invalidData);
    pie::Runtime wide(compile(u8"Dim Destaques(0 To 1) As String * 2\nType Agrupado Pack 4\n    Marca As Byte\n    Nomes(0 To 1) As String * 2\nEnd Type\nDim Grupo As Agrupado\n"
        "Dim Posicao As Long\nDim Tamanho As Long\nDim Nulo As Boolean\nDim Falha As Long\n"
        "Destaques(0) = \"A😀\"\nDestaques(1) = \"😀Z\"\n"
        "Grupo.Nomes(0) = Destaques(0)\nGrupo.Nomes(1) = Destaques(1)\n"
        "Posicao = OffsetOf(Agrupado, \"Nomes\")\nTamanho = SizeOf(Grupo)\nNulo = Grupo.Nomes(0)(2) = Chr(0)\n"
        "Files.WriteArray("+quoted(unicode)+", Grupo.Nomes)\nOn Error Resume Next\nFiles.ReadArray("+quoted(invalid)+", Destaques())\nFalha = Err.Number\n"));
    wide.cycle({});const auto& values=wide.variables();
    check(contents(unicode)==utf16,"Unicode truncation does not split a surrogate pair; fixed field array serializes per element");
    check(std::get<int64_t>(values.at("posicao"))==2&&std::get<int64_t>(values.at("tamanho"))==14,"UTF-16 alignment is the unit width, not field size");
    check(std::get<int64_t>(values.at("falha"))==1005&&pie::truth(values.at("nulo")),"Unicode character indexing and validated array read");
    check(std::get<pie::StringValue>(wide.arraySnapshots().at("destaques").elements[0]).str()==utf16.substr(0,4),"invalid terminator leaves array unchanged");
    expectCompile("Dim x(0 To 1) As String * 0\n");
    expectCompile("Dim x(0 To 1) As String * 1.5\n");
    expectCompile("Dim x() As String * 524289\n");
    expectCompile("Type Bad\n    Nome As String\nEnd Type\n");
}
void testBinaryFiles(const fs::path& directory){
    const std::string types="Type Config Pack 4\n    Tag As Byte\n    Ativo As Boolean\n    Eixo As Integer\nEnd Type\n"
        "Type Bloco\n    Pontos(1 To 2) As Short\n    Item As Config\nEnd Type\n";
    const auto record=directory/"config.bin",array=directory/"array.bin",field=directory/"field.bin",list=directory/"list.bin",empty=directory/"empty-array.bin";
    const auto badRecord=directory/"bad-config.bin",badArray=directory/"bad-array.bin",odd=directory/"incomplete-array.bin";
    const std::string rawType("\xaa\x01\0\0\x78\x56\x34\x12",8),rawArray("\xfe\xff\x34\x12\x07\0",6);
    auto corrupt=rawType;corrupt[1]=2;
    writeFixture(badRecord,corrupt);writeFixture(badArray,std::string("\0\x02",2));writeFixture(odd,"X");
    pie::Runtime runtime(compile(types+
        "Dim Perfil As Config\nDim Lido As Config\nDim Conjunto As Bloco\nDim Outros(0 To 1) As Config\nDim Pares(-2 To 0) As Short\nDim Variavel() As Short\nDim SemItens() As Short\nDim Novo() As Short\nDim Marcados() As Boolean\n"
        "Dim Anterior As Boolean\nDim Comprimento As Long\nDim Origem As Long\nDim Apagado As Long\nDim ErroType As Long\nDim ErroArray As Long\nDim ErroTamanho As Long\nDim ErroFixo As Long\nDim ErroCopia As Long\n"
        "Perfil.Tag = 170\nPerfil.Ativo = True\nPerfil.Eixo = 0x12345678\n"
        "Files.WriteType("+quoted(record)+", Perfil)\nFiles.ReadType("+quoted(record)+", Lido)\n"
        "Files.ReadType("+quoted(record)+", Conjunto.Item)\nFiles.ReadType("+quoted(record)+", Outros(1))\n"
        "Files.WriteType("+quoted(record)+", Conjunto.Item, True)\nFiles.WriteArray("+quoted(list)+", Outros())\n"
        "Pares(-2) = -2\nPares(-1) = 0x1234\nPares(0) = 7\n"
        "Files.WriteArray("+quoted(array)+", Pares())\nFiles.ReadArray("+quoted(array)+", Novo())\n"
        "ReDim Variavel(-5 To -5)\nFiles.ReadArray("+quoted(array)+", Variavel())\n"
        "Comprimento = Variavel.Length\nOrigem = LBound(Variavel)\n"
        "Conjunto.Pontos(1) = -2\nConjunto.Pontos(2) = 0x1234\nFiles.WriteArray("+quoted(field)+", Conjunto.Pontos)\n"
        "Conjunto.Pontos(2) = 0\nFiles.ReadArray("+quoted(field)+", Conjunto.Pontos)\n"
        "Files.WriteArray("+quoted(empty)+", SemItens())\nFiles.ReadArray("+quoted(empty)+", Variavel())\nApagado = Variavel.Length\n"
        "ReDim Marcados(4 To 4)\nMarcados(4) = True\nOn Error Resume Next\n"
        "Files.ReadType("+quoted(badRecord)+", Perfil)\nErroType = Err.Number\n"
        "Files.ReadArray("+quoted(badArray)+", Marcados())\nErroArray = Err.Number\nAnterior = Marcados(4)\n"
        "Files.ReadArray("+quoted(odd)+", Novo())\nErroTamanho = Err.Number\n"
        "Files.ReadArray("+quoted(field)+", Pares())\nErroFixo = Err.Number\n"
        "Files.WriteType("+quoted(record)+", Perfil)\nErroCopia = Err.Number\n"));
    runtime.cycle({});
    const auto arrays=runtime.arraySnapshots();const auto& vars=runtime.variables();
    check(contents(record)==rawType,"Type preserves Pack padding and exact little-endian bytes");
    check(contents(array)==rawArray&&contents(field)==rawArray.substr(0,4),"array output has data only, including a fixed Type field array");
    check(contents(list)==std::string(8,'\0')+rawType,"array of Type preserves layout and element order");
    check(contents(empty).empty(),"undimensioned array writes zero bytes");
    auto matches=[&](const pie::Value& value){const auto& bytes=std::get<pie::RecordValue>(value).bytes;
        return std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size())==rawType;};
    check(matches(vars.at("lido"))&&std::get<pie::RecordValue>(vars.at("perfil")).bytes[1]==2,"ReadType preserves nonzero Boolean representation in packed records");
    check(std::get<int64_t>(arrays.at("conjunto.pontos").elements[1])==0x1234,"ReadArray restores a fixed field array");
    const auto& novo=arrays.at("novo");
    check(novo.lower==0&&novo.upper==2&&std::get<int64_t>(novo.elements[0])==-2&&std::get<int64_t>(novo.elements[2])==7,"empty dynamic target infers size and starts at zero");
    check(std::get<int64_t>(vars.at("comprimento"))==3&&std::get<int64_t>(vars.at("origem"))==-5&&std::get<int64_t>(vars.at("apagado"))==0,"dynamic resizing retains the lower bound and empty input clears dimensions");
    check(!pie::truth(vars.at("anterior"))&&arrays.at("marcados").elements.size()==2&&arrays.at("marcados").lower==4&&pie::truth(arrays.at("marcados").elements[1]),"ReadArray loads Boolean zero and nonzero bytes");
    check(std::get<int64_t>(arrays.at("pares").elements[2])==7,"fixed array is unchanged on wrong length");
    for(const auto key:{"errotype","erroarray"})check(std::get<int64_t>(vars.at(key))==0,key);
    for(const auto key:{"errotamanho","errofixo"})check(std::get<int64_t>(vars.at(key))==5,key);
    check(std::get<int64_t>(vars.at("errocopia"))==57,"binary writing requires explicit overwrite");
    expectCompile("Dim itens() As String\nFiles.WriteArray(\"x\", itens())\n");
    expectCompile("Dim itens() As String\nFiles.ReadArray(\"x\", itens())\n");
    expectCompile("Files.ReadArray(\"x\", Files.Drives())\n");
    expectCompile("Dim a As Long\nFiles.ReadType(\"x\", a)\n");
    expectCompile("Files.WriteType(\"x\", 1)\n");
}
void testExtended(const fs::path& directory){
    const auto origin=directory/"payload.src",dest=directory/"renamed.bin",out=directory/"roundtrip.bin",empty=directory/"empty.bin";
    const std::string utf16("\xff\xfe\x41\0\0\0\x3d\xd8\0\xde\0\0",12);
    writeFixture(origin,utf16);
    writeFixture(dest,"keep");
    expectRuntime("Files.Move("+quoted(origin)+", "+quoted(dest)+")",pie::ErrorCode::DeviceIo);
    check(contents(origin)==utf16&&contents(dest)=="keep","move without overwrite preserves both files");
    run("Files.Move("+quoted(origin)+", "+quoted(dest)+", True)\n");
    check(!fs::exists(origin)&&contents(dest)==utf16,"move with overwrite renames the source");
#ifdef _WIN32
    SYSTEMTIME known{};known.wYear=2020;known.wMonth=2;known.wDay=29;known.wHour=23;known.wMinute=41;known.wSecond=17;known.wMilliseconds=123;
    FILETIME timestamp{};check(SystemTimeToFileTime(&known,&timestamp)!=0,"known UTC timestamp");
    HANDLE handle=CreateFileW(dest.c_str(),FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(handle!=INVALID_HANDLE_VALUE,"open fixture for timestamp");
    auto timeSet=SetFileTime(handle,nullptr,nullptr,&timestamp);CloseHandle(handle);
    check(timeSet!=0,"set UTC timestamp");
#endif
    pie::Runtime runtime(compile("Dim raw As String\nDim bytes As Long\nDim sizeOnDisk As Long\nDim modified As Date\nDim baseName As String\nDim folder As String\nDim suffix As String\nDim free As Long\n"
        "raw = Files.ReadString("+quoted(dest)+")\nbytes = LenB(raw)\nFiles.WriteString("+quoted(out)+", raw)\n"
        "Files.WriteString("+quoted(empty)+", \"\")\nsizeOnDisk = Files.Size("+quoted(out)+")\n"
        "modified = Files.FileDateTime("+quoted(dest)+")\n"
        "baseName = Files.Name("+quoted(directory/"missing.tar.gz")+")\n"
        "suffix = Files.Extension("+quoted(directory/"missing.tar.gz")+")\n"
        "folder = Files.Parent("+quoted(directory/"missing.tar.gz")+")\n"
        "free = Files.FreeSpace("+quoted(directory.root_path())+")\n"));
    runtime.cycle({});const auto& vars=runtime.variables();
    check(std::get<int64_t>(vars.at("bytes"))==12&&std::get<int64_t>(vars.at("sizeondisk"))==12,"Unicode LenB equals exact byte count");
    check(contents(out)==utf16&&fs::file_size(empty)==0,"preserve BOM, embedded/final NUL and no hidden terminator");
    check(pie::display(vars.at("basename"))=="missing.tar.gz"&&pie::display(vars.at("suffix"))==".gz"&&
          fs::u8path(pie::display(vars.at("folder")))==directory,"path extraction without existing file");
    check(std::get<int64_t>(vars.at("free"))>=0,"free space is an integer number of bytes");
#ifdef _WIN32
    const auto time=pie::dateParts(std::get<pie::DateValue>(vars.at("modified")));
    check(time.year==2020&&time.month==2&&time.day==29&&time.hour==23&&time.minute==41&&time.second==17&&time.millisecond==123,"file modification Date is UTC");
#endif
    expectRuntime("Files.WriteString("+quoted(out)+", \"B\")",pie::ErrorCode::DeviceIo);
    check(contents(out)==utf16,"write without overwrite preserves destination");
    run("Dim txt As String = \"B\" & Chr(0)\nFiles.WriteString("+quoted(out)+", txt, True)\n");
    check(contents(out)==std::string("B\0\0\0",4),"declared final NUL retained, implicit terminator omitted on overwrite");
    const auto odd=directory/"odd.bin",ansi=directory/"ansi.bin",large=directory/"large.bin";
    const std::string rawAnsi("\x80\xff\0",3);writeFixture(odd,rawAnsi);
    run("Option String Code ANSI\nDim txt As String = Files.ReadString("+quoted(odd)+")\nFiles.WriteString("+quoted(ansi)+", txt)\n");
    check(contents(ansi)==rawAnsi,"ANSI preserves all individual bytes including odd lengths");
    writeFixture(large,std::string(1024*1024+2,'A'));
    for(const auto& test:{std::make_pair(odd,pie::ErrorCode::Encoding),std::make_pair(large,pie::ErrorCode::StringLimit)}){
        bool rejected=false;
        try{run("Dim txt As String = Files.ReadString("+quoted(test.first)+")\n");}
        catch(const pie::Error& failure){rejected=failure.code==test.second;}
        check(rejected,"reject incomplete Unicode unit or payload beyond String limit");
    }
}
}
int main(){try{
    Temp temp;auto directory=temp.path/fs::u8path(u8"config ação");auto nested=directory/"nested";
    auto first=temp.path/fs::u8path(u8"origem com espaço.txt");auto second=directory/fs::u8path(u8"cópia.TXT");
    const std::string binary("A\0Z\xff",4);{std::ofstream output(first,std::ios::binary);output.write(binary.data(),binary.size());}
    expectRuntime("Files.MkDir("+quoted(nested)+")",pie::ErrorCode::DeviceIo);
    auto program=compile("Dim lista() As String\nDim unidades() As String\nDim vazia() As String\nDim app As String\nDim local As String\nDim copiou As Boolean\nDim existe As Boolean\nDim pasta As Boolean\nDim total As Long\nDim percorridos As Long\n"
        "Files.MkDir("+quoted(nested)+", True)\nFiles.MkDir("+quoted(directory)+")\n"
        "copiou = Files.Copy("+quoted(first)+", "+quoted(second)+")\n"
        "lista = Files.Dir("+quoted(directory)+", \"*.TXT\")\n"
        "vazia = Files.Dir("+quoted(directory)+", \"*.ini\")\n"
        "unidades = Files.Drives()\napp = Files.AppPath\nlocal = Files.LocalPath\n"
        "existe = Files.FileExists("+quoted(second)+") And Not Files.FileExists("+quoted(directory)+")\n"
        "pasta = Files.DirExists("+quoted(nested)+") And Not Files.DirExists("+quoted(first)+")\n"
        "total = Files.Dir("+quoted(directory)+").Length\nFor Each item As String In Files.Dir("+quoted(directory)+")\n    percorridos++\nNext item\n");
    program.filesAppPath=directory.u8string();program.filesLocalPath=temp.path.u8string();
    pie::Runtime runtime(std::move(program));runtime.cycle({});
    auto vars=runtime.variables();auto arrays=runtime.arraySnapshots();
    for(auto key:{"copiou","existe","pasta"})check(pie::truth(vars.at(key)),key);
    check(pie::display(vars.at("app"))==directory.u8string()&&pie::display(vars.at("local"))==temp.path.u8string(),"context properties");
    check(std::get<int64_t>(vars.at("total"))==2&&std::get<int64_t>(vars.at("percorridos"))==2,"array property and For Each");
    check(arrays.at("lista").lower==0&&arrays.at("lista").elements.size()==1&&pie::display(arrays.at("lista").elements[0])==second.filename().u8string(),"Dir returns Unicode basenames with a filter");
    check(arrays.at("vazia").elements.empty(),"empty directory result");
    check(!arrays.at("unidades").elements.empty(),"drives available");
    check(contents(second)==binary,"byte-exact copy");
    expectRuntime("Files.Copy("+quoted(first)+", "+quoted(second)+")",pie::ErrorCode::DeviceIo);
    check(contents(second)==binary,"failed copy preserves destination");
    expectRuntime("Files.Copy("+quoted(second)+", "+quoted(second)+", True)",pie::ErrorCode::DeviceIo);
    check(contents(second)==binary,"copy onto itself leaves data intact");
    {std::ofstream output(first);output<<"new";}
    run("Files.Copy("+quoted(first)+", "+quoted(second)+", True)\n");
    check(contents(second)=="new","explicit overwrite");
    expectRuntime("Files.RmDir("+quoted(directory)+")",pie::ErrorCode::DeviceIo);
    expectRuntime("Files.Delete("+quoted(directory)+")",pie::ErrorCode::DeviceIo);
    expectRuntime("Files.RmDir("+quoted(second)+")",pie::ErrorCode::DeviceIo);
    expectRuntime("Files.RmDir("+quoted(temp.path.root_path())+")",pie::ErrorCode::DeviceIo);
    expectRuntime("Files.Delete("+quoted(directory/"*.TXT")+")",pie::ErrorCode::InvalidArgument);
    for(auto relative:{"file.txt","./file.txt","../file.txt","C:foo","\\file.txt"}){
        expectRuntime("Files.FileExists(\""+std::string(relative)+"\")",pie::ErrorCode::InvalidArgument);
    }
    expectRuntime("Files.FileExists("+quoted(temp.path/".."/"file.txt")+")",pie::ErrorCode::InvalidArgument);
    run("Files.Delete("+quoted(second)+")\nFiles.RmDir("+quoted(nested)+")\nFiles.RmDir("+quoted(directory)+")\n");
    check(!fs::exists(directory)&&fs::exists(first),"delete and rmdir remove only explicit targets");
    pie::Runtime recovered(compile("Dim capturado As Long\nDim semProjeto As Boolean\nOn Error Resume Next\nFiles.Delete("+quoted(second)+")\ncapturado = Err.Number\nsemProjeto = Files.AppPath = \"\"\n"));
    recovered.cycle({});
    check(std::get<int64_t>(recovered.variables().at("capturado"))==57&&pie::truth(recovered.variables().at("semprojeto")),"recoverable I/O and unsaved project path");
    expectCompile("Files.AppPath = \"C:\\\"\n");
    expectCompile("Files.Copy(\"a\", \"b\", 1)\n");
    expectCompile("Files.Drives(1)\n");
    expectCompile("Dim x As String\nx = Files.Dir(\"a\")\n");
    testExtended(temp.path);
    testBinaryFiles(temp.path);
    testFixedStrings(temp.path);
    testStreams(temp.path);
    testJson(temp.path);
    std::cout<<"PASS: Files API, exact String/Type/array payloads, validated reads, metadata and guarded file operations\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
