#include "links.hh"
#include "js.hh"

namespace js {
namespace {
// A scope and a public stack share the same list of disposable records.
// A pending suspension leaves the list, exception and await state live
// in Scheme memory. No C++ frame needs to survive an await.
enum State { Head, Failure, Pending, WaitFlags, Capability, StateSize };
enum Resource { Previous, Receiver, Method, Flags, ResourceSize };
enum Kind { Async=1, Wrapped=2, Adopt=4 };
enum Wait { Needed=1, Awaited=2 };

V start(VM &vm) {
    V state=vm.ctx->vector(StateSize);
    field(state,Failure)=hole; // throwing undefined is observable
    field(state,WaitFlags)=fix(0);
    return state;
}
void push(VM &vm,V state,V receiver,V method,int flags) {
    Roots r(vm.ctx);
    V &list=r.keep(state), &self=r.keep(receiver), &fn=r.keep(method);
    V record=vm.ctx->vector(ResourceSize);
    field(record,Previous)=field(list,Head);
    field(record,Receiver)=self;
    field(record,Method)=fn;
    field(record,Flags)=fix(flags);
    vm.ctx->write(list,field(list,Head),record);
}
V use(VM &vm,V state,V input,bool async) {
    Roots r(vm.ctx);
    V &list=r.keep(state), &value=r.keep(input), &fn=r.keep(undef);
    int flags=async?Async:0;
    if(nullish(value)) {
        if(async) push(vm,list,undef,undef,Async);
        return value;
    }
    if(!jsObject(value)) throw GuestError(ErrorKind::Type,"expected a disposable object");
    if(async) fn=vm.read(value,vm.asyncDisposeKey);
    if(nullish(fn)) {
        fn=vm.read(value,vm.disposeKey);
        if(async) flags|=Wrapped;
    }
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"missing callable disposal method");
    push(vm,list,value,fn,flags);
    return value;
}
void fail(VM &vm,V state,V failure) {
    Roots r(vm.ctx);
    V &list=r.keep(state), &reason=r.keep(failure);
    if(field(list,Failure)!=hole) {
        V &error=r.keep(vm.error(ErrorKind::Suppressed,undef));
        vm.define(error,U"error",reason,Hidden);
        vm.define(error,U"suppressed",field(list,Failure),Hidden);
        reason=error;
    }
    vm.ctx->write(list,field(list,Failure),reason);
}

// Consume synchronous records up to the next required suspension.
// A null async resource still guarantees a turn before synchronous
// cleanup, unless an actual asynchronous method was already awaited.
bool step(VM &vm,V &list) {
    Roots r(vm.ctx);
    V &method=r.keep(undef), &value=r.keep(undef), &result=r.keep(undef), &reason=r.keep(undef);
    field(list,Pending)=undef;
    int wait=integer(field(list,WaitFlags));
    while(field(list,Head)!=undef) {
        V entry=field(list,Head);
        int flags=integer(field(entry,Flags));
        if(!(flags&Async)&&wait==Needed) {
            field(list,WaitFlags)=fix(0);
            return true;
        }
        method=field(entry,Method);
        value=field(entry,Receiver);
        vm.ctx->write(list,field(list,Head),field(entry,Previous));
        if(method==undef) {
            wait|=Needed;
            continue;
        }
        bool ok=vm.attempt(reason,[&] {
            result=flags&Adopt?vm.call(method,undef,{&value,1}):vm.call(method,value,{});
        });
        if(flags&Wrapped) {
            // Async fallback to Symbol.dispose ignores the method's
            // return value and turns an abrupt completion into rejection.
            result=vm.object(Type::Promise);
            if(ok) vm.fulfill(result,undef);
            else vm.reject(result,reason);
        } else if(!ok) {
            fail(vm,list,reason);
            continue;
        }
        if(flags&Async) {
            field(list,WaitFlags)=fix(wait|Awaited);
            vm.ctx->write(list,field(list,Pending),result);
            return true;
        }
    }
    field(list,WaitFlags)=fix(0);
    return wait==Needed;
}
V finish(V list) {
    if(field(list,Failure)!=hole) throw Signal{fix(0),field(list,Failure)};
    return undef;
}
void runAsync(VM &vm,V &list,V &input,bool rejected) {
    Roots r(vm.ctx);
    V &reason=r.keep(undef);
    if(rejected) fail(vm,list,input);
    while(step(vm,list)) {
        if(vm.attempt(reason,[&] {vm.awaitValue(field(list,Pending),list,runAsync);})) return;
        fail(vm,list,reason);
    }
    V promise=field(list,Capability);
    if(field(list,Failure)==hole) vm.fulfill(promise,undef);
    else vm.reject(promise,field(list,Failure));
}

template<bool async>
struct Stack {
    static constexpr Type type=async?Type::AsyncDisposableStack:Type::DisposableStack;
    static V create(VM &vm,V &,Slots,bool construct) {
        if(!construct) throw GuestError(ErrorKind::Type,"disposable stack requires new");
        Roots r(vm.ctx);
        V &self=r.keep(vm.object(type));
        V list=start(vm);
        vm.ctx->write(self,field(self,Storage),list);
        return self;
    }
    static bool disposed(V self) {
        if(!hasType(self,type)) throw GuestError(ErrorKind::Type,"invalid disposable stack receiver");
        return field(self,Storage)==undef;
    }
    static V active(V self) {
        if(disposed(self)) throw GuestError(ErrorKind::Reference,"stack already disposed");
        return field(self,Storage);
    }
    static V move(VM &vm,V &self,Slots,bool) {
        active(self);
        V result=vm.object(type);
        field(result,Storage)=field(self,Storage);
        field(self,Storage)=undef;
        return result;
    }
    static V dispose(VM &vm,V &self,Slots,bool) {
        Roots r(vm.ctx);
        if constexpr(async) {
            V &promise=r.keep(vm.object(Type::Promise));
            if(!hasType(self,type)) {
                V reason=vm.error(ErrorKind::Type,vm.ascii("invalid async disposable stack receiver"));
                vm.reject(promise,reason);
            } else if(disposed(self)) vm.fulfill(promise,undef);
            else {
                V &list=r.keep(field(self,Storage)), &input=r.keep(undef);
                field(self,Storage)=undef;
                vm.ctx->write(list,field(list,Capability),promise);
                runAsync(vm,list,input,false);
            }
            return promise;
        } else {
            if(disposed(self)) return undef;
            V &list=r.keep(field(self,Storage));
            field(self,Storage)=undef;
            if(step(vm,list)) throw std::logic_error("async resource in synchronous stack");
            return finish(list);
        }
    }
    static void install(VM &vm,Text name) {
        vm.constructor(type,name,create,0);
        V &proto=*vm.protos[int(type)];
        vm.method(proto,U"use",[](VM &vm,V &self,Slots args,bool){
            return use(vm,active(self),at(args),async);
        },1);
        vm.method(proto,U"adopt",[](VM &vm,V &self,Slots args,bool){
            V list=active(self);
            if(!callable(at(args,1))) throw GuestError(ErrorKind::Type,"expected disposal callback");
            push(vm,list,at(args),args[1],Adopt|(async?Async:0));
            return at(args);
        },2);
        vm.method(proto,U"defer",[](VM &vm,V &self,Slots args,bool){
            V list=active(self);
            if(!callable(at(args))) throw GuestError(ErrorKind::Type,"expected disposal callback");
            push(vm,list,undef,args[0],async?Async:0);
            return undef;
        },1);
        vm.method(proto,U"move",move);
        V getter=vm.builtin(U"get disposed",[](VM &,V &self,Slots,bool){return boolean(disposed(self));});
        vm.accessor(proto,vm.key(U"disposed"),getter,undef,Hidden);
        Text op=async?U"disposeAsync":U"dispose";
        vm.method(proto,op,dispose);
        V alias=vm.get(proto,op);
        vm.define(proto,async?vm.asyncDisposeKey:vm.disposeKey,alias,Hidden);
        V tag=vm.string(name);
        vm.define(proto,vm.tagKey,tag,Hidden|ReadOnly);
    }
};
}

void VM::installResources() {
    Stack<false>::install(*this,U"DisposableStack");
    Stack<true>::install(*this,U"AsyncDisposableStack");
}

V VM::resources(Op op,V &state,V &value,V flag) {
    switch(op) {
    case Op::ResourceStart: return start(*this);
    case Op::ResourceUse: return use(*this,state,value,flag==yes);
    case Op::ResourceFail: fail(*this,state,value); return undef;
    case Op::ResourceStep: return boolean(step(*this,state));
    case Op::ResourcePending: return field(state,Pending);
    case Op::ResourceFinish: return finish(state);
    default: throw std::logic_error("invalid resource operation");
    }
}
}

namespace js {
extern "C" void scheme_js_resources(VM &vm) { vm.installResources(); }
}
