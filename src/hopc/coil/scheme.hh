#pragma once
#include "scheme-abi.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <setjmp.h>
#include <string_view>
#include <string>

// Values and calling convention of the Coil Scheme AOT image. Only this
// header depends on the layout of Scheme objects, frames and the nursery.
namespace sc {
using V = uint64_t;
using Slots = std::span<V>;
using Text = std::u32string_view;
struct Context;
using Dispatch = V (*)(Context *, int64_t, V, V, V, V, V, V);
extern "C" void scheme_install_host(Dispatch);
extern "C" void scheme_install_host_try(Dispatch);
extern "C" void scheme_install_host_overflow(void (*)(Context *));
struct StackOverflow {};
extern "C" V scheme_allocate(Context *, int64_t, int64_t);
extern "C" V* scheme_borrowed_handle(Context *, V);
extern "C" void* scheme_backing(Context *, V, int64_t);
extern "C" void scheme_collect(Context *);
using HeapVisitor = void (*)(void*, V, int64_t, int64_t, int64_t);
extern "C" void scheme_visit_heap(Context *, HeapVisitor, void *);
extern "C" void scheme_prepare_old(Context *, int64_t);
extern "C" void scheme_remember(Context *, V *);
extern "C" V scheme_ephemeron(Context *, V, V);
extern "C" V scheme_weak_key(V);
extern "C" V scheme_weak_value(V);
extern "C" V *scheme_root(Context *);
extern "C" int scheme_start(int, char **, void *);
extern "C" Context *scheme_context_new();
extern "C" Context *scheme_context_limited(int64_t,int64_t,void (*)(Context*));
extern "C" void scheme_run_context(Context *,void *);
extern "C" void scheme_context_free(Context *);
extern "C" char scheme_image[];

constexpr V yes = SC_TRUE, no = SC_FALSE, nil = SC_NULL;
constexpr V undef = SC_UNSPECIFIED, hole = SC_DEFAULT;
constexpr V boolean(bool b) { return b ? yes : no; }
constexpr V fix(int64_t n) { return V(n) << SC_FIXNUM_SHIFT; }
constexpr int64_t integer(V x) { return int64_t(x) >> SC_FIXNUM_SHIFT; }
constexpr bool isFix(V x) { return !(x & ((1 << SC_FIXNUM_SHIFT) - 1)); }
constexpr bool isPtr(V x) { return (x & SC_OBJECT_MASK) == SC_OBJECT_TAG; }
inline V *words(V x) { return reinterpret_cast<V *>(x - SC_OBJECT_TAG); }
inline V *data(V x) { return words(x) + 1; }
inline size_t stringWords(size_t n) { return std::max<size_t>(2,1+(n+1)/2); }
// The caller owns the storage for the entire life of the value.
inline V immutableString(V *memory,size_t n) {
    *memory=(V(n)<<16)|(V(SC_KIND_STRING)<<8)|SC_FLAG_IMMUTABLE|SC_HEADER_TAG;
    return V(memory)+SC_OBJECT_TAG;
}
inline uint8_t kind(V x) { return uint8_t(words(x)[0] >> 8); }
inline bool is(V x, int k) { return isPtr(x) && kind(x) == k; }
inline bool isStr(V x) {
    return isPtr(x) && (kind(x)==SC_KIND_STRING || kind(x)==SC_KIND_HOST_SLICE ||
                        kind(x)==SC_KIND_HOST_EXTERNAL_STRING || kind(x)==SC_KIND_HOST_ROPE);
}
inline bool isNum(V x) { return isFix(x) || is(x, SC_KIND_FLONUM); }
inline bool isObj(V x) { return is(x, SC_KIND_HOST_OBJECT); }
inline size_t size(V x) { return words(x)[0] >> 16; }
Text externalText(V x);
Text ropeText(V x);
char32_t ropeUnit(V x,size_t at);
inline Text text(V x) {
    if(kind(x)==SC_KIND_HOST_EXTERNAL_STRING) return externalText(x);
    if(kind(x)==SC_KIND_HOST_ROPE) return ropeText(x);
    if(kind(x)==SC_KIND_HOST_SLICE)
        return {reinterpret_cast<const char32_t *>(data(data(x)[0]))+integer(data(x)[1]),size(x)};
    return {reinterpret_cast<const char32_t *>(data(x)),size(x)};
}
inline char32_t unitAt(V x,size_t at) {
    return kind(x)==SC_KIND_HOST_ROPE ? ropeUnit(x,at) : text(x)[at];
}
inline double real(V x) { return isFix(x) ? double(integer(x)) : std::bit_cast<double>(data(x)[0]); }

struct Context {
    std::atomic_ref<uint64_t> interruptSlot() {
        return std::atomic_ref(*reinterpret_cast<uint64_t*>(reinterpret_cast<char*>(this)+SC_CTX_INTERRUPT));
    }
    bool interrupted() { return interruptSlot().load(std::memory_order_acquire)!=0; }
    void requestTermination();
    template<int off> V *&ptr() {
        return *reinterpret_cast<V **>(reinterpret_cast<char *>(this) + off);
    }
    V *&top() { return ptr<SC_CTX_TOP>(); }
    V *reserve(size_t n) {
        V *base = top();
        V *limit=ptr<SC_CTX_STACK_LIMIT>();
        if(base>limit || n>size_t(limit-base)) throw StackOverflow{};
        top() = base + n;
        return base;
    }
    int64_t collectionCount() const {
        return *reinterpret_cast<const int64_t *>(reinterpret_cast<const char *>(this)+SC_CTX_COLLECTIONS);
    }
    size_t available() { return size_t(ptr<SC_CTX_LIMIT>()-ptr<SC_CTX_HP>()); }
    V allocate(unsigned k, size_t len, size_t count) {
        // The collector writes a forwarding header and a destination word
        // even for an empty vector or string (scheme.objects words-of).
        count = std::max<size_t>(2, count);
        auto &hp = ptr<SC_CTX_HP>();
        if (count > size_t(ptr<SC_CTX_LIMIT>() - hp)) return scheme_allocate(this, k, len);
        V *p = hp;
        hp += count;
        *p = (V(len) << 16) | (V(k) << 8) | SC_HEADER_TAG;
        return V(p) + SC_OBJECT_TAG;
    }
    V vector(size_t n, V fill = undef, unsigned k = SC_KIND_VECTOR) {
        V result = allocate(k, n, n + 1);
        std::fill_n(data(result), n, fill);
        return result;
    }
    V number(double d) {
        if (d >= -9007199254740991. && d <= 9007199254740991. &&
            double(int64_t(d)) == d && (d != 0 || std::bit_cast<V>(d) == 0))
            return fix(int64_t(d));
        return flonum(d);
    }
    V flonum(double d) {
        V f = allocate(SC_KIND_FLONUM, 0, 2);
        data(f)[0] = std::bit_cast<V>(d);
        return f;
    }
    V externalString(V& owner,std::u32string* cache,const void* bytes,size_t width,size_t n) {
        static_assert(SC_EXTERNAL_STRING_WORDS==5);
        V out=allocate(SC_KIND_HOST_EXTERNAL_STRING,n,SC_EXTERNAL_STRING_WORDS);
        data(out)[0]=owner;
        data(out)[1]=V(cache);
        data(out)[2]=V(bytes);
        data(out)[3]=width;
        return out;
    }
    V newString(size_t n) { return allocate(SC_KIND_STRING, n, stringWords(n)); }
    bool young(V x) {
        return x - V(ptr<SC_CTX_SPACE>()) <
            *reinterpret_cast<V *>(reinterpret_cast<char *>(this)+SC_CTX_NURSERY_BYTES);
    }
    void write(V owner, V &slot, V value) {
        slot = value;
        if (!young(owner) && young(value)) {
            auto &next = ptr<SC_CTX_REM_HP>();
            if (next == ptr<SC_CTX_REM_LIMIT>()) scheme_remember(this, &slot);
            else *next++ = V(&slot);
        }
    }
};

// Native primitives keep every live moving pointer on the precise Scheme
// stack. This reservation never moves. References into heap objects, in
// contrast, must be reloaded after a call or allocation.
struct Roots {
    Context *ctx;
    V *base;
    explicit Roots(Context *c): ctx(c), base(c->top()) {}
    Roots(const Roots &) = delete;
    ~Roots() { ctx->top() = base; }
    V &keep(V v) { V *s = ctx->reserve(1); *s = v; return *s; }
    Slots copy(const V *v, size_t n) {
        V *s = ctx->reserve(n);
        if (n) std::memcpy(s, v, n * sizeof(V));
        return {s, n};
    }
    Slots slots(size_t n, V init = undef) {
        V *s = ctx->reserve(n);
        std::fill_n(s, n, init);
        return {s, n};
    }
};

// A Hop bind-exit is live only within its body. No stack copy is required.
// An abort traverses machine-code frames with _longjmp. At each native
// boundary it becomes a C++ exception, so a callback cannot jump across
// a native destructor. A saved frame contains no moving Scheme values.
struct Signal { V target; V value; };
// The iteration stack itself is a rooted Scheme vector. A native
// exception boundary needs only its depth. A moving collection can
// therefore run in a loop body or in IteratorClose itself.
inline thread_local V *iterationStack=nullptr;
inline V iterationDepth() { return iterationStack?data(*iterationStack)[1]:fix(0); }
struct Boundary { jmp_buf registers; Boundary *previous; V depth=iterationDepth(); };
inline thread_local Boundary *boundary=nullptr;
inline thread_local Signal pendingSignal{};
inline thread_local unsigned protectedCalls=0;
// Termination is an embedder request, never a JS exception. At a
// Scheme/native boundary it unwinds C++ destructors, then resumes
// unwinding the next machine-code activation. No guest handler runs.
struct WorkerExit { int status; };
inline thread_local jmp_buf *workerBoundary=nullptr;
inline thread_local int workerStatus=0;
int runWorker(Context *,size_t stackBytes);
struct ProtectedCall {
    ProtectedCall() { ++protectedCalls; }
    ~ProtectedCall() { --protectedCalls; }
};
using Entry = V (*)(Context *, V *, V, V, V, V, V, V);
inline V enter(Entry entry,Context *ctx,V *fp,V closure,Slots args) {
    return entry(ctx,fp,closure,args.size(),
                 args.size()>0?args[0]:undef,args.size()>1?args[1]:undef,
                 args.size()>2?args[2]:undef,args.size()>3?args[3]:undef);
}
template<class F>
[[gnu::noinline]] Signal enterProtected(Context *ctx,V *fp,F body) {
    Boundary local;
    local.previous=boundary;
    boundary=&local;
    switch(_setjmp(local.registers)) {
    case 2:
        boundary=local.previous;
        ctx->top()=fp;
        throw WorkerExit{workerStatus};
    case 1:
        boundary=local.previous;
        ctx->top()=fp;
        return pendingSignal;
    }
    V result=body();
    boundary=local.previous;
    ctx->top()=fp;
    return {no,result};
}
inline Signal enterProtected(Entry entry,Context *ctx,V *fp,V closure,Slots args) {
    return enterProtected(ctx,fp,[&] { return enter(entry,ctx,fp,closure,args); });
}
// Control bodies and exception handlers have zero or one argument.
inline Signal handled(Context *ctx,V closure,Slots args) {
    Entry entry=*reinterpret_cast<Entry *>(closure+SC_CLOSURE_CODE);
    return enterProtected(entry,ctx,ctx->top(),closure,args);
}
inline V invoke(Context *ctx,V closure,Slots args) {
    Entry entry=*reinterpret_cast<Entry *>(closure+SC_CLOSURE_CODE);
    V *fp=ctx->top();
    if(args.size()>4) {
        ctx->reserve(1+args.size());
        std::copy(args.begin()+4,args.end(),fp+5);
    }
    if(boundary||protectedCalls||workerBoundary) {
        Signal result=enterProtected(entry,ctx,fp,closure,args);
        if(result.target!=no) throw result;
        return result.value;
    }
    V v=enter(entry,ctx,fp,closure,args);
    ctx->top()=fp;
    return v;
}
}
