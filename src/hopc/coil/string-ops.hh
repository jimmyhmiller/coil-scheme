#pragma once
#include "links.hh"

namespace js {
inline V receiverString(VM &vm,V self) {
    if(nullish(self)) throw GuestError(ErrorKind::Type,"invalid String receiver");
    return vm.stringOf(self);
}

// A probe must leave all arguments intact for a retry. In particular
// it cannot collect in the caller's unrooted native frame.
inline bool roomForString(VM &vm,size_t length) {
    return vm.ctx->available()>=std::max<size_t>(2,1+(length+1)/2);
}
}
