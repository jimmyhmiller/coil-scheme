#pragma once
#include "js.hh"

namespace js {
// SetterThatIgnoresPrototypeProperties. The descriptor check must observe
// proxy traps. Define directly only if there is no own property.
inline V overridePrototype(VM &vm,V &self,Type home,Key key,Slots args) {
    if(!jsObject(self)||self==vm.prototype(home))
        throw GuestError(ErrorKind::Type,"invalid property setter receiver");
    Roots roots(vm.ctx);
    Slots d=roots.slots(DescriptorSize,hole);
    if(ownDescriptor(vm,self,key,d)) {
        vm.set(self,key,at(args),true);
    } else {
        d[Enumerable]=d[Configurable]=d[Writable]=yes;
        d[Value]=at(args);
        applyDescriptor(vm,self,key,d);
    }
    return undef;
}
}
