#include "temporal.hh"

namespace js::temporal {
int monthDays(int64_t y,int m) {
    constexpr int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(m<1||m>12) range("invalid month");
    return lengths[m-1]+(m==2&&leap(y));
}
void validDate(Date d) {
    if(d.day<1||d.day>monthDays(d.year,d.month)) range("invalid calendar date");
}
// Count complete Gregorian cycles from March 1 of year zero. Treating
// February as the last month puts the leap day at the cycle boundary.
int64_t epochDay(Date date) {
    auto [y,m,d]=date;
    if(m<=2){m+=12;--y;}
    int64_t cycles=floorDiv(y,400), year=y-cycles*400;
    return cycles*146097+year*365+year/4-year/100+(153*(m-3)+2)/5+d-1-719468;
}
Date civil(int64_t days) {
    days+=719468;
    int64_t cycle=floorDiv(days,146097);
    int n=days-cycle*146097;
    int y=(n-n/1460+n/36524-n/146096)/365;
    int ordinal=n-(365*y+y/4-y/100);
    int m=(5*ordinal+2)/153;
    return {cycle*400+y+(m>=10),m+(m<10?3:-9),ordinal-(153*m+2)/5+1};
}
int weekday(Date d) {return 1+mod(epochDay(d)+3,7);}
int yearDay(Date d) {return epochDay(d)-epochDay({d.year,1,1})+1;}
std::pair<int64_t,int> weekDate(Date d) {
    Date thursday=civil(epochDay(d)+4-weekday(d));
    return {thursday.year,(yearDay(thursday)-1)/7+1};
}
Wide utc(Local local) {return Wide(epochDay(local.date))*day+local.time;}
Local balance(Wide ns) {return {civil(floorDiv(ns,day)),mod(ns,day)};}
void validLocal(Local local) {
    validDate(local.date);
    if(local.time<0||local.time>=day||magnitude(utc(local))>=limit+day)
        range("date-time out of range");
}
Wide round(Wide x,Wide step,Mode mode,bool asPositive) {
    if(step<=0) range("invalid rounding increment");
    Wide k=floorDiv(x,step), lo=k*step, delta=x-lo;
    if(!delta) return x;
    bool negative=!asPositive&&x<0;
    if(mode>=Mode::HalfCeil&&delta*2!=step) return delta*2<step?lo:lo+step;
    switch(mode) {
    case Mode::Ceil: case Mode::HalfCeil:return lo+step;
    case Mode::Floor: case Mode::HalfFloor:return lo;
    case Mode::Expand: case Mode::HalfExpand:return negative?lo:lo+step;
    case Mode::Trunc: case Mode::HalfTrunc:return negative?lo+step:lo;
    case Mode::HalfEven:return k%2?lo+step:lo;
    }
    throw std::logic_error("invalid rounding mode");
}
string decimal(Wide n,int width) {
    char buf[48];
    auto p=std::end(buf);
    Wide m=magnitude(n);
    do { *--p=char('0'+m%10); m/=10; } while(m);
    while(std::end(buf)-p<width) *--p='0';
    if(n<0) *--p='-';
    return {p,std::end(buf)};
}
Wide bigint(VM &vm,V x) {
    V b=vm.toBigInt(x,false);
    V n=field(b,Payload);
    if(isFix(n)) return integer(n);
    // Convert the exact Scheme integer in base ten. No intermediate
    // floating-point value may touch an epoch or a sub-millisecond field.
    auto digits=text(vm.stringOf(b));
    bool negative=digits.front()=='-';
    if(negative) digits.remove_prefix(1);
    if(digits.size()>22) range("instant out of range");
    Wide v=0;
    for(char32_t c:digits) v=v*10+c-'0';
    return negative?-v:v;
}
V bigValue(VM &vm,Wide n) {
    if(magnitude(n)<(Wide(1)<<61)) return vm.bigint(fix(n));
    return vm.toBigInt(vm.ascii(decimal(n)),false);
}
string dateString(Date d) {
    auto y=d.year;
    string year=y>=0&&y<=9999?decimal(y,4):(y>0?"+":"")+decimal(y,6);
    return year+"-"+decimal(d.month,2)+"-"+decimal(d.day,2);
}
string timeString(int64_t ns,int digits) {
    string s=decimal(ns/hour,2)+":"+decimal(ns/minute%60,2);
    if(digits==-2) return s;
    s+=":"+decimal(ns/second%60,2);
    if(digits>0||(digits<0&&ns%second)) {
        auto f=decimal(ns%second,9);
        if(digits>=0) f.resize(digits);
        else while(f.back()=='0') f.pop_back();
        s+="."+f;
    }
    return s;
}
string offsetString(int64_t ns,bool minutePrecision) {
    if(minutePrecision) ns=round(ns,minute,Mode::HalfExpand);
    return (ns<0?"-":"+")+timeString(magnitude(ns),ns%minute?-1:-2);
}
string lower(View id) {
    string out(id);
    for(char &c:out) if(c>='A'&&c<='Z') c+='a'-'A';
    return out;
}
}
