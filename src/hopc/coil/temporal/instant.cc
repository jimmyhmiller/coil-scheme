#include "temporal.hh"

namespace js::temporal {
V makeInstant(VM &vm,Wide ns,V target) {
    checkInstant(ns);
    return create(vm,Type::Instant,ns,target);
}
Wide toInstant(VM &vm,V item) {
    if(hasType(item,Type::Instant)||hasType(item,Type::ZonedDateTime)) return payload<Wide>(item);
    if(jsObject(item)) item=vm.primitive(item,Hint::String);
    auto p=parseISO(requireString(item),Type::Instant);
    return checkInstant(utc(p.local)-p.delta);
}

namespace {
Wide receiver(V x){brand(x,Type::Instant);return payload<Wide>(x);}
template<bool sub> V adjust(VM &vm,V &self,Slots args,bool) {
    Wide start=receiver(self);
    auto d=toDuration(vm,at(args));
    if(d.largest()<=Day) range("an instant has no calendar units");
    return makeInstant(vm,start+(sub?-d.clock():d.clock()));
}
template<bool since> V diff(VM &vm,V &self,Slots args,bool) {
    Wide start=receiver(self), finish=toInstant(vm,at(args));
    auto o=difference(vm,at(args,1),Hour,Nanosecond,Second,since);
    Wide delta=round(finish-start,Wide(o.increment)*scale[o.smallest],o.mode);
    return makeDuration(vm,fromTime(since?-delta:delta,o.largest));
}
V roundInstant(VM &vm,V &self,Slots args,bool) {
    Wide ns=receiver(self);
    if(at(args)==undef) badType("round requires options");
    V &o=args[0];
    bool shorthand=isStr(o);
    if(!shorthand) options(o);
    int64_t step=shorthand?1:increment(vm,o);
    Mode mode=shorthand?Mode::HalfExpand:rounding(vm,o,Mode::HalfExpand);
    Unit u=unit(vm,shorthand?o:vm.get(o,U"smallestUnit"));
    if(u==Unset) range("smallestUnit required");
    validateUnit(u,Hour,Nanosecond);
    checkStep(step,day/scale[u],true);
    return makeInstant(vm,round(ns,Wide(step)*scale[u],mode,true));
}
string render(Wide ns,int digits,View zone) {
    int64_t offset=zone.empty()?0:zoneOffset(zone,ns);
    auto local=balance(ns+offset);
    return dateString(local.date)+"T"+timeString(local.time,digits)+(zone.empty()?"Z":offsetString(offset,true));
}
V plainString(VM &vm,V &self,Slots,bool) {
    return vm.ascii(render(receiver(self),-1,{}));
}
V display(VM &vm,V &self,Slots args,bool) {
    Wide ns=receiver(self);
    Roots r(vm.ctx);
    V &o=r.keep(options(at(args)));
    int digits=fractionalDigits(vm,o);
    Mode mode=rounding(vm,o,Mode::Trunc);
    Unit u=unit(vm,option(vm,o,U"smallestUnit"));
    V z=option(vm,o,U"timeZone");
    validateUnit(u,Minute,Nanosecond);
    string zone=z==undef?"":timeZoneId(vm,z);
    auto p=precision(u,digits);
    return vm.ascii(render(round(ns,p.step,mode,true),p.digits,zone));
}
}

void installInstant(VM &vm,V &ns) {
    Roots r(vm.ctx);
    auto kind=Type::Instant;
    V &ctor=r.keep(constructor(vm,ns,kind,U"Instant",[](VM &vm,V &target,Slots args,bool construct){
        if(!construct) badType("Instant requires new");
        Wide n=bigint(vm,at(args));
        return makeInstant(vm,n,target);
    },1));
    vm.method(ctor,U"from",[](VM &vm,V &,Slots args,bool){return makeInstant(vm,toInstant(vm,at(args)));},1);
    vm.method(ctor,U"fromEpochMilliseconds",[](VM &vm,V &,Slots args,bool){
        double n=vm.numeric(at(args));
        if(!std::isfinite(n)||std::trunc(n)!=n||std::abs(n)>8640000000000000.) range("invalid epoch milliseconds");
        return makeInstant(vm,Wide(n)*1000000);
    },1);
    vm.method(ctor,U"fromEpochNanoseconds",[](VM &vm,V &,Slots args,bool){
        return makeInstant(vm,bigint(vm,at(args)));
    },1);
    vm.method(ctor,U"compare",[](VM &vm,V &,Slots args,bool){
        Wide a=toInstant(vm,at(args)),b=toInstant(vm,at(args,1));
        return fix(compare(a,b));
    },2);
    getter(vm,kind,U"epochMilliseconds",[](VM &,V &self,Slots,bool){return fix(floorDiv(receiver(self),1000000));});
    getter(vm,kind,U"epochNanoseconds",[](VM &vm,V &self,Slots,bool){return bigValue(vm,receiver(self));});
    V &proto=*vm.protos[size_t(kind)];
    vm.method(proto,U"add",adjust<false>,1);
    vm.method(proto,U"subtract",adjust<true>,1);
    vm.method(proto,U"until",diff<false>,1);
    vm.method(proto,U"since",diff<true>,1);
    vm.method(proto,U"round",roundInstant,1);
    vm.method(proto,U"equals",[](VM &vm,V &self,Slots args,bool){
        Wide a=receiver(self);
        return boolean(a==toInstant(vm,at(args)));
    },1);
    vm.method(proto,U"toString",display);
    vm.method(proto,U"toJSON",plainString);
    vm.method(proto,U"toLocaleString",plainString);
    vm.method(proto,U"toZonedDateTimeISO",[](VM &vm,V &self,Slots args,bool){
        Wide n=receiver(self);
        return makeZoned(vm,n,timeZoneId(vm,at(args)));
    },1);
    vm.method(vm.prototype(Type::Date),U"toTemporalInstant",[](VM &vm,V &self,Slots,bool){
        brand(self,Type::Date);
        double ms=real(field(self,Payload));
        if(!std::isfinite(ms)) range("invalid date");
        return makeInstant(vm,Wide(ms)*1000000);
    });
}
}
