#pragma once
#include "js.hh"
#include <ostream>

namespace js::node {
// Both the realm and primitive-only images use the same spacing,
// spellings, and string boundaries. The sink supplies the conversions
// required by the reachable argument types.
template<class Emit,class Other>
void formatConsole(Slots args,Emit emit,Other other) {
    for(size_t i=0;i<args.size();i++) {
        V x=args[i];
        if(i) emit(U" ");
        if(is(x,SC_KIND_STRING)) emit(text(x));
        else if(x==yes) emit(U"true");
        else if(x==no) emit(U"false");
        else if(x==nil) emit(U"null");
        else if(x==undef) emit(U"undefined");
        else other(x);
    }
}

template<typename Other>
void writeConsole(std::ostream &out, Slots args, Other other) {
    std::string line;
    formatConsole(args,[&](Text s){ line+=utf8(s); },[&](V x) {
        if(isNum(x)) {
            const auto n=real(x);
            line+=n==0&&std::signbit(n)?"-0":decimal(n);
        } else line+=other(x);
    });
    out<<line<<'\n';
}
}
