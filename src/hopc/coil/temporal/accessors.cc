#include "temporal.hh"

namespace js::temporal {
namespace {
template<Type kind> Local receiver(V x) {
    if constexpr(kind==Type::ZonedDateTime) return zonedValue(x).local();
    brand(x,kind);
    return payload<Local>(x);
}
template<Type kind,Unit u> V clockField(VM &,V &self,Slots,bool) {
    return fix(receiver<kind>(self).time/scale[u]%(scale[u-1]/scale[u]));
}
template<Type kind,size_t... i> void timeFields(VM &vm,std::index_sequence<i...>) {
    (getter(vm,kind,names[Hour+i],clockField<kind,Unit(Hour+i)>),...);
}
template<Type kind> void fields(VM &vm) {
    if constexpr(kind==Type::ZonedDateTime||kind==Type::PlainDateTime||kind==Type::PlainTime)
        timeFields<kind>(vm,std::make_index_sequence<6>{});
    if constexpr(kind!=Type::PlainTime) {
        getter(vm,kind,U"calendarId",[](VM &vm,V &x,Slots,bool){brand(x,kind);return vm.ascii("iso8601");});
        getter(vm,kind,U"monthCode",[](VM &vm,V &x,Slots,bool){
            return vm.ascii("M"+decimal(receiver<kind>(x).date.month,2));
        });
        if constexpr(kind!=Type::PlainYearMonth)
            getter(vm,kind,U"day",[](VM &,V &x,Slots,bool){return fix(receiver<kind>(x).date.day);});
        if constexpr(kind!=Type::PlainMonthDay) {
            for(Text name:{U"era",U"eraYear"})
                getter(vm,kind,name,[](VM &,V &x,Slots,bool){brand(x,kind);return undef;});
            getter(vm,kind,U"year",[](VM &,V &x,Slots,bool){return fix(receiver<kind>(x).date.year);});
            getter(vm,kind,U"month",[](VM &,V &x,Slots,bool){return fix(receiver<kind>(x).date.month);});
            getter(vm,kind,U"daysInMonth",[](VM &,V &x,Slots,bool){
                Date d=receiver<kind>(x).date;
                return fix(monthDays(d.year,d.month));
            });
            getter(vm,kind,U"daysInYear",[](VM &,V &x,Slots,bool){return fix(365+leap(receiver<kind>(x).date.year));});
            getter(vm,kind,U"inLeapYear",[](VM &,V &x,Slots,bool){return boolean(leap(receiver<kind>(x).date.year));});
            getter(vm,kind,U"monthsInYear",[](VM &,V &x,Slots,bool){brand(x,kind);return fix(12);});
            if constexpr(kind!=Type::PlainYearMonth) {
                getter(vm,kind,U"daysInWeek",[](VM &,V &x,Slots,bool){brand(x,kind);return fix(7);});
                getter(vm,kind,U"dayOfWeek",[](VM &,V &x,Slots,bool){return fix(weekday(receiver<kind>(x).date));});
                getter(vm,kind,U"dayOfYear",[](VM &,V &x,Slots,bool){return fix(yearDay(receiver<kind>(x).date));});
                getter(vm,kind,U"weekOfYear",[](VM &,V &x,Slots,bool){return fix(weekDate(receiver<kind>(x).date).second);});
                getter(vm,kind,U"yearOfWeek",[](VM &,V &x,Slots,bool){return fix(weekDate(receiver<kind>(x).date).first);});
            }
        }
    }
}
}
void installFields(VM &vm,Type kind) {
    switch(kind) {
    case Type::PlainTime:return fields<Type::PlainTime>(vm);
    case Type::PlainDate:return fields<Type::PlainDate>(vm);
    case Type::PlainYearMonth:return fields<Type::PlainYearMonth>(vm);
    case Type::PlainMonthDay:return fields<Type::PlainMonthDay>(vm);
    case Type::PlainDateTime:return fields<Type::PlainDateTime>(vm);
    case Type::ZonedDateTime:return fields<Type::ZonedDateTime>(vm);
    default:throw std::logic_error("unexpected Temporal class");
    }
}
Diff roundOptions(VM &vm,V input,bool timeOnly) {
    if(input==undef) badType("round requires options");
    Roots r(vm.ctx);
    V &o=r.keep(input);
    bool shorthand=isStr(o);
    if(!shorthand) options(o);
    int64_t step=shorthand?1:increment(vm,o);
    Mode mode=shorthand?Mode::HalfExpand:rounding(vm,o,Mode::HalfExpand);
    Unit u=unit(vm,shorthand?o:vm.get(o,U"smallestUnit"));
    if(u==Unset) range("smallestUnit required");
    validateUnit(u,timeOnly?Hour:Day,Nanosecond);
    if(u==Day) checkStep(step,1,true);
    else checkStep(step,scale[u-1]/scale[u]);
    return {u,u,step,mode};
}
int calendarName(VM &vm,V opts) {
    return choice(vm,opts,U"calendarName",{"auto","always","never","critical"},0);
}
string suffix(int show) {
    if(show==1) return "[u-ca=iso8601]";
    if(show==3) return "[!u-ca=iso8601]";
    return "";
}
}
