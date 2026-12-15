#include "links.hh"
#include <cstdlib>
namespace js {
V VM::capture(Native fn,V state,int arity) {
    Roots r(ctx);
    V &environment=r.keep(state);
    size_t index=0;
    while(index<natives.size()&&(natives[index]!=fn||agent.owners[index]!=this)) ++index;
    if(index==natives.size()) index=registerNative(fn);
    V procedure=function(fix(index),arity,U"",Captured);
    field(procedure,Storage)=environment;
    return procedure;
}
V VM::protectedCall(V fn,V receiver,Slots args) {
    Roots r(ctx);
    V &proc=r.keep(fn), &self=r.keep(receiver);
    V &record=r.keep(ctx->vector(2));
    try {
        ProtectedCall protect;
        V value=call(proc,self,args);
        ctx->write(record,field(record,1),value);
        field(record,0)=yes;
    } catch(const GuestError &err) {
        V exception=error(err);
        ctx->write(record,field(record,1),exception);
        field(record,0)=no;
    } catch(Signal jump) {
        if(jump.target!=0) throw;
        ctx->write(record,field(record,1),jump.value);
        field(record,0)=no;
    }
    return record;
}
namespace {
enum { Pending, Fulfilled, Rejected };
enum Job { Target, OnFulfilled, OnRejected, Source, Assimilate, ContextFrame, Continuation, JobSize };
V newJob(VM &vm) {
    V job=vm.ctx->vector(JobSize);
    field(job,ContextFrame)=vm.promiseSlot(PromiseContext);
    return job;
}
void hook(VM &vm,PromiseSlot slot,V promise,V parent=undef) {
    V fn=vm.promiseSlot(slot);
    if(!callable(fn)) return;
    Roots r(vm.ctx);
    V inputs[]={promise,parent};
    vm.call(fn,undef,r.copy(inputs,slot==PromiseInit?2:1));
}
void rejection(VM &vm,int kind,V promise,V reason) {
    V fn=vm.promiseSlot(PromiseReject);
    if(!callable(fn)) return;
    Roots r(vm.ctx);
    V inputs[]={fix(kind),promise,reason};
    // Reject tracking is an embedder notification, never a reaction.
    // An observer failure cannot replace the promise's original reason.
    if(!vm.agent.rejectionException) {
        vm.call(fn,undef,r.copy(inputs,3));
        return;
    }
    V &error=r.keep(undef);
    if(!vm.attempt(error,[&]{ vm.call(fn,undef,r.copy(inputs,3)); }))
        vm.agent.rejectionException(vm,error);
}
V pending(VM &vm,V parent=undef) {
    if(vm.promiseSlot(PromiseInit)==undef) return vm.object(Type::Promise);
    Roots r(vm.ctx);
    V &source=r.keep(parent);
    V &promise=r.keep(vm.object(Type::Promise));
    hook(vm,PromiseInit,promise,source);
    return promise;
}
void enqueue(VM &vm,V job) {
    vm.indexSet(*vm.jobs,length(*vm.jobs),job);
}
// Most promises are already settled when observed. Only allocate a
// reaction list for the first subscription to a pending promise.
void subscribe(VM &vm,V &source,V job) {
    Roots r(vm.ctx);
    V &reaction=r.keep(job);
    bool handled=field(source,Extra)==yes;
    field(source,Extra)=yes;
    if(length(source)!=Pending) {
        if(length(source)==Rejected && !handled) rejection(vm,1,source,undef);
        enqueue(vm,reaction);
        return;
    }
    if(field(source,Storage)==undef) {
        V list=vm.array(0,1);
        vm.ctx->write(source,field(source,Storage),list);
    }
    V list=field(source,Storage);
    vm.indexSet(list,length(list),reaction);
}
void settle(VM &vm,V promise,V value,int state) {
    if(length(promise)!=Pending) return;
    Roots r(vm.ctx);
    V &target=r.keep(promise), &result=r.keep(value);
    if(state==Fulfilled&&target==result) {
        result=vm.error(ErrorKind::Type,vm.ascii("promise resolution cycle"));
        state=Rejected;
    }
    if(state==Fulfilled&&jsObject(result)) {
        V &then=r.keep(undef);
        try {
            ProtectedCall protect;
            then=vm.get(result,U"then");
        } catch(const GuestError &err) {
            result=vm.error(err);
            state=Rejected;
        } catch(Signal jump) {
            if(jump.target!=0) throw;
            result=jump.value;
            state=Rejected;
        }
        if(callable(then)) {
            V job=newJob(vm);
            field(job,Target)=target;
            field(job,Source)=result;
            field(job,OnFulfilled)=then;
            field(job,Assimilate)=yes;
            enqueue(vm,job);
            return;
        }
    }
    field(target,Length)=fix(state);
    vm.ctx->write(target,field(target,Payload),result);
    V &reactions=r.keep(field(target,Storage));
    field(target,Storage)=undef;
    if(reactions!=undef)
        for(size_t i=0;i<length(reactions);i++) enqueue(vm,vm.indexGet(reactions,i));
    hook(vm,PromiseSettled,target);
    if(state==Rejected&&field(target,Extra)!=yes) {
        if(vm.promiseSlot(PromiseReject)!=undef) rejection(vm,0,target,result);
        else vm.indexSet(*vm.rejections,length(*vm.rejections),target);
    }
}
template<int state>
V resolve(VM &vm,V &env,Slots args,bool) {
    if(field(env,1)==no) {
        field(env,1)=yes;
        settle(vm,field(env,0),at(args),state);
    } else rejection(vm,state==Rejected?2:3,field(env,0),at(args));
    return undef;
}
void execute(VM &vm,V target,V executor,V receiver) {
    Roots r(vm.ctx);
    V &promise=r.keep(target), &fn=r.keep(executor), &self=r.keep(receiver);
    V &env=r.keep(vm.ctx->vector(2));
    field(env,0)=promise;
    field(env,1)=no;
    Slots callbacks=r.slots(2);
    callbacks[0]=vm.capture(resolve<Fulfilled>,env,1);
    callbacks[1]=vm.capture(resolve<Rejected>,env,1);
    V result=vm.protectedCall(fn,self,callbacks);
    if(field(result,0)==no&&field(env,1)==no) {
        field(env,1)=yes;
        settle(vm,promise,field(result,1),Rejected);
    }
}
enum Capability { Promise, Accept, Reject, CapabilitySize };

V capabilityExecutor(VM &vm,V &cap,Slots args,bool) {
    if(field(cap,Accept)!=undef||field(cap,Reject)!=undef)
        throw GuestError(ErrorKind::Type,"promise capability already initialized");
    vm.ctx->write(cap,field(cap,Accept),at(args));
    vm.ctx->write(cap,field(cap,Reject),at(args,1));
    return undef;
}

// Native capabilities can skip constructing a JS executor. The resolving
// functions still share their AlreadyResolved cell, including when the
// first resolve starts assimilating a thenable that hasn't settled yet.
V newCapability(VM &vm,V &ctor) {
    if(!constructible(ctor)) throw GuestError(ErrorKind::Type,"promise constructor required");
    Roots r(vm.ctx);
    V &cap=r.keep(vm.ctx->vector(CapabilitySize));
    if(ctor==*vm.promiseCtor) {
        V &promise=r.keep(pending(vm));
        vm.ctx->write(cap,field(cap,Promise),promise);
        V &env=r.keep(vm.ctx->vector(2));
        field(env,0)=promise;
        field(env,1)=no;
        V accept=vm.capture(resolve<Fulfilled>,env,1);
        vm.ctx->write(cap,field(cap,Accept),accept);
        V reject=vm.capture(resolve<Rejected>,env,1);
        vm.ctx->write(cap,field(cap,Reject),reject);
    } else {
        V &executor=r.keep(vm.capture(capabilityExecutor,cap,2));
        V promise=vm.call(ctor,undef,{&executor,1},ctor);
        vm.ctx->write(cap,field(cap,Promise),promise);
        if(!callable(field(cap,Accept))||!callable(field(cap,Reject)))
            throw GuestError(ErrorKind::Type,"invalid promise capability");
    }
    return cap;
}

V species(VM &vm,V &self) {
    V ctor=vm.get(self,U"constructor");
    if(ctor==undef) return *vm.promiseCtor;
    if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"invalid promise constructor");
    V result=vm.read(ctor,vm.speciesKey);
    if(nullish(result)) return *vm.promiseCtor;
    if(!constructible(result)) throw GuestError(ErrorKind::Type,"invalid promise species");
    return result;
}

V then(VM &vm,V &self,Slots args,bool) {
    if(!hasType(self,Type::Promise)) throw GuestError(ErrorKind::Type,"invalid Promise receiver");
    Roots r(vm.ctx);
    V &ctor=r.keep(species(vm,self));
    // The internal reaction job settles exactly once. For %Promise%
    // it can settle the result directly without allocating two closures.
    bool native=ctor==*vm.promiseCtor;
    V &out=r.keep(native?pending(vm,self):newCapability(vm,ctor));
    V job=newJob(vm);
    field(job,Target)=out;
    field(job,Source)=self;
    field(job,OnFulfilled)=at(args);
    field(job,OnRejected)=at(args,1);
    subscribe(vm,self,job);
    return native?out:field(out,Promise);
}

template<int state>
V resolved(VM &vm,V &ctor,Slots args,bool) {
    if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"promise constructor must be an object");
    Roots r(vm.ctx);
    V &value=r.keep(at(args));
    if(state==Fulfilled&&hasType(value,Type::Promise)) {
        V sourceCtor=vm.get(value,U"constructor");
        if(sourceCtor==ctor) return value;
    }
    if(ctor==*vm.promiseCtor) {
        V &out=r.keep(pending(vm));
        settle(vm,out,value,state);
        return out;
    }
    V &cap=r.keep(newCapability(vm,ctor));
    vm.call(field(cap,state==Fulfilled?Accept:Reject),undef,{&value,1});
    return field(cap,Promise);
}

