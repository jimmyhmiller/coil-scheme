#pragma once
#include "js.hh"

namespace js {
// The linker sees only the facilities selected by the image. A complete
// runtime for older frontends is provided by a separate archive member.
// Keep the order and version in sync with js.dependencies.
// A known operation can be referenced directly by native code too.
// Program-specific tables refer only to reachable entry points.
using Operation = V (*)(VM &, Slots);
#define OP(name) extern "C" V scheme_js_op_##name(VM &, Slots);
#include "ops.def"
#undef OP
constexpr size_t operationCount=0
#define OP(name) +1
#include "ops.def"
#undef OP
;
extern "C" Operation const scheme_js_ops_v1[operationCount];

struct Patterns {
    void (*install)(VM &);
    V (*literal)(VM &,V &,V &);
    V (*call)(VM &,V,V,V);
    V (*probe)(VM &,V,V,size_t,uint64_t);
    V (*reject)(VM &,V,V,V,unsigned,unsigned);
};
using Installer = void (*)(VM &);
struct BinaryData {
    Installer typedArrays, shared, buffer;
};
struct Modules {
    V (*require)(VM &,Text,bool);
    V (*operation)(VM &,Op,Slots);
    V (*json)(VM &,V);
    V (*bytes)(VM &,V);
    V (*resolve)(VM &,V);
    Installer finish, initWorker, realmHost, startAgent;
};
// A separate immutable descriptor for each selectable method keeps the
// probe and implementation live together. Only selected methods enter the
// image, in installation order, followed by a null pointer.
enum class MethodGroup {
    Array, ArrayPrototype, String, StringPrototype, StringPadding, URI,
    Iterator, IteratorPrototype, Promise, Reflect, Object, NumberPrototype, Number, Math,
    GlobalNumbers, Symbol, ObjectPrototype, FunctionPrototype
};
struct NativeMethod {
    MethodGroup group;
    Text name;
    Native code;
    int arity=0;
    Probe probe=nullptr;
};
#define METHOD(group,name) extern "C" const NativeMethod scheme_js_##group##_##name;
#define STATIC_METHOD METHOD
#include "native.methods"
#undef STATIC_METHOD
#undef METHOD
#define JS_METHOD_NAME(lit) U##lit
#define JS_NATIVE(group,name,...) \
    extern "C" const NativeMethod scheme_js_##group##_##name{ \
        MethodGroup::group, JS_METHOD_NAME(#name), __VA_ARGS__ }

// Embedders can replace the standalone extensions while retaining the
// original core globals. The two phases of installation share a root.
struct HostGlobal {
    void (*init)(VM &, V &, V &);
    void (*standalone)(VM &, V &);
};
struct Jobs {
    Installer install;
    Installer drain;
};
struct Links {
    V (*translate)(void *,V,V,V,V,V *);
    V (*extend)(void *,V,V,V,V,int64_t *);
    const Patterns *patterns;
    Installer dates;
    Installer resources;
    Installer shadow;
    const BinaryData *binary;
    Installer collections;
    Installer json;
    Installer clone;
    Installer url;
    const Modules *modules;
    const HostGlobal *process;
    Installer commonjs;
    Installer clock;
    const HostGlobal *console;
    Installer bigints;
    Installer dynamic;
    Installer generators;
    const Jobs *jobs;
};
static_assert(sizeof(Links)==20*sizeof(void *));
extern "C" void scheme_js_dynamic(VM &);
extern "C" void scheme_js_generators(VM &);
extern "C" const Jobs scheme_js_jobs;
extern "C" const HostGlobal scheme_js_process;
extern "C" void scheme_js_commonjs(VM &);
extern "C" void scheme_js_clock(VM &);
extern "C" const HostGlobal scheme_js_console;
extern "C" void scheme_js_bigints(VM &);
extern "C" const BinaryData scheme_js_binary;
extern "C" void scheme_js_collections(VM &);
extern "C" void scheme_js_json(VM &);
extern "C" void scheme_js_clone(VM &);
extern "C" void scheme_js_url(VM &);
extern "C" const Modules scheme_js_modules;
extern "C" const Links scheme_js_links_v8;
extern "C" const NativeMethod *const scheme_js_methods_v8[];
extern "C" const Patterns scheme_js_patterns;
extern "C" void scheme_js_dates(VM &);
extern "C" void scheme_js_resources(VM &);
extern "C" void scheme_js_shadow(VM &);
inline auto &links() { return scheme_js_links_v8; }
inline void installMethods(VM &vm,V &receiver,MethodGroup group) {
    for(auto it=scheme_js_methods_v8; *it; ++it) {
        auto &m=**it;
        if(m.group==group) vm.method(receiver,m.name,m.code,m.arity,m.probe);
    }
}
inline const Modules &moduleLinks() {
    if(!links().modules) throw std::logic_error("missing module dependency");
    return *links().modules;
}
inline const Patterns &patterns() {
    if(!links().patterns) throw std::logic_error("missing regular expression dependency");
    return *links().patterns;
}
}
