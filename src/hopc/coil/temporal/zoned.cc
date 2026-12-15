#include "temporal.hh"

namespace js::temporal {
namespace {
constexpr auto kind=Type::ZonedDateTime;
V construct(VM &vm,V &target,Slots args,bool constructing) {
    if(!constructing) badType("ZonedDateTime requires new");
    Wide ns=checkInstant(bigint(vm,at(args)));
    string zone=zoneIdentifier(requireString(at(args,1)));
    if(at(args,2)!=undef) calendar(vm,at(args,2));
    return makeZoned(vm,ns,zone,target);
}
V with(VM &vm,V &self,Slots args,bool) {
    auto point=zonedValue(self);
    requirePartial(vm,at(args));
    auto local=point.local();
    auto fields=readBag(vm,at(args),kind,true);
    Roots r(vm.ctx);
    V &o=r.keep(options(at(args,1)));
    auto policy=disambiguation(vm,o);
    auto selection=offsetPolicy(vm,o,OffsetPolicy::Prefer);
    auto updated=interpret(fields,kind,overflow(vm,o),&local);
    auto delta=fields.offset.value_or(zoneOffset(point.zone,point.ns));
    return makeZoned(vm,resolve(point.zone,updated,policy,delta,selection),point.zone);
}
V withTime(VM &vm,V &self,Slots args,bool) {
    auto point=zonedValue(self);
    auto local=point.local();
    if(at(args)==undef) return makeZoned(vm,dayStart(point.zone,local.date),point.zone);
    local.time=plain(vm,at(args),Type::PlainTime).time;
    return makeZoned(vm,resolve(point.zone,local),point.zone);
}
template<bool sub> V adjust(VM &vm,V &self,Slots args,bool) {
    auto start=zonedValue(self);
    auto d=toDuration(vm,at(args));
    auto end=addPoint(start,sub?d.negated():d,overflow(vm,at(args,1)));
    return makeZoned(vm,end.ns,end.zone);
}
template<bool since> V diff(VM &vm,V &self,Slots args,bool) {
    auto start=zonedValue(self),end=zoned(vm,at(args));
    auto settings=difference(vm,at(args,1),Year,Nanosecond,Hour,since);
    if(settings.largest<=Day&&!sameZone(start.zone,end.zone))
        range("calendar difference requires the same time zone");
    auto d=between(start,end,settings);
    return makeDuration(vm,since?d.negated():d);
}
std::pair<Wide,Wide> dayBounds(const Point &point) {
    Date date=point.local().date;
    Wide start=dayStart(point.zone,date);
    Wide end=dayStart(point.zone,civil(epochDay(date)+1));
    return {start,end};
}
V roundZoned(VM &vm,V &self,Slots args,bool) {
    auto point=zonedValue(self);
    auto settings=roundOptions(vm,at(args),false);
    Unit u=settings.smallest;
    Wide step=Wide(settings.increment)*scale[u];
    if(u==Day) {
        auto [start,end]=dayBounds(point);
        point.ns=start+round(point.ns-start,end-start,settings.mode);
    } else if(step>1) {
        auto local=point.local();
        auto rounded=balance(utc({local.date,0})+round(local.time,step,settings.mode));
        point.ns=resolve(point.zone,rounded,Disambiguation::Compatible,zoneOffset(point.zone,point.ns),OffsetPolicy::Prefer);
    }
    return makeZoned(vm,point.ns,point.zone);
}
template<bool format> V display(VM &vm,V &self,Slots args,bool) {
    auto point=zonedValue(self);
    Roots r(vm.ctx);
    V &o=r.keep(format?options(at(args)):undef);
    int cal=calendarName(vm,o);
    int digits=fractionalDigits(vm,o);
    int hide=choice(vm,o,U"offset",{"auto","never"},0);
    Mode mode=rounding(vm,o,Mode::Trunc);
    Unit u=unit(vm,option(vm,o,U"smallestUnit"));
    int zone=choice(vm,o,U"timeZoneName",{"auto","never","critical"},0);
    validateUnit(u,Minute,Nanosecond);
    auto p=precision(u,digits);
    Wide ns=round(point.ns,p.step,mode,true);
    int64_t offset=zoneOffset(point.zone,ns);
    auto local=balance(ns+offset);
    string s=dateString(local.date)+"T"+timeString(local.time,p.digits);
    if(!hide) s+=offsetString(offset,true);
    if(zone!=1) s+=(zone==2?"[!":"[")+point.zone+"]";
    return vm.ascii(s+suffix(cal));
}
V change(VM &vm,V &self,Slots args,bool) {
    auto point=zonedValue(self);
    if(at(args)==undef) badType("direction required");
    V direction=isStr(at(args))?at(args):vm.get(options(at(args)),U"direction");
    if(direction==undef) range("missing transition direction");
    string name=asString(vm,direction);
    if(name!="next"&&name!="previous") range("invalid transition direction");
    auto ns=transition(point.zone,point.ns,name=="next");
    return ns?makeZoned(vm,*ns,point.zone):nil;
}
template<Type result> V convert(VM &vm,V &self,Slots,bool) {
    return makePlain(vm,result,zonedValue(self).local());
}
}

void installZoned(VM &vm,V &ns) {
    Roots r(vm.ctx);
    V &ctor=r.keep(constructor(vm,ns,kind,U"ZonedDateTime",construct,2));
    vm.method(ctor,U"from",[](VM &vm,V &,Slots args,bool){
        auto point=zoned(vm,at(args),at(args,1));
        return makeZoned(vm,point.ns,point.zone);
    },1);
    vm.method(ctor,U"compare",[](VM &vm,V &,Slots args,bool){
        auto a=zoned(vm,at(args)),b=zoned(vm,at(args,1));
        return fix(compare(a.ns,b.ns));
    },2);
    installFields(vm,kind);
    getter(vm,kind,U"timeZoneId",[](VM &,V &x,Slots,bool){
        brand(x,kind);
        return field(x,Extra);
    });
    getter(vm,kind,U"epochMilliseconds",[](VM &,V &x,Slots,bool){
        brand(x,kind);
        return fix(floorDiv(payload<Wide>(x),1000000));
    });
    getter(vm,kind,U"epochNanoseconds",[](VM &vm,V &x,Slots,bool){
        brand(x,kind);
        return bigValue(vm,payload<Wide>(x));
    });
    getter(vm,kind,U"hoursInDay",[](VM &vm,V &x,Slots,bool){
        auto [start,end]=dayBounds(zonedValue(x));
        return vm.ctx->number(ratio(end-start,hour));
    });
    getter(vm,kind,U"offset",[](VM &vm,V &x,Slots,bool){
        auto point=zonedValue(x);
        return vm.ascii(offsetString(zoneOffset(point.zone,point.ns)));
    });
    getter(vm,kind,U"offsetNanoseconds",[](VM &,V &x,Slots,bool){
        auto point=zonedValue(x);
        return fix(zoneOffset(point.zone,point.ns));
    });
    V &proto=*vm.protos[size_t(kind)];
    vm.method(proto,U"add",adjust<false>,1);
    vm.method(proto,U"subtract",adjust<true>,1);
    vm.method(proto,U"until",diff<false>,1);
    vm.method(proto,U"since",diff<true>,1);
    vm.method(proto,U"round",roundZoned,1);
    vm.method(proto,U"equals",[](VM &vm,V &self,Slots args,bool){
        auto a=zonedValue(self),b=zoned(vm,at(args));
        return boolean(a.ns==b.ns&&sameZone(a.zone,b.zone));
    },1);
    vm.method(proto,U"with",with,1);
    vm.method(proto,U"withPlainTime",withTime);
    vm.method(proto,U"withTimeZone",[](VM &vm,V &self,Slots args,bool){
        auto point=zonedValue(self);
        return makeZoned(vm,point.ns,timeZoneId(vm,at(args)));
    },1);
    vm.method(proto,U"withCalendar",[](VM &vm,V &self,Slots args,bool){
        auto point=zonedValue(self);
        calendar(vm,at(args),true);
        return makeZoned(vm,point.ns,point.zone);
    },1);
    vm.method(proto,U"toString",display<true>);
    vm.method(proto,U"toJSON",display<false>);
    vm.method(proto,U"toLocaleString",display<false>);
    vm.method(proto,U"getTimeZoneTransition",change,1);
    vm.method(proto,U"startOfDay",[](VM &vm,V &self,Slots,bool){
        auto point=zonedValue(self);
        return makeZoned(vm,dayStart(point.zone,point.local().date),point.zone);
    });
    vm.method(proto,U"toInstant",[](VM &vm,V &self,Slots,bool){
        return makeInstant(vm,zonedValue(self).ns);
    });
    vm.method(proto,U"toPlainDate",convert<Type::PlainDate>);
    vm.method(proto,U"toPlainDateTime",convert<Type::PlainDateTime>);
    vm.method(proto,U"toPlainTime",convert<Type::PlainTime>);
}
}
