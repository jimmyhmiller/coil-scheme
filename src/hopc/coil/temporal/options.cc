#include "temporal.hh"

namespace js::temporal {
int choice(VM &vm,V opts,Text key,std::initializer_list<View> allowed,int fallback) {
    V x=option(vm,opts,key);
    if(x==undef) return fallback;
    string value=asString(vm,x);
    int ix=0;
    for(View candidate:allowed) {
        if(value==candidate) return ix;
        ++ix;
    }
    range("invalid Temporal option");
}
Unit unit(VM &vm,V x) {
    if(x==undef) return Unset;
    Text s=text(vm.stringOf(x));
    if(s==U"auto") return Auto;
    for(int i=Year;i<=Nanosecond;++i) if(s==names[i]||s==plurals[i]) return Unit(i);
    range("unrecognized Temporal unit");
}
void validateUnit(Unit u,Unit first,Unit last,bool autoAllowed) {
    if(u==Unset||(u==Auto&&autoAllowed)) return;
    if(u<first||u>last) range("unit out of range");
}
Mode rounding(VM &vm,V opts,Mode fallback) {
    return Mode(choice(vm,opts,U"roundingMode",{"ceil","floor","expand","trunc","halfCeil","halfFloor",
                                              "halfExpand","halfTrunc","halfEven"},int(fallback)));
}
int64_t increment(VM &vm,V opts) {
    V x=option(vm,opts,U"roundingIncrement");
    if(x==undef) return 1;
    int64_t n=finiteInt(vm,x,true);
    if(n>1000000000) range("rounding increment too large");
    return n;
}
void checkStep(int64_t step,int64_t maximum,bool inclusive) {
    if(step<=0||step>maximum||(!inclusive&&step==maximum)||maximum%step!=0)
        range("invalid rounding increment");
}
int fractionalDigits(VM &vm,V opts) {
    V x=option(vm,opts,U"fractionalSecondDigits");
    if(x==undef) return -1;
    if(!isNum(x)) {
        if(asString(vm,x)=="auto") return -1;
        range("invalid fractionalSecondDigits");
    }
    double digits=std::floor(real(x));
    if(!(digits>=0&&digits<=9)) range("invalid fractionalSecondDigits");
    return int(digits);
}
Precision precision(Unit u,int digits) {
    if(u==Minute) return {-2,minute};
    if(u!=Unset) {
        validateUnit(u,Second,Nanosecond);
        return {3*(u-Second),scale[u]};
    }
    int64_t step=1;
    if(digits>=0) for(int i=digits;i<9;++i) step*=10;
    return {digits,step};
}
Diff difference(VM &vm,V opts,Unit first,Unit last,Unit defaultLargest,bool since) {
    Roots roots(vm.ctx);
    V &o=roots.keep(options(opts));
    Unit largest=unit(vm,option(vm,o,U"largestUnit"));
    auto step=increment(vm,o);
    Mode mode=rounding(vm,o,Mode::Trunc);
    Unit smallest=unit(vm,option(vm,o,U"smallestUnit"));
    validateUnit(largest,first,last,true);
    validateUnit(smallest,first,last);
    if(smallest==Unset) smallest=last;
    if(largest==Unset||largest==Auto) largest=std::min(defaultLargest,smallest);
    if(largest>smallest) range("largestUnit smaller than smallestUnit");
    if(smallest>=Hour) checkStep(step,scale[smallest-1]/scale[smallest]);
    if(since) {
        if(mode==Mode::Ceil) mode=Mode::Floor;
        else if(mode==Mode::Floor) mode=Mode::Ceil;
        else if(mode==Mode::HalfCeil) mode=Mode::HalfFloor;
        else if(mode==Mode::HalfFloor) mode=Mode::HalfCeil;
    }
    return {largest,smallest,step,mode};
}

void tag(VM &vm,V &obj,Text label) {
    V name=vm.string(label);
    vm.define(obj,vm.tagKey,name,Hidden|ReadOnly);
}
void getter(VM &vm,Type type,Text name,Native fn) {
    V get=vm.builtin(U"get "+String(name),fn,0);
    vm.accessor(vm.prototype(type),vm.key(name),get,undef,Hidden);
}
V constructor(VM &vm,V &ns,Type type,Text name,Native fn,int arity) {
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.builtin(name,fn,arity));
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    V &proto=*vm.protos[size_t(type)];
    vm.define(ctor,U"prototype",proto,Hidden|ReadOnly|Permanent);
    vm.define(proto,U"constructor",ctor,Hidden);
    vm.define(ns,name,ctor,Hidden);
    tag(vm,proto,U"Temporal."+String(name));
    vm.method(proto,U"valueOf",[](VM &,V &,Slots,bool)->V{badType("cannot convert a Temporal object to a number");});
    return ctor;
}
}
