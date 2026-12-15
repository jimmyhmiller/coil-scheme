#include "temporal.hh"

namespace js::temporal {
namespace {
bool hasCalendar(V x) {
    return hasType(x,Type::PlainDate)||hasType(x,Type::PlainDateTime)||hasType(x,Type::PlainMonthDay)
        ||hasType(x,Type::PlainYearMonth)||hasType(x,Type::ZonedDateTime);
}
int64_t constrain(int64_t n,int64_t first,int64_t last,bool reject) {
    if(reject&&(n<first||n>last)) range("calendar or time component out of range");
    return std::clamp(n,first,last);
}
void checkCalendar(View name) {
    // ECMAScript without the optional Intl calendar extensions supports
    // the proleptic Gregorian calendar under its ISO identifier.
    if(lower(name)!="iso8601") range("unsupported calendar identifier");
}
int parseCode(View s) {
    if((s.size()!=3&&(s.size()!=4||s[3]!='L'))||s[0]!='M'||
       s[1]<'0'||s[1]>'9'||s[2]<'0'||s[2]>'9') range("invalid month code");
    int m=(s[1]-'0')*10+s[2]-'0';
    if(!m&&s.size()==3) range("invalid month code");
    return m;
}
bool needsTime(Type kind) {
    return kind==Type::PlainDateTime||kind==Type::PlainTime||kind==Type::ZonedDateTime;
}
}
bool overflow(VM &vm,V opts) {
    return choice(vm,options(opts),U"overflow",{"constrain","reject"},0);
}
void calendar(VM &,V input,bool property) {
    if(property&&hasCalendar(input)) return;
    string id=requireString(input);
    if(property&&lower(id)!="iso8601") {
        for(Type t:{Type::ZonedDateTime,Type::PlainDate,Type::PlainTime,Type::PlainYearMonth,Type::PlainMonthDay}) {
            Parsed parsed;
            try {parsed=parseISO(id,t);}
            catch(const GuestError &) {continue;}
            if(!parsed.calendar.empty()) checkCalendar(parsed.calendar);
            return;
        }
    }
    checkCalendar(id);
}
void requirePartial(VM &vm,V input) {
    if(!jsObject(input)||hasCalendar(input)||hasType(input,Type::PlainTime)) badType("expected a partial property bag");
    Roots r(vm.ctx);
    V &obj=r.keep(input);
    if(vm.get(obj,U"calendar")!=undef||vm.get(obj,U"timeZone")!=undef)
        badType("partial fields cannot replace calendar or timeZone");
}
// Both lookup and conversion of each property are observable. Prepare
// all fields in lexicographic order before reading the overflow policy.
Bag readBag(VM &vm,V input,Type kind,bool partial) {
    Roots r(vm.ctx);
    V &obj=r.keep(input);
    Bag b;
    bool date=kind!=Type::PlainTime, time=needsTime(kind);
    if(!partial&&date) {
        V value=vm.get(obj,U"calendar");
        if(value!=undef) calendar(vm,value,true);
    }
    auto number=[&](Text key,std::optional<int64_t> &out,bool positive=false) {
        V x=vm.get(obj,key);
        if(x==undef) return;
        out=finiteInt(vm,x,positive); b.any=true;
    };
    auto readTime=[&](Unit u){if(time) number(names[u],b.time[u-Hour]);};
    if(date&&kind!=Type::PlainYearMonth) number(U"day",b.day,true);
    readTime(Hour);readTime(Microsecond);readTime(Millisecond);readTime(Minute);
    if(date) {
        number(U"month",b.month,true);
        V value=vm.get(obj,U"monthCode");
        if(value!=undef) {
            V code=vm.primitive(value,Hint::String);
            b.code=requireString(code);
            parseCode(*b.code);
            b.any=true;
        }
    }
    readTime(Nanosecond);
    if(kind==Type::ZonedDateTime) {
        V value=vm.get(obj,U"offset");
        if(value!=undef) {
            b.offset=parseOffset(requireString(vm.primitive(value,Hint::String)),false);
            b.any=true;
        }
    }
    readTime(Second);
    if(!partial&&kind==Type::ZonedDateTime) {
        V zone=vm.get(obj,U"timeZone");
        if(zone!=undef) b.zone=timeZoneId(vm,zone);
    }
    if(date) number(U"year",b.year);
    if((partial||!date)&&!b.any) badType("no recognized Temporal fields");
    return b;
}
Local interpret(const Bag &b,Type kind,bool reject,const Local *base) {
    Local out;
    if(kind!=Type::PlainTime) {
        bool md=kind==Type::PlainMonthDay, ym=kind==Type::PlainYearMonth;
        if(!base&&((!md&&!b.year)||(!ym&&!b.day)||(!b.month&&!b.code))) badType("missing date fields");
        int64_t y=b.year.value_or(base&&!md?base->date.year:1972);
        int64_t m=b.month.value_or(base?base->date.month:1);
        int64_t d=b.day.value_or(base&&!ym?base->date.day:1);
        if(b.code) {
            int code=parseCode(*b.code);
            if(code<1||code>12||b.code->size()!=3||(b.month&&m!=code)) range("monthCode incompatible with ISO month");
            m=code;
        }
        m=constrain(m,1,12,reject);
        d=constrain(d,1,monthDays(y,int(m)),reject);
        out.date={md?1972:y,int(m),int(d)};
    }
    if(needsTime(kind)) {
        for(int i=Hour;i<=Nanosecond;++i) {
            auto max=scale[i-1]/scale[i];
            int64_t n=b.time[i-Hour].value_or(base?base->time/scale[i]%max:0);
            out.time+=constrain(n,0,max-1,reject)*scale[i];
        }
    }
    // A relativeTo bag with no zone contributes only its calendar
    // date. Midnight on the earliest plain date is not a date-time.
    bool dateOnly=kind==Type::ZonedDateTime&&b.zone.empty()&&!base;
    validPlain(dateOnly?Type::PlainDate:kind,out);
    return out;
}
void validPlain(Type kind,Local local) {
    if(kind==Type::PlainTime) {
        if(local.time<0||local.time>=day) range("invalid time");
        return;
    }
    auto date=local.date;
    validDate(date);
    if(date.year < -271821||date.year>275760) range("date out of range");
    if(kind==Type::PlainYearMonth) {
        if((date.year==-271821&&date.month<4)||(date.year==275760&&date.month>9)) range("year-month out of range");
    } else if(kind==Type::PlainDateTime||kind==Type::ZonedDateTime) validLocal(local);
    else validLocal({date,day/2});
}
V makePlain(VM &vm,Type type,Local local,V target) {
    validPlain(type,local);
    if(type==Type::PlainTime) local.date=Date{};
    if(!needsTime(type)) local.time=0;
    return create(vm,type,local,target);
}
Local plain(VM &vm,V x,Type kind,V opts) {
    Roots r(vm.ctx);
    V &o=r.keep(opts),&input=r.keep(x);
    Local local;
    if(hasType(input,kind)) {
        local=payload<Local>(input);
    } else if((kind==Type::PlainDate||kind==Type::PlainDateTime||kind==Type::PlainTime)&&
              hasType(input,Type::ZonedDateTime)) {
        local=zonedValue(input).local();
    } else if((kind==Type::PlainDateTime&&hasType(input,Type::PlainDate))||
              ((kind==Type::PlainDate||kind==Type::PlainTime)&&hasType(input,Type::PlainDateTime))) {
        local=payload<Local>(input);
    } else if(jsObject(input)) {
        auto b=readBag(vm,input,kind);
        return interpret(b,kind,overflow(vm,o));
    } else {
        auto result=parseISO(requireString(input),kind);
        if(kind!=Type::PlainTime&&!result.calendar.empty()) checkCalendar(result.calendar);
        local=result.local;
        if(kind==Type::PlainMonthDay) local.date.year=1972;
        if(kind==Type::PlainYearMonth) local.date.day=1;
    }
    overflow(vm,o);
    if(!needsTime(kind)) local.time=0;
    if(kind==Type::PlainTime) local.date=Date{};
    validPlain(kind,local);
    return local;
}
Point zonedValue(V x) {
    brand(x,Type::ZonedDateTime);
    return {payload<Wide>(x),utf8(text(field(x,Extra)))};
}
V makeZoned(VM &vm,Wide n,View zone,V target) {
    checkInstant(n);
    return create(vm,Type::ZonedDateTime,n,target,zone);
}

namespace {
Point toPoint(VM &vm,V input,V opts,bool relative) {
    Roots r(vm.ctx);
    V &x=r.keep(input),&o=r.keep(opts);
    if(hasType(x,Type::ZonedDateTime)) {
        disambiguation(vm,options(o));
        offsetPolicy(vm,o,OffsetPolicy::Reject);
        overflow(vm,o);
        return zonedValue(x);
    }
    if(relative&&(hasType(x,Type::PlainDate)||hasType(x,Type::PlainDateTime))) {
        return {utc({payload<Local>(x).date,0}),{}};
    }
    Parsed p;
    Bag bag;
    string zone;
    bool fields=jsObject(x);
    if(fields) {
        bag=readBag(vm,x,Type::ZonedDateTime);
        zone=bag.zone;
        if(!relative&&zone.empty()) badType("timeZone required");
    } else {
        string source=requireString(x);
        if(relative) {
            try {p=parseISO(source,Type::ZonedDateTime);}
            catch(const GuestError &) {p=parseISO(source,Type::PlainDateTime);}
        } else p=parseISO(source,Type::ZonedDateTime);
        if(!p.zone.empty()) zone=timeZoneId(vm,vm.ascii(p.zone));
        if(!p.calendar.empty()) checkCalendar(p.calendar);
    }
    auto policy=disambiguation(vm,options(o));
    auto offsets=offsetPolicy(vm,o,OffsetPolicy::Reject);
    bool reject=overflow(vm,o);
    Local local=fields?interpret(bag,Type::ZonedDateTime,reject):p.local;
    if(zone.empty()) {
        validPlain(Type::PlainDate,local);
        return {utc({local.date,0}),{}};
    }
    if(!fields&&!p.time) return {dayStart(zone,local.date),zone};
    if(p.z) return {checkInstant(utc(local)),zone};
    auto delta=bag.offset;
    if(p.offset) delta=p.delta;
    return {resolve(zone,local,policy,delta,offsets,!fields&&!p.secondsOffset),zone};
}
}
Point zoned(VM &vm,V input,V opts) {return toPoint(vm,input,opts,false);}
std::optional<Point> relativeTo(VM &vm,V opts) {
    V input=option(vm,opts,U"relativeTo");
    if(input==undef) return {};
    return toPoint(vm,input,undef,true);
}
}

