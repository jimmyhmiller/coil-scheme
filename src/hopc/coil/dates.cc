#include "links.hh"
#include "js.hh"
#include <CoreFoundation/CoreFoundation.h>
#undef nil
#include <chrono>
#include <ctime>

namespace js {
namespace {
constexpr double limit=8640000000000000.;
constexpr double day=86400000.;
double clip(double t) {
    return std::abs(t)<=limit?std::trunc(t)+0.:NAN;
}
double now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
}
// Keep the zone local to the isolate. Changing process.env.TZ must not
// call tzset() on another worker's behalf.
struct DateZone {
    CFTimeZoneRef ref=nullptr;
    struct DataSlot {
        Key key;
        V shape=undef;
        int index=-1;
        V read(VM &vm,V object) {
            if(!hasType(object,Type::Object)) return undef;
            if(shape!=field(object,ShapeId)) {
                shape=field(object,ShapeId);
                index=vm.locate(object,key);
                if(index>=0&&(vm.shape(object).props[index].flags&Accessor)) index=-1;
            }
            return index<0?undef:vm.slot(object,index);
        }
    };
    DataSlot environment, setting;
    V *currentName;
    explicit DateZone(VM &vm):environment{vm.key(U"env")},setting{vm.key(U"TZ")},
        currentName(scheme_root(vm.ctx)) {}
    struct Transition { double start, delta; };
    std::vector<Transition> transitions;
    mutable size_t recent=0;
    // CoreFoundation exposes its time zone database as TZif. Read
    // explicit transitions once (RFC 9636, section 3). Outside the
    // covered interval the OS interprets the extension rule, including
    // future changes. Unsupported formats always use the OS as well.
    void loadTransitions() {
        transitions.clear();
        recent=0;
        CFDataRef bytes=CFTimeZoneGetData(ref);
        if(!bytes) return;
        auto data=CFDataGetBytePtr(bytes);
        size_t length=CFDataGetLength(bytes), at=0;
        auto word=[](const uint8_t *p) {
            return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];
        };
        for(size_t width:{4,8}) {
            if(length-at<44) return;
            auto header=data+at;
            if(std::memcmp(header,"TZif",4)||word(header+28)) return;
            size_t count=word(header+32), types=word(header+36);
            size_t bytes=count*(width+1)+types*6+word(header+40)+word(header+20)+word(header+24);
            at+=44;
            if(bytes>length-at||types==0||types>256) return;
            if(width==4&&header[4]>='2'&&header[4]<='4') {
                at+=bytes;
                continue;
            }
            if((width==4&&header[4])||count<2) return;
            auto times=data+at, indices=times+width*count, records=indices+count;
            std::vector<Transition> loaded;
            loaded.reserve(count);
            for(size_t i=0;i<count;++i) {
                auto p=times+width*i;
                int64_t seconds=width==4?int32_t(word(p)):int64_t(uint64_t(word(p))<<32|word(p+4));
                double start=double(seconds)*1000.;
                if(indices[i]>=types||(!loaded.empty()&&start<=loaded.back().start)) return;
                loaded.push_back({start,1000.*int32_t(word(records+6*indices[i]))});
            }
            transitions.swap(loaded);
            break;
        }
    }
    ~DateZone() { if(ref) CFRelease(ref); }
    void update(VM &vm) {
        // Checking local time must not invoke guest getters. Observe
        // plain data updates, including replacement of the environment.
        V value=setting.read(vm,environment.read(vm,*vm.processObject));
        if(!isStr(value)) value=undef;
        if(ref&&*currentName==value) return;
        vm.ctx->write(V(currentName),*currentName,value);
        Text name=value==undef?Text():text(value);
        if(ref) CFRelease(ref);
        ref=nullptr;
        if(!name.empty()) {
            auto bytes=utf8(name);
            auto id=CFStringCreateWithCString(nullptr,bytes.c_str(),kCFStringEncodingUTF8);
            if(id) {
                ref=CFTimeZoneCreateWithName(nullptr,id,true);
                CFRelease(id);
            }
            if(!ref) ref=CFTimeZoneCreateWithTimeIntervalFromGMT(nullptr,0);
        } else ref=CFTimeZoneCopySystem();
        loadTransitions();
    }
    double offset(double utc) const {
        if(!transitions.empty()&&utc>=transitions.front().start&&utc<transitions.back().start) {
            if(utc<transitions[recent].start||utc>=transitions[recent+1].start) {
                auto pos=std::upper_bound(transitions.begin(),transitions.end(),utc,
                    [](double value,const Transition &t){return value<t.start;});
                recent=size_t(pos-transitions.begin())-1;
            }
            return transitions[recent].delta;
        }
        return CFTimeZoneGetSecondsFromGMT(ref,utc/1000.-kCFAbsoluteTimeIntervalSince1970)*1000.;
    }
    double universal(double wall) const {
        if(!(std::abs(wall)<=limit+day)) return NAN;
        // During an overlap choose the first instant. During a forward
        // gap apply the pre-transition offset, advancing through the gap.
        double before=offset(wall-2*day);
        double first=wall-before;
        double current=offset(first);
        if(current==before) return first;
        double second=wall-current;
        return offset(second)==current?second:first;
    }
};
namespace {
using Zone=DateZone;
Zone &zone(VM &vm) {
    vm.localZone->update(vm);
    return *vm.localZone;
}
enum Part { Year, Month, Date, Hours, Minutes, Seconds, Milliseconds, Weekday, ZoneOffset };
using Parts=std::array<double,8>;
Parts split(double t) {
    // Invert the March-based calendar in join. Split into 400-year
    // cycles first, using floor division even before the Unix epoch.
    int64_t ms=int64_t(t), days=ms/86400000;
    int rem=ms%86400000;
    if(rem<0) {rem+=86400000;--days;}
    int64_t z=days+719468;
    int era=(z<0?z-146096:z)/146097;
    unsigned d=z-era*146097;
    unsigned y=(d-d/1460+d/36524-d/146096)/365;
    unsigned within=d-(365*y+y/4-y/100);
    int m=(5*within+2)/153;
    int date=within-(153*m+2)/5+1;
    int year=era*400+int(y)+(m>=10);
    int month=m<10?m+2:m-10;
    return {double(year),double(month),double(date),double(rem/3600000),
            double(rem/60000%60),double(rem/1000%60),double(rem%1000),double((days%7+11)%7)};
}
double join(Parts p) {
    for(double &part:p) {
        if(!std::isfinite(part)) return NAN;
        part=std::trunc(part);
    }
    double y=p[Year]+std::floor(p[Month]/12.);
    double m=std::fmod(p[Month],12.);
    if(m<0) m+=12;
    if(std::abs(y)>1000000.) return NAN;
    // Count days from the March-based start of a 400-year Gregorian
    // cycle. Month and day overflow are intentional in the Date setters.
    if(m<2) { --y; m+=12; }
    double days=y*365.+std::floor(y/4.)-std::floor(y/100.)+std::floor(y/400.)
               +std::floor((153.*(m-2.)+2.)/5.)+p[Date]-1.-719468.;
    // MakeTime rounds every product and addition separately. The
    // final addition to the day component happens after MakeTime.
    double time=p[Hours]*3600000.+p[Minutes]*60000.+p[Seconds]*1000.+p[Milliseconds];
    return days*day+time;
}
double components(VM &vm,Slots args) {
    Parts p={NAN,0,1,0,0,0,0,0};
    for(size_t i=0;i<args.size()&&i<7;i++) p[i]=vm.numeric(args[i]);
    double y=std::trunc(p[Year]);
    if(y>=0&&y<=99) p[Year]=1900+y;
    return join(p);
}
constexpr const char *days[]={"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
constexpr const char *months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
double parseDate(VM &vm,Text s) {
    Parts p={0,0,1,0,0,0,0,0};
    auto consume=[&](char32_t c) {
        if(s.empty()||s[0]!=c) return false;
        s.remove_prefix(1);
        return true;
    };
    auto digits=[&](size_t count) {
        if(s.size()<count) return -1;
        int n=0;
        for(char32_t c:s.substr(0,count)) {
            if(c<'0'||c>'9') return -1;
            n=n*10+int(c-'0');
        }
        s.remove_prefix(count);
        return n;
    };
    auto name=[&](auto &table) {
        if(s.size()>=3) {
            for(size_t i=0;i<std::size(table);i++) if(std::equal(s.begin(),s.begin()+3,table[i])) {
                s.remove_prefix(3);
                return int(i);
            }
        }
        return -1;
    };
    // Date.parse accepts both canonical human-readable forms in
    // addition to ISO. Local and UTC forms put the day on opposite
    // sides of the month and use an unbounded, signed year.
    bool calendar=name(days)>=0;
    if(calendar) {
        bool utc=consume(',');
        if(!consume(' ')) return NAN;
        if(utc) {
            p[Date]=digits(2);
            if(!consume(' ')) return NAN;
            p[Month]=name(months);
        } else {
            p[Month]=name(months);
            if(!consume(' ')) return NAN;
            p[Date]=digits(2);
        }
        if(!consume(' ')) return NAN;
        bool negative=consume('-');
        size_t n=0;
        while(n<s.size()&&s[n]>='0'&&s[n]<='9') n++;
        if(n<4||n>6) return NAN;
        p[Year]=(negative?-1:1)*digits(n);
    } else {
        bool negative=consume('-');
        int year=digits(negative||consume('+')?6:4);
        if(year<0||(year==0&&negative)) return NAN;
        p[Year]=negative?-year:year;
        if(consume('-')) {
            p[Month]=digits(2)-1;
            if(consume('-')) p[Date]=digits(2);
        }
    }
    if(p[Month]<0||p[Month]>11||p[Date]<1||p[Date]>31) return NAN;
    bool clock=(!calendar&&(consume('T')||consume('t')))||consume(' ');
    if(clock) {
        p[Hours]=digits(2);
        if(!consume(':')) return NAN;
        p[Minutes]=digits(2);
        if(consume(':')) {
            p[Seconds]=digits(2);
            if(consume('.')) {
                size_t n=0;
                while(n<s.size()&&s[n]>='0'&&s[n]<='9') n++;
                if(!n) return NAN;
                p[Milliseconds]=digits(std::min(n,size_t(3)))*(n==1?100:n==2?10:1);
                if(n>3) s.remove_prefix(n-3);
            }
        }
        if(p[Hours]<0||p[Hours]>24||p[Minutes]<0||p[Minutes]>59||p[Seconds]<0||p[Seconds]>59||
           (p[Hours]==24&&(p[Minutes]||p[Seconds]||p[Milliseconds]))) return NAN;
    }
    double t=join(p);
    if(s.empty()) return clip(clock||calendar?zone(vm).universal(t):t);
    if(calendar) {
        if(!s.starts_with(U" GMT")) return NAN;
        s.remove_prefix(4);
        if(s.empty()) return clip(t);
    } else if(consume('Z')||consume('z')) return s.empty()?clip(t):NAN;
    bool west=consume('-');
    if(!west&&!consume('+')) return NAN;
    int h=digits(2);
    consume(':');
    int m=digits(2);
    if(calendar&&s.starts_with(U" (")&&s.back()==')') s={};
    if(h<0||h>23||m<0||m>59||!s.empty()) return NAN;
    return clip(t+(west?1:-1)*(h*60+m)*60000.);
}
V timeValue(V self) {
    if(!hasType(self,Type::Date)) throw GuestError(ErrorKind::Type,"invalid Date receiver");
    return field(self,Payload);
}
V saveTime(VM &vm,V &self,double t) {
    V value=vm.ctx->number(clip(t));
    vm.ctx->write(self,field(self,Payload),value);
    return value;
}
template<Part part,bool utc>
V getPart(VM &vm,V &self,Slots,bool) {
    V value=timeValue(self);
    double t=real(value);
    if(std::isnan(t)) return value;
    double delta=utc?0.:zone(vm).offset(t);
    if constexpr(part==ZoneOffset) return vm.ctx->number(delta==0?0.:-delta/60000.);
    return fix(split(t+delta)[part]);
}
// Accessors on actual Dates return an existing value or an immediate.
// No JS conversion or allocation is allowed on the unrooted call path.
template<Part part,bool utc>
V probePart(VM &vm,V self,V,V) {
    static_assert(part!=ZoneOffset);
    if(!hasType(self,Type::Date)) return retryCall;
    return getPart<part,utc>(vm,self,{},false);
}
template<Part part,bool utc>
V setPart(VM &vm,V &self,Slots args,bool) {
    double t=real(timeValue(self));
    // Read the old time before invoking user conversions. On an
    // invalid time most setters return NaN without storing it: a
    // conversion may itself have changed the receiver.
    constexpr size_t last=part<=Date?Date:Milliseconds;
    double values[last-part+1];
    values[0]=vm.numeric(at(args));
    size_t count=std::clamp<size_t>(args.size(),1,last-part+1);
    if constexpr(part!=Year)
        for(size_t i=1;i<count;++i) values[i]=vm.numeric(args[i]);
    if(std::isnan(t)) {
        if constexpr(part!=Year) return vm.ctx->number(NAN);
        t=0;
    } else if(!utc) t+=zone(vm).offset(t);
    if constexpr(part==Year)
        for(size_t i=1;i<count;++i) values[i]=vm.numeric(args[i]);
    double wall;
    if constexpr(part>=Hours) {
        // Clock setters retain the calendar day. Avoid converting the
        // date to a year and month only to reconstruct the same day.
        double midnight=std::floor(t/day)*day;
        int ms=int(t-midnight);
        double clock[]={double(ms/3600000),double(ms/60000%60),double(ms/1000%60),double(ms%1000)};
        for(size_t i=0;i<count;i++) clock[part-Hours+i]=std::trunc(values[i]);
        wall=midnight+(clock[0]*3600000.+clock[1]*60000.+clock[2]*1000.+clock[3]);
    } else {
        Parts p=split(t);
        if constexpr(part==Date) wall=t+(std::trunc(values[0])-p[Date])*day;
        else {
            std::copy_n(values,count,p.begin()+part);
            wall=join(p);
        }
    }
    return saveTime(vm,self,utc?wall:zone(vm).universal(wall));
}
V iso(VM &vm,V &self,Slots,bool) {
    double t=real(timeValue(self));
    if(!std::isfinite(t)) throw GuestError(ErrorKind::Range,"Invalid time value");
    auto p=split(t);
    char year[12],result[64];
    std::snprintf(year,sizeof year,p[Year]>=0&&p[Year]<=9999?"%04d":"%+07d",int(p[Year]));
    std::snprintf(result,sizeof result,"%s-%02d-%02dT%02d:%02d:%02d.%03dZ",year,int(p[Month])+1,
                  int(p[Date]),int(p[Hours]),int(p[Minutes]),int(p[Seconds]),int(p[Milliseconds]));
    return vm.ascii(result);
}
enum class Style { Full, DateOnly, TimeOnly, UTC };
template<Style style>
V describe(VM &vm,double t) {
    if(!std::isfinite(t)) return vm.ascii("Invalid Date");
    Zone *z=style==Style::UTC?nullptr:&zone(vm);
    double delta=z?z->offset(t):0.;
    auto p=split(t+delta);
    const char *weekday=days[int(p[Weekday])], *month=months[int(p[Month])];
    char year[12],date[48],clock[48];
    std::snprintf(year,sizeof year,"%s%04d",p[Year]<0?"-":"",std::abs(int(p[Year])));
    if(style==Style::UTC) std::snprintf(date,sizeof date,"%s, %02d %s %s",weekday,int(p[Date]),month,year);
    else std::snprintf(date,sizeof date,"%s %s %02d %s",weekday,month,int(p[Date]),year);
    if(style==Style::DateOnly) return vm.ascii(date);
    std::snprintf(clock,sizeof clock,"%02d:%02d:%02d GMT",int(p[Hours]),int(p[Minutes]),int(p[Seconds]));
    if(style==Style::UTC) return vm.ascii(std::string(date)+" "+clock);
    int minutes=int(std::abs(delta)/60000.);
    char suffix[16];
    std::snprintf(suffix,sizeof suffix,"%c%02d%02d",delta<0?'-':'+',minutes/60,minutes%60);
    std::string full=style==Style::TimeOnly?"":std::string(date)+" ";
    full+=clock;
    full+=suffix;
    auto kind=CFTimeZoneIsDaylightSavingTime(z->ref,t/1000.-kCFAbsoluteTimeIntervalSince1970)
        ?kCFTimeZoneNameStyleDaylightSaving:kCFTimeZoneNameStyleStandard;
    auto locale=CFLocaleCreate(nullptr,CFSTR("en_US"));
    auto name=CFTimeZoneCopyLocalizedName(z->ref,kind,locale);
    CFRelease(locale);
    if(name) {
        char buf[256];
        if(CFStringGetCString(name,buf,sizeof buf,kCFStringEncodingUTF8)) full+=" ("+std::string(buf)+")";
        CFRelease(name);
    }
    return vm.string(decode(full));
}

// ECMA-262 locale methods use the system locale and the isolate's
// current time zone. Keep the platform calendar and field ordering.
template<Style style>
V localized(VM &vm,V &self,Slots,bool) {
    double t=real(timeValue(self));
    if(!std::isfinite(t)) return vm.ascii("Invalid Date");
    Zone &z=zone(vm);
    auto locale=CFLocaleCopyCurrent();
    auto pattern=style==Style::TimeOnly?CFSTR("jmmss"):style==Style::DateOnly?CFSTR("yMd"):CFSTR("yMdjmmss");
    auto format=CFDateFormatterCreateDateFormatFromTemplate(nullptr,pattern,0,locale);
    auto formatter=CFDateFormatterCreate(nullptr,locale,kCFDateFormatterNoStyle,kCFDateFormatterNoStyle);
    CFRelease(locale);
    if(!format||!formatter) {
        if(format) CFRelease(format);
        if(formatter) CFRelease(formatter);
        throw GuestError(ErrorKind::Range,"unavailable date format");
    }
    CFDateFormatterSetFormat(formatter,format);
    CFDateFormatterSetProperty(formatter,kCFDateFormatterTimeZone,z.ref);
    CFRelease(format);
    auto rendered=CFDateFormatterCreateStringWithAbsoluteTime(nullptr,formatter,t/1000.-kCFAbsoluteTimeIntervalSince1970);
    CFRelease(formatter);
    if(!rendered) throw GuestError(ErrorKind::Range,"invalid date format");
    std::vector<UniChar> units(CFStringGetLength(rendered));
    CFStringGetCharacters(rendered,CFRangeMake(0,units.size()),units.data());
    CFRelease(rendered);
    return vm.string(String(units.begin(),units.end()));
}
}
namespace temporal {
std::string systemZone(VM &vm) {
    auto name=CFTimeZoneGetName(zone(vm).ref);
    char buffer[256];
    if(!name||!CFStringGetCString(name,buffer,sizeof buffer,kCFStringEncodingUTF8)) return "UTC";
    return buffer;
}
}

void VM::installDates() {
    localZone=std::make_shared<DateZone>(*this);
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::Date,U"Date",[](VM &vm,V &,Slots args,bool construct) {
        if(!construct) return describe<Style::Full>(vm,now());
        double t;
        if(args.empty()) t=now();
        else if(args.size()==1) {
            V val=hasType(args[0],Type::Date)?timeValue(args[0]):vm.primitive(args[0],Hint::Default);
            t=isStr(val)?parseDate(vm,text(val)):vm.numeric(val);
        } else {
            t=components(vm,args);
            t=zone(vm).universal(t);
        }
        Roots r(vm.ctx);
        V &obj=r.keep(vm.object(Type::Date));
        saveTime(vm,obj,t);
        return obj;
    },7));
    method(ctor,U"UTC",[](VM &vm,V &,Slots args,bool){return vm.ctx->number(clip(components(vm,args)));},7);
    method(ctor,U"now",[](VM &,V &,Slots,bool){return fix(now());});
    method(ctor,U"parse",[](VM &vm,V &,Slots args,bool){
        return vm.ctx->number(parseDate(vm,text(vm.stringOf(at(args)))));
    },1);
    V &proto=*protos[int(Type::Date)];
    V &convert=r.keep(builtin(U"[Symbol.toPrimitive]",[](VM &vm,V &self,Slots args,bool) {
        if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid receiver");
        V hint=at(args);
        if(!isStr(hint)||(text(hint)!=U"default"&&text(hint)!=U"string"&&text(hint)!=U"number"))
            throw GuestError(ErrorKind::Type,"invalid primitive hint");
        return vm.ordinaryPrimitive(self,text(hint)!=U"number");
    },1));
    define(proto,primitiveKey,convert,Hidden|ReadOnly);
    method(proto,U"valueOf",[](VM &,V &self,Slots,bool){return timeValue(self);});
    method(proto,U"getTime",[](VM &,V &self,Slots,bool){return timeValue(self);},0,
        [](VM &,V self,V,V){return hasType(self,Type::Date)?field(self,Payload):retryCall;});
    method(proto,U"setTime",[](VM &vm,V &self,Slots args,bool){
        timeValue(self);
        return saveTime(vm,self,vm.numeric(at(args)));
    },1);
    method(proto,U"getTimezoneOffset",getPart<ZoneOffset,false>);
    method(proto,U"getDay",getPart<Weekday,false>,0,probePart<Weekday,false>);
    method(proto,U"getUTCDay",getPart<Weekday,true>,0,probePart<Weekday,true>);
    auto component=[&]<Part part>(Text name,int arity) {
        method(proto,U"get"+String(name),getPart<part,false>,0,probePart<part,false>);
        method(proto,U"getUTC"+String(name),getPart<part,true>,0,probePart<part,true>);
        method(proto,U"set"+String(name),setPart<part,false>,arity);
        method(proto,U"setUTC"+String(name),setPart<part,true>,arity);
    };
    component.operator()<Year>(U"FullYear",3);
    component.operator()<Month>(U"Month",2);
    component.operator()<Date>(U"Date",1);
    component.operator()<Hours>(U"Hours",4);
    component.operator()<Minutes>(U"Minutes",3);
    component.operator()<Seconds>(U"Seconds",2);
    component.operator()<Milliseconds>(U"Milliseconds",1);
    method(proto,U"toISOString",iso);
    method(proto,U"toString",[](VM &vm,V &self,Slots,bool){return describe<Style::Full>(vm,real(timeValue(self)));});
    method(proto,U"toUTCString",[](VM &vm,V &self,Slots,bool){return describe<Style::UTC>(vm,real(timeValue(self)));});
    define(proto,U"toGMTString",get(proto,U"toUTCString"),Hidden);
    method(proto,U"toDateString",[](VM &vm,V &self,Slots,bool){return describe<Style::DateOnly>(vm,real(timeValue(self)));});
    method(proto,U"toTimeString",[](VM &vm,V &self,Slots,bool){return describe<Style::TimeOnly>(vm,real(timeValue(self)));});
    method(proto,U"toLocaleDateString",localized<Style::DateOnly>);
    method(proto,U"toLocaleTimeString",localized<Style::TimeOnly>);
    method(proto,U"toLocaleString",localized<Style::Full>);
    method(proto,U"getYear",[](VM &vm,V &self,Slots,bool){
        V year=getPart<Year,false>(vm,self,{},false);
        return isFix(year)?year-fix(1900):year;
    });
    method(proto,U"setYear",[](VM &vm,V &self,Slots args,bool){
        double t=real(timeValue(self)), y=std::trunc(vm.numeric(at(args)));
        if(std::isnan(y)) return saveTime(vm,self,NAN);
        Parts p=split(std::isnan(t)?0.:t+zone(vm).offset(t));
        p[Year]=y>=0&&y<=99?1900+y:y;
        return saveTime(vm,self,zone(vm).universal(join(p)));
    },1);
    method(proto,U"toJSON",[](VM &vm,V &self,Slots,bool){
        Roots r(vm.ctx);
        V &obj=r.keep(vm.box(self));
        V n=vm.primitive(obj);
        if(isNum(n)&&!std::isfinite(real(n))) return nil;
        V fn=vm.get(obj,U"toISOString");
        return vm.call(fn,obj,{});
    },1);
    installTemporal();
    dateShape=field(proto,ShapeId);
    dateConversionSlot=locate(proto,primitiveKey);
    dateValueSlot=locate(proto,key(U"valueOf"));
    dateConversionId=field(convert,Payload);
    dateValueId=field(slot(proto,dateValueSlot),Payload);
}
}

namespace js {
extern "C" void scheme_js_dates(VM &vm) { vm.installDates(); }
}