V withResolvers(VM &vm,V &ctor,Slots,bool) {
    Roots r(vm.ctx);
    V &cap=r.keep(newCapability(vm,ctor));
    V &out=r.keep(vm.object(Type::Object,0,3));
    vm.define(out,U"promise",field(cap,Promise));
    vm.define(out,U"resolve",field(cap,Accept));
    vm.define(out,U"reject",field(cap,Reject));
    return out;
}

V tryCall(VM &vm,V &ctor,Slots args,bool) {
    if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"promise constructor must be an object");
    Roots r(vm.ctx);
    V &value=r.keep(undef);
    bool ok=vm.attempt(value,[&]{value=vm.call(at(args),undef,args.empty()?Slots{}:args.subspan(1));});
    // A successful callback uses PromiseResolve, including its identity
    // check. Constructing the capability before Call is observable.
    return ok?resolved<Fulfilled>(vm,ctor,{&value,1},false)
             :resolved<Rejected>(vm,ctor,{&value,1},false);
}

template<bool failed>
V restore(VM &,V &input,Slots,bool) {
    if(failed) throw Signal{fix(0),input};
    return input;
}

template<bool failed>
V cleanup(VM &vm,V &env,Slots args,bool) {
    Roots r(vm.ctx);
    V &ctor=r.keep(field(env,0));
    V &result=r.keep(vm.call(field(env,1),undef,{}));
    V &promise=r.keep(resolved<Fulfilled>(vm,ctor,{&result,1},false));
    V &thunk=r.keep(vm.capture(restore<failed>,at(args),0));
    V next=vm.get(promise,U"then");
    return vm.call(next,promise,{&thunk,1});
}

