// Direct value imports. All arguments are Scheme values and the operation
// still has its fixnum tag. The result is always a Scheme value, including
// undefined. A service must finish reading these slots before allocating.
#include "console.hh"
#include <iostream>

namespace js {
static V write(std::ostream &out,V op,V a,V b,V c,V d,V e,V f) {
    const size_t count=integer(op)&7;
    V values[]={a,b,c,d,e,f};
    if(count==7 && !is(a,SC_KIND_VECTOR))
        throw std::logic_error("expected a scalar argument vector");
    const auto args=count==7 ? Slots{data(a),size(a)} : Slots{values,count};
    node::writeConsole(out,args,[](V)->std::string {
        throw std::logic_error("expected a scalar console argument");
    });
    return undef;
}

extern "C" V scheme_js_scalar_log_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return write(std::cout,op,a,b,c,d,e,f);
}
extern "C" V scheme_js_scalar_error_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return write(std::cerr,op,a,b,c,d,e,f);
}
extern "C" V scheme_js_scalar_number_value(Context *ctx,V op,V x,V,V,V,V,V) {
    if((integer(op)&7)!=1) throw std::logic_error("expected one number input");
    if(x==undef) return ctx->flonum(NAN);
    if(!is(x,SC_KIND_STRING)) throw std::logic_error("expected a numeric string");
    return ctx->flonum(parseNumeric(text(x),true));
}
}
