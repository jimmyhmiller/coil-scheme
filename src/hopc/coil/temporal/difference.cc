#include "temporal.hh"

namespace js::temporal {
namespace {
// Compare the unregulated month/day first. Jan 31 to Feb 28 is 28
// complete days even though adding one constrained month lands on Feb 28.
Date shiftMonths(Date d,int64_t months) {
    int64_t m=d.month-1+months;
    return {d.year+int64_t(floorDiv(m,12)),int(mod(m,12)+1),d.day};
}
Date clampDay(Date d,bool reject=false) {
    int maximum=monthDays(d.year,d.month);
    if(reject&&d.day>maximum) range("day does not exist in result month");
    d.day=std::min(maximum,d.day);
    return d;
}
Duration calendarUntil(Date start,Date end,Unit largest) {
    Duration result;
    if(start==end) return result;
    int sign=start<end?1:-1;
    if(largest<=Month) {
        int64_t months=(end.year-start.year)*12+end.month-start.month;
        if((start.day-end.day)*sign>0) months-=sign;
        start=clampDay(shiftMonths(start,months));
        if(largest==Year) {
            result[Year]=months/12;
            months%=12;
        }
        result[Month]=months;
    }
    int64_t days=epochDay(end)-epochDay(start);
    if(largest==Week) {
        result[Week]=days/7;
        days%=7;
    }
    result[Day]=days;
    return result;
}
struct Split {
    Duration date;
    Wide clock;
};
Split decompose(const Point &start,const Point &end,Unit largest) {
    Local a=start.local(),b=end.local();
    if(a.date==b.date) return {{},end.ns-start.ns};
    int sign=compare(end.ns,start.ns);
    int correction=sign*(b.time-a.time)<0;
    // A repeated or skipped wall time can move the intermediate instant
    // across the destination. Find the final whole local day first.
    for(;correction<=(sign>0?2:1);++correction) {
        Local pivot={civil(epochDay(b.date)-correction*sign),a.time};
        Wide ns=start.zone.empty()?utc(pivot):resolve(start.zone,pivot);
        Wide rest=end.ns-ns;
        if(rest*sign>=0) return {calendarUntil(a.date,pivot.date,largest),rest};
    }
    range("could not balance calendar difference");
}
Duration through(Duration duration,Unit unit,int64_t value) {
    duration[unit]=value;
    for(int j=unit+1;j<=Nanosecond;++j) duration[j]=0;
    return duration;
}
struct Window {
    Duration first,last;
    Wide a,b;
};
Window window(const Point &start,Wide end,Duration date,int sign,Unit u,int64_t step) {
    int64_t count=date[u];
    if(u==Week) count+=int64_t(date[Day])/7;
    count=count/step*step;
    auto first=through(date,u,count);
    Wide a=addPoint(start,first).ns;
    for(int i=0;i<2;++i) {
        count+=step*sign;
        auto last=through(date,u,count);
        Wide b=addPoint(start,last).ns;
        if((end-a)*sign>=0&&(b-end)*sign>=0&&a!=b) return {first,last,a,b};
        first=last;
        a=b;
    }
    range("no valid calendar rounding interval");
}
Duration carry(const Point &start,Wide rounded,Duration d,int sign,Diff diff) {
    if(diff.smallest==Week) return d;
    for(int i=std::min(Day,diff.smallest)-1;i>=diff.largest;--i) {
        if(i==Week&&diff.largest!=Week) continue;
        auto next=through(d,Unit(i),int64_t(d[i])+sign);
        // An adjacent boundary is only a comparison point. An
        // unrepresentable month before the first day cannot be reached.
        Wide boundary;
        if(start.zone.empty()) {
            auto local=start.local();
            local.date=addCalendar(local.date,next,false);
            boundary=utc(local);
        } else boundary=addPoint(start,next).ns;
        if((rounded-boundary)*sign<0) break;
        d=next;
    }
    return d;
}
}
Date addCalendar(Date start,const Duration &d,bool reject) {
    int64_t months=int64_t(d[Year])*12+int64_t(d[Month]);
    Date middle=clampDay(shiftMonths(start,months),reject);
    int64_t days=int64_t(d[Week])*7+int64_t(d[Day]);
    return civil(epochDay(middle)+days);
}
Point addPoint(const Point &point,const Duration &d,bool reject) {
    if(!d.sign()) return point;
    Wide ns=point.ns;
    if(d.largest()<=Day) {
        auto local=point.local();
        local.date=addCalendar(local.date,d,reject);
        validPlain(Type::PlainDate,local);
        ns=point.zone.empty()?utc(local):resolve(point.zone,local);
    }
    ns+=d.clock();
    if(point.zone.empty()) validLocal(balance(ns));
    else checkInstant(ns);
    return {ns,point.zone};
}
Duration betweenMonths(Date start,Date end,Diff diff) {
    // A difference in whole months is already exact. It need not have
    // a representable next month beyond the end of the interval.
    if(diff.smallest==Month&&diff.increment==1)
        return calendarUntil(start,end,diff.largest);
    return between({utc({start,0}),{}},{utc({end,0}),{}},diff);
}
Duration between(const Point &start,const Point &end,Diff diff) {
    auto [largest,smallest,step,mode]=diff;
    int sign=compare(end.ns,start.ns);
    if(!sign) {
        if(start.zone.empty()||largest>=Hour||(smallest==Nanosecond&&step==1)) return {};
        sign=1;
    }
    Wide tick=Wide(step)*scale[smallest];
    if(largest>=Hour) return fromTime(round(end.ns-start.ns,tick,mode),largest);
    auto [parts,clock]=decompose(start,end,largest);
    Wide rounded=end.ns;
    bool expanded=false;
    if(smallest<Day||(smallest==Day&&!start.zone.empty())) {
        auto w=window(start,end.ns,parts,sign,smallest,step);
        Wide span=magnitude(w.b-w.a);
        Wide count=int64_t(w.first[smallest])/step;
        Wide nearest=round(count*span+end.ns-w.a,span,mode);
        expanded=nearest!=count*span;
        parts=expanded?w.last:w.first;
        rounded=expanded?w.b:w.a;
        clock=0;
    } else if(tick>1) {
        if(start.zone.empty()) {
            Wide elapsed=Wide(parts[Day])*day+clock;
            Wide adjusted=round(elapsed,tick,mode);
            expanded=(adjusted/day-elapsed/day)*sign>0;
            parts[Day]=double(adjusted/day);
            clock=adjusted%day;
            rounded+=adjusted-elapsed;
        } else {
            Wide pivot=addPoint(start,parts).ns;
            auto next=parts;
            next[Day]+=sign;
            Wide boundary=addPoint(start,next).ns;
            clock=round(clock,tick,mode);
            Wide beyond=clock-(boundary-pivot);
            if(beyond*sign>=0) {
                expanded=true;
                parts=next;
                pivot=boundary;
                clock=round(beyond,tick,mode);
            }
            rounded=pivot+clock;
        }
    }
    auto time=fromTime(clock,Hour);
    for(int i=Hour;i<=Nanosecond;++i) parts[i]=time[i];
    return expanded?carry(start,rounded,parts,sign,diff):parts;
}
double total(const Point &start,const Point &end,Unit u) {
    int sign=compare(end.ns,start.ns);
    if(!sign&&start.zone.empty()) return 0;
    // A calendar total is a fraction of the actual zoned interval. Even
    // at zero the end of that interval must be a representable instant.
    if(!sign) sign=1;
    if(u>=Hour||(u==Day&&start.zone.empty())) return ratio(end.ns-start.ns,scale[u]);
    auto split=decompose(start,end,u);
    auto w=window(start,end.ns,split.date,sign,u,1);
    Wide span=magnitude(w.b-w.a);
    return ratio(int64_t(w.first[u])*span+end.ns-w.a,span);
}
}
