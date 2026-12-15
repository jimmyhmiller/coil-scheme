#include "links.hh"
#include "node.hh"
#include <chrono>
#include <stdexcept>
#include <iostream>

namespace sc {
[[noreturn]] static void leaveWorker(int status) {
    workerStatus=status;
    if(boundary) _longjmp(boundary->registers,2);
    if(!workerBoundary) std::exit(status);
    _longjmp(*workerBoundary,1);
}
[[noreturn]] static void interrupt(Context *) { leaveWorker(1); }
void Context::requestTermination() {
    interruptSlot().store(reinterpret_cast<uint64_t>(&interrupt),std::memory_order_release);
}
static thread_local size_t workerBudget;
int runWorker(Context *ctx,size_t stackBytes) {
    workerBudget=stackBytes;
    jmp_buf top;
    workerBoundary=&top;
    workerStatus=0;
    if(!_setjmp(top)) scheme_run_context(ctx,scheme_image);
    workerBoundary=nullptr;
    return workerStatus;
}
}
namespace js {
static thread_local VM *current=nullptr;
static thread_local uintptr_t nativeLimit=0;

// Native calls and Scheme root frames have different sizes. Cap both,
// leaving room to unwind iterators and allocate a real JS exception.
static constexpr size_t nativeBudget=4*1024*1024;
static thread_local uintptr_t nativeBase=0;
void setStackBudget(size_t bytes) {
    if(!nativeBase||bytes<128*1024||bytes>(workerBoundary?workerBudget:nativeBudget))
        throw std::invalid_argument("native stack budget out of range");
    nativeLimit=nativeBase-bytes;
    current->ctx->ptr<SC_CTX_NATIVE_LIMIT>()=reinterpret_cast<V*>(nativeLimit);
}
static constexpr size_t rootBudget=1024*1024;
static const char stackMessage[]="Maximum call stack size exceeded";
static Signal overflowSignal(Context* ctx) {
    auto& limit=ctx->ptr<SC_CTX_STACK_LIMIT>();
    auto* saved=limit;
    limit+=1024;
    V reason=current->error(ErrorKind::Range,current->ascii(stackMessage));
    limit=saved;
    if(!boundary) {
        std::cerr<<"Uncaught RangeError: "<<stackMessage<<"\n";
        leaveWorker(1);
    }
    return current->closeTo(boundary->depth,{fix(0),reason});
}
// Called from generated code, with no intervening C++ stack frames
// between the current Scheme activation and the nearest JS boundary.
[[noreturn]] static void overflow(Context* ctx) {
    pendingSignal=overflowSignal(ctx);
    _longjmp(boundary->registers,1);
}

// A Scheme closure enters JS through the same host function regardless
// of where it was created. Restore the calling realm on both normal and
// abrupt completion, including reentrant calls from foreign built-ins.
V VM::invokeWorker(V closure,Slots args) {
    if(current==this) return invoke(ctx,closure,args);
    ProtectedCall protect;
    VM *saved=current;
    current=this;
    try {
        V value=invoke(ctx,closure,args);
        current=saved;
        return value;
    } catch(...) {
        current=saved;
        throw;
    }
}

V VM::function(V code,int arity,Text name,int mode) {
    Roots r(ctx);
    V &proc=r.keep(code);
    V &fn=r.keep(object(Type::Function,0,functionSlots+1));
    field(fn,Payload)=proc;
    // Internal argument padding includes parameters with defaults. The
    // configurable JS length property below ends at the first default.
    field(fn,Length)=fix(arity+(mode>>OptionalShift));
    // The public optional-parameter count is now in Length. The
    // remaining high bits identify a foreign Scheme worker and keep
    // it out of call paths which cannot enter another realm.
    size_t realm=is(proc,SC_KIND_CLOSURE)?realmId:0;
    field(fn,Extra)=fix((mode&((1<<OptionalShift)-1))|(realm<<OptionalShift));
    define(fn,U"length",fix(std::max(arity,0)),Hidden|ReadOnly);
    V s=string(name);
    if(isFix(proc)) ctx->write(fn,field(fn,functionSource),s);
    define(fn,U"name",s,Hidden|ReadOnly);
    return fn;
}
V VM::builtin(Text name,Native native,int arity) {
    return function(fix(registerNative(native)),arity,name);
}
static V allocationHint(V fn) {
    V value=field(fn,Storage);
    return is(value,SC_KIND_CLASS_PLAN)?field(value,1):value;
}
static size_t lengthHint(V hint) {
    return size_t(std::clamp<int64_t>(integer(hint),4,32));
}
// [[Construct]] restores the caller before checking a derived return.
// A missing super() leaves the uninitialized-this sentinel in the result.
static V checkDerived(V result) {
    if(result==hole) throw GuestError(ErrorKind::Reference,"super must be called before using this");
    if(!jsObject(result)) throw GuestError(ErrorKind::Type,"derived constructor returned a primitive");
    return result;
}
V VM::call(V fn,V receiver,Slots args,V newConstructor,bool initializedReceiver,bool tailCall) {
    if(reinterpret_cast<uintptr_t>(__builtin_frame_address(0))<nativeLimit)
        throw GuestError(ErrorKind::Range,stackMessage);
    bool construct=newConstructor!=undef;
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"not a function: "+utf8(text(stringOf(fn))));
    if(isProxy(fn)) return proxyCall(fn,receiver,args,newConstructor);
    if(!construct&&!tailCall&&primary()&&(field(fn,Extra)==fix(0)||field(fn,Extra)==fix(NonConstructor))&&
       is(field(fn,Payload),SC_KIND_CLOSURE)&&length(fn)<=4) {
        // The callee publishes its arguments in the Scheme frame before
        // the first safepoint. An ordinary call needs no second frame.
        V argv[]={receiver,at(args),at(args,1),at(args,2),at(args,3)};
        return invokeWorker(field(fn,Payload),{argv,length(fn)+1});
    }
    Roots roots(ctx);
    V &func=roots.keep(fn), &self=roots.keep(receiver), &target=roots.keep(newConstructor);
    V body=field(func,Payload);
    if(callable(body)) {
        V captured=field(func,Storage);
        size_t count=size(captured)-1;
        Slots combined=roots.slots(count+args.size());
        std::copy_n(data(captured)+1,count,combined.begin());
        std::copy(args.begin(),args.end(),combined.begin()+count);
        return call(body,field(captured,0),combined,target==func?body:target,false,tailCall);
    }
    if(isFix(body)) {
        // IsConstructor is checked by the caller, before entering the
        // built-in's realm. A failed check creates a local TypeError.
        if(construct&&field(func,Extra)!=fix(NativeConstructor|UsesTarget)&&
           field(func,Extra)!=fix(NativeConstructor))
            throw GuestError(ErrorKind::Type,"not a constructor");
        // A built-in creates objects and exceptions using the realm
        // where it was installed, even when invoked through a proxy.
        if(!agent.children.empty()) {
            VM &owner=*agent.owners[integer(body)];
            if(&owner!=this) {
                try { return owner.call(func,self,args,target,initializedReceiver); }
                catch(const GuestError &err) { throw Signal{fix(0),owner.error(err)}; }
            }
        }
        if(construct) {
            // Constructors which need observable ordering of prototype
            // lookup perform GetPrototypeFromConstructor at their own
            // allocation point, before running user code.
            if(field(func,Extra)==fix(NativeConstructor|UsesTarget))
                return natives[integer(body)](*this,target,args,true);
            // With a different new.target, Object creates a fresh receiver
            // even when the first argument is already an object.
            if(target!=func&&body==objectConstructorId) {
                V &proto=roots.keep(constructorPrototype(target));
                V obj=object();
                if(jsObject(proto)) field(obj,Proto)=proto;
                field(obj,Extra)=target;
                return obj;
            }
        }
        if(field(func,Extra)==fix(Wrapped)) {
            // A wrapped function captures its target but also needs the
            // supplied receiver, even when that receiver is undefined.
            Slots incoming=roots.slots(args.size()+1);
            incoming[0]=self;
            std::copy(args.begin(),args.end(),incoming.begin()+1);
            self=field(func,Storage);
            return natives[integer(body)](*this,self,incoming,false);
        }
        if(field(func,Extra)==fix(Captured)) self=field(func,Storage);
        V result=natives[integer(body)](*this,self,args,construct);
        if(!construct||target==func||body==proxyConstructorId||!jsObject(result)) return result;
        V &obj=roots.keep(result);
        V proto=constructorPrototype(target,type(obj));
        if(jsObject(proto)) setProto(obj,proto);
        if(arrayObject(obj)) ctx->write(obj,field(obj,Extra),target);
        return obj;
    }
    VM &callee=agent.children.empty()?*this:functionRealm(func);
    int flags=integer(field(func,Extra));
    if(!construct&&!initializedReceiver&&(flags&ClassConstructor)) {
        GuestError error(ErrorKind::Type,"class constructor requires new");
        if(&callee!=this) throw Signal{fix(0),callee.error(error)};
        throw error;
    }
    if(construct) {
        if(flags&NonConstructor) throw GuestError(ErrorKind::Type,"not a constructor");
        if(flags&Derived) self=hole;
        else {
            V &proto=roots.keep(constructorPrototype(target));
            V hint=allocationHint(target);
            size_t slots=isFix(hint)?lengthHint(hint):4;
            self=object(Type::Object,0,slots);
            field(self,Extra)=target;
            if(jsObject(proto)) field(self,Proto)=proto;
        }
    }
    int mode=flags&ProtocolMask;
    size_t n=length(func);
    bool rest=mode==RestArray||mode==RestVector;
    bool explicitTarget=(flags&ClassConstructor)&&(flags&UsesTarget);
    size_t formalCount=mode==ArgumentsVector?1:n+(mode==ArgumentCount||rest);
    Slots passed=roots.slots(1+explicitTarget+formalCount);
    Slots params=passed.subspan(1+explicitTarget);
    if(mode==ArgumentsVector) {
        V v=ctx->vector(args.size());
        std::copy(args.begin(),args.end(),data(v));
        params[0]=v;
    } else {
        size_t supplied=std::min(n,args.size());
        std::copy_n(args.begin(),supplied,params.begin());
        if(mode==ArgumentCount) params[n]=fix(args.size());
        if(rest) {
            auto tail=args.subspan(supplied);
            if(mode==RestArray) params[n]=callee.arrayOf(tail);
            else {
                V vector=ctx->vector(tail.size());
                std::copy(tail.begin(),tail.end(),data(vector));
                params[n]=vector;
            }
        }
    }
    passed[0]=self;
    if(explicitTarget) passed[1]=target;
    // A strict-mode tail call returns control to Scheme before entering
    // the next worker. This also covers rest, bound and mismatched arity
    // calls after normal argument adaptation. Other realms and constructors
    // need their own dynamic entry and exit protocol.
    // An ordinary call passes undefined as new.target. When the dynamic
    // slot is already clear, PopTarget consumes exactly that value.
    if(tailCall&&!construct&&(&callee==this)&&(!(flags&UsesTarget)||*newTarget==undef)) {
        V frame=ctx->vector(1+passed.size());
        field(frame,0)=field(func,Payload);
        std::copy(passed.begin(),passed.end(),data(frame)+1);
        return frame;
    }
    // Older Hop procedure bodies use a dynamic slot consumed on entry.
    // Restore it if a parameter initializer exits before the pop.
    V result;
    if(!explicitTarget&&(flags&UsesTarget)) {
        V &saved=roots.keep(*newTarget);
        ctx->write(V(newTarget),*newTarget,target);
        try { result=callee.invokeWorker(field(func,Payload),passed); }
        catch(...) { ctx->write(V(newTarget),*newTarget,saved); throw; }
        ctx->write(V(newTarget),*newTarget,saved);
    } else result=callee.invokeWorker(field(func,Payload),passed);
    if(construct&&(flags&Derived)) return checkDerived(result);
    return construct&&!jsObject(result) ? self : result;
}

