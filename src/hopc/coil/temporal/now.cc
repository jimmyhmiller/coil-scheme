#include "temporal.hh"

namespace js::temporal {
namespace {
Wide current() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(system_clock::now().time_since_epoch()).count();
}
template<Type kind> V nowAs(VM &vm,V &,Slots args,bool) {
    string zone=at(args)==undef?systemZone(vm):timeZoneId(vm,at(args));
    Point point{current(),zone};
    if constexpr(kind==Type::ZonedDateTime) return makeZoned(vm,point.ns,zone);
    return makePlain(vm,kind,point.local());
}
}
void installNow(VM &vm,V &ns) {
    Roots r(vm.ctx);
    V &now=r.keep(vm.object());
    vm.define(ns,U"Now",now,Hidden);
    tag(vm,now,U"Temporal.Now");
    vm.method(now,U"instant",[](VM &vm,V &,Slots,bool){return makeInstant(vm,current());});
    vm.method(now,U"timeZoneId",[](VM &vm,V &,Slots,bool){return vm.ascii(systemZone(vm));});
    vm.method(now,U"plainDateTimeISO",nowAs<Type::PlainDateTime>);
    vm.method(now,U"plainDateISO",nowAs<Type::PlainDate>);
    vm.method(now,U"plainTimeISO",nowAs<Type::PlainTime>);
    vm.method(now,U"zonedDateTimeISO",nowAs<Type::ZonedDateTime>);
}
}

namespace js {
void VM::installTemporal() {
    Roots r(ctx);
    V &ns=r.keep(object());
    define(*global,U"Temporal",ns,Hidden);
    temporal::tag(*this,ns,U"Temporal");
    temporal::installDuration(*this,ns);
    temporal::installInstant(*this,ns);
    temporal::installPlain(*this,ns);
    temporal::installZoned(*this,ns);
    temporal::installNow(*this,ns);
}
}
