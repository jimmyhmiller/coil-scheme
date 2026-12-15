#include "js.hh"

namespace js {
namespace {
[[noreturn]] void invalid(const char *reason) {
    throw GuestError(ErrorKind::Type,reason);
}

// The trap lookup itself can run arbitrary code, including revocation.
// Keep both original internal slots live for the whole operation. Check
// invariants against the target's state *after* invoking the trap.
struct Trap {
    VM &vm;
    Roots roots;
    V &target;
    V &handler;
    V &method;

    Trap(VM &vm,V proxy,Text name)
      : vm(vm),roots(vm.ctx),target(roots.keep(field(proxy,Payload))),
        handler(roots.keep(field(proxy,Storage))),method(roots.keep(undef)) {
        if(handler==nil) invalid("operation on a revoked proxy");
        method=vm.get(handler,name);
        if(!nullish(method)&&!callable(method)) invalid("proxy trap is not callable");
    }
    explicit operator bool() const { return !nullish(method); }

    // Only the arguments actually present are passed to the trap.
    V invoke(std::initializer_list<V> rest={}) {
        Slots params=roots.slots(1+rest.size());
        params[0]=target;
        std::copy(rest.begin(),rest.end(),params.begin()+1);
        return vm.call(method,handler,params);
    }
    void checkAbsent(Key k) {
        unsigned flags;
        if(vm.own(target,k,&flags)&&((flags&Permanent)||!vm.extensible(target)))
            invalid("proxy cannot hide this property");
    }
};

void complete(Slots d) {
    auto fill=[&](DescriptorSlot i,V value) {if(d[i]==hole) d[i]=value;};
    if(d[Getter]!=hole||d[Setter]!=hole) {
        fill(Getter,undef);
        fill(Setter,undef);
    } else {
        fill(Value,undef);
        fill(Writable,no);
    }
    fill(Enumerable,no);
    fill(Configurable,no);
}

// IsCompatiblePropertyDescriptor plus the proxy-specific restrictions
// on reporting a change to configurable or writable without making it.
void checkDescriptor(VM &vm,Slots d,Slots old,bool exists,bool extensible) {
    if(!exists&&!extensible) invalid("proxy reported a new property on a non-extensible object");
    if(!exists||old[Configurable]==yes) {
        if(d[Configurable]==no) invalid("proxy getOwnPropertyDescriptor or defineProperty trap reported a new non-configurable property");
        return;
    }
    if(d[Configurable]==yes||(d[Enumerable]!=hole&&d[Enumerable]!=old[Enumerable]))
        invalid("proxy changed non-configurable attributes");
    if(old[Getter]!=hole) {
        if(d[Value]!=hole||d[Writable]!=hole||
           (d[Getter]!=hole&&d[Getter]!=old[Getter])||(d[Setter]!=hole&&d[Setter]!=old[Setter]))
            invalid("proxy changed a non-configurable accessor");
    } else {
        if(d[Getter]!=hole||d[Setter]!=hole) invalid("proxy changed property kind");
        if(old[Writable]==no) {
            if(d[Writable]==yes||(d[Value]!=hole&&!sameValue(vm,d[Value],old[Value])))
                invalid("proxy changed a non-writable property");
        } else if(d[Writable]==no) invalid("proxy reported a writable property as read-only");
    }
}

V revoke(VM &,V &cell,Slots,bool) {
    V proxy=field(cell,0);
    if(proxy!=nil) {
        field(cell,0)=nil;
        field(proxy,Payload)=field(proxy,Storage)=nil;
    }
    return undef;
}
}

void VM::installProxy() {
    Roots r(ctx);
    V &ctor=r.keep(builtin(U"Proxy",[](VM &vm,V &,Slots args,bool construct){
        if(!construct) invalid("Proxy requires new");
        return vm.makeProxy(at(args),at(args,1));
    },2));
    // Proxy has a [[Construct]] operation but no own prototype property.
    field(ctor,Extra)=fix(NativeConstructor);
    proxyConstructorId=field(ctor,Payload);
    define(*global,U"Proxy",ctor,Hidden);
    method(ctor,U"revocable",[](VM &vm,V &,Slots args,bool){
        Roots r(vm.ctx);
        V &proxy=r.keep(vm.makeProxy(at(args),at(args,1)));
        V cell=vm.ctx->vector(1);
        field(cell,0)=proxy;
        V &cancel=r.keep(vm.capture(revoke,cell,0));
        V &result=r.keep(vm.object(Type::Object,0,2));
        vm.define(result,U"proxy",proxy);
        vm.define(result,U"revoke",cancel);
        return result;
    },2);
}

V VM::makeProxy(V target,V handler) {
    if(!jsObject(target)||!jsObject(handler)) invalid("proxy requires an object target and handler");
    Roots r(ctx);
    V &obj=r.keep(target), &traps=r.keep(handler);
    if(!proxyShape) {
        // A proxy may occur anywhere in a prototype chain. Its unique
        // shape never participates in ordinary property caches. Switch
        // universal absence assumptions to exact chain guards as well.
        if(fix(shapes.size())>=specialArrayBit) throw std::overflow_error("too many object shapes");
        proxyShape=int(shapes.size());
        shapes.emplace_back().tag=fix(proxyShape)|specialArrayBit;
        for(auto &[key,guard]:writeGuards) blockAddition(key);
        field(*instanceGuard,0)=no;
        spreadableChanged=true;
    }
    V proxy=object(callable(obj)?Type::CallableProxy:Type::Proxy,proxyShape);
    field(proxy,Proto)=nil;
    field(proxy,Payload)=obj;
    field(proxy,Storage)=traps;
    // IsConstructor and IsCallable do not change when a proxy is revoked.
    field(proxy,Extra)=boolean(constructible(obj));
    return proxy;
}
bool arrayBrand(V x) {
    while(isProxy(x)) {
        x=field(x,Payload);
        if(x==nil) invalid("cannot test array brand of a revoked proxy");
    }
    return arrayObject(x);
}

// GetFunctionRealm follows bound functions and proxies, observing
// revocation only when a fallback intrinsic is actually needed.
VM &VM::functionRealm(V current) {
    while(callable(current)) {
        if(isProxy(current)) {
            current=field(current,Payload);
            if(current==nil) invalid("cannot get the realm of a revoked proxy");
        } else if(field(current,Extra)==fix(Bound)) {
            current=field(current,Payload);
        } else {
            V body=field(current,Payload);
            if(isFix(body)) return *agent.owners[integer(body)];
            if(is(body,SC_KIND_CLOSURE)) {
                size_t id=(integer(field(current,Extra))>>OptionalShift)&functionRealmMask;
                if(id) return *agent.children.at(id-1);
            }
            return *agent.primary;
        }
    }
    return *this;
}
V VM::constructorPrototype(V &target,Type fallback,size_t variant) {
    V proto=get(target,U"prototype");
    if(jsObject(proto)) return proto;
    VM &realm=functionRealm(target);
    if(fallback==Type::Error) return *realm.errors[variant];
    if(fallback==Type::TypedArray) return *realm.typedPrototypes[variant];
    return realm.prototype(fallback);
}

V VM::proxyCall(V fn,V receiver,Slots args,V newConstructor) {
    bool construct=newConstructor!=undef;
    if(construct&&!constructible(fn)) invalid("proxy target is not a constructor");
    Roots r(ctx);
    V &self=r.keep(receiver), &target=r.keep(newConstructor);
    // Some internal callers use an unrooted local argument until call
    // entry. A trap lookup can move it before we build the arguments array.
    Slots values=r.copy(args.data(),args.size());
    Trap trap(*this,fn,construct?U"construct":U"apply");
    if(!trap) return call(trap.target,self,values,target);
    V list=arrayOf(values);
    if(!construct) return trap.invoke({self,list});
    V result=trap.invoke({list,target});
    if(!jsObject(result)) invalid("proxy construct must return an object");
    return result;
}

V VM::proxyRead(V obj,Key k,V receiver) {
    Roots r(ctx);
    V &self=r.keep(receiver);
    Trap trap(*this,obj,U"get");
    if(!trap) return read(trap.target,k,self);
    V name=keyValue(k);
    V &result=r.keep(trap.invoke({name,self}));
    Slots d=r.slots(DescriptorSize);
    if(ownDescriptor(*this,trap.target,k,d)&&d[Configurable]==no) {
        if(d[Writable]==no&&!sameValue(*this,d[Value],result))
            invalid("proxy returned a different value for a frozen property");
        if(d[Getter]==undef&&result!=undef) invalid("proxy returned a value for a missing getter");
    }
    return result;
}
bool VM::proxySet(V obj,Key k,V value,V receiver) {
    Roots r(ctx);
    V &self=r.keep(receiver), &v=r.keep(value);
    Trap trap(*this,obj,U"set");
    if(!trap) return reflectSet(trap.target,k,v,self);
    V name=keyValue(k);
    if(!truthy(trap.invoke({name,v,self}))) return false;
    Slots d=r.slots(DescriptorSize);
    if(ownDescriptor(*this,trap.target,k,d)&&d[Configurable]==no) {
        if(d[Writable]==no&&!sameValue(*this,d[Value],v)) invalid("proxy changed a frozen property");
        if(d[Setter]==undef) invalid("proxy wrote a property without a setter");
    }
    return true;
}
bool VM::proxyHas(V obj,Key k) {
    Trap trap(*this,obj,U"has");
    if(!trap) return has(trap.target,k);
    bool result=truthy(trap.invoke({keyValue(k)}));
    if(!result) trap.checkAbsent(k);
    return result;
}
bool VM::proxyDelete(V obj,Key k) {
    Trap trap(*this,obj,U"deleteProperty");
    if(!trap) return remove(trap.target,k,false);
    bool result=truthy(trap.invoke({keyValue(k)}));
    if(result) trap.checkAbsent(k);
    return result;
}
bool VM::proxyOwn(V obj,Key k,Slots d) {
    Trap trap(*this,obj,U"getOwnPropertyDescriptor");
    if(!trap) return ownDescriptor(*this,trap.target,k,d);
    Roots r(ctx);
    V &result=r.keep(trap.invoke({keyValue(k)}));
    if(result==undef) {
        trap.checkAbsent(k);
        return false;
    }
    if(!jsObject(result)) invalid("proxy returned an invalid property descriptor");
    Slots old=r.slots(DescriptorSize);
    bool exists=ownDescriptor(*this,trap.target,k,old);
    bool open=extensible(trap.target);
    readDescriptor(*this,result,d);
    complete(d);
    checkDescriptor(*this,d,old,exists,open);
    return true;
}
bool VM::proxyDefine(V obj,Key k,Slots d) {
    Trap trap(*this,obj,U"defineProperty");
    if(!trap) return applyDescriptor(*this,trap.target,k,d,false);
    Roots r(ctx);
    V &name=r.keep(keyValue(k));
    V desc=descriptorObject(*this,d);
    if(!truthy(trap.invoke({name,desc}))) return false;
    Slots old=r.slots(DescriptorSize);
    bool exists=ownDescriptor(*this,trap.target,k,old);
    checkDescriptor(*this,d,old,exists,extensible(trap.target));
    return true;
}

std::vector<Key> VM::proxyKeys(V obj) {
    Trap trap(*this,obj,U"ownKeys");
    Roots r(ctx);
    std::vector<Key> result;
    if(!trap) {
        V &list=r.keep(keys(trap.target,true,false,true));
        for(size_t i=0;i<length(list);i++) result.push_back(keyOf(indexGet(list,i)));
        return result;
    }
    V &list=r.keep(trap.invoke());
    if(!jsObject(list)) invalid("proxy ownKeys must return an array-like object");
    size_t n=count(list);
    for(size_t i=0;i<n;i++) {
        V v=indexGet(list,i);
        if(!isStr(v)&&!hasType(v,Type::Symbol)) invalid("invalid key in proxy ownKeys");
        result.push_back(keyOf(v));
    }
    std::unordered_set<Key> remaining(result.begin(),result.end());
    if(remaining.size()!=n) invalid("duplicate key in proxy ownKeys");
    bool open=extensible(trap.target);
    V &actual=r.keep(keys(trap.target,true,false,true));
    // A target may be another proxy. Read every descriptor, in order,
    // before testing whether the list omitted any required key.
    Key missing=0;
    bool omitted=false,permanent=false;
    for(size_t i=0;i<length(actual);i++) {
        Key k=keyOf(indexGet(actual,i));
        unsigned flags;
        bool required=own(trap.target,k,&flags)&&(flags&Permanent);
        // Non-configurable properties are checked first. A closed
        // target also requires all remaining configurable properties.
        if(!remaining.erase(k)&&(required||!open)&&(!omitted||(required&&!permanent))) {
            missing=k;
            permanent=required;
            omitted=true;
        }
    }
    if(omitted) {
        std::string key;
        if(symbols.contains(missing)) {
            V desc=field(keyValue(missing),Payload);
            key="Symbol("+(desc==undef?std::string():utf8(text(desc)))+")";
        } else key=utf8(names[missing]);
        throw GuestError(ErrorKind::Type,"'ownKeys' on proxy: trap result did not include '"+key+"'");
    }
    if(!open&&!remaining.empty())
        invalid("'ownKeys' on proxy: trap returned extra keys but proxy target is non-extensible");
    return result;
}
V VM::proxyProto(V obj) {
    Trap trap(*this,obj,U"getPrototypeOf");
    if(!trap) return protoOf(trap.target);
    V &result=trap.roots.keep(trap.invoke());
    if(!jsObject(result)&&result!=nil) invalid("invalid proxy prototype");
    if(!extensible(trap.target)) {
        V proto=protoOf(trap.target);
        if(result!=proto) invalid("proxy reported an inconsistent prototype");
    }
    return result;
}
bool VM::proxySetProto(V obj,V proto) {
    Roots r(ctx);
    V &next=r.keep(proto);
    Trap trap(*this,obj,U"setPrototypeOf");
    if(!trap) return trySetProto(trap.target,next);
    if(!truthy(trap.invoke({next}))) return false;
    if(!extensible(trap.target)) {
        V actual=protoOf(trap.target);
        if(actual!=next) invalid("proxy accepted an inconsistent prototype");
    }
    return true;
}
bool VM::extensible(V obj) {
    if(!isProxy(obj)) return !(shape(obj).state&NonExtensible);
    Trap trap(*this,obj,U"isExtensible");
    if(!trap) return extensible(trap.target);
    bool result=truthy(trap.invoke());
    if(result!=extensible(trap.target)) invalid("proxy reported inconsistent extensibility");
    return result;
}
bool VM::preventExtensions(V obj) {
    if(isView(obj)&&!fixedLengthView(obj)) return false;
    if(!isProxy(obj)) {
        restrictObject(obj,NonExtensible);
        return true;
    }
    Trap trap(*this,obj,U"preventExtensions");
    if(!trap) return preventExtensions(trap.target);
    if(!truthy(trap.invoke())) return false;
    if(extensible(trap.target)) invalid("proxy target is still extensible");
    return true;
}
V VM::restrictProxy(V obj,unsigned state) {
    Roots r(ctx);
    V &x=r.keep(obj);
    if(!preventExtensions(x)) invalid("cannot prevent extensions on proxy");
    if(!(state&Sealed)) return x;
    V &list=r.keep(keys(x,true,false,true));
    Slots d=r.slots(DescriptorSize,hole);
    d[Configurable]=no;
    for(size_t i=0;i<length(list);i++) {
        Key k=keyOf(indexGet(list,i));
        if(state&Frozen) {
            unsigned flags;
            if(!own(x,k,&flags)) continue;
            d[Writable]=(flags&Accessor)?hole:no;
        }
        applyDescriptor(*this,x,k,d);
    }
    return x;
}
bool VM::proxyLocked(V obj,bool frozen) {
    Roots r(ctx);
    V &x=r.keep(obj);
    if(extensible(x)) return false;
    V &list=r.keep(keys(x,true,false,true));
    for(size_t i=0;i<length(list);i++) {
        Key k=keyOf(indexGet(list,i));
        unsigned flags;
        if(own(x,k,&flags)&&(!(flags&Permanent)||(frozen&&!(flags&(Accessor|ReadOnly))))) return false;
    }
    return true;
}
}