V finallyMethod(VM &vm,V &self,Slots args,bool) {
    if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid Promise.finally receiver");
    Roots r(vm.ctx);
    V &ctor=r.keep(species(vm,self));
    Slots callbacks=r.slots(2,at(args));
    if(callable(at(args))) {
        V &env=r.keep(vm.ctx->vector(2));
        field(env,0)=ctor;
        field(env,1)=args[0];
        callbacks[0]=vm.capture(cleanup<false>,env,1);
        callbacks[1]=vm.capture(cleanup<true>,env,1);
    }
    V next=vm.get(self,U"then");
    return vm.call(next,self,callbacks);
}

enum class Mode { All, AllSettled, Race, Any };
enum Group { CapabilityRecord, Values, Remaining, GroupSize };
enum Entry { Owner, Index, EntrySize };

void complete(VM &vm,V &group,bool any) {
    field(group,Remaining)-=fix(1);
    if(field(group,Remaining)) return;
    Roots r(vm.ctx);
    V &value=r.keep(field(group,Values));
    if(any) {
        V &error=r.keep(vm.error(ErrorKind::Aggregate,undef));
        vm.define(error,U"errors",value,Hidden);
        value=error;
    }
    vm.call(field(field(group,CapabilityRecord),any?Reject:Accept),undef,{&value,1});
}

