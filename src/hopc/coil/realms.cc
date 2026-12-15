#include "links.hh"

namespace js {
size_t VM::registerNative(Native fn) {
    size_t id=natives.size();
    natives.push_back(fn);
    agent.owners.push_back(this);
    return id;
}

// Prototype mutation can be performed by a built-in of a different
// realm. The guard belongs to the prototype, not the code doing the write.
void VM::invalidatePrototype(V x) {
    auto invalidate=[&](VM &vm) {
        if(vm.arrayGuard&&(x==vm.prototype(Type::Array)||x==vm.prototype(Type::Object)))
            field(*vm.arrayGuard,1)=no;
        if(vm.ownCallGuard&&(x==field(*vm.ownCallGuard,1)||x==vm.prototype(Type::Function)))
            field(*vm.ownCallGuard,0)=no;
        if(vm.stringGuard&&x==vm.prototype(Type::String)) field(*vm.stringGuard,0)=no;
        if(vm.regexpAccessorsIntact&&x==vm.prototype(Type::RegExp))
            vm.regexpAccessorsIntact=false;
    };
    invalidate(*agent.primary);
    for(auto &realm:agent.children) invalidate(*realm);
}

VM &VM::newRealm() {
    auto next=std::make_unique<VM>(ctx,agent);
    next->realmId=agent.children.size()+1;
    next->allowStringCode=allowStringCode;
    V argv=ctx->vector(0);
    next->init(argv,*integerProcedure);
    agent.children.push_back(std::move(next));
    return *agent.children.back();
}

// ShadowRealm values cross a realm boundary only as primitives or fresh,
// nonconstructible wrappers. Nothing from the thrown object (even a
// message or name getter) is observed while copying an abrupt completion.
namespace {
[[noreturn]] void shadowError(VM &caller) {
    throw Signal{fix(0),caller.error(ErrorKind::Type,undef)};
}

V wrappedCall(VM &caller,V &target,Slots incoming,bool) {
    VM &dest=caller.functionRealm(target);
    Roots roots(caller.ctx);
    auto args=roots.slots(incoming.size()-1);
    V &receiver=roots.keep(undef), &result=roots.keep(undef), &reason=roots.keep(undef);
    if(!caller.attempt(reason,[&]{
        for(size_t i=0;i<args.size();++i) args[i]=dest.wrappedValue(incoming[i+1]);
        receiver=dest.wrappedValue(incoming[0]);
        result=dest.call(target,receiver,args);
    })) shadowError(caller);
    return caller.wrappedValue(result);
}

VM &shadowContext(VM &vm,V self) {
    if(!hasType(self,Type::ShadowRealm))
        throw GuestError(ErrorKind::Type,"invalid ShadowRealm receiver");
    return *vm.agent.children.at(integer(field(self,Payload))-1);
}

V evaluateShadow(VM &caller,V &self,Slots args,bool) {
    VM &dest=shadowContext(caller,self);
    V source=at(args);
    if(!isStr(source)) throw GuestError(ErrorKind::Type,"expected source text");
    if(!dest.allowStringCode)
        throw GuestError(ErrorKind::Eval,"code generation from strings is disabled");
    // Indirect eval and ShadowRealm evaluation both have a fresh
    // lexical environment and a global var environment in sloppy code.
    // A parse failure is a SyntaxError, even when evaluation of a
    // syntactically valid script would throw a different exception.
    V result;
    ProtectedCall protect;
    try { result=dest.runSource(U"indirect",U"",text(source)); }
    catch(const GuestError &err) {
        if(err.kind==ErrorKind::Syntax) throw;
        shadowError(caller);
    } catch(Signal e) {
        if(e.target!=fix(0)) throw;
        shadowError(caller);
    }
    return caller.wrappedValue(result);
}

void deliverExport(VM &vm,V &env,V &ns,bool failed) {
    Roots roots(vm.ctx);
    V &reason=roots.keep(undef), &result=roots.keep(undef);
    bool valid=!failed&&vm.attempt(reason,[&]{
        Key name=vm.keyOf(field(env,1));
        if(!vm.own(ns,name)) throw GuestError(ErrorKind::Type,"missing export");
        result=vm.wrappedValue(vm.read(ns,name));
    });
    if(valid) vm.fulfill(field(env,0),result);
    else {
        reason=vm.error(ErrorKind::Type,undef);
        vm.reject(field(env,0),reason);
    }
}

V importShadow(VM &vm,V &self,Slots args,bool) {
    VM &dest=shadowContext(vm,self);
    Roots roots(vm.ctx);
    auto request=roots.slots(3);
    request[0]=fix(0);
    request[1]=vm.stringOf(at(args));
    if(!isStr(at(args,1))) throw GuestError(ErrorKind::Type,"expected an export name");
    V &env=roots.keep(vm.ctx->vector(2));
    field(env,1)=args[1];
    V promise=vm.pendingPromise();
    vm.ctx->write(env,field(env,0),promise);
    V inner=moduleLinks().operation(dest,Op::DynamicImport,request);
    vm.observePromise(inner,env,deliverExport);
    return field(env,0);
}
}

V VM::wrappedValue(V value) {
    if(!jsObject(value)) return value;
    if(!callable(value)) shadowError(*this);
    Roots roots(ctx);
    V &target=roots.keep(value), &reason=roots.keep(undef), &fn=roots.keep(undef);
    if(!attempt(reason,[&]{
        // Length is copied only when own. Name is an ordinary Get.
        V len=own(target,key(U"length"))?get(target,U"length"):undef;
        double arity=isNum(len)?std::max(0.,integral(real(len))):0.;
        V &name=roots.keep(get(target,U"name"));
        if(!isStr(name)) name=ascii("");
        fn=capture(wrappedCall,target,0);
        field(fn,Extra)=fix(Wrapped);
        V visible=ctx->number(arity);
        define(fn,U"length",visible,Hidden|ReadOnly);
        define(fn,U"name",name,Hidden|ReadOnly);
    })) shadowError(*this);
    return fn;
}

void VM::installShadowRealm() {
    V ctor=constructor(Type::ShadowRealm,U"ShadowRealm",[](VM &vm,V &target,Slots,bool construct) {
        if(!construct) throw GuestError(ErrorKind::Type,"ShadowRealm requires new");
        Roots roots(vm.ctx);
        V &proto=roots.keep(vm.constructorPrototype(target,Type::ShadowRealm));
        VM &realm=vm.newRealm();
        V instance=vm.object(Type::ShadowRealm);
        field(instance,Proto)=proto;
        field(instance,Payload)=fix(realm.realmId);
        return instance;
    },0);
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    V &proto=*protos[size_t(Type::ShadowRealm)];
    method(proto,U"evaluate",evaluateShadow,1);
    method(proto,U"importValue",importShadow,2);
    V tag=ascii("ShadowRealm");
    define(proto,tagKey,tag,Hidden|ReadOnly);
}

}

namespace js {
extern "C" void scheme_js_shadow(VM &vm) { vm.installShadowRealm(); }
}
