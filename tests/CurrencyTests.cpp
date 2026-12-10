#include "Core/Currency.h"
#include "Core/NumericText.h"
#include "Core/ValueOps.h"
#include "Core/TypeInfo.h"
#include "Core/Format.h"
#include "Core/StringEncoding.h"
#include <cstring>
#include <iostream>
#include <limits>
#ifdef SCRIPTPIE_CURRENCY_WINDOWS
#include "Platform.Windows/WindowsNative.h"
#endif
using namespace pie;
namespace {
int checks=0;void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void error(const std::function<void()>& f,int code){bool caught=false;try{f();}catch(const Error& e){caught=true;require(int(e.code)==code,e.what());}require(caught,"expected Currency error");}
bool resolver(const std::string& n,PropertyInfo&){return n=="input.value";}
Runtime script(const std::string& s,const std::string& routines={}){return Runtime(compile(s,routines,resolver));}
CurrencyValue cur(const Runtime& r,const char* name){return std::get<CurrencyValue>(r.variables().at(name));}
struct Case {const char *a,*b,*op,*expected;int code;};const Case cases[]={
#include "fixtures/CurrencyCases.inc"
};
}
int main(){try{
 static_assert(sizeof(CurrencyValue)==8,"Currency layout is signed64 scaled 10000");
 for(const auto& c:cases){CurrencyValue a{std::stoll(c.a)},b{std::stoll(c.b)};if(c.code)error([&]{detail::currencyBinary(c.op,a,b,{});},c.code);else require(std::get<CurrencyValue>(detail::currencyBinary(c.op,a,b,{})).scaled==std::stoll(c.expected),"exact independent Decimal arithmetic/rounding oracle over signed64 domain");}
 for(auto code:{StringCode::Ansi,StringCode::Unicode}){
    auto text=[&](const std::string& s){return encodeString(s,code);};auto parse=[&](const std::string& s){return std::get<CurrencyValue>(detail::castNumericText(text(s),"currency"));};
    for(const auto& test:std::vector<std::pair<std::string,int64_t>>{{"1.00",10000},{"0.90",9000},{"1.2345",12345},{"1.234500",12345},{"0.00000",0},{"922337203685477.5807",INT64_MAX},{"-922337203685477.5808",INT64_MIN},{"+1e-4",1}})require(parse(test.first).scaled==test.second,"exact decimal Currency parse and boundaries without silent rounding");
    for(const auto& s:{".00005","-.00005","0.00004999","-0.00004999","1.23455","-1.23455","1.23454","-922337203685477.58084","1e-999999999","922337203685477.58075","-922337203685477.58085","922337203685478","1e99999"})error([&]{parse(s);},6);
    error([&]{detail::currencyReal(1.23456);},6);require(detail::currencyReal(1.2345).scaled==12345,"exact 4-decimal Double cast to Currency");
    for(const auto& s:{"","R$ 1,00","1,00","1.00x"})error([&]{parse(s);},13);
    auto a=parse("1.00"),b=parse("0.90");auto difference=std::get<CurrencyValue>(detail::currencyBinary("-",a,b,{}));require(difference.scaled==1000&&currencyText(difference)=="0.1000","one minus ninety cents equals exactly ten cents");
    CurrencyValue total{};for(int i=0;i<10000;++i)total=std::get<CurrencyValue>(detail::currencyBinary("+",total,parse("0.01"),{}));require(total.scaled==1000000,"ten thousand cents accumulate exactly without binary drift");
    require(std::get<CurrencyValue>(detail::currencyBinary("/",parse("1"),int64_t(3),{})).scaled==3333&&std::get<CurrencyValue>(detail::currencyBinary("*",parse("-.0001"),parse(".5"),{})).scaled==-1,"fixed scale division and signed half-away multiplication");
    error([&]{detail::currencyBinary("+",CurrencyValue{INT64_MAX},CurrencyValue{1},{});},6);error([&]{detail::currencyUnary("-",CurrencyValue{INT64_MIN},{});},6);error([&]{detail::currencyBinary("/",CurrencyValue{INT64_MIN},parse("-1"),{});},6);
    require(std::get<CurrencyValue>(detail::currencyBinary("*",CurrencyValue{INT64_MIN},parse("1"),{})).scaled==INT64_MIN,"wide intermediate preserves minimum scaled64 identity");
    require(truth(detail::currencyBinary("<",CurrencyValue{INT64_MAX},int64_t(INT64_MAX),{}))&&truth(detail::currencyBinary(">",CurrencyValue{INT64_MIN},int64_t(INT64_MIN),{})),"mixed integer comparisons never overflow scaling");
    error([&]{detail::currencyBinary("+",a,0.9,{});},13);error([&]{detail::currencyReal(std::numeric_limits<double>::infinity());},6);
    require(display(detail::formatValue(CurrencyValue{INT64_MAX},"currency",text("#.###,0000"),code))=="922.337.203.685.477,5807"&&display(detail::formatValue(CurrencyValue{INT64_MIN},"currency",text("#,###.0000"),code))=="-922,337,203,685,477.5808","Format preserves all scaled64 Currency digits exactly");
    std::string option=code==StringCode::Ansi?"Option String Code ANSI\n":"Option String Code Unicode\n";
    auto r=script(option+"Dim Saldo As Currency=1.00\nDim Debito As Currency=0.90\nDim Restante As Currency=Saldo-Debito\nDim Centavos As Long=(Long)(Restante*100)\nDim Apresentado As String=Format(Restante,\"0,00\")\nDim Recebido As Long=10\nDim DeCentavos As Currency=(Currency)Recebido/100\nDim Kind As Long=VarType(Restante)\nDim Nome As String=TypeName(Restante)\nDim Polimorfico As String=Mostrar(Restante)\n", "Function Mostrar(ByVal X As Any) As String\nSelect Case VarType(X)\nCase vbCurrency\nReturn Format(X,\"0,00\")\nEnd Select\nReturn TypeName(X)\nEnd Function\n");r.cycle({});require(cur(r,"restante").scaled==1000&&std::get<int64_t>(r.variables().at("centavos"))==10&&display(r.variables().at("apresentado"))=="0,10"&&cur(r,"decentavos").scaled==1000&&number(r.variables().at("kind"))==6&&display(r.variables().at("nome"))=="Currency"&&display(r.variables().at("polimorfico"))=="0,10","BASIC money subtraction/cents/integer conversion/Format/Any introspection");
    auto values=script(option+"Const Initial As Currency=(Currency)\"1.25\"\nDim A As Currency=F()\nDim B As Currency=Persistent()\nDim C As Currency=Persistent()\nCopy(A)\nDim Before As Currency=A\nChange(A)\n", "Function F(Optional ByVal X As Currency=(Currency)\"0.90\") As Currency\nReturn X\nEnd Function\nFunction Persistent() As Currency\nStatic X As Currency=(Currency)\"0\"\nX=X+(Currency)\"0.01\"\nReturn X\nEnd Function\nSub Copy(ByVal X As Currency)\nX=0\nEnd Sub\nSub Change(ByRef X As Currency)\nX=X+(Currency)\"0.01\"\nEnd Sub\n");values.cycle({});require(cur(values,"initial").scaled==12500&&cur(values,"before").scaled==9000&&cur(values,"a").scaled==9100&&cur(values,"b").scaled==100&&cur(values,"c").scaled==200,"Currency Const/Optional/return/Static/copy/ByRef");
    auto storage=script(option+"Type Money\nTag As Byte\nAmount As Currency\nEnd Type\nDim P As Money\nDim Q As Money\nDim B(8) As Byte\nP.Tag=42\nP.Amount=(Currency)\"-922337203685477.5808\"\nWriteBytes(P,B(),True)\nReadBytes(B(),Q,True)\nDim Same As Boolean=P.Amount=Q.Amount\nDim Amounts(-1 To 1) As Currency\nAmounts(-1)=P.Amount\nDim V As Currency=Amounts(-1)\nDim Size As Long=SizeOf(Money)\nDim Offset As Long=OffsetOf(Money,\"Amount\")\n");storage.cycle({});require(truth(storage.variables().at("same"))&&cur(storage,"v").scaled==INT64_MIN&&number(storage.variables().at("size"))==9&&number(storage.variables().at("offset"))==1,"packed Type/arrays/endian exact Currency serialization");storage.withNativeBuffer("amounts",[&](void* p,size_t n,size_t stride,const std::string& type){int64_t raw;std::memcpy(&raw,p,8);require(n==3&&stride==8&&raw==INT64_MIN&&type=="currency","Currency native storage is scaled int64");});
    auto errors=script(option+"Dim X As Currency=(Currency)\"922337203685477.5807\"\nOn Error Resume Next\nX=X+(Currency)\"0.0001\"\nDim Code As Long=Err.Number\n");errors.cycle({});require(cur(errors,"x").scaled==INT64_MAX&&number(errors.variables().at("code"))==6,"overflow leaves destination unchanged and supports On Error");
    for(const auto& body:{"Dim C As Currency\nC=C+0.9","Dim C As Currency\nDim B As Boolean=C=0.1","Dim C As Currency=(Currency)True","Dim C As Currency=(Currency)DateSerial(2012,1,1)"})error([&]{compile(option+body,resolver);},13);
    error([&]{script(option+"Dim C As Currency=\"1.00\"\n");},13);
    error([&]{script(option+"Dim D As Double=1.00\nDim C As Currency=D\n");},13);
    require(std::get<int64_t>(detail::explicitCast(parse("-1.9999"),"long",{},code))==-1,"Currency integer cast truncates exactly without Double");
 }
#ifdef SCRIPTPIE_CURRENCY_WINDOWS
 auto program=compile("Dim C As Currency=(Currency)\"1.00\"\nDim E As Currency=Echo(C)\nDim NativeError As Long=Err.LastDllError\nAdvance(C,C)\nDim Diff As Currency=C-E\n",std::string("Declare Function Echo Lib \"")+SCRIPTPIE_CURRENCY_PROBE+"\" Alias \"ProbeCurrencyEcho\" (ByVal C As Currency) As Currency\nDeclare Sub Advance Lib \""+SCRIPTPIE_CURRENCY_PROBE+"\" Alias \"ProbeCurrencyAdvance\" (ByRef A As Currency,ByRef B As Currency)\n",resolver);program.nativeServices=windowsNativeServices();Runtime native(std::move(program));native.cycle({});require(cur(native,"e").scaled==10000&&cur(native,"diff").scaled==1001&&number(native.variables().at("nativeerror"))==5678,"Currency CY/int64 native ByVal/return/ByRef aliases and LastDllError");
#endif
 std::cout<<"PASS: "<<checks<<" Currency checks (Decimal oracle, scaled64 arithmetic/rounding/overflow, exact cents, casts, Format/Any, scope, binary and native ABI)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}}