// Both allSettled callbacks for one element use the same one-shot
// record. A hostile thenable may invoke either one during iteration.
template<Mode mode,bool failed,bool keyed>
V elementResult(VM &vm,V &entry,Slots args,bool) {
    if(field(entry,Index)==undef) return undef;
    Roots r(vm.ctx);
    V &group=r.keep(field(entry,Owner));
    size_t index=integer(field(entry,Index));
    field(entry,Index)=undef;
    V &value=r.keep(at(args));
    if constexpr(mode==Mode::AllSettled) {
        V &record=r.keep(vm.object(Type::Object,0,2));
        V status=vm.ascii(failed?"rejected":"fulfilled");
        vm.define(record,U"status",status);
        vm.define(record,failed?U"reason":U"value",value);
        value=record;
    }
    if constexpr(keyed) vm.define(field(group,Values),Key(index),value);
    else vm.indexSet(field(group,Values),index,value);
    complete(vm,group,mode==Mode::Any);
    return undef;
}

template<Mode mode,bool keyed=false>
V combine(VM &vm,V &ctor,Slots args,bool) {
    Roots r(vm.ctx);
    V &cap=r.keep(newCapability(vm,ctor));
    V &reason=r.keep(undef);
    auto depth=iterationDepth();
    bool ok=vm.attempt(reason,[&] {
        V &resolve=r.keep(vm.get(ctor,U"resolve"));
        if(!callable(resolve)) throw GuestError(ErrorKind::Type,"invalid Promise.resolve");
        V &source=r.keep(at(args)), &cursor=r.keep(undef);
        if constexpr(keyed) {
            if(!jsObject(source)) throw GuestError(ErrorKind::Type,"expected a promise dictionary");
            // Snapshot the keys once, including symbols. Check the current
            // descriptor just before reading each value, even for proxies.
            cursor=vm.keys(source,true,false,true);
        } else cursor=vm.openIterator(source,true);
        V &group=r.keep(undef), &values=r.keep(undef);
        if constexpr(mode!=Mode::Race) {
            if constexpr(keyed) {
                values=vm.object();
                vm.setProto(values,nil);
            } else values=vm.array(0);
            group=vm.ctx->vector(GroupSize);
            field(group,CapabilityRecord)=cap;
            field(group,Values)=values;
            // The initial count guards against immediate callback
            // invocations before we have consumed every element.
            field(group,Remaining)=fix(1);
        }
        Slots handlers=r.slots(2);
        size_t position=0;
        while(cursor!=no) {
            Roots step(vm.ctx);
            V &value=step.keep(undef);
            Key key=0;
            if constexpr(keyed) {
                if(position==length(cursor)) break;
                key=vm.keyOf(vm.indexGet(cursor,position++));
                Slots d=step.slots(DescriptorSize);
                if(!ownDescriptor(vm,source,key,d)||d[Enumerable]!=yes) continue;
                value=vm.read(source,key);
            } else {
                value=vm.iteratorStep(cursor);
                if(value==hole) break;
            }
            V &item=step.keep(vm.call(resolve,ctor,{&value,1}));
            handlers[0]=field(cap,Accept);
            handlers[1]=field(cap,Reject);
            if constexpr(mode!=Mode::Race) {
                // Reserve in input order before invoking then. The result
                // remains private until the sentinel count is released.
                size_t index;
                if constexpr(keyed) {
                    index=key;
                    vm.define(values,key,undef);
                } else {
                    index=length(values);
                    vm.indexSet(values,index,undef);
                }
                V &entry=step.keep(vm.ctx->vector(EntrySize));
                field(entry,Owner)=group;
                field(entry,Index)=fix(index);
                if constexpr(mode!=Mode::Any) handlers[0]=vm.capture(elementResult<mode,false,keyed>,entry,1);
                if constexpr(mode!=Mode::All) handlers[1]=vm.capture(elementResult<mode,true,keyed>,entry,1);
                field(group,Remaining)+=fix(1);
            }
            V next=vm.get(item,U"then");
            vm.call(next,item,handlers);
        }
        if constexpr(mode!=Mode::Race) complete(vm,group,mode==Mode::Any);
    });
    if(!ok) {
        reason=vm.closeTo(depth,{fix(0),reason}).value;
        vm.call(field(cap,Reject),undef,{&reason,1});
    }
    return field(cap,Promise);
}
// Await continues through the ordinary Promise job queue. Even an
// already fulfilled value resumes asynchronously, in registration order.
void continueAsync(VM &vm,V &state,V &input,bool rejected) {
    Roots r(vm.ctx);
    V &promise=r.keep(field(state,0)), &gen=r.keep(field(state,1));
    V &value=r.keep(input);
    for(;;) {
        bool suspended=false;
        bool ok=vm.attempt(value,[&] {
            // This is an internal generator. Its resumption must not
            // consult user-overridable Generator.prototype methods.
            V step=vm.stepGenerator(gen,rejected?GeneratorRequest::Throw:GeneratorRequest::Next,value);
            suspended=field(step,Fields+1)!=yes;
            value=field(step,Fields);
            if(suspended) vm.awaitValue(value,state,continueAsync,promise);
            else vm.fulfill(promise,value);
        });
        if(ok) return;
        if(!suspended) {
            vm.reject(promise,value);
            return;
        }
        // An abrupt PromiseResolve (e.g. a throwing constructor getter)
        // throws at the await expression before a reaction is queued.
        rejected=true;
    }
}
}
V VM::pendingPromise() { return pending(*this); }
void VM::fulfill(V promise,V value) { settle(*this,promise,value,Fulfilled); }
void VM::reject(V promise,V reason) { settle(*this,promise,reason,Rejected); }

