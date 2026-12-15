#include "js.hh"
namespace js {
namespace {
enum Slot { Promise, Iterator, Done, CloseOnReject, Size };
V result(VM &vm,V &value,V done) {
    V obj=vm.object(Type::Object,vm.iteratorShape);
    field(obj,Fields)=value;
    field(obj,Fields+1)=done;
    return obj;
}
// The sync iterator's value is resolved separately from the step. Even
// a non-promise produces an extra reaction and a fresh iteration result.
void wrap(VM &vm,V &state,V &value,bool rejected) {
    if(rejected) {
        if(field(state,Done)==no&&field(state,CloseOnReject)==yes) {
            Roots r(vm.ctx);
            V &iter=r.keep(field(state,Iterator));
            vm.closeOnThrow(iter);
        }
        vm.reject(field(state,Promise),value);
    } else {
        V step=result(vm,value,field(state,Done));
        vm.fulfill(field(state,Promise),step);
    }
}
}

V VM::asyncFromSync(V iterator,V advance,GeneratorRequest request,V value,bool supplied) {
    using enum GeneratorRequest;
    Roots r(ctx);
    V &iter=r.keep(iterator), &method=r.keep(advance), &arg=r.keep(value);
    V &promise=r.keep(object(Type::Promise));
    try {
        ProtectedCall protect;
        if(request!=Next) method=get(iter,request==Return?U"return":U"throw");
        if(request!=Next&&nullish(method)) {
            if(request==Throw) {
                V close=get(iter,U"return");
                if(!nullish(close)&&!jsObject(call(close,iter,{})))
                    throw GuestError(ErrorKind::Type,"invalid iterator return result");
                throw GuestError(ErrorKind::Type,"iterator has no throw method");
            }
            V step=result(*this,arg,yes);
            fulfill(promise,step);
        } else {
            V &step=r.keep(call(method,iter,supplied?Slots{&arg,1}:Slots{}));
            if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
            bool done=truthy(get(step,U"done"));
            V &item=r.keep(get(step,U"value"));
            V &state=r.keep(ctx->vector(Size));
            field(state,Promise)=promise;
            field(state,Iterator)=iter;
            field(state,Done)=boolean(done);
            field(state,CloseOnReject)=boolean(request!=Return);
            if(done||request==Return) awaitValue(item,state,wrap);
            else iteratorBody(iter,[&]{awaitValue(item,state,wrap);});
        }
    } catch(const GuestError &err) {
        V reason=error(err);
        reject(promise,reason);
    } catch(Signal jump) {
        if(jump.target!=0) throw;
        reject(promise,jump.value);
    }
    return promise;
}
}
