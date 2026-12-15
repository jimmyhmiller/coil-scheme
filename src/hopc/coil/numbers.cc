#include "links.hh"
#include <limits>
#include <numbers>
#include <random>

namespace js {
namespace {
V numberValue(VM &vm,V &self,Slots,bool) {
    if(isNum(self)) return self;
    if(hasType(self,Type::Number)) return field(self,Payload);
    if(self==vm.prototype(Type::Number)) return fix(0);
    throw GuestError(ErrorKind::Type,"Number receiver expected");
}
V numberString(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &x=r.keep(numberValue(vm,self,{},false));
    double radix=at(args)==undef?10:integral(vm.numeric(args[0]));
    if(!(radix>=2&&radix<=36)) throw GuestError(ErrorKind::Range,"invalid radix");
    if(radix==10||real(x)==0||!std::isfinite(real(x))) return vm.stringOf(x);
    const char *digits="0123456789abcdefghijklmnopqrstuvwxyz";
    double d=std::abs(real(x));
    double whole=std::floor(d),part=d-whole;
    std::string result;
    do {
        result+=digits[size_t(std::fmod(whole,radix))];
        whole=std::floor(whole/radix);
    } while(whole>0);
    if(real(x)<0) result+='-';
    std::reverse(result.begin(),result.end());
    if(part!=0) {
        result+='.';
        double eps=(std::nextafter(d,INFINITY)-d)/2;
        do {
            part*=radix;
            result+=digits[size_t(part)];
            part-=std::floor(part);
            eps*=radix;
        } while(part>eps&&result.size()<1100);
    }
    return vm.ascii(result);
}
// Generate one guard digit. Only a guard of 5 can straddle the
// requested rounding boundary. In that case use the exact expansion
// (at most 1074 fractional places for binary64) to avoid double
// rounding. ECMAScript selects the larger magnitude at an exact tie.
static std::string rounded(double x,bool fixed,int places,int &exponent) {
    char buf[1120];
    auto format=fixed?std::chars_format::fixed:std::chars_format::scientific;
    int kept=places+1;
    int requested=kept;
    for(;;) {
        auto result=std::to_chars(buf,buf+sizeof(buf),x,format,requested);
        if(result.ec!=std::errc()) throw std::logic_error("decimal conversion failed");
        char *end=std::find(buf,result.ptr,'e');
        if(!fixed) {
            exponent=0;
            for(char *p=end+2;p!=result.ptr;p++) exponent=exponent*10+(*p-'0');
            if(end[1]=='-') exponent=-exponent;
        }
        char *cut=std::find(buf,end,'.')+kept;
        if(*cut=='5'&&requested<1074) {
            requested=1074;
            continue;
        }
        std::string out(buf,places?cut:cut-1);
        if(*cut<'5') return out;
        for(size_t i=out.size();i-->0;) {
            if(out[i]=='.') continue;
            if(out[i]<'9') { ++out[i];return out; }
            out[i]='0';
        }
        if(fixed) out.insert(0,1,'1');
        else { out[0]='1';++exponent; }
        return out;
    }
}

enum class Format { Fixed, Exponential, Precision };
template<Format form>
V formatNumber(VM &vm,V &self,Slots args,bool) {
    double x=real(numberValue(vm,self,{},false));
    bool omitted=at(args)==undef;
    if(form==Format::Precision&&omitted) return vm.ascii(decimal(x));
    double count=integral(vm.numeric(at(args)));
    if(form!=Format::Fixed&&!std::isfinite(x)) return vm.ascii(decimal(x));
    if(count<(form==Format::Precision?1:0)||count>100)
        throw GuestError(ErrorKind::Range,"invalid digit count");
    int exponent=0;
    std::string out;
    if constexpr(form==Format::Fixed) {
        if(!std::isfinite(x)||std::abs(x)>=1e21) return vm.ascii(decimal(x));
        out=rounded(std::abs(x),true,int(count),exponent);
    } else {
        if(form==Format::Exponential&&omitted) {
            // The shortest round-tripping significand, with the exponent
            // subsequently formatted without leading zeros.
            char buf[32];
            auto end=std::to_chars(buf,buf+sizeof(buf),std::abs(x),std::chars_format::scientific).ptr;
            char *e=std::find(buf,end,'e');
            std::from_chars(e+(e[1]=='+'?2:1),end,exponent);
            out.assign(buf,e);
        } else {
            int places=int(count)-(form==Format::Precision?1:0);
            out=rounded(std::abs(x),false,places,exponent);
        }
        if(form==Format::Exponential||exponent < -6||exponent>=count) {
            out+=exponent<0?"e":"e+";
            out+=std::to_string(exponent);
        } else {
            if(out.size()>1) out.erase(1,1);
            if(exponent<0) out="0."+std::string(-exponent-1,'0')+out;
            else if(size_t(exponent+1)<out.size()) out.insert(exponent+1,1,'.');
        }
    }
    if(x<0) out.insert(0,1,'-');
    return vm.ascii(out);
}
// A binary64 number is an integral multiple of 2^-1074 and needs at
// most 2098 bits in these units. Another 53 bits cover the maximum
// iterator length. Keep both signs exact until the single final round.
struct ExactSum {
    using Limbs=std::array<uint64_t,34>;
    using Wide=unsigned __int128;
    Limbs positive{},negative{};
    bool minusZero=true;
    double special=0;

