#include "temporal.hh"

namespace js::temporal {
int Duration::sign() const {
    for(double v:field) if(v!=0) return v<0?-1:1;
    return 0;
}
Unit Duration::largest() const {
    for(int i=Year;i<Nanosecond;++i) if(field[i]!=0) return Unit(i);
    return Nanosecond;
}
Duration Duration::negated() const {
    Duration result;
    for(int i=Year;i<=Nanosecond;++i) result[i]=field[i]?-field[i]:0;
    return result;
}
Wide Duration::clock() const {
    Wide ns=0;
    for(int i=Hour;i<=Nanosecond;++i) ns+=Wide(field[i])*scale[i];
    return ns;
}
Wide Duration::elapsed() const {return Wide(field[Day])*day+clock();}
void Duration::validate() const {
    int direction=sign();
    for(int i=Year;i<=Nanosecond;++i) {
        double v=field[i];
        if(!std::isfinite(v)||std::trunc(v)!=v||v*direction<0) range("invalid duration fields");
        // Bound inputs before converting to native integers. This also
        // makes the exact sum below safe on exceptionally large Numbers.
        if(i<Day?std::abs(v)>=4294967296.:std::abs(v)>double(durationLimit)/scale[i])
            range("duration component out of range");
    }
    if(magnitude(elapsed())>=durationLimit) range("duration out of range");
}
Duration fromTime(Wide value,Unit largest) {
    Duration result;
    bool negative=value<0;
    Wide ns=magnitude(value);
    if(ns>=durationLimit) range("duration out of range");
    for(int i=std::max(Day,largest);i<=Nanosecond;++i) {
        Wide part=ns/scale[i];
        result[i]=double(negative?-part:part);
        ns%=scale[i];
    }
    result.validate();
    return result;
}

namespace {
bool isDigit(char c){return c>='0'&&c<='9';}
double component(VM &vm,V value) {
    double d=vm.numeric(value);
    if(!std::isfinite(d)||std::trunc(d)!=d) range("duration fields must be integral");
    return d==0?0:d;
}
Duration fields(VM &vm,V input,Duration result={}) {
    Roots r(vm.ctx);
    V &obj=r.keep(input);
    bool any=false;
    for(Unit u:{Day,Hour,Microsecond,Millisecond,Minute,Month,Nanosecond,Second,Week,Year}) {
        V x=vm.get(obj,plurals[u]);
        if(x==undef) continue;
        any=true;
        result[u]=component(vm,x);
    }
    if(!any) badType("no duration properties");
    result.validate();
    return result;
}
}
Duration parseDuration(View input) {
    auto s=lower(input);
    size_t i=0;
    auto peek=[&](){return i<s.size()?s[i]:'\0';};
    bool negative=peek()=='-';
    if(negative||peek()=='+') ++i;
    if(peek()!='p') range("duration must start with P");
    ++i;
    Duration result;
    bool time=false;
    int last=-1;
    while(i<s.size()) {
        if(peek()=='t'&&!time){time=true;++i;}
        if(!isDigit(peek())) range("expected duration number");
        Wide number=0;
        while(isDigit(peek())) {
            number=number*10+s[i++]-'0';
            if(number>durationLimit) range("duration too large");
        }
        bool fraction=peek()=='.'||peek()==',';
        int decimalPart=0;
        if(fraction) {
            ++i;
            if(!time||!isDigit(peek())) range("expected a fractional time unit");
            for(int n=0;n<9;++n)
                decimalPart=decimalPart*10+(isDigit(peek())?s[i++]-'0':0);
        }
        Unit u=Unset;
        switch(peek()) {
        case 'y':if(!time) u=Year;break;
        case 'm':u=time?Minute:Month;break;
        case 'w':if(!time) u=Week;break;
        case 'd':if(!time) u=Day;break;
        case 'h':if(time) u=Hour;break;
        case 's':if(time) u=Second;break;
        }
        if(u==Unset||int(u)<=last) range("invalid duration designator");
        ++i;
        last=u;
        result[u]=double(number);
        if(fraction) {
            if(i!=s.size()) range("fractional unit must be last");
            int64_t rest=int64_t(decimalPart)*(scale[u]/second);
            for(int j=u+1;j<=Nanosecond;++j) {
                result[j]=rest/scale[j];
                rest%=scale[j];
            }
        }
    }
    if(last<0) range("empty duration");
    result.validate();
    return negative?result.negated():result;
}
Duration toDuration(VM &vm,V input) {
    if(hasType(input,Type::Duration)) return payload<Duration>(input);
    if(jsObject(input)) return fields(vm,input);
    return parseDuration(requireString(input));
}
V makeDuration(VM &vm,const Duration &d,V target) {
    d.validate();
    return create(vm,Type::Duration,d,target);
}

string durationString(const Duration &d,int digits) {
    string s=d.sign()<0?"-P":"P";
    auto write=[&](Unit unit,char c) {
        if(d[unit]) s+=decimal(magnitude(Wide(d[unit])))+c;
    };
    write(Year,'Y');write(Month,'M');write(Week,'W');write(Day,'D');
    Wide sub=0;
    for(int i=Second;i<=Nanosecond;++i) sub+=magnitude(Wide(d[i]))*scale[i];
    bool showSeconds=sub||digits>=0||d.largest()>=Second;
    if(d[Hour]||d[Minute]||showSeconds) {
        s+='T';write(Hour,'H');write(Minute,'M');
        if(showSeconds) {
            s+=decimal(sub/second);
            if(digits>0||(digits<0&&sub%second)) {
                string part=decimal(sub%second,9);
                if(digits>0) part.resize(digits);
                else while(part.back()=='0') part.pop_back();
                s+="."+part;
            }
            s+='S';
        }
    }
    return s;
}

// Scale the rational into the binary64 significand range before dividing.
// Independently rounding the two operands changes the last bit for long
// durations expressed in very small units.
double ratio(Wide numerator,Wide denominator) {
    if(denominator<=0) range();
    if(!numerator) return 0;
    Wide n=magnitude(numerator),d=denominator;
    int exponent=0;
    while(n<d){n*=2;--exponent;}
    while(n>=d*2){d*=2;++exponent;}
    Wide mantissa=1;
    n-=d;
    for(int i=0;i<52;++i) {
        n*=2;
        mantissa*=2;
        if(n>=d){n-=d;++mantissa;}
    }
    if(2*n>d||(2*n==d&&mantissa%2)) ++mantissa;
    return std::ldexp(double(numerator<0?-mantissa:mantissa),exponent-52);
}

namespace {
Duration receiver(V x){brand(x,Type::Duration);return payload<Duration>(x);}
template<bool sub> V combine(VM &vm,V &self,Slots args,bool) {
    auto a=receiver(self), b=toDuration(vm,at(args));
    Unit largest=std::min(a.largest(),b.largest());
    if(largest<Day) range("cannot add variable-length calendar units without a date");
    return makeDuration(vm,fromTime(a.elapsed()+(sub?-b.elapsed():b.elapsed()),largest));
}
template<Unit u> V getField(VM &vm,V &self,Slots,bool) {
    return vm.ctx->number(receiver(self)[u]);
}
template<size_t... i> void installFields(VM &vm,std::index_sequence<i...>) {
    (getter(vm,Type::Duration,plurals[i],getField<Unit(i)>),...);
}
V compareDurations(VM &vm,V &,Slots args,bool) {
    auto a=toDuration(vm,at(args)),b=toDuration(vm,at(args,1));
    auto point=relativeTo(vm,options(at(args,2)));
    if(std::equal(std::begin(a.field),std::end(a.field),b.field)) return fix(0);
    auto largest=std::min(a.largest(),b.largest());
    if(largest<Day&&!point) range("calendar units require relativeTo");
    if(point&&largest<=Day) {
        auto left=addPoint(*point,a), right=addPoint(*point,b);
        return fix(compare(left.ns,right.ns));
    }
    return fix(compare(a.elapsed(),b.elapsed()));
}
V roundDuration(VM &vm,V &self,Slots args,bool) {
    auto d=receiver(self);
    if(at(args)==undef) badType("round requires options");
    V &o=args[0];
    bool shorthand=isStr(o);
    if(!shorthand) options(o);
    Unit largest=shorthand?Unset:unit(vm,vm.get(o,U"largestUnit"));
    auto point=shorthand?std::nullopt:relativeTo(vm,o);
    auto step=shorthand?1:increment(vm,o);
    Mode mode=shorthand?Mode::HalfExpand:rounding(vm,o,Mode::HalfExpand);
    Unit smallest=unit(vm,shorthand?o:vm.get(o,U"smallestUnit"));
    validateUnit(smallest,Year,Nanosecond);
    validateUnit(largest,Year,Nanosecond,true);
    if(smallest==Unset&&largest==Unset) range("round needs a unit");
    if(smallest==Unset) smallest=Nanosecond;
    if(largest>=Auto) largest=std::min(d.largest(),smallest);
    if(largest>smallest) range("unit order");
    if(smallest>=Hour) checkStep(step,scale[smallest-1]/scale[smallest]);
    else if(step>1&&smallest!=largest) range("cannot round several calendar units");
    if(point) {
        if(point->zone.empty()&&d.sign()) validLocal(point->local());
        return makeDuration(vm,between(*point,addPoint(*point,d),{largest,smallest,step,mode}));
    }
    if(largest<Day||d.largest()<Day) range("calendar units require relativeTo");
    return makeDuration(vm,fromTime(round(d.elapsed(),Wide(step)*scale[smallest],mode),largest));
}
V durationTotal(VM &vm,V &self,Slots args,bool) {
    auto d=receiver(self);
    if(at(args)==undef) badType("total requires options");
    V &o=args[0];
    bool shorthand=isStr(o);
    if(!shorthand) options(o);
    auto point=shorthand?std::nullopt:relativeTo(vm,o);
    Unit u=unit(vm,shorthand?o:vm.get(o,U"unit"));
    if(u>=Auto) range("expected a unit");
    if(point) {
        if(point->zone.empty()&&d.sign()) validLocal(point->local());
        return vm.ctx->number(total(*point,addPoint(*point,d),u));
    }
    if(u<Day||d.largest()<Day) range("calendar units require relativeTo");
    return vm.ctx->number(ratio(d.elapsed(),scale[u]));
}
V plainString(VM &vm,V &self,Slots,bool) {return vm.ascii(durationString(receiver(self),-1));}
V display(VM &vm,V &self,Slots args,bool) {
    auto d=receiver(self);
    Roots r(vm.ctx);
    V &o=r.keep(options(at(args)));
    int digits=fractionalDigits(vm,o);
    Mode mode=rounding(vm,o,Mode::Trunc);
    Unit u=unit(vm,option(vm,o,U"smallestUnit"));
    validateUnit(u,Second,Nanosecond);
    auto p=precision(u,digits);
    if(p.step!=1) {
        Unit top=std::min(Second,d.largest());
        auto result=fromTime(round(d.clock(),p.step,mode),top);
        for(int i=Year;i<=Day;++i) result[i]+=d[i];
        result.validate();
        d=result;
    }
    return vm.ascii(durationString(d,p.digits));
}
}

void installDuration(VM &vm,V &ns) {
    Roots r(vm.ctx);
    auto kind=Type::Duration;
    V &ctor=r.keep(constructor(vm,ns,kind,U"Duration",[](VM &vm,V &target,Slots args,bool construct){
        if(!construct) badType("Duration requires new");
        Duration d;
        for(int i=Year;i<=Nanosecond;++i)
            if(at(args,i)!=undef) d[i]=component(vm,args[i]);
        return makeDuration(vm,d,target);
    },0));
    vm.method(ctor,U"from",[](VM &vm,V &,Slots args,bool){return makeDuration(vm,toDuration(vm,at(args)));},1);
    vm.method(ctor,U"compare",compareDurations,2);
    installFields(vm,std::make_index_sequence<10>{});
    getter(vm,kind,U"blank",[](VM &,V &self,Slots,bool){return boolean(!receiver(self).sign());});
    getter(vm,kind,U"sign",[](VM &,V &self,Slots,bool){return fix(receiver(self).sign());});
    V &proto=*vm.protos[size_t(kind)];
    vm.method(proto,U"with",[](VM &vm,V &self,Slots args,bool){
        auto d=receiver(self);
        if(!jsObject(at(args))) badType();
        return makeDuration(vm,fields(vm,args[0],d));
    },1);
    vm.method(proto,U"abs",[](VM &vm,V &self,Slots,bool){
        auto d=receiver(self);
        return makeDuration(vm,d.sign()<0?d.negated():d);
    });
    vm.method(proto,U"negated",[](VM &vm,V &self,Slots,bool){return makeDuration(vm,receiver(self).negated());});
    vm.method(proto,U"add",combine<false>,1);
    vm.method(proto,U"subtract",combine<true>,1);
    vm.method(proto,U"round",roundDuration,1);
    vm.method(proto,U"total",durationTotal,1);
    vm.method(proto,U"toString",display);
    vm.method(proto,U"toJSON",plainString);
    vm.method(proto,U"toLocaleString",plainString);
}
}