V VM::init(V argv,V arithmetic) {
    Roots roots(ctx);
    V &args=roots.keep(argv);
    if(primary()) {
        integerProcedure=scheme_root(ctx);
        ctx->write(V(integerProcedure),*integerProcedure,arithmetic);
        newTarget=scheme_root(ctx);
        *newTarget=undef;
        instanceGuard=scheme_root(ctx);
        ctx->write(V(instanceGuard),*instanceGuard,ctx->vector(1,yes));
        iterationStack=scheme_root(ctx);
        ctx->write(V(iterationStack),*iterationStack,ctx->vector(2,no));
        field(*iterationStack,1)=fix(0);
        hashCounter=scheme_root(ctx);
        ctx->write(V(hashCounter),*hashCounter,ctx->vector(1,fix(0)));
        enumCache=scheme_root(ctx);
        ctx->write(V(enumCache),*enumCache,ctx->vector(4*1024,no));
        lookupCache=scheme_root(ctx);
        ctx->write(V(lookupCache),*lookupCache,ctx->vector(propertyWords*propertyEntries,no));
        // Immutable, single-unit JavaScript strings shared by charAt,
        // indexed reads, substring operations and regular-expression captures.
        codeUnits=scheme_root(ctx);
        ctx->write(V(codeUnits),*codeUnits,ctx->vector(256));
        for(char32_t i=0;i<256;i++) {
            V unit=ctx->newString(1);
            std::memcpy(data(unit),&i,4);
            ctx->write(*codeUnits,field(*codeUnits,i),unit);
        }
    } else {
        VM &root=*agent.primary;
        integerProcedure=root.integerProcedure;
        newTarget=root.newTarget;
        instanceGuard=root.instanceGuard;
        hashCounter=root.hashCounter;
        lookupCache=root.lookupCache;
        enumCache=root.enumCache;
        codeUnits=root.codeUnits;
        loop=root.loop;
    }
    for(auto &p:protos) { p=scheme_root(ctx); *p=nil; }
    for(size_t i=0;i<size_t(Type::Count);i++) {
        ctx->write(V(protos[i]),*protos[i],object(Type::Object,0,8));
    }
    // These intrinsic prototypes are themselves instances of the
    // respective exotic or boxed type. They inherit Object.prototype,
    // never themselves. Finish them before creating other instances.
    auto replacePrototype=[&](Type kind,V value) {
        V *cell=protos[size_t(kind)];
        ctx->write(value,field(value,Proto),prototype(Type::Object));
        ctx->write(V(cell),*cell,value);
    };
    replacePrototype(Type::Array,array(0));
    replacePrototype(Type::Function,builtin(U"",[](VM &,V &,Slots,bool){return undef;}));
    replacePrototype(Type::String,box(ascii("")));
    replacePrototype(Type::Boolean,box(no));
    replacePrototype(Type::Number,box(fix(0)));
    ctx->write(V(global),*global,object(Type::Object,0,24));
    define(*global,U"global",*global);
    define(*global,U"globalThis",*global,Hidden);
    define(*global,U"undefined",undef,Hidden|Permanent|ReadOnly);
    if(links().commonjs) links().commonjs(*this);
    V &process=roots.keep(object());
    if(links().process) links().process->init(*this,process,args);
    if(links().clock) links().clock(*this);
    V &console=roots.keep(undef);
    if(links().console) links().console->init(*this,console,args);
    installObjects();
    installArrays();
    if(links().binary) links().binary->typedArrays(*this);
    if(links().json) links().json(*this);
    installStrings();
    installNumbers();
    if(links().bigints) links().bigints(*this);
    if(links().collections) links().collections(*this);
    if(links().patterns) patterns().install(*this);
    if(links().jobs) links().jobs->install(*this);
    if(links().resources) links().resources(*this);
    if(links().shadow) links().shadow(*this);
    if(primary()) installNode(process,console);
    else if(links().binary) links().binary->shared(*this);
    if(links().dates) links().dates(*this);
    if(links().generators) links().generators(*this);
    installIterators();
    captureIntrinsics();
    arrayProtoShape=field(prototype(Type::Array),ShapeId);
    arrayCtorShape=field(*arrayCtor,ShapeId);
    objectProtoShape=field(prototype(Type::Object),ShapeId);
    iteratorProtoShape=field(prototype(Type::ArrayIterator),ShapeId);
    iteratorSlot=locate(prototype(Type::Array),iteratorKey);
    nextSlot=locate(prototype(Type::ArrayIterator),nextKey);
    if(iteratorSlot<0||nextSlot<0) throw std::logic_error("invalid iterator prototypes");
    // Build once before any guest code can mutate the prototypes.
    // A primitive string's named methods come from String.prototype.
    // Watch before publishing any prototype shapes or running JS. Even
    // a same-shape value replacement must invalidate the pristine cell.
    stringGuard=scheme_root(ctx);
    ctx->write(V(stringGuard),*stringGuard,ctx->vector(1,yes));
    if(watch(prototype(Type::String))==no) field(*stringGuard,0)=no;
    arrayGuard=scheme_root(ctx);
    {
        static_assert(SC_ARRAY_GUARD_WORDS==25);
        V &site=roots.keep(ctx->allocate(SC_KIND_ARRAY_GUARD,0,SC_ARRAY_GUARD_WORDS));
        V array=prototype(Type::Array), iterator=prototype(Type::ArrayIterator);
        field(site,0)=array;
        field(site,1)=array;
        field(site,2)=fix(locate(array,key(U"push")));
        field(site,3)=fix(iteratorSlot);
        field(site,4)=slot(array,iteratorSlot);
        field(site,5)=iterator;
        field(site,6)=iteratorProtoShape;
        field(site,7)=fix(nextSlot);
        field(site,8)=slot(iterator,nextSlot);
        field(site,9)=*arrayCtor;
        field(site,10)=arrayCtorShape;
        field(site,11)=fix(arrayConstructorSlot);
        field(site,12)=fix(arraySpeciesSlot);
        field(site,13)=field(slot(*arrayCtor,arraySpeciesSlot),0);
        V str=prototype(Type::String);
        int iter=locate(str,iteratorKey);
        V chars=prototype(Type::StringIterator), base=prototype(Type::Iterator);
        int advance=locate(chars,nextKey);
        if(iter<0||advance<0) throw std::logic_error("invalid string iterator");
        field(site,14)=str;
        field(site,15)=field(str,ShapeId);
        field(site,16)=fix(iter);
        field(site,17)=slot(str,iter);
        field(site,18)=chars;
        field(site,19)=field(chars,ShapeId);
        field(site,20)=fix(advance);
        field(site,21)=slot(chars,advance);
        field(site,22)=base;
        field(site,23)=field(base,ShapeId);
        if(field(iterator,Proto)!=base||field(base,Proto)!=prototype(Type::Object)||
           has(iterator,key(U"return"))) throw std::logic_error("invalid iterator chain");
        if(field(array,Proto)!=prototype(Type::Object)||field(prototype(Type::Object),Proto)!=nil)
            throw std::logic_error("invalid array prototype chain");
        ctx->write(V(arrayGuard),*arrayGuard,site);
    }
    if(links().modules && std::getenv("SCHEME_JS_TEST262")) links().modules->realmHost(*this);
    return *global;
}

// Only apply fast paths to original functions. Capture the identities
// once before executing guest code. Looking them up in the global object
// during component activation could itself run arbitrary JavaScript.
void VM::captureIntrinsics() {
    Roots roots(ctx);
    std::vector<V*> values;
    auto save=[&](String name,V value) {
        intrinsicNames.emplace(std::move(name),values.size());
        values.push_back(&roots.keep(value));
    };
    for(Text name:{U"Array",U"Boolean",U"String",U"Number",U"parseInt"})
        save(String(name),get(*global,name));
    auto methods=[&](Text owner,std::initializer_list<Text> names) {
        const auto dot=owner.find(U'.');
        // A closed program may need Function.prototype.call without
        // linking the constructor that compiles strings into functions.
        V &base=roots.keep(prototype(Type::Function));
        if(owner!=U"Function.prototype") {
            base=get(*global,owner.substr(0,dot));
            if(dot!=Text::npos) base=get(base,U"prototype");
        }
        for(auto name:names)
            save(String(owner)+U"."+String(name),get(base,name));
    };
    methods(U"Array",{U"from",U"isArray"});
    methods(U"Number",{U"isInteger",U"isNaN"});
    methods(U"Object",{U"keys",U"hasOwn",U"create"});
    if(links().json) methods(U"JSON",{U"stringify"});
    methods(U"Math",{U"floor",U"sqrt",U"imul",U"min",U"max"});
    methods(U"Object.prototype",{U"hasOwnProperty"});
    methods(U"Function.prototype",{U"call"});
    methods(U"String.prototype",{U"charAt",U"charCodeAt",U"codePointAt",U"includes",U"indexOf",
                                 U"slice",U"substring",U"substr"});
    if(links().collections) {
        methods(U"Map.prototype",{U"get",U"set",U"has"});
        methods(U"Set.prototype",{U"add",U"has"});
    }
    methods(U"Array.prototype",{U"sort",U"push",U"includes",U"indexOf"});
    std::initializer_list<Text> visitors={U"map",U"filter",U"forEach",U"reduce",U"some",U"every",U"find",U"findIndex"};
    methods(U"Array.prototype",visitors);
    if(links().binary) methods(U"Uint8Array.prototype",visitors);
    intrinsicValues=scheme_root(ctx);
    ctx->write(V(intrinsicValues),*intrinsicValues,ctx->vector(values.size()));
    for(size_t i=0;i<values.size();++i)
        ctx->write(*intrinsicValues,field(*intrinsicValues,i),*values[i]);
    ownCallGuard=scheme_root(ctx);
    ctx->write(V(ownCallGuard),*ownCallGuard,ctx->vector(3));
    V self=field(*intrinsicValues,intrinsicNames.at(U"Object.prototype.hasOwnProperty"));
    V call=field(*intrinsicValues,intrinsicNames.at(U"Function.prototype.call"));
    // Either prototype method can be absent in a closed image. Never
    // watch the shape of an undefined value or mistake it for a hit.
    const bool enabled=self!=undef && call!=undef;
    field(*ownCallGuard,0)=boolean(enabled);
    ctx->write(*ownCallGuard,field(*ownCallGuard,1),self);
    ctx->write(*ownCallGuard,field(*ownCallGuard,2),call);
    if(enabled) {
        field(self,ShapeId)|=watchBit;
        field(prototype(Type::Function),ShapeId)|=watchBit;
    }
}

