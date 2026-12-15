#pragma once
#include "scheme.hh"
#include <array>
#include <atomic>
#include <cmath>
#include <charconv>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <stdexcept>
#include <unordered_set>

namespace js {
using namespace sc;
using String = std::u32string;
using Key = uint32_t;
enum class Op {
#define OP(x) x,
#include "ops.def"
#undef OP
};
// Language exceptions are distinct from unsupported operations and
// internal runtime failures. Never unwind C++ across a Scheme frame.
enum class ErrorKind { Error, Type, Range, Reference, Syntax, URI, Eval, Aggregate, Suppressed, Count };
struct GuestError:std::runtime_error {
    ErrorKind kind;
    GuestError(ErrorKind k,const std::string &s):std::runtime_error(s),kind(k) {}
};
enum class Type { Object, Function, Array, String, Number, Boolean, RegExp, Error, Date, Map, Set, Iterator, Symbol, BigInt, Arguments, WeakMap, WeakSet, Promise, Generator, GeneratorFunction, ArrayBuffer, TypedArray, EventEmitter, SharedArrayBuffer, URL, DataView, Proxy, CallableProxy, ArrayIterator, StringIterator, MapIterator, SetIterator, WeakRef, RawJSON, FinalizationRegistry, SparseArray, AsyncGenerator, AsyncGeneratorFunction, AsyncFunction, AsyncIterator, IteratorWrapper, IteratorHelper, DisposableStack, AsyncDisposableStack, RegExpStringIterator, ModuleNamespace, ModuleSource, ShadowRealm,
    Instant, Duration, PlainDate, PlainDateTime, PlainTime, PlainYearMonth, PlainMonthDay, ZonedDateTime, Count };
enum class GeneratorRequest { Next, Return, Throw };
// Element order is also used by the guarded AOT indexed operations.
enum class Element { Int8, Uint8, Clamped, Int16, Uint16, Int32, Uint32, Float32, Float64, BigInt64, BigUint64, Float16, Count };
enum class Hint { Number, String, Default };
enum FunctionMode { Fixed=0, ArgumentsVector=1, ArgumentCount=2, Bound=3, Captured=4,
                    RestArray=5, RestVector=6, NativeConstructor=7, ProtocolMask=7, NonConstructor=8, UsesTarget=16,
                    ClassConstructor=32, Derived=64, Wrapped=Captured|NonConstructor, OptionalShift=7 };
// Async/generator internal slots survive user changes to [[Prototype]].
// The low 7 bits encode the calling convention. The middle bits carry
// the closure's realm. Neither is a property visible to guest code.
constexpr unsigned functionKindShift=56;
constexpr uint64_t functionRealmMask=(uint64_t(1)<<(functionKindShift-OptionalShift))-1;
enum FunctionKind : uint64_t { OrdinaryFn, AsyncFn, GeneratorFn, AsyncGeneratorFn };
enum Field { Class, ShapeId, Proto, Properties, Storage, Length, Payload, Extra, Fields };
// Constructed ordinary objects record new.target in Extra. It survives
// prototype replacement independently of visible constructor properties.
// A Function reserves its last word for the shared [name, source] pair,
// direct source for dynamic functions, or the native function's name.
// It is never part of the public property slots.
constexpr size_t functionSlots=3, functionSource=Fields+functionSlots;
// A single-element vector marks an ordinary non-strict function. Its
// contents can be a dynamically generated string or a source range.
inline bool hasFunctionInfo(V info) { return is(info,SC_KIND_VECTOR)&&size(info)==2; }
inline V functionSourceOf(V fn) {
    V info=data(fn)[functionSource];
    return hasFunctionInfo(info)?data(info)[1]:info;
}
inline bool sloppySource(V source) { return is(source,SC_KIND_VECTOR) && size(source)==1; }
enum PrivateField { PrivateLabel, PrivateFunction, PrivateGetter, PrivateSetter, PrivateEnvironment, PrivateIndex, PrivateOwner, PrivateStatic, PrivateFields };
static_assert(SC_PRIVATE_WORDS==1+PrivateFields);
static_assert(SC_HOST_DATA==8*(Fields+1)-SC_OBJECT_TAG);
static_assert(fix(int(Type::Array))==4&&fix(int(Type::Function))==2&&
              fix(int(Type::RegExp))==12&&fix(int(Type::Map))==18&&fix(int(Type::Set))==20&&
              fix(int(Type::Symbol))==24&&fix(int(Type::BigInt))==26&&
              fix(int(Type::CallableProxy))==54&&fix(int(Type::SparseArray))==70);
// %js-type-object? and %js-nonnull-object? use one bit per host class.
static_assert(int(Type::Count)<=64);
static_assert(((1ULL<<int(Type::Function))|(1ULL<<int(Type::Symbol))|
               (1ULL<<int(Type::BigInt))|(1ULL<<int(Type::CallableProxy)))==134230018);
// Mapped argument slots hold private read/write closures for a lexical
// cell. Keep Accessor set internally to exclude raw data-slot caches.
// Their observable descriptors are ordinary writable data properties.
enum Attr { ReadOnly = 1, Hidden = 2, Permanent = 4, Accessor = 8, Deleted = 16, Mapped = 32 };
enum Restriction : unsigned { NonExtensible=1, Sealed=2, Frozen=4, LengthLocked=8, Deferred=16 };
struct Property { Key key; unsigned flags; };
// The low 32 bits contain the tagged shape index. The high bits are a
// fingerprint of all keys in the current layout.
// A clear bit proves the receiver cannot shadow an inherited property.
constexpr V keyMask(Key k) { return V(1) << (32+(k&31)); }
// A watched object has the same logical layout but a distinct tag.
// Ordinary read ICs can learn it. Write ICs must miss until the watch
// is invalidated, even on an assignment that leaves the layout intact.
constexpr V watchBit=V(1)<<31;
// A named field need not interfere with the dense index vector. Mark
// layouts with potentially numeric keys, a push override or restrictions.
// The tests in scheme.prims use the same flag (1 << 30).
constexpr V specialArrayBit=V(1)<<30;
inline int shapeIndex(V tag) { return (tag&(specialArrayBit-1))>>SC_FIXNUM_SHIFT; }
// Consecutive additions share one ordered descriptor table. A shape
// sees only its immutable prefix. Branching from an older shape forks
// that prefix, so other instances and compiled offsets remain valid.
class Descriptors {
    struct Table {
        std::vector<Property> entries;
        std::vector<uint32_t> index; // slot + 1, zero means empty

