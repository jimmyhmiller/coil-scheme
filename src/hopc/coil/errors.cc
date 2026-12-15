#include "overrides.hh"
#include "stack-map.hh"
#include <execinfo.h>

namespace js {
namespace {
constexpr Text names[]={
    U"Error",U"TypeError",U"RangeError",U"ReferenceError",U"SyntaxError",
    U"URIError",U"EvalError",U"AggregateError",U"SuppressedError"
};
static_assert(std::size(names)==size_t(ErrorKind::Count));
void appendSite(String &out,Slots site,size_t offset) {
    V file=site[offset],line=site[offset+1];
    V column=site[offset+2],fn=site[offset+3];
    if(!isStr(file)||!isFix(line)||!isFix(column)||!isStr(fn)) return;
    out+=U"\n    at ";
    if(size(fn)) {
        out+=text(fn);
        out+=U" (";
    }
    out+=text(file);
    out+=U":";
    out+=decode(std::to_string(integer(line)));
    out+=U":";
    out+=decode(std::to_string(integer(column)));
    if(size(fn)) out+=U")";
}
V getStack(VM &vm,V &self,Slots,bool) {
    if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid stack receiver");
    if(!hasType(self,Type::Error)) return undef;
    V saved=field(self,Payload);
    if(isStr(saved)) return saved;
    String output=U"Error";
    if(is(saved,SC_KIND_VECTOR)&&size(saved)&&isFix(field(saved,0))&&
       size_t(integer(field(saved,0)))<std::size(names))
        output=names[integer(field(saved,0))];
    // Never invoke user getters while formatting an exception.
    int index=vm.locate(self,vm.key(U"message"));
    if(index>=0) {
        V message=vm.slot(self,index);
        if(isStr(message)&&size(message)) {
            output+=U": ";
            output+=text(message);
        }
    }
    if(is(saved,SC_KIND_VECTOR)) {
        for(size_t i=1;i<size(saved);i++) {
            stackmap::Site storage;
            auto site=stackmap::fields(field(saved,i),storage);
            for(size_t j=0;j+4<=site.size();j+=6) appendSite(output,site,j);
        }
    }
    V result=vm.string(output);
    vm.ctx->write(self,field(self,Payload),result);
    return result;
}
V setStack(VM &vm,V &self,Slots args,bool) {
    if(!jsObject(self)||!isStr(at(args)))
        throw GuestError(ErrorKind::Type,"stack must be a string on an object");
    return overridePrototype(vm,self,Type::Error,vm.key(U"stack"),args);
}
}

void captureStack(VM &vm,V &obj,ErrorKind type) {
    const auto &rows=stackmap::lines();
    V trace[10];
    size_t n=0;
    if(!rows.empty()) {
        void *frames[64];
        int count=backtrace(frames,std::size(frames));
        for(int i=0;i<count&&n<std::size(trace);i++) {
            auto pc=reinterpret_cast<uintptr_t>(frames[i])-1;
            if(V site=stackmap::lookup(pc)) trace[n++]=site;
        }
    }
    V saved=vm.ctx->vector(n+1);
    field(saved,0)=fix(int64_t(type));
    std::copy_n(trace,n,data(saved)+1);
    vm.ctx->write(obj,field(obj,Payload),saved);
}
void installStack(VM &vm) {
    Roots roots(vm.ctx);
    V &getter=roots.keep(vm.builtin(U"get stack",getStack,0));
    V &setter=roots.keep(vm.builtin(U"set stack",setStack,1));
    vm.accessor(vm.prototype(Type::Error),vm.key(U"stack"),getter,setter,Hidden);
}
}