// Await uses the intrinsic Promise constructor and subscribes directly
// without consulting Promise.prototype.then. A native continuation has
// no observable result capability. Keep callback pointers out of the heap.
void VM::awaitValue(V value,V state,Reaction resume,V parent) {
    Roots r(ctx);
    V &source=r.keep(value),&env=r.keep(state),&promise=r.keep(undef);
    V &outer=r.keep(parent);
    if(hasType(source,Type::Promise)) {
        V ctor=get(source,U"constructor");
        if(ctor==*promiseCtor) promise=source;
    }
    if(promise==undef) {
        // Await creates a wrapper only for values that are not intrinsic
        // promises. Promise hooks count it as a child of the async call.
        promise=pending(*this,outer);
        fulfill(promise,source);
    }
    observePromise(promise,env,resume);
}
// Internal capabilities, including async module execution, subscribe
// directly without reading the guest's constructor or then properties.
void VM::observePromise(V input,V state,Reaction resume) {
    Roots r(ctx);
    V &promise=r.keep(input), &env=r.keep(state);
    auto continuationEntry=std::pair{this,resume};
    auto it=std::find(reactions.begin(),reactions.end(),continuationEntry);
    size_t id=it-reactions.begin();
    if(it==reactions.end()) reactions.push_back(continuationEntry);
    // A continuation has no user-visible capability. Materialize the
    // derived promise when the embedder observes its identity.
    V &continuation=r.keep(undef);
    if(promiseSlot(PromiseInit)!=undef || promiseSlot(PromiseBefore)!=undef ||
       promiseSlot(PromiseAfter)!=undef || promiseSlot(PromiseSettled)!=undef)
        continuation=pending(*this,promise);
    V job=newJob(*this);
    field(job,Continuation)=continuation;
    field(job,Target)=env;
    field(job,Source)=promise;
    field(job,Assimilate)=fix(id);
    subscribe(*this,promise,job);
}
V VM::spawn(V fn,V receiver) {
    Roots r(ctx);
    V &proc=r.keep(fn), &self=r.keep(receiver);
    V &promise=r.keep(pending(*this));
    V &status=r.keep(protectedCall(proc,self,{}));
    if(field(status,0)==no) settle(*this,promise,field(status,1),Rejected);
    else {
        V &state=r.keep(ctx->vector(2));
        field(state,0)=promise;
        field(state,1)=field(status,1);
        V &value=r.keep(undef);
        continueAsync(*this,state,value,false);
    }
    return promise;
}
void VM::queueTask(V callback) {
    Roots r(ctx);
    V &fn=r.keep(callback);
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"expected a callback");
    V job=newJob(*this);
    field(job,OnFulfilled)=fn;
    enqueue(*this,job);
}
V VM::drainJobs() {
    microtaskCheckpoint();
    // The collector clears weak cells, so a checkpoint without a
    // collection cannot add work. A callback can itself collect or
    // re-enter the event loop. Leave that work for the next checkpoint.
    const int64_t epoch=ctx->collectionCount();
    if(registries && !agent.cleaningRegistries && epoch!=agent.cleanedThrough) {
        struct Reset {
            bool& active;
            ~Reset() { active=false; }
        } reset{agent.cleaningRegistries};
        agent.cleaningRegistries=true;
        cleanupRegistries();
        agent.cleanedThrough=epoch;
    }
    return undef;
}

