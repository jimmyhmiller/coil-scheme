#include "temporal.hh"

namespace js::temporal {
namespace {
constexpr auto DT=Type::PlainDateTime, PD=Type::PlainDate, PT=Type::PlainTime,
               YM=Type::PlainYearMonth, MD=Type::PlainMonthDay;
template<Type kind> Local receiver(V x) {
    brand(x,kind);
    return payload<Local>(x);
}
template<Type kind> V construct(VM &vm,V &target,Slots args,bool constructing) {
    if(!constructing) badType("Temporal constructor requires new");
    int64_t y=1970,m=1,d=1,clock[6]={};
    int position=0;
    auto next=[&](){return finiteInt(vm,at(args,position++));};
    if constexpr(kind!=PT) {
        if constexpr(kind!=MD) y=next();
        m=next();
        if constexpr(kind!=YM) d=next();
    }
    if constexpr(kind==PT||kind==DT) {
        for(auto &component:clock) {
            V x=at(args,position++);
            if(x!=undef) component=finiteInt(vm,x);
        }
    }
    if constexpr(kind!=PT) {
        V cal=at(args,position++);
        if(cal!=undef) calendar(vm,cal);
    }
    if constexpr(kind==MD) y=at(args,position)==undef?1972:next();
    if constexpr(kind==YM) d=at(args,position)==undef?1:next();
    if(m<1||m>12||d<1||d>31) range("invalid calendar date");
    Local local={{y,int(m),int(d)},0};
    for(int i=Hour;i<=Nanosecond;++i) {
        auto component=clock[i-Hour];
        if(component<0||component>=scale[i-1]/scale[i]) range("invalid time");
        local.time+=component*scale[i];
    }
    return makePlain(vm,kind,local,target);
}
// A year-month may straddle the lower limit of PlainDate. Calendar
// arithmetic operates on day one, irrespective of the reference day.
Date firstDay(Date date) {
    date.day=1;
    validPlain(PD,{date,0});
    return date;
}
template<Type kind,bool subtract> V adjust(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<kind>(self);
    auto d=toDuration(vm,at(args));
    if(subtract) d=d.negated();
    if constexpr(kind==PT) {
        local.time=mod(local.time+d.clock(),day);
    } else {
        bool reject=overflow(vm,at(args,1));
        if constexpr(kind==YM) {
            if(d[Week]||d.elapsed()) range("year-month arithmetic requires years and months");
            local.date=firstDay(local.date);
        } else if constexpr(kind==DT) {
            Wide value=local.time+d.clock();
            local.time=mod(value,day);
            d[Day]+=double(floorDiv(value,day));
        } else d[Day]+=double(d.clock()/day);
        local.date=addCalendar(local.date,d,reject);
        if constexpr(kind==YM) validPlain(PD,local);
    }
    return makePlain(vm,kind,local);
}
template<Type kind,bool since> V diff(VM &vm,V &self,Slots args,bool) {
    auto start=receiver<kind>(self);
    auto end=plain(vm,at(args),kind);
    constexpr Unit first=kind==PT?Hour:Year;
    constexpr Unit last=kind==YM?Month:kind==PD?Day:Nanosecond;
    constexpr Unit largest=kind==YM?Year:kind==PT?Hour:Day;
    auto settings=difference(vm,at(args,1),first,last,largest,since);
    Duration result;
    if constexpr(kind==YM) {
        if(start.date!=end.date) {
            Date a=firstDay(start.date),b=firstDay(end.date);
            result=betweenMonths(a,b,settings);
        }
    } else {
        if constexpr(kind==PD) start.time=end.time=day/2;
        result=between({utc(start),{}},{utc(end),{}},settings);
    }
    return makeDuration(vm,since?result.negated():result);
}
template<Type kind> V with(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<kind>(self);
    requirePartial(vm,at(args));
    auto b=readBag(vm,at(args),kind,true);
    bool reject=overflow(vm,at(args,1));
    return makePlain(vm,kind,interpret(b,kind,reject,&local));
}
template<Type kind> V roundLocal(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<kind>(self);
    auto settings=roundOptions(vm,at(args),kind==PT);
    Wide rounded=round(local.time,Wide(settings.increment)*scale[settings.smallest],settings.mode);
    if constexpr(kind==PT) local.time=mod(rounded,day);
    else local=balance(utc({local.date,0})+rounded);
    return makePlain(vm,kind,local);
}
template<Type kind,bool format> V display(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<kind>(self);
    Roots r(vm.ctx);
    V &o=r.keep(format?options(at(args)):undef);
    int show=kind==PT?0:calendarName(vm,o);
    string result;
    if constexpr(kind==PT||kind==DT) {
        int digits=fractionalDigits(vm,o);
        Mode mode=rounding(vm,o,Mode::Trunc);
        Unit u=unit(vm,option(vm,o,U"smallestUnit"));
        validateUnit(u,Minute,Nanosecond);
        auto p=precision(u,digits);
        local=balance(utc({local.date,0})+round(local.time,p.step,mode));
        if constexpr(kind==DT) {
            validLocal(local);
            result=dateString(local.date)+"T";
        }
        result+=timeString(local.time,p.digits);
    } else {
        result=dateString(local.date);
        if(show==0||show==2) {
            if constexpr(kind==YM) result.resize(result.size()-3);
            if constexpr(kind==MD) result=result.substr(result.size()-5);
        }
    }
    return vm.ascii(result+suffix(show));
}
V dateInZone(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<PD>(self);
    V item=at(args);
    V tz=jsObject(item)?vm.get(item,U"timeZone"):undef;
    string zone=timeZoneId(vm,tz==undef?at(args):tz);
    V time=tz==undef?undef:vm.get(at(args),U"plainTime");
    if(time==undef) return makeZoned(vm,dayStart(zone,local.date),zone);
    local.time=plain(vm,time,PT).time;
    return makeZoned(vm,resolve(zone,local),zone);
}
V dateTimeInZone(VM &vm,V &self,Slots args,bool) {
    auto local=receiver<DT>(self);
    string zone=timeZoneId(vm,at(args));
    auto policy=disambiguation(vm,options(at(args,1)));
    return makeZoned(vm,resolve(zone,local,policy),zone);
}
template<Type kind> V toPlainDate(VM &vm,V &self,Slots args,bool) {
    Local local=receiver<kind>(self);
    if constexpr(kind==YM||kind==MD) {
        V item=at(args);
        if(!jsObject(item)) badType();
        V part=vm.get(item,kind==YM?U"day":U"year");
        if(part==undef) badType("missing date field");
        Bag fields;
        if constexpr(kind==YM) fields.day=finiteInt(vm,part,true);
        else fields.year=finiteInt(vm,part);
        local=interpret(fields,PD,false,&local);
    }
    return makePlain(vm,PD,local);
}
template<Type kind> void install(VM &vm,V &ns,Text name,int arity) {
    Roots r(vm.ctx);
    V &ctor=r.keep(constructor(vm,ns,kind,name,construct<kind>,arity));
    vm.method(ctor,U"from",[](VM &vm,V &,Slots args,bool){
        return makePlain(vm,kind,plain(vm,at(args),kind,at(args,1)));
    },1);
    installFields(vm,kind);
    V &proto=*vm.protos[size_t(kind)];
    vm.method(proto,U"with",with<kind>,1);
    vm.method(proto,U"equals",[](VM &vm,V &self,Slots args,bool){
        auto local=receiver<kind>(self);
        return boolean(local==plain(vm,at(args),kind));
    },1);
    vm.method(proto,U"toString",display<kind,true>);
    vm.method(proto,U"toJSON",display<kind,false>);
    vm.method(proto,U"toLocaleString",display<kind,false>);
    if constexpr(kind!=MD) {
        vm.method(ctor,U"compare",[](VM &vm,V &,Slots args,bool){
            Local a=plain(vm,at(args),kind),b=plain(vm,at(args,1),kind);
            return fix(int(a>b)-int(a<b));
        },2);
        vm.method(proto,U"add",adjust<kind,false>,1);
        vm.method(proto,U"subtract",adjust<kind,true>,1);
        vm.method(proto,U"since",diff<kind,true>,1);
        vm.method(proto,U"until",diff<kind,false>,1);
    }
    if constexpr(kind==PD||kind==DT) {
        vm.method(proto,U"withCalendar",[](VM &vm,V &self,Slots args,bool){
            auto local=receiver<kind>(self);
            calendar(vm,at(args),true);
            return makePlain(vm,kind,local);
        },1);
        vm.method(proto,U"toZonedDateTime",kind==PD?dateInZone:dateTimeInZone,1);
        vm.method(proto,kind==PD?U"toPlainDateTime":U"withPlainTime",[](VM &vm,V &self,Slots args,bool){
            auto local=receiver<kind>(self);
            local.time=at(args)==undef?0:plain(vm,at(args),PT).time;
            return makePlain(vm,DT,local);
        });
    }
    if constexpr(kind==PD) {
        vm.method(proto,U"toPlainMonthDay",[](VM &vm,V &self,Slots,bool){
            auto local=receiver<PD>(self);
            local.date.year=1972;
            return makePlain(vm,MD,local);
        });
        vm.method(proto,U"toPlainYearMonth",[](VM &vm,V &self,Slots,bool){
            auto local=receiver<PD>(self);
            local.date.day=1;
            return makePlain(vm,YM,local);
        });
    }
    if constexpr(kind==DT) vm.method(proto,U"toPlainTime",[](VM &vm,V &self,Slots,bool){
        return makePlain(vm,PT,receiver<DT>(self));
    });
    if constexpr(kind==PT||kind==DT) vm.method(proto,U"round",roundLocal<kind>,1);
    if constexpr(kind==DT||kind==YM||kind==MD) vm.method(proto,U"toPlainDate",toPlainDate<kind>,kind==DT?0:1);
}
}
void installPlain(VM &vm,V &ns) {
    install<PD>(vm,ns,U"PlainDate",3);
    install<PT>(vm,ns,U"PlainTime",0);
    install<DT>(vm,ns,U"PlainDateTime",3);
    install<MD>(vm,ns,U"PlainMonthDay",2);
    install<YM>(vm,ns,U"PlainYearMonth",2);
}
}
