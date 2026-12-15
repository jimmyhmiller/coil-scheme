#include "js.hh"

namespace js {
namespace {
using enum GeneratorRequest;
enum State { Initial, Executing, Suspended, Awaiting, Delegating, Completed };
// Keep the state constants in the guarded AOT resume and yield paths in sync.
static_assert(fix(int(Type::Generator))==36&&fix(Executing)==2&&fix(Suspended)==4&&fix(Completed)==10);
enum IteratorRecord { Iterator, Advance, FromSync, NeedsClose, IteratorSize };
enum class Action { Request, Resume, Deliver, Step, Close, DelegateReturn, ForwardReturn };
enum Queue { Head, Tail, Busy, Delegate, AfterAwait, PendingKind, QueueSize };
enum Entry { Promise, Kind, Argument, Link, EntrySize };

void complete(V gen) {
    field(gen,Extra)=fix(Completed);
    field(gen,Payload)=undef;
    if(hasType(gen,Type::Generator)) field(gen,Storage)=undef;
}

// Hop compiles each continuation as a Scheme procedure. The first call
// starts at the function entry and discards its argument. Later calls
// enter the suspended expression with a normal or abrupt completion.
void execute(VM &vm,V &gen,V &result,GeneratorRequest request,V &value) {
    Roots r(vm.ctx);
    Slots passed=r.slots(5);
    passed[0]=field(gen,Extra)==fix(Initial)?undef:value;
    passed[1]=request==Return?fix(1):boolean(request==Throw);
    passed[2]=gen;
    passed[3]=result;
    passed[4]=*vm.global;
    field(gen,Extra)=fix(Executing);
    V depth=iterationDepth();
    try {
        ProtectedCall protect;
        invoke(vm.ctx,field(gen,Payload),passed);
    } catch(Signal &s) {
        V &saved=r.keep(s.value);
        vm.abortGenerator(gen);
        s.value=saved;
        throw;
    } catch(...) {
        vm.abortGenerator(gen);
        throw;
    }
    if(field(gen,Extra)==fix(Executing)) vm.yield(gen,result,undef,true,undef);
    if(iterationDepth()>depth) vm.suspendPatterns(gen,depth);
}

V openDelegate(VM &vm,V &value,bool async) {
    Roots r(vm.ctx);
    V &method=r.keep(async?vm.read(value,vm.asyncIteratorKey):undef);
    bool sync=nullish(method);
    if(sync) method=vm.read(value,vm.iteratorKey);
    V &iter=r.keep(vm.call(method,value,{}));
    if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
    V &advance=r.keep(vm.read(iter,vm.nextKey));
    V record=vm.ctx->vector(IteratorSize);
    field(record,Iterator)=iter;
    field(record,Advance)=advance;
    field(record,FromSync)=boolean(async&&sync);
    return record;
}

// yield* caches next once, but looks up return and throw on demand.
// A missing throw closes the iterator before reporting the protocol error.
Action send(VM &vm,V record,GeneratorRequest request,V &value,bool async) {
    Roots r(vm.ctx);
    V &iter=r.keep(field(record,Iterator)), &method=r.keep(field(record,Advance));
    if(field(record,FromSync)==yes) {
        value=vm.asyncFromSync(iter,method,request,value,true);
        return Action::Step;
    }
    if(request!=Next) {
        method=vm.get(iter,request==Return?U"return":U"throw");
        if(nullish(method)) {
            if(request==Return) return async?Action::ForwardReturn:Action::Resume;
            method=vm.get(iter,U"return");
            if(!nullish(method)) {
                value=vm.call(method,iter,{});
                if(async) return Action::Close;
                if(!jsObject(value)) throw GuestError(ErrorKind::Type,"iterator return must return an object");
            }
            throw GuestError(ErrorKind::Type,"iterator has no throw method");
        }
    }
    value=vm.call(method,iter,{&value,1});
    return Action::Step;
}

bool finished(VM &vm,V &step) {
    if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
    return truthy(vm.get(step,U"done"));
}

template<GeneratorRequest request>
V resume(VM &vm,V &self,Slots args,bool) {
    return vm.stepGenerator(self,request,at(args));
}

void settleRequest(VM &vm,V &queue,V &value,bool done,bool rejected) {
    Roots r(vm.ctx);
    V &entry=r.keep(field(queue,Head));
    vm.ctx->write(queue,field(queue,Head),field(entry,Link));
    if(field(queue,Head)==undef) field(queue,Tail)=undef;
    if(rejected) vm.reject(field(entry,Promise),value);
    else {
        V step=vm.object(Type::Object,vm.iteratorShape);
        field(step,Fields)=value;
        field(step,Fields+1)=boolean(done);
        vm.fulfill(field(entry,Promise),step);
    }
}

void afterAwait(VM &vm,V &gen,V &value,bool rejected);

// Process queued calls in order. Each await stores the next action on
// the generator and returns to the microtask queue. Calls made by a
// getter, thenable or the generator body itself only append to the list.
void drain(VM &vm,V &gen,Action action,GeneratorRequest request,V input) {
    Roots roots(vm.ctx);
    V &queue=roots.keep(field(gen,Storage)), &value=roots.keep(input);
    V &result=roots.keep(undef);
    field(queue,Busy)=yes;
    while(field(queue,Head)!=undef) {
        bool waiting=false;
        auto pause=[&](Action next) {
            field(queue,AfterAwait)=fix(int(next));
            field(queue,PendingKind)=fix(int(request));
            vm.awaitValue(value,gen,afterAwait);
            waiting=true;
        };
        bool ok=vm.attempt(value,[&] {
            if(action==Action::Request) {
                V entry=field(queue,Head);
                request=GeneratorRequest(integer(field(entry,Kind)));
                value=field(entry,Argument);
                if(request!=Next&&field(gen,Extra)==fix(Initial)) complete(gen);
                // AsyncGeneratorUnwrapYieldResumption awaits return's
                // argument before yield* can inspect the delegate. This
                // applies to both queued and suspended requests.
                if(request==Return) {
                    action=field(queue,Delegate)==undef?Action::Resume:Action::DelegateReturn;
                    pause(action);
                    return;
                }
                if(field(queue,Delegate)!=undef) {
                    pause(send(vm,field(queue,Delegate),request,value,true));
                    return;
                }
            } else if(action==Action::DelegateReturn) {
                // A rejected argument becomes a throw to the iterator.
                // Any error from the iterator itself resumes the body.
                action=Action::Resume;
                pause(send(vm,field(queue,Delegate),request,value,true));
                return;
            } else if(action==Action::Deliver) {
                settleRequest(vm,queue,value,false,false);
                action=Action::Request;
                return;
            } else if(action==Action::Step) {
                bool done=finished(vm,value);
                value=vm.get(value,U"value");
                if(!done) {
                    settleRequest(vm,queue,value,false,false);
                    action=Action::Request;
                    return;
                }
                if(request!=Return) request=Next;
            } else if(action==Action::Close) {
                if(!jsObject(value)) throw GuestError(ErrorKind::Type,"iterator return must return an object");
                throw GuestError(ErrorKind::Type,"iterator has no throw method");
            }
            field(queue,Delegate)=undef;
            if(field(gen,Extra)==fix(Completed)) {
                if(request==Next) value=undef;
                settleRequest(vm,queue,value,true,request==Throw);
                action=Action::Request;
                return;
            }
            if(result==undef) result=vm.object(Type::Object,vm.iteratorShape);
            execute(vm,gen,result,request,value);
            value=field(result,Fields);
            request=Next;
            switch(integer(field(gen,Extra))) {
            case Completed:
                settleRequest(vm,queue,value,true,false);
                action=Action::Request;
                break;
            case Delegating: {
                V record=openDelegate(vm,value,true);
                vm.ctx->write(queue,field(queue,Delegate),record);
                value=undef;
                pause(send(vm,record,Next,value,true));
                break;
            }
            case Awaiting: pause(Action::Resume); break;
            case Suspended: pause(Action::Deliver); break;
            }
        });
        if(waiting) return;
        if(!ok) {
            // A failing await, iterator method or value getter throws at
            // the suspended expression, where a user catch may handle it.
            if(action!=Action::DelegateReturn) action=Action::Resume;
            request=Throw;
        }
    }
    field(queue,Busy)=no;
}

void afterAwait(VM &vm,V &gen,V &value,bool rejected) {
    V queue=field(gen,Storage);
    Action action=Action(integer(field(queue,AfterAwait)));
    GeneratorRequest request=GeneratorRequest(integer(field(queue,PendingKind)));
    if(rejected&&action!=Action::DelegateReturn) action=Action::Resume;
    drain(vm,gen,action,rejected?Throw:request,value);
}

template<GeneratorRequest request>
V enqueue(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &promise=r.keep(vm.object(Type::Promise));
    if(!hasType(self,Type::AsyncGenerator)) {
        V reason=vm.error(ErrorKind::Type,vm.ascii("invalid async generator receiver"));
        vm.reject(promise,reason);
        return promise;
    }
    V &queue=r.keep(field(self,Storage));
    if(queue==undef) {
        queue=vm.ctx->vector(QueueSize);
        vm.ctx->write(self,field(self,Storage),queue);
    }
    V entry=vm.ctx->vector(EntrySize);
    field(entry,Promise)=promise;
    field(entry,Argument)=at(args);
    field(entry,Kind)=fix(int(request));
    V tail=field(queue,Tail);
    if(tail==undef) vm.ctx->write(queue,field(queue,Head),entry);
    else vm.ctx->write(tail,field(tail,Link),entry);
    vm.ctx->write(queue,field(queue,Tail),entry);
    if(field(queue,Busy)!=yes) drain(vm,self,Action::Request,Next,undef);
    return promise;
}
}

// for await...of and async yield* share iterator acquisition and the
// AsyncFromSync adapter. A loop passes no next argument, and only the
// step is awaited. An async iterator can yield a promise as its value.
V VM::asyncIteration(Op op,V &record,V &input) {
    if(op==Op::AsyncIterOpen) return openDelegate(*this,record,true);
    if(op==Op::CheckIterResult) {
        if(!jsObject(record)) throw GuestError(ErrorKind::Type,"invalid iterator return result");
        return undef;
    }
    if(op==Op::AsyncIterRead) {
        if(finished(*this,input)) return hole;
        V value=get(input,U"value");
        field(record,NeedsClose)=yes;
        return value;
    }
    Roots r(ctx);
    V &iter=r.keep(field(record,Iterator));
    if(op==Op::AsyncIterStep) {
        field(record,NeedsClose)=no;
        V method=field(record,Advance);
        return field(record,FromSync)==yes?asyncFromSync(iter,method,Next):call(method,iter,{});
    }
    if(field(record,NeedsClose)!=yes) return hole;
    field(record,NeedsClose)=no;
    if(field(record,FromSync)==yes) return asyncFromSync(iter,undef,Return);
    V method=get(iter,U"return");
    return nullish(method)?hole:call(method,iter,{});
}

// In the absence of source handlers, a throw from the loop body
// propagates to the existing generator boundary. Track the active
// iterators there once per loop, avoiding a handler on every resume.
// Length is a traced, private slot on generators. Suspended binding
// patterns are stacked above the cleanup links by suspendPatterns.
enum Cleanup { Outer, Cursor, CleanupSize };
V VM::openSuspended(V &source,V &owner) {
    Roots r(ctx);
    V &cursor=r.keep(openIterator(source,false,Iteration::Suspended));
    if(hasType(owner,Type::Generator)&&cursor!=no) {
        V link=ctx->vector(CleanupSize);
        field(link,Outer)=field(owner,Length);
        field(link,Cursor)=cursor;
        ctx->write(owner,field(owner,Length),link);
    }
    return cursor;
}

void VM::closeSuspended(V &cursor,V &owner,bool throwing) {
    if(hasType(owner,Type::Generator)&&cursor!=no) {
        V link=field(owner,Length);
        if(!is(link,SC_KIND_VECTOR)||field(link,Cursor)!=cursor)
            throw std::logic_error("generator iterator stack mismatch");
        ctx->write(owner,field(owner,Length),field(link,Outer));
    }
    closeIterator(cursor,throwing);
}

void VM::abortGenerator(V generator) {
    Roots r(ctx);
    V &gen=r.keep(generator), &cursor=r.keep(undef);
    resumePatterns(gen,yes);
    while(is(field(gen,Length),SC_KIND_VECTOR)) {
        cursor=field(field(gen,Length),Cursor);
        closeSuspended(cursor,gen,true);
    }
    complete(gen);
}

V VM::stepGenerator(V generator,GeneratorRequest request,V arg,V privateResult) {
    if(!hasType(generator,Type::Generator)) throw GuestError(ErrorKind::Type,"invalid generator receiver");
    auto state=integer(field(generator,Extra));
    if(state==Executing) throw GuestError(ErrorKind::Type,"generator already executing");
    Roots r(ctx);
    V &gen=r.keep(generator), &value=r.keep(arg);
    V &result=r.keep(privateResult);
    if(state==Completed||(request!=Next&&state==Initial)) {
        complete(gen);
        if(request==Throw) throw Signal{fix(0),value};
        if(result==undef) result=object(Type::Object,iteratorShape);
        ctx->write(result,field(result,Fields),request==Return?value:undef);
        field(result,Fields+1)=yes;
        return result;
    }
    if(result==undef) result=object(Type::Object,iteratorShape);
    for(;;) {
        if(field(gen,Extra)!=fix(Delegating)) {
            execute(*this,gen,result,request,value);
            if(field(gen,Extra)!=fix(Delegating)) return result;
            value=field(result,Fields);
            request=Next;
        }
        field(gen,Extra)=fix(Executing);
        bool forward=false;
        bool ok=attempt(value,[&] {
            if(field(gen,Storage)==undef) {
                V record=openDelegate(*this,value,false);
                ctx->write(gen,field(gen,Storage),record);
                value=undef;
            }
            if(send(*this,field(gen,Storage),request,value,false)==Action::Resume) return;
            if(!finished(*this,value)) { forward=true; return; }
            value=get(value,U"value");
            if(request!=Return) request=Next;
        });
        if(forward) {
            field(gen,Extra)=fix(Delegating);
            return value;
        }
        field(gen,Storage)=undef;
        if(!ok) request=Throw;
    }
}

V VM::generator(size_t slots,V continuation,V proto,bool async) {
    Roots r(ctx);
    V &proc=r.keep(continuation), &parent=r.keep(proto);
    Type kind=async?Type::AsyncGenerator:Type::Generator;
    // GetPrototypeFromConstructor follows parameter initialization.
    // A non-object value selects the intrinsic prototype for this kind.
    if(hasType(parent,Type::Object)&&hasType(field(parent,Storage),Type::Function))
        parent=get(field(parent,Storage),U"prototype");
    V gen=object(kind,0,slots);
    if(jsObject(parent)) field(gen,Proto)=parent;
    field(gen,Payload)=proc;
    field(gen,Extra)=fix(Initial);
    return gen;
}

V VM::yield(V gen,V record,V value,bool done,V continuation,Op op) {
    if(done) complete(gen);
    else {
        ctx->write(gen,field(gen,Payload),continuation);
        field(gen,Extra)=fix(op==Op::Delegate?Delegating:op==Op::Await?Awaiting:Suspended);
    }
    ctx->write(record,field(record,Fields),value);
    field(record,Fields+1)=boolean(done);
    return record;
}

extern "C" void scheme_js_generators(VM &vm) { vm.installGenerators(); }
void VM::installGenerators() {
    auto tag=[&](V &obj,const char *name) {
        V label=ascii(name);
        define(obj,tagKey,label,Hidden|ReadOnly);
    };
    auto install=[&](bool async) {
        V &proto=*protos[int(async?Type::AsyncGenerator:Type::Generator)];
        V &fn=*protos[int(async?Type::AsyncGeneratorFunction:Type::GeneratorFunction)];
        setProto(fn,prototype(Type::Function));
        define(fn,U"prototype",proto,ReadOnly|Hidden);
        define(proto,U"constructor",fn,ReadOnly|Hidden);
        setProto(proto,prototype(async?Type::AsyncIterator:Type::Iterator));
        tag(proto,async?"AsyncGenerator":"Generator");
        tag(fn,async?"AsyncGeneratorFunction":"GeneratorFunction");
        method(proto,U"next",async?enqueue<Next>:resume<Next>,1);
        method(proto,U"return",async?enqueue<Return>:resume<Return>,1);
        method(proto,U"throw",async?enqueue<Throw>:resume<Throw>,1);
    };
    V id=builtin(U"[Symbol.asyncIterator]",[](VM &,V &self,Slots,bool){return self;});
    define(prototype(Type::AsyncIterator),asyncIteratorKey,id,Hidden);
    V dispose=builtin(U"[Symbol.asyncDispose]",[](VM &vm,V &self,Slots,bool) {
        Roots r(vm.ctx);
        V &promise=r.keep(vm.object(Type::Promise)), &error=r.keep(undef);
        if(!vm.attempt(error,[&]{
            V method=vm.get(self,U"return");
            if(nullish(method)) vm.fulfill(promise,undef);
            else {
                V value=vm.call(method,self,{});
                vm.awaitValue(value,promise,[](VM &vm,V &out,V &reason,bool rejected){
                    if(rejected) vm.reject(out,reason);
                    else vm.fulfill(out,undef);
                });
            }
        })) vm.reject(promise,error);
        return promise;
    });
    define(prototype(Type::AsyncIterator),asyncDisposeKey,dispose,Hidden);
    V &fn=*protos[int(Type::AsyncFunction)];
    setProto(fn,prototype(Type::Function));
    tag(fn,"AsyncFunction");
    install(false);
    generatorNextId=field(get(prototype(Type::Generator),U"next"),Payload);
    install(true);
}
}
