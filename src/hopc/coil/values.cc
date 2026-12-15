#include "js.hh"
#include <stdexcept>

namespace js {
V VM::string(Text s) {
    if(s.size()==1&&s.front()<256) return field(*codeUnits,s.front());
    // A view may point at the Scheme heap. Preserve it across the slow path.
    String temp;
    if (size_t(ctx->ptr<SC_CTX_LIMIT>()-ctx->ptr<SC_CTX_HP>()) < 1+(s.size()+1)/2) {
        temp.assign(s);
        s=temp;
    }
    V v=ctx->newString(s.size());
    if(!s.empty()) std::memcpy(data(v), s.data(), s.size()*sizeof(char32_t));
    return v;
}
V VM::ascii(std::string_view s) {
    // The source may be a Buffer view. A slow allocation moves its
    // backing bytevector before the characters can be widened.
    std::string temp;
    if(ctx->available()<std::max<size_t>(2,1+(s.size()+1)/2)) {
        temp.assign(s);
        s=temp;
    }
    V v=ctx->newString(s.size());
    std::copy(s.begin(),s.end(),reinterpret_cast<char32_t *>(data(v)));
    return v;
}

V VM::primitive(V x,Hint hint) {
    if(!jsObject(x)) return x;
    if(hint==Hint::Number&&plainDate(x)) return field(x,Payload);
    Roots r(ctx);
    V &v=r.keep(x);
    if(primitiveKey!=UINT32_MAX) {
        V &hook=r.keep(read(v,primitiveKey));
        if(!nullish(hook)) {
            if(!callable(hook)) throw GuestError(ErrorKind::Type,"invalid Symbol.toPrimitive");
            // A hook that observes arguments allocates its argument
            // vector before reading this slot, so it must be a root.
            V &arg=r.keep(ascii(hint==Hint::String?"string":hint==Hint::Number?"number":"default"));
            V value=call(hook,v,{&arg,1});
            if(jsObject(value)) throw GuestError(ErrorKind::Type,"Symbol.toPrimitive returned an object");
            return value;
        }
    }
    return ordinaryPrimitive(v,hint==Hint::String);
}
V VM::ordinaryPrimitive(V x,bool stringHint) {
    Roots r(ctx);
    V &v=r.keep(x);
    for(int i=0;i<2;i++) {
        V fn=get(v,(stringHint==(i==0))?U"toString":U"valueOf");
        if(callable(fn)) {
            V value=call(fn,v,{});
            if(!jsObject(value)) return value;
        }
    }
    throw GuestError(ErrorKind::Type,"cannot convert object to primitive");
}
V VM::stringOf(V x) {
    if (isStr(x)) return x;
    if (isFix(x)) {
        char digits[32];
        auto end=std::to_chars(digits,digits+sizeof(digits),integer(x)).ptr;
        return ascii({digits,size_t(end-digits)});
    }
    if (isNum(x)) return ascii(decimal(real(x)));
    if (x==nil) return ascii("null");
    if (x==undef) return ascii("undefined");
    if (x==no) return ascii("false");
    if (x==yes) return ascii("true");
    if(hasType(x,Type::BigInt)) return integerOp(Op::ToString,field(x,Payload),fix(10));
    if(hasType(x,Type::Symbol)) throw GuestError(ErrorKind::Type,"Cannot convert a Symbol value to a string");
    if(jsObject(x)) return stringOf(primitive(x,Hint::String));
    throw GuestError(ErrorKind::Type,"cannot convert value to string");
}

double VM::numeric(V x) {
    if(isNum(x)) return real(x);
    if(x==nil || x==no) return 0;
    if(x==yes) return 1;
    if(x==undef) return NAN;
    if(jsObject(x)) return numeric(primitive(x));
    if(!isStr(x)) throw GuestError(ErrorKind::Type,"cannot convert value to number");
    Text chars=text(x);
    if(chars.size()<=15) {
        uint64_t value=0;
        for(char32_t c:chars) {
            if(c<'0'||c>'9') goto general;
            value=value*10+(c-'0');
        }
        return double(value);
    }
general:
    return parseNumeric(chars,true);
}

V VM::add(V a,V b) {
    if(isNum(a)&&isNum(b)) return ctx->number(real(a)+real(b));
    Roots r(ctx);
    V &x=r.keep(a), &y=r.keep(b);
    if(jsObject(x)) x=primitive(x,Hint::Default);
    if(jsObject(y)) y=primitive(y,Hint::Default);
    if(isStr(x)||isStr(y)) {
        x=stringOf(x); y=stringOf(y);
        return concatenate(x,y);
    }
    if(hasType(x,Type::BigInt)||hasType(y,Type::BigInt)) return bigintBinary(Op::Add,x,y);
    return ctx->number(numeric(x)+numeric(y));
}
bool VM::strictEqual(V x,V y) {
    if (isNum(x)) return isNum(y) && real(x)==real(y);
    if(hasType(x,Type::BigInt)&&hasType(y,Type::BigInt)) {
        V a=field(x,Payload), b=field(y,Payload);
        if(a==b) return true;
        if(isFix(a)||isFix(b)||size(a)!=size(b)) return false;
        return !((words(a)[0]^words(b)[0])&SC_FLAG_NEGATIVE)&&!std::memcmp(data(a),data(b),size(a)*sizeof(V));
    }
    return x==y || (isStr(x)&&isStr(y)&&text(x)==text(y));
}
bool VM::equal(V x,V y) {
    if(nullish(x)||nullish(y)) return nullish(x)&&nullish(y);
    if(jsObject(x)&&jsObject(y)) return x==y;
    if(jsObject(x)||jsObject(y)) {
        Roots r(ctx);
        V &a=r.keep(x), &b=r.keep(y);
        if(jsObject(a)) a=primitive(a,Hint::Default);
        else b=primitive(b,Hint::Default);
        return equal(a,b);
    }
    if(hasType(x,Type::BigInt)||hasType(y,Type::BigInt)) return bigintBinary(Op::Equal,x,y)==yes;
    if(hasType(x,Type::Symbol)||hasType(y,Type::Symbol)) return x==y;
    if(isStr(x)&&isStr(y)) return text(x)==text(y);
    Roots r(ctx);
    V &a=r.keep(x), &b=r.keep(y);
    double d=numeric(a);
    return d==numeric(b);
}
}