    void add(double x) {
        if(!std::isfinite(x)) {
            special+=x;
            return;
        }
        if(x==0&&std::signbit(x)) return;
        minusZero=false;
        uint64_t bits=std::bit_cast<uint64_t>(x);
        auto &out=bits>>63?negative:positive;
        unsigned e=(bits>>52)&2047, shift=e?e-1:0;
        uint64_t significand=bits&((uint64_t(1)<<52)-1);
        if(e) significand|=uint64_t(1)<<52;
        Wide carry=Wide(significand)<<(shift%64);
        for(unsigned i=shift/64;carry;++i) {
            carry+=out[i];
            out[i]=uint64_t(carry);
            carry>>=64;
        }
    }
    double result() {
        if(special!=0) return special;
        if(minusZero) return -0.;
        bool neg=std::lexicographical_compare(positive.rbegin(),positive.rend(),
                                              negative.rbegin(),negative.rend());
        auto &a=neg?negative:positive;
        const auto &b=neg?positive:negative;
        unsigned high=0;
        uint64_t borrow=0;
        for(unsigned i=0;i<a.size();++i) {
            Wide diff=Wide(a[i])-b[i]-borrow;
            a[i]=uint64_t(diff);
            borrow=diff>>127;
            if(a[i]) high=64*i+std::bit_width(a[i]);
        }
        // Keep 53 significant bits and use every discarded bit for
        // nearest-even rounding. A carry into bit 54 is still exact.
        unsigned drop=high>53?high-53:0;
        unsigned word=drop/64,offset=drop%64;
        uint64_t n=a[word]>>offset;
        if(offset&&word+1<a.size()) n|=a[word+1]<<(64-offset);
        if(drop) {
            unsigned i=(drop-1)/64;
            uint64_t half=uint64_t(1)<<((drop-1)%64);
            if(a[i]&half) {
                bool sticky=(a[i]&(half-1))!=0;
                for(unsigned j=0;j<i;++j) sticky|=a[j]!=0;
                if(sticky||(n&1)) ++n;
            }
        }
        double value=std::ldexp(double(n),int(drop)-1074);
        return neg?-value:value;
    }
};
V sumPrecise(VM &vm,V &,Slots args,bool) {
    Roots roots(vm.ctx);
    V &cursor=roots.keep(vm.openIterator(at(args),true,VM::Iteration::Suspended));
    uint64_t count=0;
    ExactSum sum;
    for(;;) {
        V item=vm.iteratorStep(cursor,true);
        if(item==hole) break;
        if(count==9007199254740991ULL||!isNum(item)) {
            vm.closeIterator(cursor,true);
            if(count==9007199254740991ULL) throw GuestError(ErrorKind::Range,"too many summands");
            throw GuestError(ErrorKind::Type,"Math.sumPrecise requires numbers");
        }
        sum.add(real(item));
        ++count;
    }
    return vm.ctx->number(sum.result());
}
V hypot(VM &vm,V &,Slots args,bool) {
    // Scale to avoid intermediate overflow and underflow. Coercion of
    // later arguments remains observable even after an infinity or NaN.
    std::vector<double> terms;
    terms.reserve(args.size());
    double scale=0;
    bool nan=false;
    for(V arg:args) {
        double x=std::abs(vm.numeric(arg));
        terms.push_back(x);
        if(x>scale) scale=x;
        if(std::isnan(x)) nan=true;
    }
    if(std::isinf(scale)) return vm.ctx->number(INFINITY);
    if(nan) return vm.ctx->number(NAN);
    if(scale==0) return fix(0);
    double sum=0,error=0;
    for(double x:terms) {
        double unit=x/scale, increment=unit*unit-error, next=sum+increment;
        error=(next-sum)-increment;
        sum=next;
    }
    return vm.ctx->number(std::sqrt(sum)*scale);
}
template<bool max>
V minmax(VM &vm,V &,Slots args,bool) {
    double result=max?-INFINITY:INFINITY;
    bool nan=false;
    for(V arg:args) {
        double x=vm.numeric(arg);
        if(std::isnan(x)) nan=true;
        if(max?x>result:x<result) result=x;
        if(x==result&&std::signbit(x)!=max) result=x;
    }
    return vm.ctx->number(nan?NAN:result);
}
}
V VM::explicitNumber(V x) {
    V value=primitive(x);
    return hasType(value,Type::BigInt)?integerOp(Op::ToNumber,field(value,Payload)):
           isNum(value)?value:ctx->number(numeric(value));
}

JS_NATIVE(NumberPrototype,toLocaleString,[](VM &vm,V &self,Slots,bool){
    return numberString(vm,self,{},false);
});
JS_NATIVE(NumberPrototype,toFixed,formatNumber<Format::Fixed>,1);
JS_NATIVE(NumberPrototype,toExponential,formatNumber<Format::Exponential>,1);
JS_NATIVE(NumberPrototype,toPrecision,formatNumber<Format::Precision>,1);
JS_NATIVE(Number,isInteger,[](VM &,V &,Slots args,bool) {
    V x=at(args); return boolean(isNum(x)&&std::isfinite(real(x))&&std::floor(real(x))==real(x));
},1);
JS_NATIVE(Number,isSafeInteger,[](VM &,V &,Slots args,bool) {
    V x=at(args); return boolean(isNum(x)&&std::abs(real(x))<=9007199254740991.&&std::floor(real(x))==real(x));
},1);
JS_NATIVE(Number,isNaN,[](VM &,V &,Slots args,bool) {
    V x=at(args); return boolean(isNum(x)&&std::isnan(real(x)));
},1);
JS_NATIVE(Number,isFinite,[](VM &,V &,Slots args,bool) {
    V x=at(args); return boolean(isNum(x)&&std::isfinite(real(x)));
},1);
JS_NATIVE(Math,min,minmax<false>,2);
JS_NATIVE(Math,max,minmax<true>,2);
JS_NATIVE(Math,imul,[](VM &vm,V &,Slots args,bool) {
    uint32_t a=uint32_t(int32(vm.numeric(at(args))));
    uint32_t b=uint32_t(int32(vm.numeric(at(args,1))));
    return fix(int32_t(a*b));
},2);
JS_NATIVE(Math,pow,[](VM &vm,V &,Slots args,bool) {
    double x=vm.numeric(at(args)), y=vm.numeric(at(args,1));
    return vm.ctx->number(exponentiate(x,y));
},2);
JS_NATIVE(Math,hypot,hypot,2);
JS_NATIVE(Math,sumPrecise,sumPrecise,1);
JS_NATIVE(Math,atan2,[](VM &vm,V &,Slots args,bool) {
    double y=vm.numeric(at(args)), x=vm.numeric(at(args,1));
    return vm.ctx->number(std::atan2(y,x));
},2);
JS_NATIVE(Math,clz32,[](VM &vm,V &,Slots args,bool) {
    return fix(std::countl_zero(uint32_t(int32(vm.numeric(at(args))))));
},1);
JS_NATIVE(Math,sign,[](VM &vm,V &,Slots args,bool) {
    double x=vm.numeric(at(args));
    return x<0?fix(-1):x>0?fix(1):vm.ctx->number(x);
},1);
JS_NATIVE(Math,fround,[](VM &vm,V &,Slots args,bool) {
    return vm.ctx->number(float(vm.numeric(at(args))));
},1);
JS_NATIVE(Math,f16round,[](VM &vm,V &,Slots args,bool) {
    return vm.ctx->number(_Float16(vm.numeric(at(args))));
},1);
JS_NATIVE(Math,random,[](VM &vm,V &,Slots,bool) {
    static thread_local std::mt19937_64 rng=[] {
        std::random_device seed;
        std::seed_seq bits{seed(),seed(),seed(),seed()};
        return std::mt19937_64(bits);
    }();
    return vm.ctx->number(double(rng()>>11)*0x1p-53);
});
JS_NATIVE(Math,round,[](VM &vm,V &,Slots args,bool) {
    double x=vm.numeric(at(args));
    if(std::signbit(x)&&x>=-0.5) return vm.ctx->number(-0.);
    return vm.ctx->number(std::floor(x)+(x-std::floor(x)>=0.5));
},1);

#define UNARY(name) JS_NATIVE(Math,name,[](VM &vm,V &,Slots args,bool){return vm.ctx->number(std::name(vm.numeric(at(args))));},1)
UNARY(abs);
UNARY(floor);
UNARY(ceil);
UNARY(trunc);
UNARY(sqrt);
UNARY(sin);
UNARY(cos);
UNARY(tan);
UNARY(log);
UNARY(exp);
UNARY(acos);
UNARY(acosh);
UNARY(asin);
UNARY(asinh);
UNARY(atan);
UNARY(atanh);
UNARY(cbrt);
UNARY(cosh);
UNARY(expm1);
UNARY(log1p);
UNARY(log2);
UNARY(log10);
UNARY(sinh);
UNARY(tanh);
#undef UNARY

void VM::installNumbers() {
    Roots r(ctx);
    V &num=r.keep(constructor(Type::Number,U"Number",[](VM &vm,V &,Slots args,bool construct) {
        V result=args.empty()?fix(0):vm.explicitNumber(args[0]);
        return construct?vm.box(result):result;
    }));
    V &proto=*protos[int(Type::Number)];
    method(proto,U"valueOf",numberValue);
    method(proto,U"toString",numberString,1);
    installMethods(*this,proto,MethodGroup::NumberPrototype);
    V &inf=r.keep(ctx->number(INFINITY)), &nan=r.keep(ctx->number(NAN));
    unsigned attrs=Hidden|ReadOnly|Permanent;
    define(*global,U"Infinity",inf,attrs);
    define(*global,U"NaN",nan,attrs);
    define(num,U"NaN",nan,attrs);
    define(num,U"POSITIVE_INFINITY",inf,attrs);
    auto constant=[&](Text name,double x){
        V value=ctx->number(x);
        define(num,name,value,attrs);
    };
    constant(U"NEGATIVE_INFINITY",-INFINITY);
    constant(U"MAX_SAFE_INTEGER",9007199254740991.);
    constant(U"MIN_SAFE_INTEGER",-9007199254740991.);
    constant(U"MAX_VALUE",std::numeric_limits<double>::max());
    constant(U"MIN_VALUE",std::numeric_limits<double>::denorm_min());
    constant(U"EPSILON",std::numeric_limits<double>::epsilon());
    installMethods(*this,num,MethodGroup::Number);
    method(num,U"parseInt",[](VM &vm,V &,Slots args,bool){
        Roots r(vm.ctx);
        auto params=r.slots(6);
        params[0]=at(args); params[1]=at(args,1);
        return scheme_js_op_ParseInt(vm,params.first(2));
    },2);
    method(num,U"parseFloat",[](VM &vm,V &,Slots args,bool){
        return vm.ctx->number(parseNumeric(text(vm.stringOf(at(args))),false));
    },1);
    for(auto name:{U"parseFloat",U"parseInt"}) {
        V fn=get(num,name);
        define(*global,name,fn,Hidden);
    }
    constructor(Type::Boolean,U"Boolean",[](VM &vm,V &,Slots args,bool construct) {
        V value=boolean(truthy(at(args)));
        return construct?vm.box(value):value;
    });
    method(prototype(Type::Boolean),U"valueOf",[](VM &vm,V &self,Slots,bool) {
        if(self==yes||self==no) return self;
        if(self==vm.prototype(Type::Boolean)) return no;
        if(hasType(self,Type::Boolean)) return field(self,Payload);
        throw GuestError(ErrorKind::Type,"invalid Boolean");
    });
    method(prototype(Type::Boolean),U"toString",[](VM &vm,V &self,Slots,bool) {
        V fn=vm.get(vm.prototype(Type::Boolean),U"valueOf");
        return vm.stringOf(vm.call(fn,self,{}));
    });
    V &math=r.keep(object(Type::Object,0,48));
    define(*global,U"Math",math,Hidden);
    V mathTag=ascii("Math");
    define(math,tagKey,mathTag,ReadOnly|Hidden);
    installMethods(*this,math,MethodGroup::Math);
    // Keep native identities, never object addresses. Reading a replaced
    // global, accessor, or method must still take the JavaScript path.
    for(auto name:{U"imul",U"min",U"max",U"abs",U"sqrt",U"exp",U"log",U"sin",U"cos",U"tan",
                   U"asin",U"acos",U"atan",U"floor",U"ceil",U"trunc",U"round"})
        if(own(math,key(name))) mathNatives.emplace(key(name),field(ownData(math,key(name)),Payload));
    auto mathConstant=[&](Text name,double x) {
        V value=ctx->number(x);
        define(math,name,value,attrs);
    };
    mathConstant(U"E",std::numbers::e);
    mathConstant(U"LN10",std::numbers::ln10);
    mathConstant(U"LN2",std::numbers::ln2);
    mathConstant(U"LOG10E",std::numbers::log10e);
    mathConstant(U"LOG2E",std::numbers::log2e);
    mathConstant(U"PI",std::numbers::pi);
    mathConstant(U"SQRT1_2",0x1.6a09e667f3bcdp-1);
    mathConstant(U"SQRT2",std::numbers::sqrt2);
}
}