        size_t bucket(Key key) const {
            size_t mask=index.size()-1;
            size_t i=(key*2654435761u)&mask;
            while(index[i]&&entries[index[i]-1].key!=key) i=(i+1)&mask;
            return i;
        }
        void reindex() {
            if(entries.size()<=16) return;
            index.assign(std::bit_ceil(entries.size()*2),0);
            for(size_t i=0;i<entries.size();i++)
                index[bucket(entries[i].key)]=uint32_t(i+1);
        }
    };
    std::shared_ptr<Table> table;
    size_t count=0;
public:
    size_t size() const { return count; }
    bool empty() const { return !count; }
    const Property *begin() const { return count?table->entries.data():nullptr; }
    const Property *end() const { return count?begin()+count:nullptr; }
    const Property &operator[](size_t i) const { return table->entries[i]; }
    int find(Key key) const {
        if(count<=16) {
            for(int i=int(count)-1;i>=0;--i) if((*this)[i].key==key) return i;
            return -1;
        }
        uint32_t slot=table->index[table->bucket(key)];
        return slot&&slot<=count?int(slot-1):-1;
    }
    void assign(std::vector<Property> properties) {
        table=std::make_shared<Table>();
        table->entries=std::move(properties);
        count=table->entries.size();
        table->reindex();
    }
    void append(Property prop) {
        if(!table) table=std::make_shared<Table>();
        else if(table->entries.size()!=count) assign({begin(),end()});
        table->entries.push_back(prop);
        count++;
        if(count>16) {
            if(count*2>table->index.size()) table->reindex();
            else table->index[table->bucket(prop.key)]=uint32_t(count);
        }
    }
};
struct Shape {
    V tag=0;
    int prefix=0; // layout before the last property was added
    Descriptors props;
    V *enumerableNames=nullptr,*ownNames=nullptr;
    bool enumerationInSlotOrder=false;
    bool hasEnumerable=false, hasSymbols=false;
    unsigned state=0;
    int basis=0;
    std::unordered_map<uint64_t, int> transitions;
    int find(Key key) const { return props.find(key); }
};
inline V &field(V x, size_t i) { return data(x)[i]; }
// The low word holds the tagged type. Hashing an object must survive GC,
// property transitions, prototype guards, and Object.freeze without
// changing the JS-visible layout. Keep the identity in the upper word.
inline Type type(V x) { return Type(integer(uint32_t(field(x, Class)))); }
inline bool hasType(V x, Type t) { return isObj(x) && type(x) == t; }
inline bool isArray(V x) { return hasType(x, Type::Array); }
// Sparse arrays retain their dense prefix and use a private integer
// map for more distant elements. The separate storage class makes
// existing dense-only machine code miss its class guard immediately.
inline bool arrayObject(V x) { return isArray(x)||hasType(x,Type::SparseArray); }
inline bool isBuffer(V x) { return hasType(x,Type::ArrayBuffer)||hasType(x,Type::SharedArrayBuffer); }
// Fixed buffers use nil for [[ArrayBufferMaxByteLength]]. On detach
// the bytevector is released and the resizable flag is preserved.
inline bool detached(V buffer) { return field(buffer,Storage)==undef; }
inline bool resizable(V buffer) { return hasType(buffer,Type::ArrayBuffer)&&isFix(field(buffer,Extra)); }
// Immutable and resizable backing stores are mutually exclusive. The
// fast AOT store guards require nil here and therefore reject both.
inline bool immutableBuffer(V buffer) {
    return hasType(buffer,Type::ArrayBuffer)&&field(buffer,Extra)==yes;
}
// A WebAssembly memory exposes a fixed-length ArrayBuffer with a detach
// key. Only its memory owner can replace the view after successful growth.
inline bool keyedBuffer(V buffer) {
    return hasType(buffer,Type::ArrayBuffer)&&field(buffer,Extra)==no;
}
inline bool immutableView(V view) { return immutableBuffer(field(view,Storage)); }
inline void requireWritableView(V view) {
    if(immutableView(view)) throw GuestError(ErrorKind::Type,"immutable ArrayBuffer");
}
// An unshared, fixed typed array can own a small traced bytevector
// directly. The first operation that exposes its buffer replaces the
// storage slot with a normal ArrayBuffer referencing those same bytes.
inline bool directBytes(V storage) { return is(storage,SC_KIND_BYTEVECTOR); }
inline uint8_t *storageBytes(V buffer) {
    if(directBytes(buffer)) return reinterpret_cast<uint8_t *>(data(buffer));
    if(detached(buffer)) throw GuestError(ErrorKind::Type,"detached ArrayBuffer");
    V dataOrAddress=field(buffer,Storage);
    // Page-aligned external stores are immediate words. Keep this in
    // sync with the compiler's host-view-data address calculation.
    if(isFix(dataOrAddress)) return reinterpret_cast<uint8_t *>(dataOrAddress);
    return reinterpret_cast<uint8_t *>(data(dataOrAddress));
}
inline bool isView(V x) { return hasType(x,Type::TypedArray); }
inline Element element(V x) { return Element(integer(field(x,Extra))); }
inline bool isProxy(V x) { return isObj(x)&&(type(x)==Type::Proxy||type(x)==Type::CallableProxy); }
inline bool callable(V x) { return isObj(x)&&(type(x)==Type::Function||type(x)==Type::CallableProxy); }
// IsArray is observable for revoked proxies. Keep it separate from
// isArray(), which proves the object actually owns dense array storage.
bool arrayBrand(V x);
constexpr size_t elementWidth(Element e) {
    constexpr size_t widths[]={1,1,1,2,2,4,4,4,8,8,8,2};
    static_assert(std::size(widths)==size_t(Element::Count));
    return widths[size_t(e)];
}
inline size_t rawLength(V v) { return size_t(integer(field(v,Length))); }
// A growable shared block reserves its capacity once. All wrappers see
// the same atomic logical length, even after a structured clone.
inline bool growable(V buffer) {
    return hasType(buffer,Type::SharedArrayBuffer)&&field(buffer,Payload)!=undef;
}
inline std::atomic_ref<uint64_t> sharedLength(V buffer) {
    return std::atomic_ref(*reinterpret_cast<uint64_t *>(field(buffer,Payload)));
}
inline size_t bufferByteLength(V buffer) {
    return growable(buffer)?sharedLength(buffer).load():rawLength(buffer);
}
inline bool variableLength(V buffer) { return resizable(buffer)||growable(buffer); }
inline bool tracksLength(V v) { return field(v,Length)==fix(-1); }
// IsTypedArrayFixedLength concerns the possible set of indexed keys.
// Even an explicit length can go out of bounds on a resizable buffer.
// A growable shared block cannot shrink below a fixed view's end.
inline bool fixedLengthView(V v) {
    return !tracksLength(v)&&!resizable(field(v,Storage));
}
// A fixed view can temporarily become out of bounds. Never overwrite its
// original length or offset on shrink. Growing the buffer restores both.
inline bool viewBounds(V v,size_t &count) {
    V buffer=field(v,Storage);
    if(directBytes(buffer)) { count=rawLength(v); return true; }
    size_t start=integer(field(v,Payload)),capacity=bufferByteLength(buffer);
    if(detached(buffer)||start>capacity) return false;
    size_t width=type(v)==Type::DataView?1:elementWidth(element(v));
    size_t available=(capacity-start)/width;
    count=tracksLength(v)?available:rawLength(v);
    return count<=available;
}
inline size_t checkedViewLength(V v) {
    size_t count;
    if(!viewBounds(v,count)) throw GuestError(ErrorKind::Type,"detached or out-of-bounds view");
    return count;
}
inline size_t length(V a) {
    if(type(a)==Type::SharedArrayBuffer) return bufferByteLength(a);
    if(type(a)!=Type::TypedArray) return rawLength(a);
    size_t n;
    return viewBounds(a,n)?n:0;
}
inline bool nullish(V x) { return x == undef || x == nil; }
inline bool space(char32_t c) {
    return (c>=9&&c<=13)||c==32||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||
           c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;
}
inline bool truthy(V v) {
    if (isFix(v)) return v != 0;
    if (!isPtr(v)) return v == yes;
    if (hasType(v,Type::BigInt)) return field(v,Payload)!=fix(0);
    if (isStr(v)) return size(v) != 0;
    if (kind(v) == SC_KIND_FLONUM) return real(v) != 0 && !std::isnan(real(v));
    return true;
}
inline V at(Slots args,size_t i=0,V fallback=undef) { return i<args.size()?args[i]:fallback; }
inline bool lazyPrototype(V fn) {
    return hasType(fn,Type::Function)&&is(field(fn,Payload),SC_KIND_CLOSURE)&&!(integer(field(fn,Extra))&NonConstructor);
}
inline bool constructible(V fn) {
    while(hasType(fn,Type::Function)&&callable(field(fn,Payload))) fn=field(fn,Payload);
    if(hasType(fn,Type::CallableProxy)) return field(fn,Extra)==yes;
    return lazyPrototype(fn)||(callable(fn)&&(field(fn,Extra)==fix(NativeConstructor)||
           field(fn,Extra)==fix(NativeConstructor|UsesTarget)));
}
inline bool jsObject(V x) { return isObj(x)&&type(x)!=Type::Symbol&&type(x)!=Type::BigInt; }
inline double exponentiate(double base,double exponent) {
    // C pow treats 1 to a NaN or infinite exponent, and -1 to an
    // infinite exponent, as 1. ECMAScript requires NaN in each case.
    if(std::abs(base)==1&&!std::isfinite(exponent)) return NAN;
    return std::pow(base,exponent);
}
inline double integral(double d) { return std::isnan(d)?0:std::trunc(d); }
int32_t int32(double);
std::string decimal(double);
double parseNumeric(Text input,bool whole);
double parseInteger(Text input,int radix);
bool indexText(Text s,uint32_t &i);
bool indexOf(V k,uint32_t &i);
std::string utf8(Text);
String decode(std::string_view);
namespace node { struct Loop; }
void setStackBudget(size_t bytes);
struct VM;
struct DateZone;
struct ModuleGraph;
using Native = V (*)(VM &, V &, Slots, bool);
// Fast built-ins run with unpublished Scheme roots. Only nursery
// reservations proven to fit are permitted. A miss retries the call.
constexpr V retryCall=SC_UNDEFINED;
using Probe = V (*)(VM &, V, V, V);

struct TextHash {
    using is_transparent=void;
    size_t operator()(Text t) const noexcept { return std::hash<Text>{}(t); }
};

// A single ECMAScript agent owns the heap and job queues. Realms share
// key and shape identities, including the well-known symbols, but each
// has its own global environment, constructors and prototype objects.
using Reaction = void (*)(VM &,V &,V &,bool);
// Optional embedder hooks. All realms share the job queue, callbacks
// and current continuation data. Slots are collector roots.
enum PromiseSlot { PromiseInit, PromiseBefore, PromiseAfter, PromiseSettled,
                   PromiseReject, PromiseContext, PromiseSlotCount };
// Debug mode checks the ownership of backing stores independently
// of the weak tokens used by the allocator. A store may outlive a VM.
struct BufferAudit {
    std::unordered_map<const void*,size_t> allocations;
    ~BufferAudit();
    void add(const void*,size_t);
    void remove(const void*,size_t);
};
struct Agent {
    std::shared_ptr<BufferAudit> bufferAudit;
    V *promiseSlots[PromiseSlotCount]{};
    struct Backing {
        std::shared_ptr<uint8_t> data;
        size_t size=0;
    };
    std::vector<Backing> largeBuffers;
    V *bufferKeys=nullptr;
    // Optional embedder compiler for source not present at image creation.
    V *dynamicSource=nullptr;
    // A packed image can supply a host loader for direct eval imports.
    V *importModule=nullptr;
    size_t bytesSinceCollection=0;
    // Optional embedder callback gets the newly allocated, rooted Error.
    void (*captureException)(VM&,V&)=nullptr;
    void (*rejectionException)(VM&,V&)=nullptr;
    VM *primary=nullptr;
    std::vector<std::unique_ptr<VM>> children;
    std::vector<VM *> owners;
    std::unordered_map<String,Key> wellKnown;
    struct WriteGuard {
        V *cell=nullptr;
        bool blocked=false;
        std::vector<V *> initialShapes;
    };
    std::unordered_map<Key,WriteGuard> writeGuards;
    std::unordered_map<String,Key,TextHash,std::equal_to<>> ids;
    std::unordered_map<Key,V *> internedNames;
    std::vector<String> names;
    std::vector<Shape> shapes{1};
    std::vector<Native> natives;
    std::vector<Probe> probes;
    // Internal continuations have no JS function object to carry [[Realm]].
    std::vector<std::pair<VM *,Reaction>> reactions;
    String entryPath;
    std::unordered_map<Key,V *> symbols;
    std::unordered_map<String,Key> symbolRegistry;
    std::unordered_map<uint64_t,int> restricted;
    std::vector<V *> joining;
    uint64_t nextBlock=0;
    V nextWatch=fix(1);
    bool spreadableChanged=false;
    V *registries=nullptr;
    int64_t cleanedThrough=0;
    bool cleaningRegistries=false;
    V *privateTable=nullptr;
};

struct VM {
    Agent &agent;
    size_t realmId=0;
    bool allowStringCode=true;
    bool scriptDeclarations=false;
    VM &functionRealm(V fn);
    V invokeWorker(V closure,Slots args);
    bool primary() const { return agent.primary==this; }
    VM &newRealm();
    void installRealmHost();
    void installShadowRealm();
    V wrappedValue(V value);
    size_t registerNative(Native fn);
    void invalidatePrototype(V x);
    Context *ctx;
    V *global, *jobs=nullptr, *rejections=nullptr, *newTarget, *integerProcedure;
    // Each script publishes its top-level lexical cells to this realm.
    // The packet is rooted once, regardless of the number of bindings.
    struct Lexical { V *packet; size_t index; };
    std::unordered_map<Key,Lexical> globalLexicals;
    V *lexicalVersion=nullptr;
    V integerOp(Op op,V a,V b=undef);
    V bigint(V value);
    V toBigInt(V value,bool allowNumber=true);
    V bigintBinary(Op op,V a,V b);
    void installBigInts();
    V *errors[size_t(ErrorKind::Count)]{};
    V *throwTypeError=nullptr;
    struct SourceFactory {
        String kind,parameters,body;
        V *factory, *instantiate;
    };
    std::vector<SourceFactory> sources;
    // Scheme closures compiled lazily for source supplied by the program.
    // Only code is shared. Every call receives its own realm and bindings.
    V originalText(V bytes,size_t begin,size_t end);
    V *sourceCompiler=nullptr;
    struct CompiledSource {
        String kind, parameters, body, layout;
        V *code=nullptr, *literals=nullptr;
    };
    // Bound the number of original sources retained. Compiled Scheme
    // procedures live as long as the code arena and are shared by
    // identical translations, including after a source cache eviction.
    std::vector<CompiledSource> compiledSources;
    std::unordered_map<String,V *> compiledWorkers;
    V evalId=undef,typedLengthId=undef,generatorNextId=undef;
    std::unordered_map<Key,V> mathNatives;
    V evaluate(V text,bool strict);
    V runSource(Text kind,Text parameters,Text body,V importer=undef,V locals=undef);
    V error(ErrorKind kind,V message);
    V error(const GuestError &exception) { return error(exception.kind,string(decode(exception.what()))); }
    uint64_t &nextBlock=agent.nextBlock;
    V *hashCounter=nullptr;
    uint32_t identityHash(V obj) {
        V &word=field(obj,Class);
        if(!(word>>32)) {
            // The Scheme emitter allocates from the same sequence.
            V &counter=field(*hashCounter,0);
            uint32_t next=uint32_t(integer(counter))+1;
            if(!next) ++next;
            counter=fix(next);
            word|=V(next)<<32;
        }
        return uint32_t(word>>32);
    }
    V *lookupCache=nullptr, *enumCache=nullptr, *codeUnits=nullptr;
    int matchShape=0, iteratorShape=0, dataDescriptorShape=0, accessorDescriptorShape=0;
    std::unordered_map<Key,Agent::WriteGuard> &writeGuards=agent.writeGuards;
    void blockAddition(Key k) {
        auto &guard=writeGuards[k];
        guard.blocked=true;
        if(guard.cell) field(*guard.cell,0)=no;
        for(V *layout:guard.initialShapes) field(*layout,0)=no;
        guard.initialShapes.clear();
    }
    V makeSite(Key k);
    V initialShape(Slots sites);
    V prefixShape(Slots sites);
    V probeShape(V parent,V descriptor);
    V fieldCache(Slots args);
    V openColumns(V &spec);
    V commitColumns(V plan);
    V enterLayout(V x,V plan);
    // Shape, name, own index, write policy, and two prototype tags.
    static constexpr size_t propertyWords=8, propertyEntries=1024;
    int cachedProperty(V obj,V name);
    bool cacheMissing(V obj,V name);
    V arrayProtoShape=0, objectProtoShape=0, iteratorProtoShape=0;
    int iteratorSlot=-1, nextSlot=-1;
    V *arrayCtor=nullptr;
    std::vector<V *> &joining=agent.joining;
    V arraySpeciesId=undef, arrayCtorShape=0;
    int arraySpeciesSlot=-1, arrayConstructorSlot=-1;
    Key spreadableKey=UINT32_MAX, primitiveKey=UINT32_MAX;
    bool &spreadableChanged=agent.spreadableChanged;
    bool ordinaryIndices(V array) {
        V parent=prototype(Type::Array), grand=prototype(Type::Object);
        return field(array,Proto)==parent&&length(parent)==0&&field(parent,ShapeId)==arrayProtoShape&&
               field(parent,Proto)==grand&&field(grand,ShapeId)==objectProtoShape&&field(grand,Proto)==nil;
    }
    V capture(Native fn,V data,int arity);
    V protectedCall(V fn,V receiver,Slots args);
    // Convert only guest exceptions to abrupt completions. Scheme
    // nonlocal exits still unwind to their matching dynamic target.
    template<class Body> bool attempt(V &reason,Body body) {
        ProtectedCall protect;
        try {
            body();
            return true;
        } catch(const GuestError &err) {
            reason=error(err);
        } catch(Signal jump) {
            if(jump.target!=0) throw;
            reason=jump.value;
        }
        return false;
    }
    void installPromises();
    V promiseSlot(PromiseSlot slot) const {
        auto* p=agent.promiseSlots[slot];
        return p?*p:undef;
    }
    void setPromiseSlot(PromiseSlot slot,V value) {
        auto*& p=agent.promiseSlots[slot];
        if(!p) p=scheme_root(ctx);
        ctx->write(V(p),*p,value);
    }
    void installResources();
    V resources(Op op,V &state,V &value,V flag);
    std::unordered_map<String,V *> modules;
    std::shared_ptr<node::Loop> loop;
    V *bufferConstructor=nullptr, *processObject=nullptr;
    void installNode(V &process,V &console);
    V nodeModule(Text name,bool asNamespace);
    V importMeta(V url);
    void queueTask(V callback);
    V makeBuffer(std::string_view bytes);
    V decodeBytes(std::string_view bytes,Text encoding);
    void finishNode();
    void installGenerators();
    V asyncIteration(Op op,V &record,V &input);
    V spawn(V fn,V receiver);
    V generator(size_t slots,V continuation,V proto,bool async=false);
    V yield(V generator,V record,V value,bool done,V continuation,Op op=Op::Yield);
    V asyncFromSync(V iterator,V step,GeneratorRequest request,V value=undef,bool supplied=false);
    V stepGenerator(V gen,GeneratorRequest request,V value,V privateResult=undef);
    void abortGenerator(V generator);
    V openSuspended(V &source,V &owner);
    void closeSuspended(V &cursor,V &owner,bool throwing);
    V drainJobs();
    void microtaskCheckpoint();
    void cleanupRegistries();
    V * &registries=agent.registries;
    V pendingPromise();
    void fulfill(V promise,V value);
    void reject(V promise,V reason);
    std::vector<std::pair<VM *,Reaction>> &reactions=agent.reactions;
    V *promiseCtor=nullptr;
    void awaitValue(V value,V state,Reaction resume,V parent=undef);
    void observePromise(V promise,V state,Reaction resume);
    // Source-phase imports have their own host records. The values are
    // realm-local rooted objects, independent of evaluation namespaces.
    std::unordered_map<String,V *,TextHash,std::equal_to<>> moduleSources;
    std::shared_ptr<ModuleGraph> moduleGraph;
    V resolveModule(V ns);
    V moduleOperation(Op op,Slots args);
    V moduleExports(V ns,Key key=UINT32_MAX);
    void finishModules();
    std::unordered_map<Key,V *> &symbols=agent.symbols;
    std::unordered_map<String,Key> &symbolRegistry=agent.symbolRegistry;
    Key disposeKey{}, asyncDisposeKey{};
    Key iteratorKey{}, asyncIteratorKey{}, nextKey{}, tagKey{}, hasInstanceKey=UINT32_MAX;
    V *instanceGuard=nullptr;
    V *arrayGuard=nullptr;
    V *stringGuard=nullptr;
    V *ownCallGuard=nullptr;
    // Lazily loaded components must compare with realm intrinsics,
    // including after application code has installed an accessor.
    V *intrinsicValues=nullptr;
    std::unordered_map<String,size_t,TextHash,std::equal_to<>> intrinsicNames;
    void captureIntrinsics();
    // Ordinary objects reserve Extra while watched. Positive values
    // are unique prototype versions. A negative value encodes an own
    // data key and arity, with its private Scheme worker in Storage.
    V &nextWatch=agent.nextWatch;
    void invalidateWatch(V x) {
        if(field(x,ShapeId)&watchBit) {
            field(x,ShapeId)&=~watchBit;
            // A watched RegExp keeps its compiled program ID. The
            // generation invalidates all dependent prefix rows at once.
            // Never recycle a positive generation after exhaustion.
            if(hasType(x,Type::RegExp)) {
                V &generation=field(*regexpGuard,10);
                if(integer(generation)>0) generation+=fix(1);
                return;
            }
            // Functions use Extra for their call flags. The watch on
            // intrinsic functions is a one-way dependency, never a
            // generation or worker stored in that field.
            if(hasType(x,Type::Function)) {
                invalidatePrototype(x);
                return;
            }
            // String.prototype has its own permanent mutation cell.
            // Like a watched ordinary object it reserves Extra.
            if(hasType(x,Type::String)) invalidatePrototype(x);
            if(integer(field(x,Extra))<0) field(x,Storage)=undef;
            field(x,Extra)=undef;
        }
    }
    V watch(V owner) {
        if(hasType(owner,Type::Function)) return no;
        if(!(field(owner,ShapeId)&watchBit)) {
            if(field(owner,Extra)!=undef||integer(nextWatch)<=0) return no;
            field(owner,ShapeId)|=watchBit;
            field(owner,Extra)=nextWatch;
            nextWatch+=fix(1);
        }
        V version=field(owner,Extra);
        return integer(version)>0?version:no;
    }
    // No fast shape transition is installed out of either initial
    // prototype shape. These are the only two receivers that can
    // invalidate the shared chain test used by dense array operations.
    bool watchedShape(V tag) const {
        return (tag&watchBit)||tag==arrayProtoShape||tag==objectProtoShape;
    }
    void changeLayout(V x,V next) {
        invalidateWatch(x);
        if(arrayGuard&&field(x,ShapeId)!=next&&
           (watchedShape(field(x,ShapeId))||!agent.children.empty()))
            invalidatePrototype(x);
        field(x,ShapeId)=next;
    }
    V symbol(V description);
    Key symbolKey(V symbol);
    bool registeredSymbol(V symbol);
    V *keptAlive=nullptr;
    void keepAlive(V &target);
    bool privateSymbol(Key k) const {
        auto it=symbols.find(k);
        return it!=symbols.end()&&field(*it->second,Storage)==yes;
    }
    V keyValue(Key k);
    V box(V x);
    V primitive(V x,Hint hint=Hint::Number);
    V ordinaryPrimitive(V x,bool stringHint);
    std::shared_ptr<DateZone> localZone;
    V dateShape=0, dateValueId=undef, dateConversionId=undef;
    int dateValueSlot=-1, dateConversionSlot=-1;
    bool plainDate(V value) {
        if(!hasType(value,Type::Date)||field(value,ShapeId)!=0||dateValueSlot<0) return false;
        V proto=prototype(Type::Date);
        if(field(value,Proto)!=proto||field(proto,ShapeId)!=dateShape) return false;
        V a=slot(proto,dateValueSlot), b=slot(proto,dateConversionSlot);
        return hasType(a,Type::Function)&&field(a,Payload)==dateValueId&&
               hasType(b,Type::Function)&&field(b,Payload)==dateConversionId;
    }
    V explicitNumber(V x);
    V protoOf(V x);
    V setProto(V x,V proto);
    bool trySetProto(V x,V proto);
    bool instanceOf(V x,V ctor);
    bool inherits(V x,V proto);
    bool own(V obj,Key k,unsigned *flags=nullptr);
    bool has(V obj,Key k);
    bool remove(V obj,Key k,bool strict);
    V forInKeys(V obj);
    V forInCursor(V obj);
    V forInNext(V obj,V cursor,size_t index);
    V keys(V obj,bool hidden=false,bool snapshot=false,bool includeSymbols=false,bool symbolsOnly=false,bool skipIndices=false);
    void accessor(V obj,Key k,V getter,V setter,unsigned flags);
    V arguments(Slots args);
    V apply(V fn,V receiver,V list,V newConstructor=undef);
    size_t lengthOf(V x);
    size_t count(V x);
    V get(V x,Text name) { return read(x,key(name)); }
    void method(V x,Text name,Native impl,int arity=0,Probe probe=nullptr);
    std::vector<Probe> &probes=agent.probes;
    V tryString(Text s) {
        if(s.size()==1&&s.front()<256) return field(*codeUnits,s.front());
        if(ctx->available()<std::max<size_t>(2,1+(s.size()+1)/2)) return retryCall;
        V v=ctx->newString(s.size());
        if(!s.empty()) std::memcpy(data(v),s.data(),s.size()*sizeof(char32_t));
        return v;
    }
    V constructor(Type type,Text name,Native impl,int arity=1);
    std::unordered_map<uint64_t,int> &restricted=agent.restricted;
    int restrictedShape(int id,unsigned state);
    V restrictObject(V x,unsigned state);
    bool locked(V x,bool frozen);
    void installObjects();
    void installDynamic();
    V copyDataProperties(V target,V source,V excluded=undef);
    void installProxy();
    int proxyShape=0;
    V makeProxy(V target,V handler);
    V proxyCall(V fn,V receiver,Slots args,V newConstructor);
    V proxyRead(V obj,Key k,V receiver);
    bool proxySet(V obj,Key k,V value,V receiver);
    bool proxyHas(V obj,Key k);
    bool proxyDelete(V obj,Key k);
    std::vector<Key> proxyKeys(V obj);
    bool proxyOwn(V obj,Key k,Slots descriptor);
    bool proxyDefine(V obj,Key k,Slots descriptor);
    V proxyProto(V obj);
    bool proxySetProto(V obj,V proto);
    bool extensible(V obj);
    bool preventExtensions(V obj);
    V restrictProxy(V obj,unsigned state);
    bool proxyLocked(V obj,bool frozen);
    bool ordinaryInstanceOf(V x,V ctor);
    void installArrays();
    V projectedSort(V self,V plan,V order,bool selectors);
    void installTypedArrays();
    V typedSpecies(V &source,Slots args);
    V bytesModule(V bytes);
    V newUint8Array(size_t n);
    void installByteConversions();
    V decoratorOperation(Op op,Slots args);
    void nameMethod(V &fn,Key k,Text prefix={});
    V newBuffer(size_t n,V max=nil);
    V viewBuffer(V view);
    size_t externalBufferBytes();
    void discardBacking(V buffer);
    uint8_t* pinBuffer(V& buffer);
    V borrowedBuffer(uint8_t* data,size_t n,V owner);
    V mappedBuffer(std::shared_ptr<uint8_t> data,size_t n);
    void installBuffers();
    V *typedConstructors[size_t(Element::Count)]{}, *typedPrototypes[size_t(Element::Count)]{};
    bool numericIndex(Key k,uint32_t &index);
    V typedGet(V view,uint32_t index);
    void typedSet(V view,uint32_t index,V value);
    V *iteratorCtor=nullptr;
    void installIterators();
    V iterateValues(V items,V body,V global,V limit,bool close,V method=hole);
    void closeOnThrow(V &iter);
    // An abrupt iterator body triggers IteratorClose. A failure in
    // next(), done or value does not. Preserve the original exception
    // even if looking up or calling return also throws.
    template<class Body> void iteratorBody(V &iter,Body body) {
        ProtectedCall protect;
        try { body(); }
        catch(Signal &s) {
            Roots r(ctx);
            V &saved=r.keep(s.value);
            closeOnThrow(iter);
            s.value=saved;
            throw;
        } catch(const GuestError &) {
            closeOnThrow(iter);
            throw;
        }
    }
    enum class Iteration { Loop, Suspended, Pattern };
    V openIterator(V items,bool close,Iteration mode=Iteration::Loop);
    V iteratorStep(V cursor,bool suspended=false,bool readValue=true);
    V pattern(Op op,V &value);
    void closeIterator(V cursor,bool throwing);
    Signal closeTo(V depth,Signal signal);
    void suspendPatterns(V generator,V depth);
    void resumePatterns(V generator,V mode);
    V spread(Op operation,Slots args);
    void installJson();
    V parseJsonModule(V source);
    void installStrings();
    V unitMap(Slots entries);
    V translateUnits(V input,V start,V prefix,V table);
    void installNumbers();
    void installDates();
    void installTemporal();
    void installCollections();
    V collectionNext(V &iterator);
    V collectionSnapshot(V source);
    // PrivateElement records are attached by identity, even on frozen
    // receivers or proxies. They are never JS properties.
    V * &privateTable=agent.privateTable;
    V privateList(V receiver);
    V privateSlot(V receiver,V name);
    void addPrivate(V receiver,V name,V value);
    void addPrivateDefaults(V receiver,V env,size_t first,size_t count);
    V ensurePrivate(V receiver,V env);
    V getPrivate(V receiver,V name);
    V setPrivate(V receiver,V name,V value);
    V emptyCollection(Type t);
    bool hasEntry(V collection,V key);
    void insertEntry(V &target,Slots entry);
    void installRegexps();
    struct RegExpHook { Key key=0; int slot=-1; V id=undef; };
    RegExpHook matchHook, matchAllHook, searchHook, replaceHook, splitHook;
    Key speciesKey=0, unscopablesKey=0;
    V *regexpConstructor=nullptr, *regexpGuard=nullptr, *regexpPrograms=nullptr;
    V regexpShape=0, regexpCtorShape=0, regexpSpeciesId=undef;
    int regexpConstructorSlot=-1, regexpSpeciesSlot=-1;
    bool regexpAccessorsIntact=false;
    bool isRegExp(V value);
    V literalRegExp(V &source,V &flags);
    V execId=undef, testId=undef, regexpProtoShape=0;
    Key execKey=0;
    int execSlot=-1;
    V regexpCall(V id,V receiver,V subject);
    V probeExec(V receiver,V subject,size_t needed,uint64_t strings);
    V rejectPrefixes(V owner,V subject,V plan,unsigned depth,unsigned receiver);
    V *protos[size_t(Type::Count)]{};
    std::unordered_map<String,Key,TextHash,std::equal_to<>> &ids=agent.ids;
    std::unordered_map<Key,V *> &internedNames=agent.internedNames;
    std::vector<String> &names=agent.names;
    std::vector<Shape> &shapes=agent.shapes;
    std::vector<Native> &natives=agent.natives;
    V objectConstructorId=undef, proxyConstructorId=undef;
    VM(Context *ctx,Agent &agent):agent(agent),ctx(ctx),global(scheme_root(ctx)) {
        if(!agent.primary) agent.primary=this;
    }
    V prototype(Type t) { return *protos[size_t(t)]; }
    static constexpr size_t ropeThreshold=SC_ROPE_MIN;
    static constexpr size_t maxStringUnits=0x1fffffe8;
    V concatenate(V left,V right);
    V string(Text s);
    V ascii(std::string_view s);
    V stringOf(V x);
    double numeric(V x);
    V add(V x, V y);
    bool strictEqual(V x, V y);
    bool equal(V x, V y);
    // A direct-mapped front end for repeated ToPropertyKey lookups. The
    // characters are checked on every hit. Entries never hold heap pointers.
    std::array<Key,2048> recent{};
    std::array<Key,256> integerKeys{};
    Key intern(Text s);
    Key key(Text s) {
        size_t hash=s.empty()?0:s.front()*17+s.back()*71+s.size()*113;
        Key &cached=recent[hash&(recent.size()-1)];
        if(cached&&Text(names[cached-1])==s) return cached-1;
        Key k=intern(s);
        cached=k+1;
        return k;
    }
    Key keyOf(V v) {
        if(isStr(v)) return key(text(v));
        if(isFix(v)&&uint64_t(integer(v)+128)<integerKeys.size()) {
            Key &id=integerKeys[integer(v)+128];
            if(!id) id=key(text(stringOf(v)))+1;
            return id-1;
        }
        if(jsObject(v)) v=primitive(v,Hint::String);
        if(hasType(v,Type::Symbol)) return symbolKey(v);
        return key(text(stringOf(v)));
    }
    int transition(int shape, Key name, unsigned flags);
    // A shortcut to the canonical transition for a normal data property.
    // Cache the edge only. The key and source shape are both checked.
    struct DataEdge { int from=-1; Key key=0; int to=0; size_t slot=0; };
    std::array<DataEdge,2048> additions{};
    const DataEdge &dataEdge(int from,Key k) {
        DataEdge &edge=additions[(from*101u+k)&(additions.size()-1)];
        if(edge.from!=from||edge.key!=k) {
            int to=transition(from,k,0);
            const auto &layout=shapes[to];
            size_t index=layout.props.size()>shapes[from].props.size()?
                layout.props.size()-1:size_t(layout.find(k));
            edge={from,k,to,index};
        }
        return edge;
    }
    Shape &shape(V x) { return shapes[shapeIndex(field(x, ShapeId))]; }
    V object(Type t = Type::Object, int shape = 0, size_t space = 0);
    // Callers reserve enough space with available() and initialize all
    // entries and the named fields before the next allocation safepoint.
    V freshArray(size_t n,size_t capacity,int id,size_t slots) {
        V arr=ctx->allocate(SC_KIND_HOST_OBJECT,slots,1+Fields+slots);
        field(arr,Class)=fix(int(Type::Array));
        field(arr,ShapeId)=shapes[id].tag;
        field(arr,Proto)=prototype(Type::Array);
        field(arr,Properties)=field(arr,Payload)=field(arr,Extra)=undef;
        field(arr,Length)=fix(n);
        field(arr,Storage)=ctx->allocate(SC_KIND_VECTOR,capacity,1+capacity);
        return arr;
    }
    V array(size_t n, size_t capacity = 0, int shape = 0);
    V holeyArray(size_t n, size_t capacity=0);
    V sparseElement(V x, uint32_t index);
    void storeSparse(V &x, uint32_t index, V value);
    void sparseIndices(V x, std::vector<uint32_t> &out, uint32_t from=0);
    V arrayElement(V x, uint32_t index) {
        if(index>=length(x)) return hole;
        V store=field(x,Storage);
        if(index<size(store)) return field(store,index);
        return sparseElement(x,index);
    }
    V arrayOf(Slots args);
    // The inline and overflow forms use the same logical slot number.
    V &slot(V x, size_t i) {
        V props=field(x,Properties);
        return props==undef?field(x,Fields+i):field(props,i);
    }
    // Cache only layout facts, including failed lookups. Descriptor and
    // prototype changes always install a new shape or a new prototype.
    struct Location { int shape; Key key; int index; };
    std::array<Location,2048> locations{};
    int locate(V obj,Key name) {
        V tag=field(obj,ShapeId);
        if(!(tag&keyMask(name))) return -1;
        int id=shapeIndex(tag);
        Location &where=locations[(id*31u+name)&(locations.size()-1)];
        if(where.shape==id&&where.key==name) return where.index;
        int index=shapes[id].find(name);
        where={id,name,index};
        return index;
    }
    void growProperties(V &x,size_t capacity);
    void putSlot(V x, size_t i, V v);
    void declareVariable(V global, Key name, bool configurable);
    void instantiateVariables(V &scope, V &packet, size_t start, size_t functions, unsigned attrs);
    void define(V x, Key key, V value, unsigned flags = 0);
    void define(V x, Text s, V value, unsigned flags = 0) { define(x, key(s), value, flags); }
    V ownData(V x,Key k);
    V getName(V x,V cache);
    V getSuperName(V base,V cache,V receiver);
    V putName(V x,V cache,V value,bool strict);
    V set(V x,Key k,V value,bool strict,V cache=no);
    V get(V x, V k);
    V read(V x,Key k) {return read(x,k,x);}
    V read(V x,Key k,V receiver);
    bool reflectSet(V target,Key k,V value,V receiver);
    V put(V x, V k, V value, bool strict);
    uint32_t arrayLength(V value);
    bool resizeArray(V &obj,uint32_t n,bool strict,bool lock=false);
    V reserveArray(V &obj,size_t capacity);
    void indexSet(V x, uint32_t i, V v);
    V indexGet(V x, size_t i);
    V constructorPrototype(V &target,Type fallback=Type::Object,size_t variant=0);
    V function(V code, int arity, Text name, int mode=0);
    V builtin(Text name, Native native, int arity = 0);
    V call(V fn,V receiver,Slots args,V newConstructor=undef,bool initializedReceiver=false,bool tailCall=false);
    V init(V argv,V arithmetic);
    template<Op op> V perform(Slots args);
    V dispatch(Op op, Slots args);
};
V objectToString(VM &,V &,Slots,bool);
double readNumber(Element,const uint8_t *);
void writeNumber(Element,uint8_t *,double);
size_t bufferIndex(VM &,V);
std::pair<size_t,V> bufferLimits(VM &,Slots);
size_t relativeIndex(VM &,V,size_t,size_t);
V readBig(VM &,uint64_t n,bool sign);
uint64_t bigBits(VM &,V value);
// Descriptor fields are held on the Scheme stack. An omitted field is
// different from a present undefined, in particular for accessor updates.
enum DescriptorSlot { Enumerable, Configurable, Value, Writable, Getter, Setter, DescriptorSize };
void readDescriptor(VM &vm,V &desc,Slots out);
bool ownDescriptor(VM &vm,V obj,Key k,Slots out);
bool applyDescriptor(VM &vm,V &obj,Key k,Slots descriptor,bool strict=true);
V descriptorObject(VM &vm,Slots descriptor);
bool sameValue(VM &vm,V a,V b);
}
