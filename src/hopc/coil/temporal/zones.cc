#include "temporal.hh"
#include <unicode/ucal.h>
#include <unicode/uenum.h>

namespace js::temporal {
namespace {
bool fixed(View zone){return !zone.empty()&&(zone.front()=='+'||zone.front()=='-');}
bool universal(View zone) {return zone=="UTC"||zone=="Etc/UTC"||zone=="GMT"||zone=="Etc/GMT";}
void check(UErrorCode error) {
    if(U_FAILURE(error)) range("time zone data unavailable");
}
using Calendar=std::unique_ptr<UCalendar,decltype(&ucal_close)>;
const std::unordered_map<string,string> &namesByCase() {
    static const auto index=[]{
        std::unordered_map<string,string> all;
        UErrorCode status=U_ZERO_ERROR;
        std::unique_ptr<UEnumeration,decltype(&uenum_close)> ids(ucal_openTimeZones(&status),uenum_close);
        check(status);
        while(auto *s=uenum_next(ids.get(),nullptr,&status)) {
            View id=s;
            if(id=="Etc/Unknown"||id=="SystemV"||id.starts_with("SystemV/")) continue;
            all.emplace(lower(id),id);
        }
        check(status);
        all.emplace("utc","UTC");
        return all;
    }();
    return index;
}
string zoneName(View input) {
    if(fixed(input)) return offsetString(parseOffset(input,true));
    if(!zoneSyntax(input)) range("invalid time zone name");
    auto &zones=namesByCase();
    auto it=zones.find(lower(input));
    if(it==zones.end()) range("unknown time zone");
    return it->second;
}
string canonical(View zone) {
    if(universal(zone)) return "UTC";
    if(fixed(zone)) return string(zone);
    std::u16string id(zone.begin(),zone.end());
    UChar result[256];
    UErrorCode error=U_ZERO_ERROR;
    UBool system=false;
    int n=ucal_getCanonicalTimeZoneID(id.data(),int(id.size()),result,256,&system,&error);
    check(error);
    string name(result,result+n);
    return universal(name)?"UTC":name;
}
// Each native worker owns its calendar. Supplying the epoch explicitly
// avoids dependence on the default civil calendar or process time zone.
UCalendar *atTime(View zone,Wide ns) {
    struct Cache { string name; Calendar cal{nullptr,ucal_close}; };
    static thread_local Cache cache;
    UErrorCode error=U_ZERO_ERROR;
    if(!cache.cal||cache.name!=zone) {
        std::u16string id(zone.begin(),zone.end());
        Calendar cal(ucal_open(id.data(),int(id.size()),"en_US_POSIX",UCAL_GREGORIAN,&error),ucal_close);
        check(error);
        cache.cal=std::move(cal);
        cache.name=zone;
    }
    ucal_setMillis(cache.cal.get(),double(floorDiv(ns,1000000)),&error);
    check(error);
    return cache.cal.get();
}
}
bool sameZone(View a,View b){return a==b||canonical(a)==canonical(b);}
string zoneIdentifier(View input){return zoneName(input);}
string timeZoneId(VM &vm,V value) {
    (void)vm;
    if(hasType(value,Type::ZonedDateTime)) return utf8(text(field(value,Extra)));
    string input=requireString(value);
    if(!fixed(input)&&zoneSyntax(input)) return zoneName(input);
    if(fixed(input)&&input.size()<=6) return zoneName(input);
    // Only the bracketed annotation contributes a zone when both an
    // annotation and an offset are present.
    for(Type kind:{Type::ZonedDateTime,Type::PlainDateTime,Type::Instant,Type::PlainTime,
                   Type::PlainMonthDay,Type::PlainYearMonth}) {
        Parsed date;
        try {date=parseISO(input,kind);}
        catch(const GuestError &) {continue;}
        if(!date.zone.empty()) return zoneName(date.zone);
        if(date.z) return "UTC";
        if(date.offset&&!date.secondsOffset) return offsetString(date.delta);
        break;
    }
    range("time zone required");
}
int64_t zoneOffset(View zone,Wide ns) {
    if(zone.empty()||universal(zone)) return 0;
    if(fixed(zone)) return parseOffset(zone,true);
    auto *cal=atTime(zone,ns);
    UErrorCode error=U_ZERO_ERROR;
    int64_t raw=ucal_get(cal,UCAL_ZONE_OFFSET,&error);
    int64_t dst=ucal_get(cal,UCAL_DST_OFFSET,&error);
    check(error);
    return (raw+dst)*1000000;
}
std::optional<Wide> transition(View zone,Wide ns,bool next) {
    if(zone.empty()||universal(zone)||fixed(zone)) return {};
    auto *cal=atTime(zone,ns);
    UDate value=0;
    UErrorCode error=U_ZERO_ERROR;
    auto direction=next?UCAL_TZ_TRANSITION_NEXT:
        ns%1000000?UCAL_TZ_TRANSITION_PREVIOUS_INCLUSIVE:UCAL_TZ_TRANSITION_PREVIOUS;
    bool found=ucal_getTimeZoneTransitionDate(cal,direction,&value,&error);
    check(error);
    if(!found||!std::isfinite(value)||std::abs(value)>8640000000000000.) return {};
    return Wide(value)*1000000;
}
Wide resolve(View zone,Local local,Disambiguation policy,std::optional<int64_t> offset,
             OffsetPolicy selection,bool matchMinutes) {
    validLocal(local);
    Wide wall=utc(local);
    if(offset&&selection==OffsetPolicy::Use) return checkInstant(wall-*offset);
    // When checking an explicit offset, the unshifted ISO date also
    // has to be within the instant day range (CheckISODaysRange).
    if(offset&&selection!=OffsetPolicy::Ignore&&magnitude(epochDay(local.date))>100000000)
        range("date outside the UTC offset matching range");
    int64_t before=zoneOffset(zone,wall-day), after=zoneOffset(zone,wall+day);
    Wide candidates[2];
    int count=0;
    for(int64_t delta:{before,after}) {
        Wide instant=wall-delta;
        if(count&&candidates[0]==instant) continue;
        if(zoneOffset(zone,instant)!=delta) continue;
        if(offset&&selection!=OffsetPolicy::Ignore&&
           (delta==*offset||(matchMinutes&&round(delta,minute,Mode::HalfExpand)==*offset)))
            return checkInstant(instant);
        candidates[count++]=instant;
    }
    if(offset&&selection==OffsetPolicy::Reject) range("UTC offset does not match the time zone");
    if(count==1) return checkInstant(candidates[0]);
    if(policy==Disambiguation::Reject) range("ambiguous or skipped local time");
    if(count==2) {
        if(candidates[1]<candidates[0]) std::swap(candidates[0],candidates[1]);
        return checkInstant(candidates[policy==Disambiguation::Later]);
    }
    return checkInstant(wall-(policy==Disambiguation::Earlier?after:before));
}
Wide dayStart(View zone,Date date) {
    Local midnight{date,0};
    Wide n=resolve(zone,midnight);
    if(n+zoneOffset(zone,n)==utc(midnight)) return n;
    // A forward transition can straddle midnight. The first instant
    // after the gap, rather than midnight shifted by the gap, starts it.
    auto start=transition(zone,n+1,false);
    if(!start) range("missing start-of-day transition");
    return *start;
}
Disambiguation disambiguation(VM &vm,V opts) {
    return Disambiguation(choice(vm,opts,U"disambiguation",{"compatible","earlier","later","reject"},0));
}
OffsetPolicy offsetPolicy(VM &vm,V opts,OffsetPolicy fallback) {
    return OffsetPolicy(choice(vm,opts,U"offset",{"use","prefer","ignore","reject"},int(fallback)));
}
Local Point::local() const {return balance(ns+zoneOffset(zone,ns));}
}
