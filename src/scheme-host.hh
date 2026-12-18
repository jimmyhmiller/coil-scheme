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
inline size_t size(V x) { return words(x)[0] >> 16; }
} // namespace sc
