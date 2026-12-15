#pragma once
#include "../js.hh"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <optional>
#include <string_view>
#include <type_traits>

namespace js::temporal {
// ISO dates extend one day past the instant range. Durations may be
// much larger. Keep absolute positions, offsets and fractions integral
// until the conversion to a JavaScript Number.
using Wide=__int128;
using View=std::string_view;
using std::string;
constexpr int64_t second=1000000000, minute=60*second, hour=60*minute, day=24*hour;
constexpr Wide limit=Wide(100000000)*day;
constexpr Wide durationLimit=(Wide(1)<<53)*second;
enum Unit { Year,Month,Week,Day,Hour,Minute,Second,Millisecond,Microsecond,Nanosecond,Auto,Unset };
constexpr int64_t scale[]={0,0,0,day,hour,minute,second,1000000,1000,1};
constexpr Text names[]={U"year",U"month",U"week",U"day",U"hour",U"minute",U"second",
                        U"millisecond",U"microsecond",U"nanosecond"};
constexpr Text plurals[]={U"years",U"months",U"weeks",U"days",U"hours",U"minutes",U"seconds",
                          U"milliseconds",U"microseconds",U"nanoseconds"};
enum class Mode { Ceil,Floor,Expand,Trunc,HalfCeil,HalfFloor,HalfExpand,HalfTrunc,HalfEven };
struct Date {
    int64_t year=1970;
    int month=1,day=1;
    auto operator<=>(const Date &) const=default;
};
struct Local {
    Date date;
    int64_t time=0;
    auto operator<=>(const Local &) const=default;
};
struct Duration {
    double field[10]{};
    double &operator[](size_t n){return field[n];}
    double operator[](size_t n)const{return field[n];}
    int sign() const;
    Unit largest() const;
    Duration negated() const;
    Wide clock() const;
    Wide elapsed() const;
    void validate() const;
};
struct Parsed {
    Local local;
    bool date=false, time=false, z=false, offset=false, secondsOffset=false;
    int64_t delta=0;
    string zone,calendar;
};
struct Bag {
    std::optional<int64_t> year,month,day;
    std::optional<string> code;
    std::optional<int64_t> time[6],offset;
    string zone;
    bool any=false;
};
struct Point {
    Wide ns=0; // UTC instant, or wall-clock nanoseconds for a plain date
    string zone;
    Local local() const;
};
struct Diff {
    Unit largest,smallest;
    int64_t increment;
    Mode mode;
};
struct Precision {
    int digits=-1; // -1 selects the shortest fraction, -2 omits seconds
    int64_t step=1;
};

[[noreturn]] inline void range(const char *message="invalid Temporal value"){throw GuestError(ErrorKind::Range,message);}
[[noreturn]] inline void badType(const char *message="invalid Temporal argument"){throw GuestError(ErrorKind::Type,message);}
inline Wide magnitude(Wide v){return v<0?-v:v;}
inline Wide floorDiv(Wide n,Wide d){return n/d-(n%d<0);}
inline int64_t mod(Wide n,int64_t d){int64_t r=n%d;return r<0?r+d:r;}
inline int compare(Wide a,Wide b){return (a>b)-(a<b);}
inline bool leap(int64_t year){return year%4==0&&(year%100!=0||year%400==0);}
inline Wide checkInstant(Wide ns){if(magnitude(ns)>limit) range("instant out of range");return ns;}
inline V arg(Slots a,int i=0){return at(a,i);}
inline void brand(V x,Type t){if(!hasType(x,t)) badType("incompatible Temporal receiver");}
inline string asString(VM &vm,V x){return utf8(text(vm.stringOf(x)));}
inline string requireString(V x){if(!isStr(x)) badType("expected a string");return utf8(text(x));}
inline V option(VM &vm,V object,Text name){return object==undef?undef:vm.get(object,name);}
inline V options(V x){if(x!=undef&&!jsObject(x)) badType("options must be an object");return x;}
inline int64_t finiteInt(VM &vm,V x,bool positive=false) {
    double n=std::trunc(vm.numeric(x));
    if(!std::isfinite(n)||(positive&&n<=0)) range();
    // Finite integral inputs are constrained or rejected by the caller.
    constexpr int64_t bound=INT64_C(1)<<54;
    return n>bound?bound:n<-bound?-bound:int64_t(n);
}
template<class T> inline T payload(V x) {
    static_assert(std::is_trivially_copyable_v<T>);
    V v=field(x,Payload);
    if(!is(v,SC_KIND_BYTEVECTOR)||size(v)!=sizeof(T)) throw std::logic_error("invalid Temporal slots");
    T result;
    std::memcpy(&result,data(v),sizeof(T));
    return result;
}
template<class T> V create(VM &vm,Type type,const T &value,V target=undef,View zone={}) {
    static_assert(std::is_trivially_copyable_v<T>);
    Roots r(vm.ctx);
    V &ctor=r.keep(target);
    V &parent=r.keep(ctor==undef?vm.prototype(type):vm.constructorPrototype(ctor,type));
    V &bytes=r.keep(vm.ctx->allocate(SC_KIND_BYTEVECTOR,sizeof(T),1+(sizeof(T)+7)/8));
    std::memcpy(data(bytes),&value,sizeof(T));
    V &name=r.keep(zone.empty()?undef:vm.ascii(zone));
    V obj=vm.object(type);
    field(obj,Proto)=parent;
    field(obj,Payload)=bytes;
    field(obj,Extra)=name;
    return obj;
}

int monthDays(int64_t y,int m);
int64_t epochDay(Date date);
Date civil(int64_t days);
int weekday(Date date);
int yearDay(Date date);
std::pair<int64_t,int> weekDate(Date date);
void validDate(Date date);
void validLocal(Local local);
Wide utc(Local local);
Local balance(Wide ns);
Wide round(Wide value,Wide step,Mode mode,bool asPositive=false);
Wide bigint(VM &vm,V x);
V bigValue(VM &vm,Wide n);
string decimal(Wide n,int width=1);
string dateString(Date d);
string timeString(int64_t ns,int digits=-1);
string offsetString(int64_t ns,bool minutePrecision=false);
string lower(View ascii);
Parsed parseISO(View text,Type type);
int64_t parseOffset(View input,bool minutesOnly);
bool zoneSyntax(View text);
Duration parseDuration(View text);
Duration toDuration(VM &vm,V input);
Duration fromTime(Wide nanos,Unit largest);
V makeDuration(VM &vm,const Duration &duration,V target=undef);
Wide toInstant(VM &vm,V item);
V makeInstant(VM &vm,Wide ns,V target=undef);
string zoneIdentifier(View input);
string timeZoneId(VM &vm,V input);
string systemZone(VM &vm);
int64_t zoneOffset(View zone,Wide ns);
enum class Disambiguation { Compatible,Earlier,Later,Reject };
enum class OffsetPolicy { Use,Prefer,Ignore,Reject };
Disambiguation disambiguation(VM &vm,V opts);
OffsetPolicy offsetPolicy(VM &vm,V opts,OffsetPolicy defaultPolicy);
bool sameZone(View a,View b);
std::optional<Wide> transition(View zone,Wide ns,bool next);
Wide resolve(View zone,Local local,Disambiguation policy=Disambiguation::Compatible,
             std::optional<int64_t> offset={},OffsetPolicy selection=OffsetPolicy::Reject,bool matchMinutes=false);
Wide dayStart(View zone,Date date);
V makeZoned(VM &vm,Wide ns,View zone,V target=undef);

int choice(VM &vm,V opts,Text key,std::initializer_list<View> allowed,int fallback);
Unit unit(VM &vm,V x);
void validateUnit(Unit unit,Unit first,Unit last,bool autoAllowed=false);
Mode rounding(VM &vm,V opts,Mode fallback);
int64_t increment(VM &vm,V opts);
void checkStep(int64_t step,int64_t maximum,bool inclusive=false);
int fractionalDigits(VM &vm,V opts);
Precision precision(Unit unit,int digits);
Diff difference(VM &vm,V opts,Unit first,Unit last,Unit defaultLargest,bool since);
void getter(VM &vm,Type type,Text name,Native fn);
void tag(VM &vm,V &obj,Text label);
V constructor(VM &vm,V &ns,Type type,Text name,Native fn,int arity);
bool overflow(VM &vm,V opts);
void calendar(VM &vm,V input,bool property=false);
void requirePartial(VM &vm,V input);
Bag readBag(VM &vm,V input,Type kind,bool partial=false);
Local interpret(const Bag &bag,Type kind,bool reject,const Local *base=nullptr);
Local plain(VM &vm,V x,Type kind,V opts=undef);
void validPlain(Type kind,Local local);
V makePlain(VM &vm,Type type,Local local,V target=undef);
Point zoned(VM &vm,V input,V opts=undef);
Point zonedValue(V x);
Diff roundOptions(VM &vm,V input,bool timeOnly);
int calendarName(VM &vm,V opts);
string suffix(int show);
void installFields(VM &vm,Type kind);
std::optional<Point> relativeTo(VM &vm,V opts);
Date addCalendar(Date start,const Duration &d,bool reject);
Point addPoint(const Point &point,const Duration &d,bool reject=false);
Duration betweenMonths(Date start,Date end,Diff options);
Duration between(const Point &start,const Point &end,Diff options);
double total(const Point &start,const Point &end,Unit unit);
double ratio(Wide numerator,Wide denominator);
void installInstant(VM &vm,V &ns);
void installDuration(VM &vm,V &ns);
void installPlain(VM &vm,V &ns);
void installZoned(VM &vm,V &ns);
void installNow(VM &vm,V &ns);
}
