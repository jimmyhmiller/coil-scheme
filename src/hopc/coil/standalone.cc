#include "links.hh"
#include "node.hh"

// Keep the standalone module registry and the opt-in realm host in an
// archive member reachable only through the dynamic module interface.
namespace js {
V VM::nodeModule(Text raw,bool asNamespace) {
    if(raw.starts_with(U"node:")) raw.remove_prefix(5);
    String name(raw);
    String cacheKey=(asNamespace?U"import:":U"require:")+name;
    if(auto it=modules.find(cacheKey);it!=modules.end()) return *it->second;
    Roots r(ctx);
    V &exports=r.keep(object());
    if(asNamespace) {
        V &value=r.keep(nodeModule(name,false));
        field(exports,Proto)=nil;
        V &keys=r.keep(this->keys(value,true));
        for(size_t i=0;i<length(keys);i++) {
            Key k=keyOf(indexGet(keys,i));
            V binding=read(value,k);
            define(exports,k,binding,ReadOnly|Permanent);
        }
        define(exports,U"default",value,ReadOnly|Permanent);
        V tag=string(U"Module");
        define(exports,tagKey,tag,ReadOnly|Permanent|Hidden);
        restrictObject(exports,NonExtensible);
    }
#define HOST_BUILTIN(label,install) else if(name==U##label) { install; }
#define HOST_SOURCE(label,source)
#include "standalone.host"
#undef HOST_SOURCE
#undef HOST_BUILTIN
    else throw GuestError(ErrorKind::Error,"cannot load builtin module "+utf8(name));
    V *root=scheme_root(ctx);
    ctx->write(V(root),*root,exports);
    modules.emplace(std::move(cacheKey),root);
    return exports;
}

// Explicit opt-in host API. No extra globals are visible in normal
// executables. All operations use the same JavaScript heap as the caller.
void VM::installRealmHost() {
    Roots roots(ctx);
    V &host=roots.keep(object());
    define(host,U"global",*global);
    // The Test262 host supplies one virtual module with a source phase.
    // Its intrinsic constructor, like the source object, is realm local.
    V &ctor=roots.keep(builtin(U"AbstractModuleSource",[](VM &,V &,Slots,bool)->V {
        throw GuestError(ErrorKind::Type,"AbstractModuleSource is abstract");
    }));
    field(ctor,Extra)=fix(NativeConstructor);
    define(ctor,U"prototype",prototype(Type::ModuleSource),Hidden|Permanent|ReadOnly);
    define(prototype(Type::ModuleSource),U"constructor",ctor,Hidden);
    V tag=builtin(U"get [Symbol.toStringTag]",[](VM &,V &self,Slots,bool) {
        return hasType(self,Type::ModuleSource)?field(self,Payload):undef;
    });
    accessor(prototype(Type::ModuleSource),tagKey,tag,undef,Hidden);
    define(host,U"AbstractModuleSource",ctor);
    V &source=roots.keep(object(Type::ModuleSource));
    V name=string(U"ModuleSource");
    ctx->write(source,field(source,Payload),name);
    auto *cell=scheme_root(ctx);
    ctx->write(V(cell),*cell,source);
#define HOST_BUILTIN(label,install)
#define HOST_SOURCE(label,source) moduleSources.emplace(U##label,source);
#include "standalone.host"
#undef HOST_SOURCE
#undef HOST_BUILTIN
    method(host,U"createRealm",[](VM &vm,V &,Slots,bool) {
        VM &realm=vm.newRealm();
        return realm.get(*realm.global,U"$262");
    });
    method(host,U"evalScript",[](VM &vm,V &,Slots args,bool) {
        V source=vm.stringOf(at(args));
        return vm.runSource(U"script",U"",text(source));
    },1);
    method(host,U"detachArrayBuffer",[](VM &vm,V &,Slots args,bool) {
        V buffer=at(args);
        if(!hasType(buffer,Type::ArrayBuffer))
            throw GuestError(ErrorKind::Type,"expected an ArrayBuffer");
        if(immutableBuffer(buffer)||keyedBuffer(buffer))
            throw GuestError(ErrorKind::Type,"non-detachable ArrayBuffer");
        vm.discardBacking(buffer);
        field(buffer,Storage)=undef;
        field(buffer,Length)=fix(0);
        return nil;
    },1);
    node::installAgents(*this,host);
    define(*global,U"$262",host,Hidden);
}
}
