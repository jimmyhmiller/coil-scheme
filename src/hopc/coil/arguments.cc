// A closed scalar image needs no mutable JS process object. The launch
// table selects this adapter only when an argument survives liveness.
// The native command line outlives the Scheme entry point. Its cache
// contains only immutable text, outside the moving heap like literals.
#include "utf8.hh"

namespace js {
using namespace sc;
namespace {
struct Arguments {
    int count;
    char **values;
    V *cache=nullptr;

    V read(int64_t i) {
        if(i<0 || i>=count) return undef;
        if(!cache) {
            cache=static_cast<V*>(std::calloc(count,sizeof(V)));
            if(!cache) std::abort();
        }
        if(!cache[i]) {
            const std::string_view bytes=values[i];
            // Each input byte contributes at most one UTF-16 code unit.
            auto *memory=static_cast<V*>(std::malloc(stringWords(bytes.size())*sizeof(V)));
            if(!memory) std::abort();
            auto *dst=reinterpret_cast<char32_t*>(memory+1);
            size_t n=0;
            decodeUtf8(bytes,[&](char32_t c){ dst[n++]=c; });
            cache[i]=immutableString(memory,n);
        }
        return cache[i];
    }
    void release() {
        if(cache) {
            for(int i=0;i<count;++i) if(cache[i]) std::free(words(cache[i]));
            std::free(cache);
        }
    }
};
// A standalone image has one entry point. The caller remains alive until
// scheme_start's worker joins. Scalar code cannot re-enter or spawn.
Arguments *active;
}

extern "C" int (*const scheme_js_argument_program_v1)(int,char **,void *);
extern "C" int scheme_js_with_arguments(int argc,char **argv,void *image) {
    Arguments args{argc,argv};
    active=&args;
    int status=scheme_js_argument_program_v1(argc,argv,image);
    active=nullptr;
    args.release();
    return status;
}

extern "C" V scheme_js_scalar_argc_value(Context *,V,V,V,V,V,V,V) {
    return fix(active->count);
}
extern "C" V scheme_js_scalar_arg_value(Context *,V,V index,V,V,V,V,V) {
    if(!isFix(index)) std::abort();
    return active->read(integer(index));
}
}