void VM::declareVariable(V object,Key name,bool configurable) {
    if(object==*global&&globalLexicals.contains(name))
        throw GuestError(ErrorKind::Syntax,"global variable conflicts with lexical binding");
    Roots roots(ctx);
    V &scope=roots.keep(object);
    if(!own(scope,name)) {
        if(shape(scope).state&NonExtensible)
            throw GuestError(ErrorKind::Type,"cannot declare global property");
        define(scope,name,undef,configurable?0:Permanent);
    }
}

// Script and eval declarations must all be legal before we create the
// first binding. The compiler puts function names before ordinary vars.
// The packet and scope are rooted by the caller across define().
void VM::instantiateVariables(V &scope,V &packet,size_t start,size_t functions,unsigned attrs) {
    if(start>size(packet)||functions>size(packet)-start)
        throw std::logic_error("invalid variable declaration list");
    std::vector<Key> keys;
    keys.reserve(size(packet)-start);
    for(size_t i=start;i<size(packet);++i) {
        unsigned flags=0;
        Key k=keyOf(field(packet,i));
        if(scope==*global&&globalLexicals.contains(k))
            throw GuestError(ErrorKind::Syntax,"declaration conflicts with global lexical binding");
        if(own(scope,k,&flags)) {
            if(i-start<functions&&(flags&Permanent)&&(flags&(Accessor|ReadOnly|Hidden)))
                throw GuestError(ErrorKind::Type,"cannot declare global function");
        } else if(shape(scope).state&NonExtensible)
            throw GuestError(ErrorKind::Type,"cannot declare global property");
        keys.push_back(k);
    }
    for(size_t i=0;i<keys.size();++i) {
        unsigned flags=0;
        Key name=keys[i];
        if(!own(scope,name,&flags)||(i<functions&&!(flags&Permanent)))
            define(scope,name,undef,attrs);
    }
}

static V functionName(VM &vm,Key k,Text prefix={}) {
    String name(prefix);
    auto sym=vm.symbols.find(k);
    if(sym==vm.symbols.end()) name+=vm.names[k];
    else if(field(*sym->second,Payload)!=undef) {
        name+=U'[';
        name+=vm.names[k];
        name+=U']';
    }
    return vm.string(name);
}

// SetFunctionName applies to newly created methods only. Assigning
// an existing function as a data property leaves its identity intact.
void VM::nameMethod(V &fn,Key k,Text prefix) {
    if(fn==undef) return;
    if(!hasType(fn,Type::Function)) throw std::logic_error("invalid literal method");
    field(fn,Extra)|=fix(NonConstructor);
    V label=functionName(*this,k,prefix);
    define(fn,U"name",label,ReadOnly|Hidden);
}