void VM::microtaskCheckpoint() {
    size_t i=0;
    while(i<length(*jobs)) {
        Roots r(ctx);
        V &job=r.keep(indexGet(*jobs,i));
        field(field(*jobs,Storage),i++)=undef;
        // Reuse consumed slots. A chain of awaits has bounded pending
        // work even if it takes millions of turns to complete.
        if(i==length(*jobs)) {
            field(*jobs,Length)=fix(0);
            i=0;
        } else if(i>=4096&&i*2>=length(*jobs)) {
            size_t n=length(*jobs)-i;
            V store=field(*jobs,Storage);
            for(size_t j=0;j<n;j++) {
                ctx->write(store,field(store,j),field(store,i+j));
                field(store,i+j)=undef;
            }
            field(*jobs,Length)=fix(n);
            i=0;
        }
        V &src=r.keep(field(job,Source)), &target=r.keep(field(job,Target));
        V &previous=r.keep(promiseSlot(PromiseContext));
        struct Restore {
            VM& vm;
            V& value;
            ~Restore() {
                if(vm.promiseSlot(PromiseContext)!=value) vm.setPromiseSlot(PromiseContext,value);
            }
        } restore{*this,previous};
        if(previous!=field(job,ContextFrame)) setPromiseSlot(PromiseContext,field(job,ContextFrame));
        V &tracked=r.keep(isFix(field(job,Assimilate))?field(job,Continuation):
                          is(target,SC_KIND_VECTOR)?field(target,Promise):target);
        if(hasType(tracked,Type::Promise)) hook(*this,PromiseBefore,tracked);
        if(src==undef) {
            call(field(job,OnFulfilled),undef,{});
        } else if(field(job,Assimilate)==yes) {
            execute(*this,target,field(job,OnFulfilled),src);
        } else if(isFix(field(job,Assimilate))) {
            V &value=r.keep(field(src,Payload));
            auto [owner,resume]=reactions.at(integer(field(job,Assimilate)));
            resume(*owner,target,value,length(src)==Rejected);
            if(tracked!=undef) fulfill(tracked,undef);
        } else {
            bool ok=length(src)==Fulfilled;
            V fn=field(job,ok?OnFulfilled:OnRejected);
            V &value=r.keep(field(src,Payload));
            if(callable(fn)) ok=attempt(value,[&]{value=call(fn,undef,{&value,1});});
            if(is(target,SC_KIND_VECTOR))
                call(field(target,ok?Accept:Reject),undef,{&value,1});
            else settle(*this,target,value,ok?Fulfilled:Rejected);
        }
        if(hasType(tracked,Type::Promise)) hook(*this,PromiseAfter,tracked);
    }
    // Only a realm with WeakRef installs the shared kept-objects set.
    if(keptAlive) *keptAlive=undef;
    // A rejection may acquire a handler in a later microtask. Report it
    // only at the end of the checkpoint, including a rejected async main.
    for(size_t j=0;j<length(*rejections);j++) {
        V promise=indexGet(*rejections,j);
        field(field(*rejections,Storage),j)=undef;
        if(field(promise,Extra)==yes) continue;
        // HostPromiseRejectionTracker is a host policy. Shells may report
        // an unhandled rejection without turning it into a script throw.
        // Do not coerce the reason here. That could run more guest code.
        const char *policy=std::getenv("SCHEME_JS_UNHANDLED_REJECTIONS");
        if(policy&&std::string_view(policy)=="warn")
            std::fputs("Unhandled promise rejection\n",stderr);
        else throw Signal{fix(0),field(promise,Payload)};
    }
    field(*rejections,Length)=fix(0);
}
JS_NATIVE(Promise,all,combine<Mode::All>,1);
JS_NATIVE(Promise,allSettled,combine<Mode::AllSettled>,1);
JS_NATIVE(Promise,allKeyed,combine<Mode::All,true>,1);
JS_NATIVE(Promise,allSettledKeyed,combine<Mode::AllSettled,true>,1);
JS_NATIVE(Promise,any,combine<Mode::Any>,1);
JS_NATIVE(Promise,race,combine<Mode::Race>,1);
JS_NATIVE(Promise,try,tryCall,1);
JS_NATIVE(Promise,withResolvers,withResolvers);

