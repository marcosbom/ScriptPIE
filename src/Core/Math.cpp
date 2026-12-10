#include "Math.h"
#include "ValueOps.h"
#include <cmath>
#include <limits>

namespace pie::detail {
namespace {
const std::map<std::string,double>& constants(){
    static const std::map<std::string,double> values{{"pi",Pi},{"half_pi",Pi/2},{"two_pi",2*Pi},{"deg_to_rad",Pi/180},{"rad_to_deg",180/Pi},{"euler",2.718281828459045235360287471352662498}};
    return values;
}
[[noreturn]] void invalid(Location at,const std::string& name,const char* message){throw Error(at,name+": "+message);}
double finiteResult(long double value,Location at){
    if(!std::isfinite(value)||std::abs(value)>std::numeric_limits<double>::max())throw Error(at,"Resultado matematico fora dos limites de Double.",ErrorCode::Overflow);
    return static_cast<double>(value);
}
double wrapAngle(double angle){
    double result=std::fmod(angle,2*Pi);
    if(result>=Pi)result-=2*Pi;
    else if(result<-Pi)result+=2*Pi;
    return result==0?0:result;
}
}
const MathSignature* mathSignature(const std::string& name){
    static const std::map<std::string,MathSignature> signatures{
        {"sin",{1,1}},{"cos",{1,1}},{"tan",{1,1}},{"asin",{1,1}},{"acos",{1,1}},{"atan",{1,1}},{"atan2",{2,2}},
        {"sqrt",{1,1}},{"pow",{2,2}},{"sq",{1,1}},{"exp",{1,1}},{"log",{1,1}},{"log10",{1,1}},
        {"radians",{1,1}},{"degrees",{1,1}},{"floor",{1,1}},{"ceil",{1,1}},{"round",{1,1}},{"trunc",{1,1}},{"hypot",{2,2}},
        {"map",{5,6}},{"lerp",{3,3}},{"wrap",{3,3}},{"wrapangle",{1,1}},{"angledelta",{2,2}}
    };
    auto found=signatures.find(name);return found==signatures.end()?nullptr:&found->second;
}
bool mathOptional(const std::string& name,size_t index){return name=="map"&&index==5;}
bool mathBooleanArgument(const std::string& name,size_t index){return name=="map"&&index==5;}
bool mathConstantName(const std::string& name){return constants().count(name)>0;}
ConstantInfo mathConstant(const std::string& name,Location at){
    auto found=constants().find(name);if(found==constants().end())throw Error(at,"Constante matematica desconhecida: "+name,ErrorCode::Internal);
    ConstantInfo result;result.at=at;result.state=2;result.type="double";result.value=found->second;return result;
}
Value mathFunction(const std::string& name,const std::vector<std::optional<Value>>& args,Location at){
    auto signature=mathSignature(name);if(!signature)throw Error(at,"Funcao matematica desconhecida: "+name,ErrorCode::Internal);
    if(args.size()<size_t(signature->minimum)||args.size()>size_t(signature->maximum))invalid(at,name,"quantidade de argumentos invalida.");
    double values[6]{};bool limit=true;
    for(size_t i=0;i<args.size();++i){
        if(!args[i]){if(!mathOptional(name,i))invalid(at,name,"argumento obrigatorio ausente.");continue;}
        if(mathBooleanArgument(name,i)){limit=strictBool(*args[i],at);continue;}
        values[i]=number(*args[i],at);
        if(!std::isfinite(values[i]))invalid(at,name,"argumentos devem ser finitos.");
    }
    double x=values[0],y=values[1];
    if(name=="sin")return finiteResult(std::sin(x),at);
    if(name=="cos")return finiteResult(std::cos(x),at);
    if(name=="tan")return finiteResult(std::tan(x),at);
    if(name=="asin"||name=="acos"){
        if(x<-1||x>1)invalid(at,name,"argumento deve estar entre -1 e 1.");
        return finiteResult(name=="asin"?std::asin(x):std::acos(x),at);
    }
    if(name=="atan")return finiteResult(std::atan(x),at);
    if(name=="atan2"){
        if(x==0&&y==0)invalid(at,name,"vetor (0, 0) nao define um angulo.");
        return finiteResult(std::atan2(x,y),at); // Public order is Atan2(y, x).
    }
    if(name=="sqrt"){
        if(x<0)invalid(at,name,"argumento deve ser nao negativo.");
        return finiteResult(std::sqrt(x),at);
    }
    if(name=="pow"){
        if((x<0&&std::trunc(y)!=y)||(x==0&&y<0))invalid(at,name,"base/expoente fora do dominio real.");
        return finiteResult(std::pow(x,y),at); // Pow(0, 0) = 1; finite underflow may produce zero.
    }
    if(name=="sq")return finiteResult(static_cast<long double>(x)*x,at);
    if(name=="exp")return finiteResult(std::exp(x),at);
    if(name=="log"||name=="log10"){
        if(x<=0)invalid(at,name,"argumento deve ser positivo.");
        return finiteResult(name=="log"?std::log(x):std::log10(x),at);
    }
    if(name=="radians")return finiteResult(static_cast<long double>(x)*(Pi/180),at);
    if(name=="degrees")return finiteResult(static_cast<long double>(x)*(180/Pi),at);
    if(name=="floor")return finiteResult(std::floor(x),at);
    if(name=="ceil")return finiteResult(std::ceil(x),at);
    if(name=="round")return finiteResult(std::round(x),at);
    if(name=="trunc")return finiteResult(std::trunc(x),at);
    if(name=="hypot")return finiteResult(std::hypot(x,y),at);
    if(name=="map"){
        long double low=y,high=values[2],start=values[3],end=values[4],input=x;
        if(low==high)invalid(at,name,"limites de entrada devem ser diferentes.");
        if(limit){
            if((high>low&&input<=low)||(high<low&&input>=low))return values[3];
            if((high>low&&input>=high)||(high<low&&input<=high))return values[4];
        }
        long double t=(input-low)/(high-low);
        return finiteResult(t==0?start:t==1?end:start+t*(end-start),at);
    }
    if(name=="lerp"){
        long double t=values[2],start=x,end=y;
        return finiteResult(t==0?start:t==1?end:start+t*(end-start),at);
    }
    if(name=="wrap"){
        double minimum=y,maximum=values[2];
        if(minimum>=maximum)invalid(at,name,"minimo deve ser menor que maximo.");
        long double width=static_cast<long double>(maximum)-minimum;
        long double remainder=std::fmod(static_cast<long double>(x)-minimum,width);
        if(remainder<0)remainder+=width;
        double result=finiteResult(static_cast<long double>(minimum)+remainder,at);
        // The interval is half-open, including after final Double rounding.
        return result>=maximum?minimum:result<minimum?minimum:result;
    }
    if(name=="wrapangle")return wrapAngle(x);
    if(name=="angledelta")return wrapAngle(wrapAngle(y)-wrapAngle(x));
    throw Error(at,"Funcao matematica sem implementacao: "+name,ErrorCode::Internal);
}
}