template<Op op>
V VM::perform(Slots args) {
    // The dispatcher reserves at least six stack slots, including padding.
    V *p=args.data();
    V &a=p[0], &b=p[1], &c=p[2], &d=p[3];
    switch(op) {
    case Op::Init: return init(a,b);
    case Op::DecoratorMetadata: case Op::Decorate: case Op::RunInitializers:
        return decoratorOperation(op,args);
    case Op::DrainJobs:
        if(links().jobs) links().jobs->drain(*this);
        if(links().modules) links().modules->finish(*this);
        return undef;
    case Op::ModuleRecord: case Op::EvaluateModule: case Op::DynamicImport: case Op::ModuleSource:
    case Op::LinkedModule: case Op::DeferredModule:
        return moduleLinks().operation(*this,op,args);
    case Op::ParseJsonModule: return moduleLinks().json(*this,a);
    case Op::BytesModule: return moduleLinks().bytes(*this,a);
    case Op::ModuleNamespace: {
        V ns=object(Type::ModuleNamespace,0,integer(a)+1);
        field(ns,Proto)=nil;
        return ns;
    }
    case Op::ModuleExport:
        // The getter is an internal reader for an AOT lexical cell. It
        // must be invisible through GetOwnProperty and descriptor APIs.
        accessor(a,keyOf(b),c,undef,Permanent);
        return undef;
    case Op::ModuleSeal: {
        V tag=string(U"Module");
        define(a,tagKey,tag,ReadOnly|Permanent|Hidden);
        return restrictObject(a,NonExtensible);
    }
    case Op::ImportModule: return moduleLinks().require(*this,text(a),true);
    case Op::ImportBinding: {
        Key id=keyOf(b);
        if(!own(a,id)) throw GuestError(ErrorKind::Syntax,"missing module export "+utf8(names[id]));
        return read(a,id);
    }
    case Op::ImportMeta: return importMeta(a);
    case Op::Global: return *global;
    case Op::ScriptBindings: {
        if(args.size()==2) {
            Key name=keyOf(b);
            return own(a,name)?read(a,name):undef;
        }
        if(!lexicalVersion) {
            lexicalVersion=scheme_root(ctx);
            ctx->write(V(lexicalVersion),*lexicalVersion,ctx->vector(1,fix(0)));
        }
        if(args.empty()) return *lexicalVersion;
        // Check the complete declaration list before publishing any cell.
        // A closed script needs the same conflicts checked, but no
        // getter/setter packet can be accessed from another script.
        const bool checkOnly=args.size()==1;
        std::vector<Key> keys;
        for(size_t i=0;i<size(a);i+=checkOnly?1:3) {
            Key k=keyOf(field(a,i));
            unsigned attrs=0;
            // GlobalDeclarationInstantiation checks existing lexicals
            // and restricted properties. Sloppy eval may have created
            // configurable properties that a later script can shadow.
            if(globalLexicals.contains(k)||(own(*global,k,&attrs)&&(attrs&Permanent)))
                throw GuestError(ErrorKind::Syntax,"conflicting global lexical declaration");
            if(!checkOnly) keys.push_back(k);
        }
        if(args.size()==3) instantiateVariables(*global,b,0,integer(c),Permanent);
        if(keys.empty()) return undef;
        V *packet=scheme_root(ctx);
        ctx->write(V(packet),*packet,a);
        for(size_t i=0;i<keys.size();++i) globalLexicals.emplace(keys[i],Lexical{packet,3*i+1});
        // A new script can shadow a configurable global property without
        // changing the shape of the global object. Retire old IC entries.
        ctx->write(*lexicalVersion,field(*lexicalVersion,0),a);
        return undef;
    }
    case Op::DeleteBinding: {
        Key k=keyOf(a);
        if(globalLexicals.contains(k)) return no;
        if(!own(*global,k)) return yes;
        if(!remove(*global,k,false)) return no;
        return yes;
    }
    case Op::ReadLayout: {
        // A read-only worker has no safepoint at which guest code could
        // run. Recheck the actual descriptors on every entry, including
        // a getter replaced without a change to its owner's shape.
        if(!hasType(a,Type::Object)||!is(b,SC_KIND_VECTOR)||!is(c,SC_KIND_VECTOR)||
           !size(b)||size(b)>32||size(c)%2) return no;
        V proto=field(a,Proto);
        if(args.size()==5) {
            // A self-recursive method call needs the very same closure,
            // with unchanged dispatch on every projected receiver.
            Key key=integer(field(d,0));
            if(locate(a,key)>=0||!hasType(proto,Type::Object)) return no;
            int i=locate(proto,key);
            if(i<0||(shape(proto).props[i].flags&Accessor)) return no;
            V method=slot(proto,i);
            if(!hasType(method,Type::Function)||field(method,Extra)!=fix(NonConstructor)||
               length(method)||field(method,Payload)!=p[4]) return no;
        }
        for(size_t j=0;j<size(c);j+=2) {
            Key key=integer(field(field(c,j),0));
            if(locate(a,key)>=0||!hasType(proto,Type::Object)) return no;
            int i=locate(proto,key);
            if(i<0||!(shape(proto).props[i].flags&Accessor)) return no;
            V getter=field(slot(proto,i),0);
            if(!hasType(getter,Type::Function)||field(getter,Extra)!=fix(NonConstructor)) return no;
            V info=field(getter,Storage);
            if(!is(info,SC_KIND_VECTOR)||size(info)!=1||field(info,0)!=field(c,j+1)) return no;
        }
        V plan=ctx->vector(size(b)+2);
        field(plan,0)=field(a,ShapeId);
        ctx->write(plan,field(plan,1),field(a,Proto));
        for(size_t j=0;j<size(b);j++) {
            int i=locate(a,integer(field(field(b,j),0)));
            if(i<0||shape(a).props[i].flags&Accessor) return no;
            field(plan,j+2)=fix(i);
        }
        return plan;
    }
    case Op::PackNumbers: {
        // Private storage for a repeated, read-only numeric scan. Never
        // coerce an object or read through a hole while probing.
        if(!is(a,SC_KIND_VECTOR)||!isFix(b)||uint64_t(integer(b))>size(a)||
           integer(b)>(1<<20)) return no;
        size_t n=integer(b);
        // A packed snapshot is always small enough for a traced store.
        V result=ctx->allocate(SC_KIND_BYTEVECTOR,n*sizeof(double),1+n);
        auto* data=reinterpret_cast<uint8_t*>(sc::data(result));
        for(size_t i=0;i<n;i++) {
            V item=field(a,i);
            if(!isNum(item)) return no;
            double x=real(item);
            std::memcpy(data+i*sizeof(x),&x,sizeof(x));
        }
        return result;
    }
    case Op::TypedCount:
        if(!isView(a)) throw GuestError(ErrorKind::Type,"expected a typed array");
        return fix(checkedViewLength(a));
    case Op::TypedSpecies: return typedSpecies(a,args.subspan(1));
    case Op::ViewLength: {
        // A loop guard cannot invoke a user getter. Inspect the first
        // descriptor in ordinary lookup order, including own overrides.
        if(!isView(a)) return no;
        Key k=key(U"length");
        for(V current=a;isObj(current);current=field(current,Proto)) {
            int index=locate(current,k);
            if(index<0) continue;
            if(!(shape(current).props[index].flags&Accessor)) return no;
            V getter=field(slot(current,index),0);
            if(!callable(getter)||field(getter,Payload)!=typedLengthId) return no;
            return fix(length(a));
        }
        return no;
    }
    case Op::CanAddProperty: {
        // The region may defer a single assignment to this missing key.
        // No observable setter, existing property or proxy can intervene.
        if(!hasType(a,Type::Object)||(shape(a).state&NonExtensible)) return no;
        Key k=keyOf(b);
        for(V x=a;x!=nil;x=field(x,Proto)) {
            if(!hasType(x,Type::Object)||locate(x,k)>=0) return no;
        }
        return yes;
    }
    case Op::PlanMethod: {
        // Only inline an ordinary data method installed on this exact
        // class prototype. A repeated class expression can share a site
        // but uses a fresh inner class binding on every evaluation.
        if(!hasType(a,Type::Object)) return no;
        int i=locate(a,keyOf(b));
        if(i<0||(shape(a).props[i].flags&Accessor)) return no;
        V fn=slot(a,i);
        if(!hasType(fn,Type::Function)||field(fn,Extra)!=fix(NonConstructor)) return no;
        V info=field(fn,Storage);
        return boolean(is(info,SC_KIND_VECTOR)&&size(info)>=3&&field(info,0)==fix(0)&&
                       field(info,1)==c&&field(info,2)==a);
    }
    case Op::StandardSqrt: case Op::StandardMath: case Op::MathNumber: {
        auto ownData=[&](V obj,Key name) {
            if(!hasType(obj,Type::Object)) return undef;
            int i=locate(obj,name);
            return i<0||(shape(obj).props[i].flags&Accessor)?undef:slot(obj,i);
        };
        Key method=op==Op::StandardSqrt?key(U"sqrt"):keyOf(a);
        if(globalLexicals.contains(key(U"Math"))) return no;
        V fn=ownData(ownData(*global,key(U"Math")),method);
        if(op==Op::MathNumber) return isNum(fn)?fn:no;
        auto it=mathNatives.find(method);
        return boolean(it!=mathNatives.end()&&hasType(fn,Type::Function)&&field(fn,Payload)==it->second);
    }
    // Object environment records recheck existence for GetBindingValue
    // and SetMutableBinding. Accessing @@unscopables or evaluating the
    // RHS can have removed the property. Proxies observe both probes.
    case Op::WithGet: case Op::WithSet: {
        Key k=keyOf(b);
        if(!has(a,k)) {
            if((op==Op::WithGet?c:d)==yes)
                throw GuestError(ErrorKind::Reference,utf8(names[k])+" is not defined");
            if(op==Op::WithGet) return undef;
        }
        return op==Op::WithGet?read(a,k):put(a,b,c,d==yes);
    }
    case Op::WithHas: {
        Key k=keyOf(b);
        if(!has(a,k)) return no;
        V blocked=read(a,unscopablesKey);
        return boolean(!jsObject(blocked)||!truthy(read(blocked,k)));
    }
    case Op::DeclareVar:
        declareVariable(a,keyOf(b),c==yes);
        return undef;
    case Op::ResolveGlobal: {
        Key k=is(a,SC_KIND_HOST_CACHE)?integer(field(a,0)):keyOf(a);
        return boolean(globalLexicals.contains(k)||has(*global,k));
    }
    case Op::GlobalRead: case Op::GlobalWrite: {
        bool cached=is(b,SC_KIND_HOST_CACHE);
        Key k=cached?integer(field(b,0)):keyOf(b);
        if(a==*global&&!globalLexicals.empty()) {
            auto it=globalLexicals.find(k);
            if(it!=globalLexicals.end()) {
                auto [packet,index]=it->second;
                // Embedded source interpreters can publish live bindings
                // alongside compiled Script declarations. Their accessors
                // are JS functions instead of direct Scheme closures.
                const bool write=op==Op::GlobalWrite;
                V accessor=field(*packet,index+write);
                Slots values=write?args.subspan(2,1):Slots{};
                if(callable(accessor)) return call(accessor,undef,values);
                return invokeWorker(accessor,values);
            }
        }
        if(cached&&hasType(a,Type::Object)) {
            // Only an own data binding can bypass HasBinding. A miss
            // still distinguishes a missing name from undefined and
            // preserves proxy and inherited accessor behavior.
            int i=locate(a,k);
            unsigned reject=Accessor|(op==Op::GlobalWrite?ReadOnly:0);
            if(i>=0&&!(shape(a).props[i].flags&reject)) {
                if(op==Op::GlobalWrite) putSlot(a,i,c);
                field(b,1)=field(a,ShapeId);
                field(b,2)=fix(i);
                if(lexicalVersion) ctx->write(b,field(b,3),field(*lexicalVersion,0));
                return op==Op::GlobalRead?slot(a,i):c;
            }
        }
        if(((op==Op::GlobalRead&&c!=yes)||d==yes)&&!has(a,k))
            throw GuestError(ErrorKind::Reference,utf8(names[k])+" is not defined");
        return op==Op::GlobalRead?read(a,k):set(a,k,c,d==yes);
    }
    case Op::NumberValue: return explicitNumber(a);
    case Op::SourceCompiler: {
        // A closed image still registers its path for stacks and module
        // resolution, without installing an evaluator closure.
        if(a!=undef) {
            if(!sourceCompiler) sourceCompiler=scheme_root(ctx);
            ctx->write(V(sourceCompiler),*sourceCompiler,a);
        }
        if(args.size()>1&&isStr(b)) agent.entryPath=text(b);
        if(loop->testAgent) moduleLinks().startAgent(*this);
        return undef;
    }
    case Op::SourceFactory: {
        V *cell=scheme_root(ctx);
        ctx->write(V(cell),*cell,d);
        V *instantiate=scheme_root(ctx);
        ctx->write(V(instantiate),*instantiate,p[4]);
        sources.push_back({String(text(a)),String(text(b)),String(text(c)),cell,instantiate});
        return undef;
    }
    case Op::EvalScript: case Op::EvalAt: {
        // The last argument is a private packet. A replaced eval sees
        // all the original arguments and none of our lexical metadata.
        if(op==Op::EvalAt&&(!hasType(a,Type::Function)||field(a,Payload)!=evalId))
            return call(a,b,args.subspan(2,args.size()-3));
        if(op==Op::EvalAt&&!allowStringCode)
            throw GuestError(ErrorKind::Eval,"Code generation from strings disallowed for this context");
        // A Script creates non-deletable globals. Indirect eval uses the
        // same compiled factory, but its variable bindings are deletable.
        const unsigned attrs=op==Op::EvalScript&&scriptDeclarations?Permanent:0;
        if(op==Op::EvalScript) scriptDeclarations=false;
        V &packet=args.back();
        if(!is(packet,SC_KIND_VECTOR)||!size(packet)) throw std::logic_error("invalid eval closure");
        if(field(packet,0)==no) {
            // Preserve the syntax diagnostic without throwing until eval
            // resolves to the intrinsic and all arguments have run.
            if(size(packet)>1 && isStr(field(packet,1))) {
                auto message=utf8(text(field(packet,1)));
                constexpr std::string_view prefix=": SyntaxError: ";
                if(auto pos=message.find(prefix);pos!=std::string::npos)
                    message.erase(0,pos+prefix.size());
                throw GuestError(ErrorKind::Syntax,message);
            }
            throw GuestError(ErrorKind::Syntax,"conflicting eval declaration");
        }
        if(size(packet)<3||!isFix(field(packet,2))) throw std::logic_error("invalid eval declaration list");
        const size_t functions=integer(field(packet,2));
        Roots roots(ctx);
        V &scope=roots.keep(field(packet,1)==no?*global:field(packet,1));
        instantiateVariables(scope,packet,3,functions,attrs);
        return call(field(packet,0),undef,{});
    }
    case Op::EvalIntrinsic:
        return boolean(hasType(a,Type::Function)&&field(a,Payload)==evalId);
    case Op::EvalCaptured:
        if(hasType(a,Type::Function)&&field(a,Payload)==evalId) {
            V input=at(args,4);
            if(!isStr(input)) return input;
            if(!allowStringCode)
                throw GuestError(ErrorKind::Eval,"Code generation from strings disallowed for this context");
            if(!agent.dynamicSource&&!agent.primary->sourceCompiler) return evaluate(input,c==yes);
            if(!is(d,SC_KIND_VECTOR)) throw std::logic_error("invalid eval environment");
            return runSource(c==yes?U"strict":U"eval",U"",text(input),undef,d);
        }
        return call(a,b,args.subspan(4));
    case Op::DirectEval:
        if(hasType(a,Type::Function)&&field(a,Payload)==evalId) return evaluate(at(args,3),c==yes);
        return call(a,b,args.subspan(3));
    case Op::HashCounter: return *hashCounter;
    case Op::CodeUnits: return *codeUnits;
    case Op::Gather: {
        // A promoted loop observes only ordinary data properties. All
        // referenced rows must be distinct, even if the shapes differ.
        if(!isArray(a)||!isFix(b)||field(a,Length)!=b||!is(c,SC_KIND_VECTOR)||size(c)%3) return no;
        V elements=field(a,Storage);
        for(size_t i=0;i<length(a);i++) {
            V row=field(elements,i);
            if(!hasType(row,Type::Object)) return no;
            for(size_t j=0;j<i;j++) if(row==field(elements,j)) return no;
        }
        V state=ctx->vector(size(c));
        for(size_t i=0;i<size(c);i+=3) {
            V index=field(c,i), name=field(c,i+1);
            if(!isFix(index)||index>=b||!isStr(name)) return no;
            V row=field(field(a,Storage),integer(index));
            int id=shape(row).find(key(text(name)));
            if(id<0) return no;
            unsigned flags=shape(row).props[id].flags;
            if((flags&Accessor)||((flags&ReadOnly)&&field(c,i+2)==yes)) return no;
            V value=slot(row,id);
            if(!isNum(value)) return no;
            field(state,i)=value;
            field(state,i+1)=row;
            field(state,i+2)=fix(id);
        }
        return state;
    }
    case Op::Scatter: {
        // No calls to user code are possible from the numerical region.
        // The validated locations in the rooted state remain valid.
        if(!is(a,SC_KIND_VECTOR)||!is(b,SC_KIND_VECTOR)||!is(c,SC_KIND_VECTOR)||size(a)!=size(b)||size(a)%3)
            throw std::runtime_error("invalid numeric loop state");
        size_t out=0;
        for(size_t i=0;i<size(a);i+=3) {
            if(field(b,i+2)!=yes) continue;
            if(out==size(c)||!isNum(field(c,out))) throw std::runtime_error("invalid promoted value");
            putSlot(field(a,i+1),integer(field(a,i+2)),field(c,out++));
        }
        if(out!=size(c)) throw std::runtime_error("invalid numeric loop outputs");
        return undef;
    }
    case Op::PushTarget: ctx->write(V(newTarget),*newTarget,a); return undef;
    case Op::PopTarget: { V target=*newTarget; *newTarget=undef; return target; }
    case Op::TypeError: throw GuestError(ErrorKind::Type,utf8(text(stringOf(a))));
    case Op::ReferenceError: throw GuestError(ErrorKind::Reference,utf8(text(stringOf(a))));
    case Op::ObjectWithProto: {
        V instance=object(Type::Object,0,size_t(integer(b)));
        field(instance,Proto)=a;
        return instance;
    }
    case Op::FunctionPrototype:
        // The generated worker captures the original prototype, even
        // when its function binding is later reassigned. Link that
        // private allocation site to the actual generator function.
        if(hasType(b,Type::Object)&&(c==prototype(Type::GeneratorFunction)||
                                    c==prototype(Type::AsyncGeneratorFunction)))
            ctx->write(b,field(b,Storage),a);
        if(c!=undef) {
            FunctionKind kind=c==prototype(Type::GeneratorFunction)?GeneratorFn:
                              c==prototype(Type::AsyncGeneratorFunction)?AsyncGeneratorFn:
                              c==prototype(Type::AsyncFunction)?AsyncFn:OrdinaryFn;
            field(a,Extra)|=fix(uint64_t(kind)<<functionKindShift);
        }
        if(b!=undef) define(a,U"prototype",b,Hidden|Permanent);
        if(c!=undef) setProto(a,c);
        return a;
    case Op::IteratorSymbol: return keyValue(iteratorKey);
    case Op::GeneratorPrototype: return prototype(Type::Generator);
    case Op::GeneratorFunctionPrototype: return prototype(Type::GeneratorFunction);
    case Op::AsyncGeneratorPrototype: return prototype(Type::AsyncGenerator);
    case Op::AsyncGeneratorFunctionPrototype: return prototype(Type::AsyncGeneratorFunction);
    case Op::AsyncFunctionPrototype: return prototype(Type::AsyncFunction);
    case Op::Generator: case Op::AsyncGenerator: {
        V gen=generator(integer(a),b,c,op==Op::AsyncGenerator);
        // A generator which cannot delegate has no delegate record.
        // Mark that fact for the guarded direct resume in Scheme.
        if(op==Op::Generator&&args.size()>=4&&d==yes) field(gen,Storage)=yes;
        return gen;
    }
    case Op::Yield: case Op::Await: case Op::Delegate: return yield(a,b,c,d==yes,p[4],op);
    case Op::Spawn: return spawn(a,b);
    case Op::PlannedClass: case Op::Class: {
        if(b!=undef) {
            define(a,U"prototype",b,Hidden|Permanent|ReadOnly);
            define(b,U"constructor",a,Hidden);
        }
        if(c!=undef&&c!=nil) setProto(a,c);
        V hint=callable(c)?allocationHint(c):undef;
        V count=(isFix(hint)?hint:fix(0))+d;
        if(op==Op::PlannedClass&&jsObject(b)) {
            // An own, immutable prototype is the only observable input
            // to allocating an ordinary base-class receiver.
            static_assert(SC_CLASS_PLAN_WORDS==5);
            V plan=ctx->allocate(SC_KIND_CLASS_PLAN,0,SC_CLASS_PLAN_WORDS);
            field(plan,0)=b;
            field(plan,1)=count;
            // Private compiler identity of the initializer. Instances of
            // a repeated class expression have distinct prototypes.
            field(plan,2)=args.size()>4?p[4]:no;
            field(plan,3)=a;
            ctx->write(a,field(a,Storage),plan);
        } else field(a,Storage)=count;
        return a;
    }
    case Op::ClassReceiver: {
        if(!is(a,SC_KIND_CLASS_PLAN)) return a;
        V receiver=object(Type::Object,0,lengthHint(b));
        field(receiver,Proto)=field(a,0);
        field(receiver,Extra)=field(a,3);
        return receiver;
    }
    case Op::SubclassPrototype: {
        if(a!=nil&&!constructible(a)) throw GuestError(ErrorKind::Type,"invalid superclass");
        Roots r(ctx);
        V &proto=r.keep(a==nil?nil:get(a,U"prototype"));
        if(proto!=nil&&!jsObject(proto)) throw GuestError(ErrorKind::Type,"invalid superclass prototype");
        V obj=object(Type::Object,0,4);
        field(obj,Proto)=proto;
        return obj;
    }
    case Op::ClassParent: return field(a,Proto);
    case Op::SuperName: return getSuperName(a,b,c);
    case Op::SuperGet: case Op::SuperPut: {
        if(nullish(a)) throw GuestError(ErrorKind::Type,"null super base");
        Key k=keyOf(b);
        if(op==Op::SuperGet) return read(a,k,c);
        if(!reflectSet(a,k,d,c)&&p[4]==yes)
            throw GuestError(ErrorKind::Type,"cannot set super property");
        return d;
    }
    case Op::SuperCall: return call(a,undef,args.subspan(2),b);
    case Op::SuperApply: return apply(a,undef,args.size()==4&&jsObject(d)?d:c,b);
    case Op::InitThis:
        if(b!=hole) throw GuestError(ErrorKind::Reference,"super already called");
        return a;
    case Op::DerivedResult: return a==undef?b:a;
    case Op::CheckDerived: return checkDerived(a);
    case Op::Receiver: {
        V hint=field(c,Storage);
        V receiver=object(Type::Object,0,isFix(hint)?lengthHint(hint):4);
        field(receiver,Proto)=jsObject(a)?a:b;
        field(receiver,Extra)=c;
        return receiver;
    }
    case Op::InstanceGuard: return *instanceGuard;
    case Op::Inherits: {
        V proto=getName(b,c);
        return boolean(inherits(a,proto));
    }
    case Op::EnumCache: return *enumCache;
    case Op::KeyVector: return keys(a,false,true);
    case Op::OwnKeyCount: return fix(length(keys(a)));
    case Op::DescriptorLayout: {
        Roots r(ctx);
        V &meta=r.keep(ctx->vector(4));
        field(meta,0)=shapes[dataDescriptorShape].tag;
        field(meta,1)=prototype(Type::Object);
        V obj=get(get(*global,U"Object"),U"getOwnPropertyDescriptor");
        ctx->write(meta,field(meta,2),obj);
        V reflect=get(get(*global,U"Reflect"),U"getOwnPropertyDescriptor");
        ctx->write(meta,field(meta,3),reflect);
        return meta;
    }
    case Op::LookupCache: return *lookupCache;
    case Op::MemberCache: return ctx->vector(3,no);
    case Op::GetMember: {
        if(hasType(a,Type::Object)&&isStr(b)) {
            int i=cachedProperty(a,b);
            if(i>=0&&!(shape(a).props[i].flags&Accessor)) {
                field(c,0)=field(a,ShapeId);
                ctx->write(c,field(c,1),b);
                field(c,2)=fix(i);
                return slot(a,i);
            }
        }
        return get(a,b);
    }
    case Op::AsyncIterOpen: case Op::AsyncIterStep: case Op::AsyncIterRead:
    case Op::AsyncIterClose: case Op::CheckIterResult:
        return asyncIteration(op,a,b);
    case Op::ResumePatterns: resumePatterns(a,b); return undef;
    case Op::SuspendedIterator: return openSuspended(a,b);
    case Op::SuspendedStep: return iteratorStep(a,true);
    case Op::SuspendedClose: closeSuspended(a,c,b==fix(2));return undef;
    case Op::IterationStack: return *iterationStack;
    case Op::OpenIterator: return openIterator(a,b==yes);
    case Op::IteratorStep: return iteratorStep(a);
    case Op::RegExpGuard:
        if(!regexpGuard) throw std::logic_error("missing regular expression guard");
        return *regexpGuard;
    case Op::RegExpSite: {
        if(!regexpConstructor) throw std::logic_error("missing regular expression constructor");
        V site=ctx->vector(2,no);
        field(site,0)=*regexpConstructor;
        return site;
    }
    case Op::NewRegExp: {
        // The template is private. Give each evaluation its own object
        // and lastIndex, including the evaluation that fills the cache.
        // Machine code compares a cached pattern as a flat string.
        bool cache=a==field(c,0)&&is(b,SC_KIND_STRING);
        V result=call(a,undef,args.subspan(1,1),a);
        if(!cache) return result;
        ctx->write(c,field(c,1),result);
        a=result;
        [[fallthrough]];
    }
    case Op::RegExpLiteral: {
        if(args.size()==2) return patterns().literal(*this,a,b);
        if(!hasType(a,Type::RegExp)||field(a,ShapeId)!=regexpShape)
            throw std::logic_error("invalid RegExp literal template");
        V rx=object(Type::RegExp,shapeIndex(regexpShape));
        field(rx,Storage)=field(a,Storage);
        field(rx,Payload)=field(a,Payload);
        field(rx,Length)=field(a,Length);
        field(rx,Extra)=field(a,Extra);
        field(rx,Fields)=fix(0);
        return rx;
    }
    case Op::StringGuard: return *stringGuard;
    case Op::OwnCallGuard: return *ownCallGuard;
    case Op::IntrinsicValue: {
        auto entry=intrinsicNames.find(text(a));
        if(entry==intrinsicNames.end()) throw std::logic_error("unknown compiler intrinsic: "+utf8(text(a)));
        return field(*intrinsicValues,entry->second);
    }
    case Op::ArrayGuard: return *arrayGuard;
    case Op::SourceSubstring: return originalText(a,integer(b),integer(c));
    case Op::Key: return makeSite(keyOf(a));
    case Op::PropertySites: {
        bool packed=is(b,SC_KIND_BYTEVECTOR);
        if(!is(a,SC_KIND_VECTOR)||!(packed||is(b,SC_KIND_VECTOR)))
            throw std::logic_error("invalid property site metadata");
        const size_t width=packed&&size(a)>256 ? 2:1;
        if(packed && (size(a)>65536||size(b)%width))
            throw std::logic_error("invalid packed property sites");
        size_t count=size(b)/width;
        // All entries are literal descriptors. Keep just integers here:
        // the GC may move the input vectors while creating the caches.
        struct Site {
            enum Kind { Named, Computed, Layout } kind;
            Key index;
        };
        std::vector<Site> entries;
        entries.reserve(size(a));
        for(size_t i=0;i<size(a);++i) {
            V descriptor=field(a,i);
            if(descriptor==no) entries.push_back({Site::Computed,0});
            else if(is(descriptor,SC_KIND_VECTOR)) {
                int id=0;
                for(size_t j=0;j<size(descriptor);++j) {
                    V name=field(descriptor,j);
                    if(!isStr(name)) throw std::logic_error("invalid literal shape key");
                    id=transition(id,key(text(name)),0);
                }
                entries.push_back({Site::Layout,Key(id)});
            } else entries.push_back({Site::Named,keyOf(descriptor)});
        }
        Roots roots(ctx);
        V& sites=roots.keep(ctx->vector(count,no));
        for(size_t i=0;i<count;++i) {
            size_t index;
            if(packed) {
                // Allocation may move a nonliteral bytevector. Reload
                // the base from its rooted slot on every iteration.
                auto *bytes=reinterpret_cast<const uint8_t*>(data(b))+i*width;
                index=bytes[0];
                if(width==2) index|=size_t(bytes[1])<<8;
            } else {
                V v=field(b,i);
                if(!isFix(v)) throw std::logic_error("invalid property site index");
                index=integer(v);
            }
            if(index>=entries.size()) throw std::logic_error("invalid property site index");
            auto site=entries[index];
            V value=site.kind==Site::Named ? makeSite(site.index) :
                    site.kind==Site::Layout ? shapes[site.index].tag : ctx->vector(3,no);
            ctx->write(sites,field(sites,i),value);
        }
        return sites;
    }
    case Op::UnitMap: return unitMap(args);
    case Op::TranslateUnits: return translateUnits(a,b,c,d);
    case Op::ConcatStrings: {
        size_t n=0;
        for(V v:args) {
            if(!isStr(v)) throw std::logic_error("non-string in concatenation");
            n+=size(v);
        }
        if(n>=ropeThreshold) {
            Roots roots(ctx);
            V& result=roots.keep(args[0]);
            for(size_t i=1;i<args.size();++i) result=concatenate(result,args[i]);
            return result;
        }
        V result=ctx->newString(n);
        auto dst=reinterpret_cast<char32_t *>(data(result));
        for(V v:args) dst=std::copy(text(v).begin(),text(v).end(),dst);
        return result;
    }
    case Op::PrefixPlan: {
        // Path keys, candidate triples, dispatch row, prototype and
        // final owner versions, then shape/index pairs and the
        // generation of the watched expressions.
        Roots roots(ctx);
        V &row=roots.keep(ctx->allocate(SC_KIND_BYTEVECTOR,128,1+128/sizeof(V)));
        V plan=ctx->vector(6+2*size(a),no);
        field(plan,0)=a;
        field(plan,1)=b;
        field(plan,2)=row;
        return plan;
    }
    case Op::RejectPrefixes: return patterns().reject(*this,a,b,c,integer(args[4])>>1,integer(args[4])&1);
    case Op::PathCache: {
        V plan=ctx->vector(3*args.size(),no);
        for(size_t i=0;i<args.size();++i) field(plan,i*3)=args[i];
        return plan;
    }
    case Op::ReadPath: {
        // a and b refer to rooted argument slots. An accessor can run
        // arbitrary code, collect, and reenter the very same path.
        for(size_t i=0;i<size(b);i+=3) {
            V site=field(b,i);
            if(i+3==size(b)) return getName(a,site);
            if(isObj(a)) {
                int index=locate(a,integer(field(site,0)));
                if(index>=0&&!(shape(a).props[index].flags&Accessor)) {
                    field(b,i+1)=field(a,ShapeId);
                    field(b,i+2)=fix(index);
                    a=slot(a,index);
                    continue;
                }
            }
            a=getName(a,site);
        }
        return a;
    }
    case Op::FieldCache: return fieldCache(args);
    case Op::OpenColumns: return openColumns(a);
    case Op::CommitColumns: return commitColumns(a);
    case Op::EnterLayout: return enterLayout(a,b);
    case Op::TryField:
    case Op::CheckStringMethod: {
        // Side-effect-free probes for speculative loops. A property
        // lookup invoking user code must occur only on the generic path.
        bool stringMethod=op==Op::CheckStringMethod;
        if(stringMethod?!isStr(a):!hasType(a,Type::Object)) return stringMethod?no:hole;
        V owner=stringMethod?prototype(Type::String):a;
        int i=locate(owner,integer(field(b,0)));
        if(i<0||(shape(owner).props[i].flags&Accessor)) return stringMethod?no:hole;
        if(stringMethod) {
            field(b,3)=hole;
            field(b,4)=field(owner,ShapeId);
            field(b,5)=fix(i);
            ctx->write(b,field(b,6),owner);
            return boolean(slot(owner,i)==c);
        }
        field(b,1)=field(owner,ShapeId);
        field(b,2)=fix(i);
        return slot(owner,i);
    }
    case Op::WarmMethod: {
        // For a stream of objects with the same layout and different
        // functions, store the dispatch information on each receiver.
        // Never observe an accessor twice, or watch a bound function.
        if(hasType(a,Type::Object)&&!watchedShape(field(a,ShapeId))&&
           field(a,Extra)==undef&&field(a,Storage)==undef) {
            Key key=integer(field(b,0));
            int i=locate(a,key);
            if(i>=0&&!(shape(a).props[i].flags&Accessor)) {
                V fn=slot(a,i);
                if(callable(fn)&&field(fn,Length)==c&&
                   (field(fn,Extra)==fix(0)||field(fn,Extra)==fix(NonConstructor))&&
                   is(field(fn,Payload),SC_KIND_CLOSURE)) {
                    field(a,ShapeId)|=watchBit;
                    field(a,Extra)=-fix(1+int64_t(key)*8+integer(c));
                    ctx->write(a,field(a,Storage),field(fn,Payload));
                }
            }
        }
        return getName(a,b);
    }
    case Op::GetName: return getName(a,b);
    case Op::ExecMember: {
        V fn=getName(a,c);
        return call(fn,a,args.subspan(1,1));
    }
    case Op::PutName: return putName(a,b,c,d==yes);
    case Op::Get: return get(a,b);
    case Op::Put: return put(a,b,c,d==yes);
    case Op::SpreadEval: case Op::TailSpread:
    case Op::SpreadArray: case Op::SpreadApply: case Op::SpreadConstruct:
        return spread(op,args);
    case Op::Apply: return apply(a,b,args.size()==4&&jsObject(d)?d:c);
    case Op::InstanceOf: return boolean(instanceOf(a,b));
    case Op::ObjectPrototype:
        // Realm intrinsics cannot be recovered by looking up mutable
        // global constructors. The zero-argument form asks for Object.
        return prototype(args.empty()?Type::Object:integer(a)==1?Type::Function:Type::Array);
    case Op::SetPrototype: return setProto(a,b);
    case Op::RecordLayout: return ctx->vector(2,no);
    case Op::CopyRecord: {
        // The first spread in a fresh literal can reuse a plain data
        // layout. Reuse the layout only, never the source's prototype,
        // hidden slots, identity, or backing storage.
        if(hasType(a,Type::Object)) {
            auto &s=shape(a);
            if(!s.state&&s.tag==field(a,ShapeId)&&s.props.size()<=256&&
               std::all_of(s.props.begin(),s.props.end(),[](auto &prop){return !prop.flags;})) {
                size_t n=s.props.size();
                field(b,0)=s.tag;
                field(b,1)=fix(n);
                V out=object(Type::Object,shapeIndex(s.tag));
                field(out,Proto)=c;
                for(size_t i=0;i<n;i++) field(out,Fields+i)=slot(a,i);
                return out;
            }
        }
        V out=object(Type::Object,0,4);
        field(out,Proto)=c;
        return copyDataProperties(out,a);
    }
    case Op::DefineName: {
        // A literal definition creates an own data property. An existing
        // plain slot with the same shape can be overwritten directly.
        Key key=integer(field(b,0));
        define(a,key,c);
        if(hasType(a,Type::Object)&&!watchedShape(field(a,ShapeId))) {
            int i=locate(a,key);
            if(i>=0&&!shape(a).props[i].flags) {
                field(b,1)=field(a,ShapeId);
                field(b,2)=fix(i);
            }
        }
        return c;
    }
    case Op::CopyDataProperties: return copyDataProperties(a,b);
    case Op::ObjectRest: {
        V out=object();
        return copyDataProperties(out,a,b);
    }
    case Op::PatternOpen: case Op::PatternNext: case Op::PatternSkip:
    case Op::PatternRest: case Op::PatternClose:
        return pattern(op,a);
    case Op::OwnKeys: return keys(a);
    case Op::HasOwn: { Key k=keyOf(b); return boolean(own(a,k)); }
    case Op::In: {
        // Check the RHS before ToPropertyKey. That conversion can run
        // user code and move the receiver. Reload it from the rooted
        // argument slot after conversion, before passing it by value.
        if(!jsObject(a)) throw GuestError(ErrorKind::Type,"right-hand side of in is not an object");
        if(is(b,SC_KIND_HOST_PRIVATE)) return boolean(privateSlot(a,b)!=undef);
        Key k=keyOf(b);
        return boolean(has(a,k));
    }
    case Op::Delete: {
        if(hasType(a,Type::Object)&&isStr(b)&&cachedProperty(a,b)<0) return yes;
        Key k=keyOf(b);
        return boolean(remove(a,k,c==yes));
    }
    case Op::ForOf: return iterateValues(a,b,c,undef,d==yes);
    case Op::IteratorToArray: return iterateValues(a,undef,undef,b,true);
    case Op::ForInCursor: return forInCursor(a);
    case Op::ForInKeys: return forInKeys(a);
    case Op::ForInNext: return forInNext(a,b,integer(c));
    case Op::StrictArguments: case Op::Arguments: case Op::ArrayFromVector: {
        if(!is(a,SC_KIND_VECTOR)) throw std::runtime_error("expected vector");
        Roots r(ctx);
        // Rest and arguments can coexist. Copy the rest from the incoming
        // vector before evaluating any default, without consulting user code.
        size_t start=op==Op::ArrayFromVector&&args.size()>1
            ? std::min(size_t(size(a)),size_t(integer(b))) : 0;
        auto entries=r.copy(data(a)+start,size(a)-start);
        if(op==Op::ArrayFromVector) return arrayOf(entries);
        V &obj=r.keep(arguments(entries));
        if(op==Op::StrictArguments)
            accessor(obj,key(U"callee"),*throwTypeError,*throwTypeError,Hidden|Permanent);
        return obj;
    }
    case Op::MapArgument:
        accessor(a,keyOf(b),c,d,Mapped);
        return a;
    case Op::Accessor: {
        Key k=keyOf(b);
        // A getter and setter declared separately in the same class
        // update different halves of a single property descriptor.
        if(args.size()==6&&(p[5]==yes||p[5]==hole)) {
            if(p[5]==yes) {
                nameMethod(c,k,U"get ");
                nameMethod(d,k,U"set ");
            }
            int i=shape(a).find(k);
            if(i>=0&&(shape(a).props[i].flags&Permanent))
                throw GuestError(ErrorKind::Type,"non-configurable accessor target");
            if(i>=0&&(shape(a).props[i].flags&Accessor)) {
                V pair=slot(a,i);
                if(c==undef) c=field(pair,0);
                if(d==undef) d=field(pair,1);
            }
        }
        accessor(a,k,c,d,integer(p[4]));
        return a;
    }
    case Op::Temporal: return hole;
    case Op::ConstWrite:
        if(b==hole) throw GuestError(ErrorKind::Reference,"lexical binding used before initialization");
        throw GuestError(ErrorKind::Type,"Assignment to constant variable.");
    case Op::CheckLet:
        if(a==hole) throw GuestError(ErrorKind::Reference,"lexical binding used before initialization");
        return a;
    case Op::IsNumber: return boolean(isNum(a));
    case Op::IsSymbol: return boolean(hasType(a,Type::Symbol));
    case Op::IsNaN: return boolean(std::isnan(numeric(a)));
    case Op::ToInt32: return fix(int32(numeric(a)));
    case Op::ToObject: return box(a);
    case Op::Floor: return ctx->number(std::floor(numeric(a)));
    case Op::Sqrt: return ctx->number(std::sqrt(numeric(a)));
    case Op::BigInt: return bigint(a);
    case Op::ToBigInt: return toBigInt(a);
    case Op::Increment: case Op::Decrement: {
        // ++ and -- add the unit of the operand's numeric type. This
        // is distinct from ordinary + 1, which rejects mixed BigInts.
        a=primitive(a);
        if(hasType(a,Type::BigInt))
            return bigint(integerOp(op==Op::Increment?Op::Add:Op::Sub,field(a,Payload),fix(1)));
        return ctx->number(numeric(a)+(op==Op::Increment?1:-1));
    }
    case Op::ToNumeric:
        a=primitive(a);
        return hasType(a,Type::BigInt)||isNum(a)?a:ctx->number(numeric(a));
    case Op::BitNot: case Op::Neg:
        a=primitive(a);
        if(hasType(a,Type::BigInt)) return bigint(integerOp(op,field(a,Payload)));
        return op==Op::Neg?ctx->number(-numeric(a)):fix(~int32(numeric(a)));
    case Op::ReserveAppend: {
        // A counted sequence of intrinsic pushes has no observable
        // intermediate length. Reserve storage without publishing it.
        if(!isArray(a)||field(a,ShapeId)!=0||!ordinaryIndices(a)||!isFix(b)||
           integer(b)<=0||uint64_t(integer(b))+length(a)>0x1000000||
           slot(prototype(Type::Array),integer(field(*arrayGuard,2)))!=c) return no;
        if(args.size()==4&&isFix(d)&&integer(d)>0&&integer(d)<=4&&integer(b)>=65536) {
            size_t capacity=length(a)+integer(b);
            size_t extra=capacity>size(field(a,Storage))?capacity+1:0;
            scheme_prepare_old(ctx,extra+integer(b)*(Fields+1+integer(d)));
        }
        return reserveArray(a,length(a)+integer(b));
    }
    case Op::PushOne: {
        V fn=get(a,U"push");
        return call(fn,a,args.subspan(1));
    }
    case Op::CharEqual: {
        V value=call(a,b,args.subspan(2,1));
        return boolean(strictEqual(value,args[4]));
    }
    case Op::TailCall: return call(a,b,args.subspan(2),undef,false,true);
    case Op::ExecCall:
    case Op::Call: return call(a,b,args.subspan(2));
    case Op::Initialize: return call(a,b,args.subspan(2),undef,true);
    case Op::Construct: return call(a,undef,args.subspan(1),a);
    case Op::Function: {
        if(!is(c,SC_KIND_VECTOR)||size(c)!=2||!isStr(field(c,0))) throw std::logic_error("invalid function metadata");
        V fn=function(a,int(integer(b)),String(text(field(c,0))),int(integer(d)));
        ctx->write(fn,field(fn,functionSource),c);
        return fn;
    }
    case Op::Array: {
        if(!isNum(a)) return arrayOf(args.first(1));
        double len=real(a);
        if(!(len>=0&&len<=UINT32_MAX&&std::floor(len)==len)) throw GuestError(ErrorKind::Range,"invalid array length");
        return holeyArray(size_t(len));
    }
    case Op::ArrayOf: return arrayOf(args);
    case Op::ResourceStart: case Op::ResourceUse: case Op::ResourceFail:
    case Op::ResourceStep: case Op::ResourcePending: case Op::ResourceFinish:
        return resources(op,a,b,c);
    case Op::TemplateObject:
        restrictObject(b,NonExtensible|Sealed|Frozen);
        define(a,U"raw",b,Hidden|Permanent|ReadOnly);
        return restrictObject(a,NonExtensible|Sealed|Frozen);
    case Op::Sort:
    case Op::SortBy:
        if(a==d) {
            V sorted=projectedSort(b,args[4],args[5],op==Op::SortBy);
            if(sorted!=no) return sorted;
        }
        return call(a,b,args.subspan(2,1));
    case Op::VisitGet: {
        Key k=keyOf(b);
        return has(a,k)?read(a,k):hole;
    }
    case Op::VisitStore:
        if(!arrayObject(a)||field(a,ShapeId)!=0||!isFix(b)||size_t(integer(b))>=length(a))
            throw std::logic_error("invalid private array result store");
        indexSet(a,integer(b),c);
        return c;
    case Op::ToPropertyKey: {
        if(is(a,SC_KIND_HOST_PRIVATE)) return a;
        V key=primitive(a,Hint::String);
        return hasType(key,Type::Symbol)?key:stringOf(key);
    }
    case Op::InferName: {
        // NamedEvaluation precedes the class body, including any
        // replacement or deletion of the initial name by static elements.
        V name=isStr(a)?a:functionName(*this,keyOf(a));
        define(b,U"name",name,Hidden|ReadOnly);
        return b;
    }
    case Op::MethodValue:
        nameMethod(b,keyOf(a));
        return b;
    case Op::ComputedObject: {
        if(!is(a,SC_KIND_VECTOR)||!is(b,SC_KIND_VECTOR)||size(a)!=size(b))
            throw std::runtime_error("invalid computed property vectors");
        Roots r(ctx);
        V &obj=r.keep(object(Type::Object,0,size(a)));
        for(size_t i=0;i<size(a);i++) {
            Key k=keyOf(field(b,i));
            define(obj,k,field(a,i));
        }
        return obj;
    }
    case Op::InitialShape: return initialShape(args);
    case Op::PrefixShape: return prefixShape(args);
    case Op::ProbeShape: return probeShape(a,b);
    case Op::Shape: {
        int id=0;
        for(V k:args) id=transition(id,keyOf(k),0);
        return shapes[id].tag;
    }
    case Op::FunctionShape: {
        // The fast function allocator encodes the primary realm.
        // Foreign functions need the realm tag supplied by function().
        if(!primary()) return no;
        int id=transition(0,key(U"length"),Hidden|ReadOnly);
        return shapes[transition(id,key(U"name"),Hidden|ReadOnly)].tag;
    }
    case Op::Object: {
        int id=shapeIndex(a);
        if(shapes.at(id).props.size()!=args.size()-1) throw std::runtime_error("object literal shape mismatch");
        V obj=object(Type::Object,id);
        std::copy(args.begin()+1,args.end(),data(obj)+Fields);
        return obj;
    }
    case Op::PrivateNames:
    case Op::PrivateName: {
        // The descriptor is immutable. Each evaluation of the class makes
        // a new private environment, even for the same syntactic class.
        const bool layout=op==Op::PrivateNames;
        Roots roots(ctx);
        V &env=roots.keep(layout ? ctx->vector(size(a)/2) : a);
        const size_t count=layout ? size(env) : 1;
        V token=undef;
        for(size_t i=0;i<count;++i) {
            token=ctx->allocate(SC_KIND_HOST_PRIVATE,0,SC_PRIVATE_WORDS);
            field(token,PrivateLabel)=layout ? field(a,i*2) : c;
            field(token,PrivateOwner)=layout ? b : d;
            field(token,PrivateStatic)=layout ? field(a,i*2+1) : p[4];
            field(token,PrivateFunction)=field(token,PrivateGetter)=field(token,PrivateSetter)=undef;
            field(token,PrivateEnvironment)=env;
            field(token,PrivateIndex)=layout ? fix(i) : b;
            ctx->write(env,field(env,layout ? i : integer(b)),token);
        }
        return layout ? env : token;
    }
    case Op::PrivateMethod: {
        size_t which=integer(c);
        if(!is(a,SC_KIND_HOST_PRIVATE)||which<PrivateFunction||which>PrivateSetter)
            throw std::logic_error("invalid private method definition");
        if(args.size()==3)
            nameMethod(b,keyOf(field(a,PrivateLabel)),
                which==PrivateGetter?U"get ":which==PrivateSetter?U"set ":U"");
        ctx->write(a,field(a,which),b);
        return undef;
    }
    case Op::PrivateDefaults:
        addPrivateDefaults(a,b,integer(c),integer(d));
        return undef;
    case Op::PrivateAdd:
        addPrivate(a,b,undef);
        return undef;
    case Op::ClassField: {
        bool hidden=is(b,SC_KIND_HOST_PRIVATE);
        if(hidden&&d!=yes) {
            addPrivate(a,b,c);
            return undef;
        }
        Key k=keyOf(hidden?field(b,PrivateLabel):b);
        if(d==yes) {
            int i=locate(c,key(U"name"));
            if(i<0||(shape(c).props[i].flags==(Hidden|ReadOnly)&&isStr(slot(c,i)))) {
                V label=functionName(*this,k);
                define(c,U"name",label,Hidden|ReadOnly);
            }
        }
        if(hidden) {
            addPrivate(a,b,c);
            return undef;
        }
        // DefineField uses CreateDataPropertyOrThrow. In particular it
        // bypasses inherited setters and honors proxy defineProperty.
        if(hasType(a,Type::Object)&&!shape(a).state&&locate(a,k)<0) {
            define(a,k,c);
        } else {
            Roots r(ctx);
            Slots desc=r.slots(DescriptorSize,hole);
            desc[Value]=c;
            desc[Writable]=desc[Enumerable]=desc[Configurable]=yes;
            applyDescriptor(*this,a,k,desc);
        }
        return undef;
    }
    case Op::Property: {
        Key k=keyOf(b);
        if(args.size()>4&&(p[4]==yes||p[4]==hole)) {
            if(p[4]==yes) nameMethod(c,k);
            // Method definitions always request configurable: true.
            int i=locate(a,k);
            if(i>=0&&(shape(a).props[i].flags&Permanent))
                throw GuestError(ErrorKind::Type,"non-configurable method target");
        }
        define(a,k,c,integer(d));
        return c;
    }
    case Op::Length: return read(a,key(U"length"));
    case Op::IsArray: return boolean(arrayObject(a));
    case Op::ProxyArray: return boolean(arrayBrand(a));
    case Op::IsFunction: return boolean(callable(a));
    case Op::IsObject: return boolean(jsObject(a));
    case Op::Truthy: return boolean(truthy(a));
    case Op::Typeof:
        return ascii(isNum(a)?"number":isStr(a)?"string":a==undef?"undefined":
                     (a==yes||a==no)?"boolean":callable(a)?"function":
                     hasType(a,Type::Symbol)?"symbol":hasType(a,Type::BigInt)?"bigint":"object");
    case Op::ToString: return stringOf(a);
    case Op::StringOperand: return stringOf(primitive(a,Hint::Default));
    case Op::ToNumber: return isNum(a)?a:ctx->number(numeric(a));
    case Op::StrictEqual: return boolean(strictEqual(a,b));
    case Op::Equal: return boolean(equal(a,b));
    case Op::Add: return add(a,b);
    case Op::Clock:
        return fix(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    case Op::ParseInt: {
        Roots r(ctx);
        V &str=r.keep(stringOf(a));
        int base=b==undef?0:int32(numeric(b));
        return ctx->number(parseInteger(text(str),base));
    }
    case Op::Exit:
        if(workerBoundary) throw WorkerExit{int(numeric(a))};
        std::exit(int(numeric(a)));
    default: break;
    }
    if(jsObject(a)) a=primitive(a);
    // Arithmetic finishes ToNumeric on the left before invoking
    // ToPrimitive on the right. Comparisons convert both primitives
    // first, as they may need lexicographic string comparison.
    bool compare=op==Op::Less||op==Op::Greater||op==Op::LessEq||op==Op::GreaterEq||
                 op==Op::LessEqNan||op==Op::GreaterEqNan;
    if(!compare&&hasType(a,Type::Symbol))
        throw GuestError(ErrorKind::Type,"cannot convert symbol to number");
    if(jsObject(b)) b=primitive(b);
    if(hasType(a,Type::BigInt)||hasType(b,Type::BigInt)) return bigintBinary(op,a,b);
    if(isStr(a)&&isStr(b)) {
        if(op==Op::Less) return boolean(text(a)<text(b));
        if(op==Op::LessEq) return boolean(text(a)<=text(b));
        if(op==Op::Greater) return boolean(text(a)>text(b));
        if(op==Op::GreaterEq) return boolean(text(a)>=text(b));
    }
    double x=numeric(a), y=numeric(b);
    switch(op) {
    case Op::Sub: return ctx->number(x-y);
    case Op::Mul: return ctx->number(x*y);
    case Op::Div: return ctx->number(x/y);
    case Op::LessEqNan: return boolean(std::isnan(x)||x<=y);
    case Op::GreaterEqNan: return boolean(std::isnan(x)||x>=y);
    case Op::Or: return fix(int32(x)|int32(y));
    case Op::And: return fix(int32(x)&int32(y));
    case Op::Xor: return fix(int32(x)^int32(y));
    case Op::Shl: return fix(int32_t(uint32_t(int32(x))<<(int32(y)&31)));
    case Op::Shr: return fix(int32(x)>>(int32(y)&31));
    case Op::LShr: return fix(uint32_t(int32(x))>>(int32(y)&31));
    case Op::Pow: return ctx->number(exponentiate(x,y));
    case Op::Mod: return ctx->number(std::fmod(x,y));
    case Op::Less: return boolean(x<y);
    case Op::LessEq: return boolean(x<=y);
    case Op::Greater: return boolean(x>y);
    case Op::GreaterEq: return boolean(x>=y);
    default: throw std::runtime_error("unknown JavaScript operation");
    }
}

#define OP(name) extern "C" V scheme_js_op_##name(VM &vm, Slots args) { return vm.perform<Op::name>(args); }
#include "ops.def"
#undef OP

V VM::dispatch(Op op,Slots args) {
    size_t index=static_cast<size_t>(op);
    if(index>=std::size(scheme_js_ops_v1)) throw std::logic_error("invalid JavaScript operation");
    auto fn=scheme_js_ops_v1[index];
    if(!fn) throw std::logic_error("missing JavaScript operation");
    return fn(*this,args);
}

// Returning a signal to the dispatch frame allows native roots and
// resources to unwind before jumping back over the Scheme frames. C++
// exceptions are only necessary when a signal crosses a native callback.
static Signal control(VM &vm,Op op,V a,V b,V c) {
    Roots r(vm.ctx);
    if(op==Op::Block) {
        V &tag=r.keep(fix(++vm.nextBlock));
        Signal result=handled(vm.ctx,a,{&tag,1});
        if(result.target==tag) result.target=no;
        return result;
    }
    V &handler=r.keep(b), &cleanup=r.keep(c), &value=r.keep(undef);
    Signal result=handled(vm.ctx,a,{});
    if(result.target==fix(0)&&handler!=no) {
        value=result.value;
        result=handled(vm.ctx,handler,{&value,1});
    }
    if(cleanup!=no) {
        value=result.value;
        Signal final=handled(vm.ctx,cleanup,{});
        if(final.target!=no) return final;
        result.value=value;
    }
    return result;
}
[[noreturn]] static void transfer(VM &vm,Signal jump) {
    if(!boundary) throw jump;
    pendingSignal=vm.closeTo(boundary->depth,jump);
    _longjmp(boundary->registers,1);
}

// The callee was captured before argument evaluation. Use its actual
// native id, never the method spelling or a remembered callee address.
static V hostTry(Context *ctx,int64_t code,V fn,V self,V a,V b,V needed,V strings) noexcept {
    VM *vm=current;
    int n=code&7;
    if(!vm||vm->ctx!=ctx) return retryCall;
    if(Op(code>>3)==Op::ExecMember||Op(code>>3)==Op::ExecCall) {
        if(!links().patterns) return retryCall;
        bool saved=Op(code>>3)==Op::ExecCall;
        if(saved&&fn!=field(*vm->regexpGuard,4)) return retryCall;
        try {return patterns().probe(*vm,saved?self:fn,saved?a:self,integer(needed),integer(strings));}
        catch(const std::exception &) {return retryCall;}
    }
    if(Op(code>>3)!=Op::Call||n<2||n>4||
       !callable(fn)||field(fn,Extra)!=fix(0)||!isFix(field(fn,Payload))) return retryCall;
    size_t id=integer(field(fn,Payload));
    if(id>=vm->probes.size()||!vm->probes[id]||
       (!vm->agent.children.empty()&&vm->agent.owners[id]!=vm)) return retryCall;
    try {
        return vm->probes[id](*vm,self,n>2?a:undef,n>3?b:undef);
    } catch(const std::exception &) {
        // A matcher may report an error. Reproduce it in the rooted
        // dispatcher, where a JS exception can safely be constructed.
        return retryCall;
    }
}

// A large argument list travels in an ordinary Scheme vector. Copy it onto
// the traced stack before dispatch so no interior pointer survives a GC.
V host(Context *ctx,int64_t code,V a,V b,V c,V d,V e,V f) {
    if(ctx->interrupted()) interrupt(ctx);
    // A VM thread owns one agent and one primary realm. Additional
    // realms on that same thread enter through invokeWorker().
    static thread_local Agent agent;
    static thread_local VM primary(ctx,agent);
    if(!current) {
        current=&primary;
        nativeBase=reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
        setStackBudget(workerBoundary?workerBudget:nativeBudget);
        auto& stop=ctx->ptr<SC_CTX_STACK_LIMIT>();
        stop=std::min(stop,ctx->top()+rootBudget);
    }
    if(reinterpret_cast<uintptr_t>(__builtin_frame_address(0))<nativeLimit ||
       ctx->top()+128>=ctx->ptr<SC_CTX_STACK_LIMIT>()) overflow(ctx);
    VM &vm=*current;
    static const bool trace=std::getenv("SCHEME_JS_TRACE");
    if(trace) {
        static const char *const operations[]={
#define OP(x) #x,
#include "ops.def"
#undef OP
        };
        std::cerr<<operations[code>>3];
        if((code&7)>0&&isStr(a)) std::cerr<<" "<<utf8(text(a).substr(0,80));
        if((code&7)>1&&isStr(b)) std::cerr<<" "<<utf8(text(b).substr(0,80));
        if(Op(code>>3)==Op::GetName||Op(code>>3)==Op::PutName)
            std::cerr<<" ."<<utf8(vm.names[integer(field(b,0))]);
        if(callable(a)) {
            int i=vm.shape(a).find(vm.key(U"name"));
            if(i>=0 && isStr(vm.slot(a,i))) std::cerr<<" "<<utf8(text(vm.slot(a,i)));
        }
        std::cerr<<"\n";
    }
    bool terminating=false;
    try {
        const Op operation=Op(code>>3);
        // These operations root their arguments internally before an
        // allocation. Do not set up a second six-slot frame for them.
        switch(operation) {
        case Op::OpenIterator: return vm.openIterator(a,b==yes);
        case Op::IteratorStep: return vm.iteratorStep(a);
        case Op::ForOf: return vm.iterateValues(a,b,c,undef,d==yes);
        case Op::IteratorToArray: return vm.iterateValues(a,undef,undef,b,true);
        case Op::CloseIterations: {
            if(!isFix(b)||integer(b)<1||b>iterationDepth())
                throw std::logic_error("invalid lexical iterator exit");
            Signal result=vm.closeTo(iterationDepth()-b,{no,a});
            if(result.target!=no) transfer(vm,result);
            return result.value;
        }
        case Op::Attempt: {
            Signal result=handled(ctx,a,{});
            if(result.target==no) return result.value;
            if(result.target!=fix(0)) transfer(vm,result);
            Roots roots(ctx);
            V &value=roots.keep(result.value);
            V thrown=ctx->allocate(SC_KIND_HOST_EXCEPTION,0,2);
            field(thrown,0)=value;
            return thrown;
        }
        case Op::Escape: transfer(vm,{a,b});
        case Op::Throw: transfer(vm,{fix(0),a});
        case Op::Block: case Op::Protect: {
            Signal result=control(vm,operation,a,b,c);
            if(result.target!=no) transfer(vm,result);
            return result.value;
        }
        case Op::EnterLayout: return vm.enterLayout(a,b);
        case Op::GetName: return vm.getName(a,b);
        case Op::PutName: return vm.putName(a,b,c,d==yes);
        case Op::Get: return vm.get(a,b);
        case Op::Put: return vm.put(a,b,c,d==yes);
        case Op::TranslateUnits: return vm.translateUnits(a,b,c,d);
        case Op::Add: return vm.add(a,b);
        case Op::In:
            if(isStr(b)&&hasType(a,Type::Object)) {
                if(vm.cachedProperty(a,b)>=0) return yes;
                if(vm.cacheMissing(a,b)) return no;
            }
            break;
        case Op::HasOwn:
            if(isStr(b)&&hasType(a,Type::Object)) return boolean(vm.cachedProperty(a,b)>=0);
            break;
        case Op::OwnKeys: return vm.keys(a);
        case Op::StrictEqual: return boolean(vm.strictEqual(a,b));
        case Op::Equal: return boolean(vm.equal(a,b));
        case Op::InstanceOf: return boolean(vm.instanceOf(a,b));
        case Op::ToNumber: return isNum(a)?a:ctx->number(vm.numeric(a));
        case Op::ToString: return vm.stringOf(a);
        case Op::ExecCall:
        case Op::Call:
            if(vm.primary()&&(code&7)!=7&&callable(a)&&(field(a,Extra)==fix(0)||field(a,Extra)==fix(NonConstructor))&&
               is(field(a,Payload),SC_KIND_CLOSURE)&&length(a)<=4) {
                // Adapt an ordinary fixed-arity call directly into the ABI
                // registers. invoke installs the Scheme frame before a GC.
                size_t n=(code&7)-2;
                V argv[]={b,n>0?c:undef,n>1?d:undef,n>2?e:undef,n>3?f:undef};
                return invoke(ctx,field(a,Payload),{argv,length(a)+1});
            }
            if((code&7)!=7&&callable(a)&&isFix(field(a,Payload))) {
                V id=field(a,Payload);
                size_t n=(code&7)-2;
                if(n==1&&(id==vm.execId||id==vm.testId)&&isStr(c)) {
                    V result=patterns().call(vm,id,b,c);
                    if(result!=hole) return result;
                }
                // Wrapped calls also need the original receiver. Defer
                // to call() to assemble its target and receiver together.
                if(field(a,Extra)==fix(Wrapped)||
                   (!agent.children.empty()&&agent.owners[integer(id)]!=&vm)) break;
                Native native=vm.natives[integer(id)];
                Roots roots(ctx);
                V *frame=ctx->reserve(n+1);
                frame[0]=field(a,Extra)==fix(Captured)?field(a,Storage):b;
                if(n>0) frame[1]=c;
                if(n>1) frame[2]=d;
                if(n>2) frame[3]=e;
                if(n>3) frame[4]=f;
                return native(vm,frame[0],{frame+1,n},false);
            }
            break;
        default: break;
        }
        Roots roots(ctx);
        V values[]={a,b,c,d,e,f};
        size_t n=code&7;
        if(n==7) {
            if(!is(a,SC_KIND_VECTOR)) throw std::runtime_error("expected argument vector");
            return vm.dispatch(operation,roots.copy(data(a),size(a)));
        }
        return vm.dispatch(operation,roots.copy(values,6).first(n));
    } catch(WorkerExit exit) {
        terminating=true;
        workerStatus=exit.status;
    } catch(const StackOverflow&) {
        pendingSignal=overflowSignal(ctx);
    } catch(Signal jump) {
        jump=vm.closeTo(boundary?boundary->depth:fix(0),jump);
        if(!boundary) {
            if(jump.target!=0) std::cerr<<"JavaScript: invalid nonlocal exit\n";
            else {
                try { std::cerr<<"Uncaught "<<utf8(text(vm.stringOf(jump.value)))<<"\n"; }
                catch(...) { std::cerr<<"JavaScript: uncaught exception\n"; }
            }
            terminating=true;
            workerStatus=1;
        }
        pendingSignal=jump;
    } catch(const GuestError &err) {
        V object=vm.error(err);
        pendingSignal=vm.closeTo(boundary?boundary->depth:fix(0),{fix(0),object});
        if(!boundary) {
            std::cerr<<"Uncaught "<<utf8(text(vm.stringOf(object)))<<"\n";
            terminating=true;
            workerStatus=1;
        }
    } catch(const std::exception &err) {
        std::cerr<<"JavaScript: "<<err.what()<<" (operation "<<(code>>3)<<")\n";
        terminating=true;
        workerStatus=1;
    }
    // All temporary roots and native objects have unwound at this point.
    if(terminating) leaveWorker(workerStatus);
    _longjmp(boundary->registers,1);
}
}

extern "C" void scheme_js_install_vm() {
    sc::scheme_install_host(js::host);
    sc::scheme_install_host_try(js::hostTry);
    sc::scheme_install_host_overflow(js::overflow);
}
