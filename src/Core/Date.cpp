#include "Date.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
namespace pie {
namespace {
constexpr double millisecondsPerDay=86400000.0;
// Proleptic Gregorian civil/day conversion, using Howard Hinnant's era algorithm.
int64_t civilDays(int64_t year,unsigned month,unsigned day){
    year-=month<=2;int64_t era=(year>=0?year:year-399)/400;unsigned yoe=unsigned(year-era*400);
    unsigned doy=(153*(month>2?month-3:month+9)+2)/5+day-1;unsigned doe=yoe*365+yoe/4-yoe/100+doy;
    return era*146097+int64_t(doe)-719468;
}
DateParts civil(int64_t days){
    days+=719468;int64_t era=(days>=0?days:days-146096)/146097;unsigned doe=unsigned(days-era*146097);
    unsigned yoe=(doe-doe/1460+doe/36524-doe/146096)/365;int year=int(yoe+era*400);
    unsigned doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153;
    unsigned day=doy-(153*mp+2)/5+1,month=mp<10?mp+3:mp-9;year+=month<=2;
    DateParts out;out.year=year;out.month=int(month);out.day=int(day);return out;
}
const int64_t epoch=civilDays(1899,12,30),minimum=civilDays(100,1,1)-epoch,maximum=civilDays(9999,12,31)-epoch;
[[noreturn]] void invalid(Location at){throw Error(at,"Data/hora invalida; use calendario Gregoriano, anos 0100..9999 e horario 00:00:00..23:59:59.999.");}
bool leap(int64_t y){return y%4==0&&(y%100!=0||y%400==0);}
bool space(uint16_t c){return c==' '||(c>=9&&c<=13);}
struct Reader {
    const StringValue& source;Location at;const std::function<void()>& pulse;size_t count,width,first=0,last=0,pos=0,work=0;
    Reader(const StringValue& text,Location location,const std::function<void()>& callback):source(text),at(location),pulse(callback),count(text.length()),width(text.unitWidth()),last(count){
        check();while(first<last&&space(unit(first))){++first;step();}while(last>first&&space(unit(last-1))){--last;step();}pos=first;
    }
    void check(){if(pulse)pulse();}void step(){if((++work&127)==0)check();}
    uint16_t unit(size_t i)const{if(i>=last)return 0;auto p=reinterpret_cast<const uint8_t*>(source.data())+i*width;return width==1?p[0]:uint16_t(p[0])|(uint16_t(p[1])<<8);}
    int digits(size_t& length){int value=0;auto begin=pos;while(pos<last&&unit(pos)>='0'&&unit(pos)<='9'){if(pos-begin>=4)invalid(at);value=value*10+int(unit(pos++)-'0');step();}length=pos-begin;if(!length)invalid(at);return value;}
    int two(){size_t n=0;int value=digits(n);if(n!=2)invalid(at);return value;}
    DateValue parse(int64_t order){
        if(order<0||order>2)invalid(at);
        int fields[3];size_t lengths[3];fields[0]=digits(lengths[0]);auto sep=unit(pos++);if(sep!='/'&&sep!='-'&&sep!='.')invalid(at);
        fields[1]=digits(lengths[1]);if(unit(pos++)!=sep)invalid(at);fields[2]=digits(lengths[2]);
        int yi=order==2?0:2,mi=order==0?1:order==1?0:1,di=order==0?0:order==1?1:2;
        if(lengths[yi]!=4||lengths[mi]>2||lengths[di]>2)invalid(at);
        int h=0,m=0,s=0,ms=0;
        if(pos<last){
            if(unit(pos)=='T'||unit(pos)=='t')++pos;
            else{if(!space(unit(pos)))invalid(at);while(pos<last&&space(unit(pos))){++pos;step();}}
            h=two();if(unit(pos++)!=':')invalid(at);m=two();
            if(unit(pos)==':'){++pos;s=two();if(unit(pos)=='.'){++pos;size_t n=0;ms=digits(n);if(n>3)invalid(at);for(;n<3;++n)ms*=10;}}
        }
        if(pos!=last)invalid(at);
        check();return makeDate(fields[yi],fields[mi],fields[di],h,m,s,ms,at);
    }
};
DateValue localNow(Location at){
    auto clock=std::chrono::system_clock::now();auto whole=std::chrono::time_point_cast<std::chrono::seconds>(clock);auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(clock-whole).count();
    if(ms<0){whole-=std::chrono::seconds(1);ms+=1000;}auto time=std::chrono::system_clock::to_time_t(whole);std::tm parts{};
    {static std::mutex lock;std::lock_guard guard(lock);auto value=std::localtime(&time);if(!value)invalid(at);parts=*value;}
    return makeDate(parts.tm_year+1900,parts.tm_mon+1,parts.tm_mday,parts.tm_hour,parts.tm_min,parts.tm_sec,ms,at);
}
}
DateValue dateFromSerial(double serial,Location at){
    if(!std::isfinite(serial))invalid(at);
    double day=std::trunc(serial);if(day<minimum||day>maximum)invalid(at);return {serial};
}
double dateLinear(DateValue value,Location at){dateFromSerial(value.serial,at);double day=std::trunc(value.serial);return day+std::abs(value.serial-day);}
DateValue dateFromLinear(double days,Location at){
    if(!std::isfinite(days)||days<minimum||days>=double(maximum)+1)invalid(at);
    double day=std::floor(days),fraction=days-day;return dateFromSerial(day<0?day-fraction:day+fraction,at);
}
DateValue makeDate(int64_t y,int64_t m,int64_t d,int64_t h,int64_t minute,int64_t s,int64_t ms,Location at){
    static const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(y<100||y>9999||m<1||m>12||d<1||d>lengths[m-1]+(m==2&&leap(y))||h<0||h>23||minute<0||minute>59||s<0||s>59||ms<0||ms>999)invalid(at);
    double day=double(civilDays(y,unsigned(m),unsigned(d))-epoch),fraction=double(((h*60+minute)*60+s)*1000+ms)/millisecondsPerDay;
    return dateFromSerial(day<0?day-fraction:day+fraction,at);
}
DateParts dateParts(DateValue value,Location at){
    dateFromSerial(value.serial,at);double day=std::trunc(value.serial);auto out=civil(int64_t(day)+epoch);
    auto ms=std::min<int64_t>(86399999,std::llround(std::abs(value.serial-day)*millisecondsPerDay));out.hour=int(ms/3600000);ms%=3600000;out.minute=int(ms/60000);ms%=60000;out.second=int(ms/1000);out.millisecond=int(ms%1000);return out;
}
bool DateValue::operator<(const DateValue& other)const{return dateLinear(*this)<dateLinear(other);}
std::string dateDisplay(DateValue value){auto p=dateParts(value);std::ostringstream out;out.imbue(std::locale::classic());out<<std::setfill('0')<<std::setw(4)<<p.year<<'-'<<std::setw(2)<<p.month<<'-'<<std::setw(2)<<p.day<<' '<<std::setw(2)<<p.hour<<':'<<std::setw(2)<<p.minute<<':'<<std::setw(2)<<p.second;if(p.millisecond)out<<'.'<<std::setw(3)<<p.millisecond;return out.str();}
namespace detail {
const DateSignature* dateSignature(const std::string& name){
    static const std::map<std::string,DateSignature> entries{{"datetime",{2,2,"date"}},{"dateserial",{3,3,"date"}},{"timeserial",{3,4,"date"}},{"now",{0,0,"date"}},{"year",{1,1,"long"}},{"month",{1,1,"long"}},{"day",{1,1,"long"}},{"hour",{1,1,"long"}},{"minute",{1,1,"long"}},{"second",{1,1,"long"}}};
    auto found=entries.find(name);return found==entries.end()?nullptr:&found->second;
}
const char* dateArgument(const std::string& name,size_t index){return name=="datetime"?(index==0?"string":"integer"):name=="dateserial"||name=="timeserial"?"integer":"date";}
bool dateConstantName(const std::string& name){return name=="vbdayfirst"||name=="vbmonthfirst"||name=="vbyearfirst";}
ConstantInfo dateConstant(const std::string& name,Location at){ConstantInfo value;value.type="long";value.state=2;value.at=at;value.value=int64_t(name=="vbdayfirst"?0:name=="vbmonthfirst"?1:2);return value;}
Value dateFunction(const std::string& name,const std::vector<std::optional<Value>>& args,Location at,const std::function<void()>& pulse,const DateServices& services){
    auto sig=dateSignature(name);if(!sig||args.size()<size_t(sig->minimum)||args.size()>size_t(sig->maximum))throw Error(at,"Quantidade de argumentos Date invalida.");if(pulse)pulse();
    auto value=[&](size_t i)->const Value&{if(i>=args.size()||!args[i])throw Error(at,"Argumento Date obrigatorio ausente.");return *args[i];};
    auto integer=[&](size_t i){auto p=std::get_if<int64_t>(&value(i));if(!p)throw Error(at,"Componente/ordem Date requer inteiro.",ErrorCode::TypeMismatch);return *p;};
    if(name=="now"){auto out=services.now?services.now(at):localNow(at);return dateFromSerial(out.serial,at);}
    if(name=="datetime"){auto text=std::get_if<StringValue>(&value(0));if(!text)throw Error(at,"DateTime requer String.",ErrorCode::TypeMismatch);return Reader(*text,at,pulse).parse(integer(1));}
    if(name=="dateserial")return makeDate(integer(0),integer(1),integer(2),0,0,0,0,at);
    if(name=="timeserial")return makeDate(1899,12,30,integer(0),integer(1),integer(2),args.size()>3&&args[3]?integer(3):0,at);
    auto date=std::get_if<DateValue>(&value(0));if(!date)throw Error(at,"Consulta de calendario requer Date.",ErrorCode::TypeMismatch);auto p=dateParts(*date,at);
    return int64_t(name=="year"?p.year:name=="month"?p.month:name=="day"?p.day:name=="hour"?p.hour:name=="minute"?p.minute:p.second);
}
}
}
