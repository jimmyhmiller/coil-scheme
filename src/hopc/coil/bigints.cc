#include "links.hh"

namespace js {
// Exact integers live in Scheme. JS wraps them so 1n and 1 remain
// distinct even when both payloads fit into a single machine word.
V VM::integerOp(Op op,V a,V b) {
    if(*integerProcedure==undef) throw std::logic_error("missing integer procedure");
    Roots r(ctx);
    Slots args=r.slots(3);
    args[0]=fix(int(op));
    args[1]=a;
    args[2]=b;
    return invoke(ctx,*integerProcedure,args);
}
V VM::bigint(V value) {
    Roots r(ctx);
    V &payload=r.keep(value);
    V result=object(Type::BigInt);
    field(result,Payload)=payload;
    return result;
}

namespace {
bool negative(V n) {
    return isFix(n)?integer(n)<0:bool(words(n)[0]&SC_FLAG_NEGATIVE);
}
V parseInteger(VM &vm,Text s) {
    while(!s.empty()&&space(s.front())) s.remove_prefix(1);
    while(!s.empty()&&space(s.back())) s.remove_suffix(1);
    if(s.empty()) return fix(0);
    unsigned base=10;
    if(s.size()>1&&s[0]=='0') {
        switch(s[1]) {
        case 'B': case 'b': base=2; break;
        case 'O': case 'o': base=8; break;
        case 'X': case 'x': base=16; break;
        }
        if(base!=10) s.remove_prefix(2);
    }
    size_t start=base==10&&(s[0]=='+'||s[0]=='-');
    if(start==s.size()) return no;
    for(char32_t c:s.substr(start)) {
        unsigned digit=c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:16;
        if(digit>=base) return no;
    }
    V str=vm.string(s);
    return vm.integerOp(Op::ToBigInt,str,fix(base));
}
V asValue(VM &,V &self,Slots,bool) {
    if(hasType(self,Type::BigInt)) return self;
    if(jsObject(self)&&hasType(field(self,Payload),Type::BigInt)) return field(self,Payload);
    throw GuestError(ErrorKind::Type,"BigInt receiver expected");
}
V asString(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &value=r.keep(asValue(vm,self,{},false));
    double radix=at(args)==undef?10:integral(vm.numeric(args[0]));
    if(!(radix>=2&&radix<=36)) throw GuestError(ErrorKind::Range,"invalid radix");
    return vm.integerOp(Op::ToString,field(value,Payload),fix(radix));
}
template<bool isSigned>
V truncateToWidth(VM &vm,V &,Slots args,bool) {
    double bits=integral(vm.numeric(at(args)));
    if(!(bits>=0&&bits<=9007199254740991.)) throw GuestError(ErrorKind::Range,"invalid bit count");
    Roots r(vm.ctx);
    V &input=r.keep(vm.toBigInt(at(args,1),false));
    if(bits==0) return vm.bigint(fix(0));
    V &n=r.keep(field(input,Payload));
    if((isSigned||!negative(n))&&bits>(isFix(n)?64:size(n)*64+1)) return input;
    if(bits>(1u<<30)) throw GuestError(ErrorKind::Range,"BigInt too large");
    V &limit=r.keep(vm.integerOp(Op::Shl,fix(1),fix(bits)));
    V &mask=r.keep(vm.integerOp(Op::Sub,limit,fix(1)));
    n=vm.integerOp(Op::And,n,mask);
    if(isSigned) {
        V sign=vm.integerOp(Op::Shr,limit,fix(1));
        if(vm.integerOp(Op::GreaterEq,n,sign)==yes) n=vm.integerOp(Op::Sub,n,limit);
    }
    return vm.bigint(n);
}
}

V VM::toBigInt(V v,bool allowNumber) {
    V x=primitive(v);
    if(hasType(x,Type::BigInt)) return x;
    if(x==yes||x==no) return bigint(fix(x==yes));
    if(isNum(x)&&allowNumber) {
        if(!std::isfinite(real(x))||std::floor(real(x))!=real(x))
            throw GuestError(ErrorKind::Range,"BigInt needs an integral number");
        return bigint(integerOp(Op::BigInt,x));
    }
    if(!isStr(x)) throw GuestError(ErrorKind::Type,"cannot convert to BigInt");
    V value=parseInteger(*this,text(x));
    if(value==no) throw GuestError(ErrorKind::Syntax,"invalid BigInt string");
    return bigint(value);
}

V VM::bigintBinary(Op op,V left,V right) {
    Roots r(ctx);
    V &a=r.keep(left), &b=r.keep(right);
    if(jsObject(a)) a=primitive(a);
    if(jsObject(b)) b=primitive(b);
    bool mixed=!hasType(a,Type::BigInt)||!hasType(b,Type::BigInt);
    if(op==Op::Equal||op==Op::Less||op==Op::LessEq||op==Op::Greater||op==Op::GreaterEq) {
        bool swap=!hasType(a,Type::BigInt);
        if(swap) std::swap(a,b);
        a=field(a,Payload);
        if(!mixed) b=field(b,Payload);
        else if(isStr(b)) {
            b=parseInteger(*this,text(b));
            if(b==no) return no;
        } else {
            if(op==Op::Equal&&(nullish(b)||hasType(b,Type::Symbol))) return no;
            double d=numeric(b);
            if(std::isnan(d)) return no;
            if(std::isinf(d)) {
                if(op==Op::Equal) return no;
                return boolean(((d>0)!=swap)==(op==Op::Less||op==Op::LessEq));
            }
            b=integerOp(Op::BigInt,ctx->number(d));
        }
        return swap?integerOp(op,b,a):integerOp(op,a,b);
    }
    if(mixed||op==Op::LShr) throw GuestError(ErrorKind::Type,"invalid BigInt operands");
    a=field(a,Payload);
    b=field(b,Payload);
    if((op==Op::Div||op==Op::Mod)&&b==fix(0)) throw GuestError(ErrorKind::Range,"BigInt division by zero");
    if(op==Op::Pow) {
        if(negative(b)) throw GuestError(ErrorKind::Range,"negative BigInt exponent");
        if(b==fix(0)||a==fix(1)) return bigint(fix(1));
        if(a==fix(0)) return bigint(fix(0));
        if(a==fix(-1)) return bigint(integerOp(Op::And,b,fix(1))?fix(-1):fix(1));
        if(!isFix(b)||integer(b)>(1<<30)) throw GuestError(ErrorKind::Range,"BigInt too large");
    }
    if(op==Op::Shl||op==Op::Shr) {
        if(a==fix(0)) return bigint(a);
        if(!isFix(b)||std::abs(integer(b))>(1<<30)) {
            if(negative(b)==(op==Op::Shl)) return bigint(fix(negative(a)?-1:0));
            throw GuestError(ErrorKind::Range,"BigInt too large");
        }
    }
    return bigint(integerOp(op,a,b));
}

extern "C" void scheme_js_bigints(VM &vm) { vm.installBigInts(); }

void VM::installBigInts() {
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::BigInt,U"BigInt",[](VM &vm,V &,Slots xs,bool construct) {
        if(construct) throw GuestError(ErrorKind::Type,"BigInt is not a constructor");
        return vm.toBigInt(at(xs));
    }));
    V &proto=*protos[int(Type::BigInt)];
    V tag=ascii("BigInt");
    define(proto,tagKey,tag,Hidden|ReadOnly);
    method(proto,U"valueOf",asValue);
    method(proto,U"toString",asString);
    method(ctor,U"asUintN",truncateToWidth<false>,2);
    method(ctor,U"asIntN",truncateToWidth<true>,2);
}
}
