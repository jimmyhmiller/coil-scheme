#include "console.hh"
#include "utf8.hh"

// A scalar program with no double arguments needs neither floating point
// conversion nor iostream initialization. Stream UTF-8 through a bounded
// buffer so the output never needs space proportional to its input.
namespace js {
namespace {
[[noreturn]] void invalid() {
    std::fputs("coil-js: invalid primitive console operand\n",stderr);
    std::abort();
}
template<bool integers>
V writeLine(std::FILE *out,V op,V a,V b,V c,V d,V e,V f) {
    const size_t count=integer(op)&7;
    V values[]={a,b,c,d,e,f};
    if(count==7&&!is(a,SC_KIND_VECTOR)) invalid();
    const auto args=count==7 ? Slots{data(a),size(a)} : Slots{values,count};
    if(out==stderr) std::fflush(stdout);
    char bytes[1024];
    size_t used=0;
    auto flush=[&] {
        if(used) std::fwrite(bytes,1,used,out);
        used=0;
    };
    auto put=[&](char ch) {
        bytes[used++]=ch;
        if(used==sizeof bytes) flush();
    };
    node::formatConsole(args,[&](Text text){ encodeUtf8(text,put); },[&](V x) {
        if constexpr(integers) {
            if(!isFix(x)) invalid();
            // Proven JS safe integers never need exponent notation.
            // A signed 64-bit integer takes at most 20 bytes.
            if(sizeof bytes-used<20) flush();
            auto result=std::to_chars(bytes+used,bytes+sizeof bytes,integer(x));
            used=result.ptr-bytes;
            if(used==sizeof bytes) flush();
        } else invalid();
    });
    put('\n');
    flush();
    return undef;
}
}
extern "C" V scheme_js_scalar_log_text_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return writeLine<false>(stdout,op,a,b,c,d,e,f);
}
extern "C" V scheme_js_scalar_error_text_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return writeLine<false>(stderr,op,a,b,c,d,e,f);
}
extern "C" V scheme_js_scalar_log_int_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return writeLine<true>(stdout,op,a,b,c,d,e,f);
}
extern "C" V scheme_js_scalar_error_int_value(Context *,V op,V a,V b,V c,V d,V e,V f) {
    return writeLine<true>(stderr,op,a,b,c,d,e,f);
}
}
