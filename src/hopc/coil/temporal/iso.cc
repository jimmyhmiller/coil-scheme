#include "temporal.hh"

namespace js::temporal {
namespace {
bool digit(char c){return c>='0'&&c<='9';}
bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
bool sign(char c){return c=='+'||c=='-';}
char first(View s){return s.empty()?'\0':s.front();}

struct Reader {
    View s;
    char peek() const {return first(s);}
    bool eat(char c) {
        if(s.empty()||s.front()!=c) return false;
        s.remove_prefix(1);
        return true;
    }
    int number(int width) {
        int result=0;
        while(width--) {
            if(!digit(peek())) range("expected ISO digits");
            result=result*10+peek()-'0';
            s.remove_prefix(1);
        }
        return result;
    }
    int year() {
        if(!sign(peek())) return number(4);
        bool negative=eat('-');
        if(!negative) eat('+');
        int y=number(6);
        if(negative&&!y) range("negative zero year");
        return negative?-y:y;
    }
    int fraction() {
        if(!eat('.')&&!eat(',')) return 0;
        int ns=number(1);
        for(int i=1;i<9;++i) ns=ns*10+(digit(peek())?number(1):0);
        return ns;
    }
    int64_t clock(bool offset,bool minutesOnly,bool &hasSecond) {
        int h=number(2), m=0, sec=0, ns=0;
        bool extended=eat(':');
        if(extended||digit(peek())) {
            m=number(2);
            if(!minutesOnly&&(extended?eat(':'):digit(peek()))) {
                hasSecond=true;
                sec=number(2);
                ns=fraction();
            }
        }
        if(h>23||m>59||sec>(offset?59:60)) range("invalid ISO time");
        return h*hour+m*minute+std::min(sec,59)*second+ns;
    }
    int64_t offset(bool minutesOnly,bool &hasSecond) {
        int direction=eat('-')?-1:eat('+')?1:0;
        if(!direction) range("missing sign on UTC offset");
        return direction*clock(true,minutesOnly,hasSecond);
    }
    void annotations(Parsed &result) {
        bool criticalCalendar=false, any=false;
        while(eat('[')) {
            bool critical=eat('!');
            size_t close=s.find(']');
            if(close==0||close==View::npos) range("invalid annotation");
            View body=s.substr(0,close);
            s.remove_prefix(close+1);
            size_t equals=body.find('=');
            if(equals==View::npos) {
                if(any||!zoneSyntax(body)) range("invalid time zone annotation");
                result.zone=body;
            } else {
                auto key=body.substr(0,equals),value=body.substr(equals+1);
                if(key.empty()||value.empty()) range("empty annotation key or value");
                for(size_t i=0;i<key.size();++i) {
                    char c=key[i];
                    if((c<'a'||c>'z')&&c!='_'&&(!i||(!digit(c)&&c!='-'))) range("invalid annotation key");
                }
                bool component=false;
                for(char c:value) {
                    if(c=='-'&&component) component=false;
                    else if(alpha(c)||digit(c)) component=true;
                    else range("invalid annotation value");
                }
                if(!component) range("invalid annotation value");
                if(key=="u-ca") {
                    if(result.calendar.empty()) {
                        result.calendar=lower(value);
                        criticalCalendar=critical;
                    } else if(critical||criticalCalendar) range("conflicting calendar annotations");
                } else if(critical) range("unrecognized critical annotation");
            }
            any=true;
        }
        if(!s.empty()) range("trailing characters in ISO value");
    }
};

bool shortForm(View main,Type kind,Date &date) {
    if(kind==Type::PlainMonthDay) {
        if(main.starts_with("--")) main.remove_prefix(2);
        if(main.size()!=4&&main.size()!=5) return false;
        Reader r{main};
        int m=r.number(2);
        r.eat('-');
        date={1972,m,r.number(2)};
        if(!r.s.empty()) range();
        validDate(date);
        return true;
    }
    if(kind==Type::PlainYearMonth) {
        size_t n=sign(first(main))?7:4;
        if(main.size()!=n+2&&main.size()!=n+3) return false;
        Reader r{main};
        int y=r.year();
        r.eat('-');
        date={y,r.number(2),1};
        if(!r.s.empty()) range();
        validDate(date);
        return true;
    }
    return false;
}
bool ambiguous(View main) {
    Date d;
    for(Type t:{Type::PlainMonthDay,Type::PlainYearMonth}) {
        try { if(shortForm(main,t,d)) return true; }
        catch(const GuestError &){ /* Invalid as a date, possibly valid as a time. */ }
    }
    return false;
}
}

int64_t parseOffset(View input,bool minutesOnly) {
    Reader r{input};
    bool sec=false;
    int64_t result=r.offset(minutesOnly,sec);
    if(!r.s.empty()) range("trailing characters in UTC offset");
    return result;
}
bool zoneSyntax(View s) {
    if(sign(first(s))) {
        parseOffset(s,true);
        return true;
    }
    bool start=true;
    for(char c:s) {
        if(c=='/'&&!start) start=true;
        else if(alpha(c)||c=='.'||c=='_'||(!start&&(digit(c)||sign(c)))) start=false;
        else return false;
    }
    return !start;
}

Parsed parseISO(View text,Type kind) {
    Parsed result;
    Reader r{text};
    auto main=text.substr(0,text.find('['));
    if(shortForm(main,kind,result.local.date)) {
        result.date=true;
        r.s.remove_prefix(main.size());
        r.annotations(result);
        if(!result.calendar.empty()&&result.calendar!="iso8601") range("partial dates need an ISO calendar");
        return result;
    }
    bool plainTime=kind==Type::PlainTime;
    bool standalone=plainTime&&main.find_first_of("Tt ")==View::npos;
    if(plainTime&&(r.eat('T')||r.eat('t'))) standalone=true;
    else if(standalone&&ambiguous(main)) range("ambiguous time without T");
    if(!standalone) {
        int y=r.year();
        bool extended=r.eat('-');
        int m=r.number(2);
        if(extended&&!r.eat('-')) range("expected date separator");
        result.date=true;
        result.local.date={y,m,r.number(2)};
        validDate(result.local.date);
    }
    if(standalone||r.eat('T')||r.eat('t')||r.eat(' ')) {
        bool seconds=false;
        result.time=true;
        result.local.time=r.clock(false,false,seconds);
        if(r.eat('Z')||r.eat('z')) {
            if(kind!=Type::Instant&&kind!=Type::ZonedDateTime) range("UTC designator on plain date or time");
            result.z=true;
        } else if(sign(r.peek())) {
            result.offset=true;
            result.delta=r.offset(false,result.secondsOffset);
        }
    }
    if(plainTime&&!result.time) range("time required");
    if(kind==Type::Instant&&!result.offset&&!result.z) range("an instant requires a UTC offset");
    r.annotations(result);
    if(kind==Type::ZonedDateTime&&result.zone.empty()) range("time zone annotation required");
    return result;
}
}
