#include "Core/Script.h"
#include "Core/BinaryStorage.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <functional>
#include <iostream>
#ifdef SCRIPTPIE_BINARY_PROBE
#include <windows.h>
#endif
using namespace pie;
namespace {
int checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void closeEnough(double a,double b,const char* message){require(std::abs(a-b)<1e-10,message);}
bool resolver(const std::string&,PropertyInfo&){return false;}
Runtime script(const std::string& source,const std::string& routines={}){return Runtime(compile(source,routines,resolver));}
int64_t integer(const Runtime& runtime,const std::string& name){return std::get<int64_t>(runtime.variables().at(name));}
void error(const std::function<void()>& action,int code){try{action();throw std::runtime_error("expected binary error");}catch(const Error& e){if(int(e.code)!=code)std::cerr<<"Expected "<<code<<" got "<<int(e.code)<<" "<<e.what()<<"\n";require(int(e.code)==code,"binary error code");}}
const std::string packet="Type Packet\nTag As Byte\nCode As Short\nCount As Integer\nStamp As Long\nReal As Float\nExact As Double\nValid As Boolean\nEnd Type\n";
#ifdef SCRIPTPIE_BINARY_PROBE
template<class T> T procedure(HMODULE dll,const char* name){auto address=GetProcAddress(dll,name);T result;static_assert(sizeof(result)==sizeof(address));std::memcpy(&result,&address,sizeof(result));return result;}
#endif
const std::string initialize="p.Tag = 171\np.Code = -2\np.Count = 305419896\np.Stamp = 72623859790382856\np.Real = 1.5\np.Exact = -2.25\np.Valid = True\n";
std::vector<uint8_t> bytes(const Runtime& runtime,const std::string& name){auto snapshots=runtime.arraySnapshots();std::vector<uint8_t> result;for(const auto& value:snapshots.at(name).elements)result.push_back(uint8_t(std::get<int64_t>(value)));return result;}
void testLSet(){
    const std::string declarations=R"(Type Baixa
    Parte As Short
End Type
Type Alta
    Parte As Integer
    Sufixo As Byte
End Type
Type Janela
    Tag As Byte
    Dados(0 To 2) As Byte
End Type
Type Diagnostico
    Nivel As Byte
    Ok As Boolean
End Type
)";
    auto runtime=script(R"(Dim Origem As Integer = 0x12345678
Dim Pequeno As Short
Dim Grande As Integer = 0x11223344
Dim RealLido As Float
LSet Pequeno = Origem
LSet Grande = (Byte)0xAB
LSet RealLido = (Integer)0x3F800000
Dim A As Alta
Dim B As Baixa
A.Parte = 0x0A0B0C0D
A.Sufixo = 9
LSet B = A
LSet A = (Byte)0x77
Dim CampoVisto As Short = B.Parte
Dim RestoVisto As Byte = A.Sufixo
Dim Extenso As Integer = A.Parte
Dim J As Janela
J.Tag = 11
J.Dados(0) = 12
J.Dados(1) = 13
J.Dados(2) = 14
LSet J = J.Dados
Dim Curto(1 To 2) As Byte
LSet Curto() = J
Dim Destino() As Short
ReDim Destino(-2 To 0)
Destino(-1) = 0x1200
Destino(0) = 0x3456
LSet Destino() = J.Dados
Dim Vazio() As Byte
LSet Vazio() = Grande
LSet Grande = Vazio()
Dim D As Diagnostico
D.Nivel = 7
D.Ok = True
On Error Resume Next
LSet D = (Short)0x0209
Dim CodigoLSet As Long = Err.Number
Dim NivelVisto As Byte = D.Nivel
Dim SegueValido As Boolean = D.Ok
)",declarations);
    runtime.cycle({});
    require(integer(runtime,"pequeno")==0x5678&&integer(runtime,"grande")==0x112233AB,"LSet copies prefix and retains scalar suffix");
    require(number(runtime.variables().at("reallido"))==1.0,"LSet reinterprets bits without numeric cast");
    require(integer(runtime,"campovisto")==0x0C0D&&integer(runtime,"restovisto")==9&&integer(runtime,"extenso")==0x0A0B0C77,"LSet copies between Types and scalars of different sizes");
    require(bytes(runtime,"curto")==std::vector<uint8_t>({12,13}),"overlapping Type/field copy and array prefix");
    const auto arrays=runtime.arraySnapshots();auto value=[&](size_t i){return std::get<int64_t>(arrays.at("destino").elements[i]);};
    require(arrays.at("destino").lower==-2&&arrays.at("destino").upper==0&&value(0)==0x0E0D&&value(1)==0x120E&&value(2)==0x3456,"LSet does not resize and preserves partial element plus tail");
    require(arrays.at("vazio").elements.empty(),"LSet never dimensions an empty array");
    require(integer(runtime,"codigolset")==0&&integer(runtime,"nivelvisto")==9&&truth(runtime.variables().at("seguevalido")),"LSet accepts non-zero Boolean and preserves the other copied byte");
    error([]{script("Const n As Short = 1\nLSet n = 2\n");},13);
    error([]{script("Dim a As Long\nLSet a = \"String\"\n");},13);
    const std::string fixedDecl=R"(Type TipoBytes
    Dados(0 To 3) As Byte
End Type
Type TipoUnidades
    Unidades(0 To 3) As UShort
End Type
Type ComTexto
    Texto As String * 4
End Type
)";
    auto ansiFixed=script(R"(Option String Code ANSI
Dim sValor As String * 4 = "AB€"
Dim t As TipoBytes
LSet t = sValor
Dim b0 As Byte = t.Dados(0)
Dim b1 As Byte = t.Dados(1)
Dim b2 As Byte = t.Dados(2)
Dim b3 As Byte = t.Dados(3)
Dim volta As String * 4
LSet volta = t
Dim leitura As String = volta
Dim ct As ComTexto
LSet ct.Texto = t
Dim campoLido As String = ct.Texto
Dim corrompe(0 To 4) As Byte
corrompe(0) = 65 : corrompe(4) = 1
On Error Resume Next
LSet volta = corrompe()
Dim erroTerm As Long = Err.Number
)",fixedDecl);
    ansiFixed.cycle({});
    require(integer(ansiFixed,"b0")==65&&integer(ansiFixed,"b1")==66&&integer(ansiFixed,"b2")==128&&integer(ansiFixed,"b3")==0,"ANSI LSet String * 4 copies CP1252 bytes matching Asc");
    require(display(ansiFixed.variables().at("leitura"))==std::string("AB\xE2\x82\xAC\0",6)&&display(ansiFixed.variables().at("campolido"))==std::string("AB\xE2\x82\xAC\0",6),"ANSI LSet back into scalar and field String * 4 preserves NUL terminator");
    require(integer(ansiFixed,"erroterm")==1005&&display(ansiFixed.inspectedVariables().at("volta"))==std::string("AB\xE2\x82\xAC\0",6),"invalid terminator in LSet String * N fails atomically and Watch shows string");
    auto uniFixed=script(R"(Dim sValor As String * 4 = "ABCD"
Dim u As TipoUnidades
LSet u = sValor
Dim c0 As UShort = u.Unidades(0)
Dim c3 As UShort = u.Unidades(3)
Dim volta As String * 4
LSet volta = u
Dim texto As String = volta
)",fixedDecl);
    uniFixed.cycle({});
    require(integer(uniFixed,"c0")==65&&integer(uniFixed,"c3")==68&&display(uniFixed.variables().at("texto"))=="ABCD","Unicode LSet String * 4 roundtrips UTF-16LE units via UShort");
}
}
void testRegisterTypes(){
    auto runtime=script(R"basic(Dim S As SByte = -128
Dim U16 As UShort = 65535
Dim U32 As UInteger = 0xFFFFFFFF
Dim U64 As ULong = 18446744073709551615UL
Dim Vista As String = (String)U64
Dim DecimalExato As ULong = (ULong)"18446744073709551615"
Dim Exato As Boolean = U64 > 9223372036854775807 And U64 = 0xFFFFFFFFFFFFFFFFUL
Dim Gigante As Wrap ULong = 0xFFFFFFFFFFFFFFFFUL
Gigante++
Dim W As Wrap Byte = 255
Dim Intermediario As Byte = (W + 1) >> 1
W++
W--
Dim ComSinal As Wrap SByte = 127
ComSinal++
Dim Giro As SByte = RotR((SByte)1, 1)
Dim GiroLargo As ULong = RotR(1UL, 1)
Dim Logico As UInteger = U32 >> 31
Dim Inverso As UShort = Not (UShort)0
Dim Ar(0 To 1) As Wrap UShort
Ar(1) = 65535
Ar(1)++
Dim Um As Boolean = (Boolean)-4
Dim Nada As Boolean = (Boolean)0UL
Dim Marcador As Long
If -8 Then Marcador = 42
Dim B As Byte = 255
LSet S = B
)basic" );
    runtime.cycle({});const auto& values=runtime.variables();
    auto signedAt=[&](const char* key){return std::get<int64_t>(values.at(key));};
    auto unsignedAt=[&](const char* key){return std::get<uint64_t>(values.at(key));};
    require(signedAt("s")==-1&&signedAt("u16")==65535&&signedAt("u32")==4294967295LL,"SByte reinterpretation and new unsigned widths");
    require(unsignedAt("u64")==UINT64_MAX&&unsignedAt("decimalexato")==UINT64_MAX&&display(values.at("vista"))=="18446744073709551615"&&truth(values.at("exato")),"ULong full range stays exact");
    require(unsignedAt("gigante")==0&&signedAt("w")==255&&signedAt("comsinal")==-128&&signedAt("intermediario")==0,"wrap applies to each operation including intermediate values and +/- one");
    require(signedAt("giro")==-128&&unsignedAt("girolargo")==uint64_t(1)<<63&&signedAt("logico")==1&&signedAt("inverso")==65535,"rotation and bit operations preserve width and sign");
    require(std::get<int64_t>(runtime.arraySnapshots().at("ar").elements[1])==0,"wrapped array element increments in its own width");
    require(truth(values.at("um"))&&!truth(values.at("nada"))&&signedAt("marcador")==42,"conditions and explicit Boolean cast interpret numbers by zero");
    for(const auto& source:{"Dim x As Wrap Byte = -1\n","Dim x As Wrap SByte = (Wrap SByte)0xFF\n","Dim x As SByte = (SByte)255\n","Dim x As ULong = 18446744073709551615UL + 1\n","Dim x As Long = (Long)18446744073709551615UL\n","Dim x As Double = (Double)9007199254740993\n","Dim x As Double = (Double)9223372036854775807\n","Dim x As Double = (Double)18446744073709551615UL\n","Dim x As Float = (Float)16777217\n"})
        error([&]{script(source).cycle({});},6);
    auto exactFloatCasts=script("Dim d As Double = (Double)9007199254740992\nDim f As Float = (Float)16777216\nDim b As Byte = 10\nDim l As Long = b\nDim df As Double = f\n");
    exactFloatCasts.cycle({});
    require(number(exactFloatCasts.variables().at("d"))==9007199254740992.0&&number(exactFloatCasts.variables().at("f"))==16777216.0&&integer(exactFloatCasts,"l")==10&&number(exactFloatCasts.variables().at("df"))==16777216.0,"exact integer-to-real casts and lossless widenings succeed");
    error([]{script("Dim x As Wrap Byte\nDim n As Integer\nx = x + n\n");},13);
    error([]{script("Dim x As Boolean = -4\n").cycle({});},13);
    error([]{script("Dim x As Boolean = 0UL\n").cycle({});},13);
    for(const auto& source:{
        "Dim x As Long = 18446744073709551615UL\n",
        "Dim b As Byte = 10\nDim s As SByte = b\n",
        "Dim l As Long = 10\nDim b As Byte = l\n",
        "Dim u As ULong = 5\nDim l As Long = 3\nDim r As ULong = u + l\n",
        "Dim d As Double = 2.0\nDim n As Long = d\n",
        "Dim n As Long = 2\nDim d As Double = n\n",
        "Dim d As Double = 2.0\nDim n As Long = 1\nDim r As Double = d + n\n",
        "Dim d As Double = 1.5\nDim f As Float = d\n",
        "Dim d As Double = 1.5\nDim c As Currency = d\n"})
        error([&]{script(source);},13);
}
int main(){try{
    testLSet();
    testRegisterTypes();
    for(const auto& item:std::vector<std::pair<std::string,size_t>>{{"Byte",1},{"Short",2},{"Integer",4},{"Long",8},{"Float",4},{"Double",8},{"Boolean",1}}){
        auto runtime=script("Dim a(-1 To 1) As "+item.first+"\nDim count As Long = SizeOf(a)\nDim width As Long = SizeOf("+item.first+")\nDim length As Long = a.ByteLength\n");runtime.cycle({});require(integer(runtime,"count")==int64_t(item.second*3)&&integer(runtime,"width")==int64_t(item.second)&&integer(runtime,"length")==int64_t(item.second*3),"native element widths and array ByteLength");
        runtime.withNativeBuffer("a",[&](void* data,size_t count,size_t stride,const std::string& type){require(data&&count==3&&stride==item.second&&type==lower(item.first),"contiguous native buffer descriptor");auto raw=static_cast<uint8_t*>(data);for(size_t i=0;i<count*stride;++i)require(raw[i]==0,"binary default bytes are zero");});
    }
    auto limits=script("Dim s As Short = -32768\nDim i As Integer = 2147483647\nDim l As Long = 9223372036854775807\nDim casted As Short = (Short)-3.9\n");limits.cycle({});require(integer(limits,"s")==INT16_MIN&&integer(limits,"i")==INT32_MAX&&integer(limits,"l")==INT64_MAX&&integer(limits,"casted")==-3,"scalar widths and casts");
    for(const std::string expression:{"Dim x As Short = 32768","Dim x As Short = -32769","Dim x As Integer = 2147483648","Dim x As Integer = -2147483649"})error([&]{script(expression+"\n").cycle({});},6);
    error([]{script("Dim n As Integer\nS(n)\n","Sub S(ByRef n As Long)\nEnd Sub\n");},5);
    auto wide=script("Dim s As Short = 1\nDim i As Integer = 1\nDim a As Long = s << 15\nDim b As Long = i << 31\nDim c As Long = (i << 31) >> 31\nDim d As Long = (Short)32767 And (Short)-1\nDim e As Long = ((Short)1 Or (Integer)2) << 31\n");wide.cycle({});require(integer(wide,"a")==INT16_MIN&&integer(wide,"b")==INT32_MIN&&integer(wide,"c")==-1&&integer(wide,"d")==32767&&integer(wide,"e")==INT32_MIN,"16/32-bit sign, bitwise promotion and shifts");
    error([]{script("Dim x As Short = 1\nx = x << 16\n").cycle({});},5);error([]{script("Dim x As Integer = 1\nx = x << 32\n").cycle({});},5);
    for(const auto& pack:std::vector<std::pair<int,size_t>>{{1,5},{2,6},{4,8},{8,8}}){auto layout=compile("Type Aligned Pack "+std::to_string(pack.first)+"\nTag As Byte\nCount As Integer\nEnd Type\n",resolver);require(layout.types.at("aligned").size==pack.second,"explicit packing and tail alignment");require(layout.types.at("aligned").fields[1].offset==(pack.first==1?1:pack.first==2?2:4),"explicit packed field offset");}
    error([]{script("Type Bad Pack 3\nX As Long\nEnd Type\n");},5);
    auto program=compile("Dim p As Packet\n"+initialize+"Dim wire(27) As Byte\nDim n As Long = WriteBytes(p, wire)\nDim size As Long = SizeOf(Packet)\nDim offset As Long = OffsetOf(Packet, \"Exact\")\nDim result As Integer = p.Count\n",packet,resolver);
    require(program.types.at("packet").size==28,"packed total has no tail padding");std::vector<size_t> offsets{0,1,3,7,15,19,27};for(size_t i=0;i<offsets.size();++i)require(program.types.at("packet").fields[i].offset==offsets[i],"declared field order without internal padding");
    Runtime runtime(std::move(program));runtime.cycle({});require(integer(runtime,"n")==28&&integer(runtime,"size")==28&&integer(runtime,"offset")==19&&integer(runtime,"result")==305419896,"SizeOf/OffsetOf and field reads");
    const std::vector<uint8_t> little{171,254,255,120,86,52,18,8,7,6,5,4,3,2,1,0,0,192,63,0,0,0,0,0,0,2,192,1};require(bytes(runtime,"wire")==little,"golden little-endian packed protocol bytes");
    auto endian=script("Dim p As Packet\n"+initialize+"Dim wire(27) As Byte\nWriteBytes(p, wire, True)\nDim q As Packet\nReadBytes(wire, q, True)\nDim count As Integer = q.Count\nDim exact As Double = q.Exact\n",packet);endian.cycle({});auto big=little;for(const auto& range:std::vector<std::pair<size_t,size_t>>{{1,2},{3,4},{7,8},{15,4},{19,8}})std::reverse(big.begin()+range.first,big.begin()+range.first+range.second);require(bytes(endian,"wire")==big,"big endian reverses each field, never field order");require(integer(endian,"count")==305419896,"big endian signed integer roundtrip");closeEnough(number(endian.variables().at("exact")),-2.25,"IEEE double roundtrip");
    const std::string nested=packet+"Type Envelope\nHeader As Packet\nSamples(-1 To 1) As Short\nTail As Byte\nEnd Type\n";
    auto records=script("Dim p As Envelope\np.Header.Code = -7\np.Samples(-1) = 10\nInc p.Samples(0)\np.Tail = 255\nDim a(1) As Envelope\na(0) = p\na(1).Header.Count = 12\na(1).Samples(1) = 22\na(1).Samples(0)++\nDim size As Long = SizeOf(Envelope)\nDim total As Long = SizeOf(a)\nDim offset As Long = OffsetOf(Envelope, \"Header.Exact\")\nDim first As Long = a(0).Header.Code\nDim last As Long = a(1).Samples(1)\nDim middle As Long = a(1).Samples(0)\nDim samples As Long = SizeOf(p.Samples)\n",nested);records.cycle({});require(integer(records,"size")==35&&integer(records,"total")==70&&integer(records,"offset")==19,"nested packed record and record array stride");require(integer(records,"first")==-7&&integer(records,"last")==22&&integer(records,"middle")==1&&integer(records,"samples")==6,"nested fields and fixed array fields, including lvalues");
    auto byref=script("Dim p As Packet\np.Count = 9\nTouch(p.Code, p)\nDim count As Long = p.Count\nDim code As Long = p.Code\nDim copied As Long = Copy(p)\nDim after As Long = p.Count\n",packet+"Sub Touch(ByRef code As Short, ByRef p As Packet)\nDim replacement As Packet\nreplacement.Count = 44\np = replacement\ncode = -123\nEnd Sub\nFunction Copy(ByVal p As Packet) As Long\np.Count = 999\nReturn p.Count\nEnd Function\n");byref.cycle({});require(integer(byref,"count")==44&&integer(byref,"code")==-123,"ByRef field remains valid after whole record replacement");require(integer(byref,"copied")==999&&integer(byref,"after")==44,"ByVal record is a real independent copy");
    auto refs=script("Dim p As Envelope\nS(p.Samples)\nDim result As Long = p.Samples(-1)\n",nested+"Sub S(ByRef values() As Short)\nvalues(LBound(values)) = 123\nEnd Sub\n");refs.cycle({});require(integer(refs,"result")==123,"fixed field array passed ByRef without marshaling");
    auto local=script("Dim a As Long = F()\nDim b As Long = F()\n",packet+"Function F() As Long\nStatic p As Packet\np.Count++\nReturn p.Count\nEnd Function\n");local.cycle({});require(integer(local,"a")==1&&integer(local,"b")==2,"Static Type retains packed fields");
    auto returned=script("Dim p As Packet = F()\nDim result As Long = p.Count\nDim direct As Long = F().Count\n",packet+"Function F() As Packet\nDim p As Packet\np.Count = 77\nReturn p\nEnd Function\n");returned.cycle({});require(integer(returned,"result")==77&&integer(returned,"direct")==77,"Type returns and member of returned value");
    auto scalar=script("Dim s As Short = -2\nDim wire(1) As Byte\nWriteBytes(s, wire)\nDim result As Short\nReadBytes(wire, result)\n");scalar.cycle({});require(integer(scalar,"result")==-2&&bytes(scalar,"wire")==std::vector<uint8_t>({254,255}),"scalar binary width matches declared type");
    error([&]{script("Type Bad\nText As String\nEnd Type\n");},13);error([]{script("Type A\nB As A\nEnd Type\n");},5);error([]{script("Dim x As Missing\n");},5);
    error([]{script("Type A\nX As Long\nx As Byte\nEnd Type\n");},5);error([]{script("Type A\nEnd Type\n");},5);
    error([&]{script("Dim p As Packet\np.Code = 32768\n",packet).cycle({});},6);error([&]{script("Dim p As Packet\np.Unknown = 1\n",packet);},5);
    error([&]{script("Dim p As Packet\nDim wire(0) As Byte\nWriteBytes(p,wire)\n",packet).cycle({});},9);
    auto protocol=script("Dim p As Packet\nDim wire(27) As Byte\nwire(27) = 255\nReadBytes(wire,p)\nDim result As Boolean = p.Valid\n",packet);protocol.cycle({});require(truth(protocol.variables().at("result")),"non-zero protocol Boolean decodes to True");
    auto tight=script("Dim a(-1 To 1) As Integer\na(-1) = -2147483648\na(0) = 17\na(1) = 2147483647\nDim result As Long\nresult = a(-1)\n");tight.cycle({});void* address=nullptr;tight.withNativeBuffer("a",[&](void* data,size_t count,size_t stride,const std::string&){require(count==3&&stride==4,"Integer array is 3 contiguous int32_t values");address=data;auto p=static_cast<int32_t*>(data);require(p[0]==INT32_MIN&&p[1]==17&&p[2]==INT32_MAX,"native typed pointer values");});
    auto nan=script("Dim value As Float = 3\nDim wire(3) As Byte\nwire(2) = 192\nwire(3) = 127\nOn Error Resume Next\nReadBytes(wire,value)\nDim code As Long = Err.Number\n");nan.cycle({});require(integer(nan,"code")==6&&number(nan.variables().at("value"))==3,"non-finite IEEE payload decode is atomic");
    auto recordCopy=script("Dim a(1) As Packet\na(0).Count = 7\nF(a)\nDim result As Long = a(0).Count\n",packet+"Sub F(ByVal values() As Packet)\nvalues(0).Count = 99\nEnd Sub\n");recordCopy.cycle({});require(integer(recordCopy,"result")==7,"ByVal record array preserves independent packed storage");
#ifdef SCRIPTPIE_BINARY_PROBE
    HMODULE dll=LoadLibraryW(L"" SCRIPTPIE_BINARY_PROBE);require(dll!=nullptr,"load independently compiled binary probe DLL");
    using Version=uint32_t(*)();using Size=uint64_t(*)();using Probe=int32_t(*)(void*,uint64_t,uint64_t);
    auto version=procedure<Version>(dll,"binary_probe_version");auto size=procedure<Size>(dll,"binary_probe_size");auto probe=procedure<Probe>(dll,"binary_probe_packet");auto integers=procedure<Probe>(dll,"binary_probe_integer");
    require(version&&size&&probe&&integers&&version()==1&&size()==28,"C ABI exports/version/packed sizeof");
    runtime.withNativeBuffer("p",[&](void* data,size_t count,size_t stride,const std::string&){require(probe(data,count,stride)==0,"DLL reads unaligned packed fields at exact offsets and updates original");});
    auto matrix=script("Dim p As Packet\n"+initialize+"Dim rows(1) As Packet\nrows(0) = p\nrows(1) = p\n",packet);matrix.cycle({});
    matrix.withNativeBuffer("rows",[&](void* data,size_t count,size_t stride,const std::string&){require(count==2&&stride==28&&probe(data,count,stride)==0,"DLL array of packed records uses exact native stride");});
    auto rows=matrix.arraySnapshots().at("rows");auto second=std::get<RecordValue>(rows.elements[1]);Program metadata;require(std::get<int64_t>(readBinary(second.bytes.data(),"byte",metadata))==77&&number(readBinary(second.bytes.data()+19,"double",metadata))==9.5,"DLL modifies second packed record without copying back");
    auto changed=std::get<RecordValue>(runtime.variables().at("p"));require(std::get<int64_t>(readBinary(changed.bytes.data()+3,"integer",compile("",resolver)))==123456789,"DLL record write is visible without copying back");
    tight.withNativeBuffer("a",[&](void* data,size_t count,size_t stride,const std::string&){require(data==address&&integers(data,count,stride)==0,"DLL receives original Integer buffer address");});auto snapshot=tight.arraySnapshots().at("a");require(std::get<int64_t>(snapshot.elements[0])==42&&std::get<int64_t>(snapshot.elements[1])==-99&&std::get<int64_t>(snapshot.elements[2])==7,"DLL array writes directly update interpreter storage");FreeLibrary(dll);
#endif
    std::cout<<"PASS: "<<checks<<" binary layout checks (8/16/32/64 bits, contiguous native arrays, packed/nested Type, fields/ByRef, golden protocol bytes, endian, atomic decode and DLL zero-copy ABI)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}}