void VM::installPromises() {
    if(primary()) {
        rejections=scheme_root(ctx);
        ctx->write(V(rejections),*rejections,array(0));
        jobs=scheme_root(ctx);
        ctx->write(V(jobs),*jobs,array(0));
    } else {
        rejections=agent.primary->rejections;
        jobs=agent.primary->jobs;
    }
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::Promise,U"Promise",[](VM &vm,V &target,Slots args,bool construct) {
        if(!construct||!callable(at(args))) throw GuestError(ErrorKind::Type,"invalid Promise constructor");
        Roots r(vm.ctx);
        V &proto=r.keep(vm.constructorPrototype(target,Type::Promise));
        V &out=r.keep(pending(vm));
        if(jsObject(proto)) vm.setProto(out,proto);
        execute(vm,out,args[0],undef);
        return out;
    }));
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    promiseCtor=scheme_root(ctx);
    ctx->write(V(promiseCtor),*promiseCtor,ctor);
    V getter=builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){return self;});
    accessor(ctor,speciesKey,getter,undef,Hidden);
    V &proto=*protos[int(Type::Promise)];
    V tag=ascii("Promise");
    define(proto,tagKey,tag,Hidden|ReadOnly);
    method(proto,U"then",then,2);
    method(proto,U"catch",[](VM &vm,V &self,Slots args,bool){
        Roots r(vm.ctx);
        Slots callbacks=r.slots(2);
        callbacks[1]=at(args);
        V fn=vm.get(self,U"then");
        return vm.call(fn,self,callbacks);
    },1);
    method(*global,U"queueMicrotask",[](VM &vm,V &,Slots args,bool) {
        vm.queueTask(at(args));
        return undef;
    },1);
    method(proto,U"finally",finallyMethod,1);
    installMethods(*this,ctor,MethodGroup::Promise);
    method(ctor,U"resolve",resolved<Fulfilled>,1);
    method(ctor,U"reject",resolved<Rejected>,1);
}
}
