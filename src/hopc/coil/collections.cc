#include "links.hh"
#include "js.hh"
#include <cstdlib>
namespace js {
namespace {
// Entries stay in insertion order. A serial number lets an iterator continue
// correctly if the caller deletes keys or clears and refills the collection.
constexpr size_t stride=3;
inline bool weak(V c) { return hasType(c,Type::WeakSet)||hasType(c,Type::WeakMap); }
inline bool isMap(V c) { return hasType(c,Type::Map)||hasType(c,Type::WeakMap); }
void check(V c) {
    if(!isMap(c)&&!hasType(c,Type::Set)&&!hasType(c,Type::WeakSet))
        throw GuestError(ErrorKind::Type,"invalid collection receiver");
}
V entry(V c,size_t i,bool value=false) {
    V *slot=data(field(c,Storage))+stride*i;
    if(weak(c)) return value?scheme_weak_value(slot[0]):scheme_weak_key(slot[0]);
    return slot[value];
}
// SameValueZero. After the identity test only primitive values with
// multiple possible representations can still match. Scheme strings
// are fixed-width, including any unpaired UTF-16 surrogates.
inline bool sameKey(VM &vm,V k,V other) {
    if(k==other) return true;
    if(isStr(k)) return isStr(other)&&text(k)==text(other);
    if(isNum(k)) {
        if(!isNum(other)) return false;
        double a=real(k),b=real(other);
        return a==b||(std::isnan(a)&&std::isnan(b));
    }
    return hasType(k,Type::BigInt)&&vm.strictEqual(k,other);
}
// Keep small collections packed. Larger collections retain the ordered
// triples but use a separate, GC-managed open-addressing index. The first
// index word counts all triples (including deleted slots). The remaining
// power-of-two words contain tagged positions, empty or deleted markers.
// No bucket stores a raw heap address.
constexpr size_t smallCapacity=8;
// The Scheme emitter probes the identity of the first eight triples.
static_assert(stride==3&&smallCapacity==8);
constexpr size_t missing=SIZE_MAX;
inline size_t used(V c) {
    V index=field(c,Payload);
    return index==undef?length(c):size_t(integer(field(index,0)));
}
// Keep the fixnum hash in sync with host-map-probe! in the AOT emitter.
static uint64_t mix(uint64_t h) {
    h^=h>>32;
    h*=0xd6e8feb86659fd93ULL;
    h^=h>>32;
    return h;
}
// A Number can arrive as a tagged integer or a boxed double. Use
// one representation of exact safe integers in the table. This also
// implements CanonicalizeKeyedCollectionKey on both signs of zero.
static V canonicalKey(V key) {
    if(is(key,SC_KIND_FLONUM)) {
        double d=real(key);
        if(std::abs(d)<=9007199254740991.&&double(int64_t(d))==d) return fix(int64_t(d));
    }
    return key;
}
static uint64_t hashKey(VM &vm,V key) {
    if(!isPtr(key)) return mix(key);
    if(isStr(key)) return TextHash{}(text(key));
    if(isNum(key)) {
        // A boxed double and a tagged integer can be SameValueZero.
        double d=real(key);
        if(std::isnan(d)) return mix(0x7ff8000000000000ULL);
        V normalized=canonicalKey(key);
        if(isFix(normalized)) return mix(normalized);
        return mix(std::bit_cast<uint64_t>(d));
    }
    if(hasType(key,Type::BigInt)) {
        V n=field(key,Payload);
        if(isFix(n)) return mix(n);
        return std::hash<std::string_view>{}({reinterpret_cast<char *>(data(n)),size(n)*sizeof(V)});
    }
    return mix(vm.identityHash(key));
}
struct Lookup { size_t pos, bucket; };
template<bool isWeak=false>
inline Lookup lookup(VM &vm,V c,V key) {
    V store=field(c,Storage), index=field(c,Payload);
    auto matches=[&](size_t pos) {
        V entry=field(store,stride*pos);
        if constexpr(isWeak) return scheme_weak_key(entry)==key;
        return sameKey(vm,key,entry);
    };
    if(index==undef) {
        for(size_t i=0;i<length(c);i++)
            if(matches(i)) return {i,0};
        return {missing,0};
    }
    size_t mask=size(index)-2;
    size_t i=hashKey(vm,key)&mask, deleted=0;
    for(;;i=(i+1)&mask) {
        V slot=field(index,i+1);
        if(slot==undef) return {missing,deleted?deleted:i+1};
        if(slot==hole) {
            if(!deleted) deleted=i+1;
        } else {
            size_t pos=integer(slot);
            if(matches(pos)) return {pos,i+1};
        }
    }
}
Lookup find(VM &vm,V c,V k) {
    check(c);
    if(!weak(c)) return lookup(vm,c,k);
    if(!jsObject(k)&&!hasType(k,Type::Symbol)) return {missing,0};
    return lookup<true>(vm,c,k);
}
void erase(VM &vm,V c,Lookup at) {
    V store=field(c,Storage);
    size_t start=stride*at.pos;
    if(at.bucket) {
        field(field(c,Payload),at.bucket)=hole;
        field(store,start)=hole;
        field(store,start+1)=undef;
    } else {
        size_t end=stride*(length(c)-1);
        if(vm.ctx->young(store))
            std::memmove(data(store)+start,data(store)+start+stride,(end-start)*sizeof(V));
        else
            for(size_t j=start;j<end;j++) vm.ctx->write(store,field(store,j),field(store,j+stride));
        std::fill_n(data(store)+end,stride,undef);
    }
    field(c,Length)=fix(length(c)-1);
}
void append(VM &vm,V self,V k,V v,size_t bucket) {
    V store=field(self,Storage);
    size_t n=used(self), pos=n*stride;
    vm.ctx->write(store,field(store,pos),k);
    vm.ctx->write(store,field(store,pos+1),v);
    field(store,pos+2)=field(self,Extra);
    if(bucket) {
        V index=field(self,Payload);
        field(index,bucket)=fix(n);
        field(index,0)=fix(n+1);
    }
    field(self,Extra)+=fix(1);
    field(self,Length)+=fix(1);
}
void grow(VM &vm,V &self) {
    Roots r(vm.ctx);
    bool isWeak=weak(self);
    size_t n=used(self), live=length(self);
    // The index contains no strong edge to a weak key. Collect cleared
    // ephemerons at capacity boundaries, not on each insertion. More
    // keys can die while allocating the replacement vectors below.
    if(isWeak) for(size_t i=0;i<n;i++) {
        V ephemeron=field(field(self,Storage),stride*i);
        if(ephemeron!=hole&&scheme_weak_key(ephemeron)==undef) --live;
    }
    size_t capacity=live*4<3*n?n:2*n;
    V &next=r.keep(vm.ctx->vector(capacity*stride));
    V index=vm.ctx->vector(1+2*capacity);
    V store=field(self,Storage);
    size_t dest=0;
    for(size_t i=0;i<n;i++) {
        V key=field(store,stride*i);
        if(key==hole) continue;
        if(isWeak) {
            key=scheme_weak_key(key);
            if(key==undef) continue;
        }
        size_t mask=2*capacity-1;
        size_t pos=hashKey(vm,key)&mask;
        while(field(index,pos+1)!=undef) pos=(pos+1)&mask;
        field(index,pos+1)=fix(dest);
        for(size_t j=0;j<stride;j++)
            vm.ctx->write(next,field(next,stride*dest+j),field(store,stride*i+j));
        ++dest;
    }
    field(index,0)=field(self,Length)=fix(dest);
    vm.ctx->write(self,field(self,Storage),next);
    vm.ctx->write(self,field(self,Payload),index);
}
enum class Action { Get, Has, Delete, Insert };
template<Type t,Action op>
V probe(VM &vm,V self,V key,V value) {
    if(!hasType(self,t)) return retryCall;
    Lookup hit=lookup(vm,self,key);
    if(hit.pos!=missing) {
        V store=field(self,Storage);
        if constexpr(op==Action::Get) return field(store,stride*hit.pos+1);
        if constexpr(op==Action::Has) return yes;
        if constexpr(op==Action::Delete) {
            erase(vm,self,hit);
            return yes;
        }
        if constexpr(t==Type::Map) vm.ctx->write(store,field(store,stride*hit.pos+1),value);
        return self;
    }
    if constexpr(op==Action::Get) return undef;
    if constexpr(op!=Action::Insert) return no;
    if(used(self)*stride>=size(field(self,Storage))) return retryCall;
    key=canonicalKey(key);
    append(vm,self,key,t==Type::Map?value:key,hit.bucket);
    return self;
}
template<Type t,Native fn>
V checked(VM &vm,V &self,Slots args,bool construct) {
    if(!hasType(self,t)) throw GuestError(ErrorKind::Type,"incompatible collection receiver");
    return fn(vm,self,args,construct);
}
void requireWeakKey(VM &vm,V k) {
    if(jsObject(k)) return;
    if(!hasType(k,Type::Symbol)) throw GuestError(ErrorKind::Type,"invalid weak collection key");
    if(vm.registeredSymbol(k))
        throw GuestError(ErrorKind::Type,"registered symbol in weak collection");
}
V insert(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &k=r.keep(canonicalKey(at(args))), &v=r.keep(isMap(self)?at(args,1):k);
    Lookup hit=find(vm,self,k);
    bool isWeak=weak(self);
    if(isWeak) {
        requireWeakKey(vm,k);
        k=scheme_ephemeron(vm.ctx,k,isMap(self)?v:yes);
        v=undef;
    }
    V store=field(self,Storage);
    if(hit.pos!=missing) {
        if(isWeak) vm.ctx->write(store,field(store,hit.pos*stride),k);
        else vm.ctx->write(store,field(store,hit.pos*stride+1),v);
        return self;
    }
    if(used(self)*stride>=size(store)) {
        grow(vm,self);
        hit=isWeak?lookup<true>(vm,self,args[0]):lookup(vm,self,k);
    }
    append(vm,self,k,v,hit.bucket);
    return self;
}
template<Type t>
V construct(VM &vm,V &,Slots args,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"collection constructor requires new");
    Roots r(vm.ctx);
    V &result=r.keep(vm.object(t));
    V items=vm.ctx->vector(stride*smallCapacity);
    vm.ctx->write(result,field(result,Storage),items);
    field(result,Extra)=fix(0);
    if(!nullish(at(args))) {
        V &add=r.keep(vm.get(result,isMap(result)?U"set":U"add"));
        if(!callable(add)) throw GuestError(ErrorKind::Type,"invalid collection adder");
        V method=vm.read(args[0],vm.iteratorKey);
        V &iter=r.keep(vm.call(method,args[0],{}));
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        V &next=r.keep(vm.get(iter,U"next"));
        V &step=r.keep(undef), &value=r.keep(undef);
        Slots p=r.slots(isMap(result)?2:1);
        for(;;) {
            step=vm.call(next,iter,{});
            if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
            if(truthy(vm.get(step,U"done"))) break;
            value=vm.get(step,U"value");
            vm.iteratorBody(iter,[&] {
                if(isMap(result)) {
                    if(!jsObject(value)) throw GuestError(ErrorKind::Type,"expected collection entry");
                    p[0]=vm.indexGet(value,0);
                    p[1]=vm.indexGet(value,1);
                } else p[0]=value;
                vm.call(add,result,p);
            });
        }
    }
    return result;
}
V fetch(VM &vm,V &self,Slots args,bool) {
    size_t i=find(vm,self,at(args)).pos;
    return i==missing?undef:entry(self,i,true);
}
V removeEntry(VM &vm,V &self,Slots args,bool) {
    Lookup hit=find(vm,self,at(args));
    if(hit.pos==missing) return no;
    erase(vm,self,hit);
    return yes;
}
size_t nextPosition(V c,V serial) {
    V store=field(c,Storage);
    size_t n=used(c), first=0, last=n;
    // Most iterations need a single direct access. If a delete compacted
    // the store, find the next live serial without restarting the walk.
    if(n&&serial>field(store,2)) {
        size_t offset=integer(serial-field(store,2));
        if(offset<n&&field(store,stride*offset+2)==serial) first=offset;
        else while(first<last) {
            size_t mid=first+(last-first)/2;
            if(field(store,stride*mid+2)<serial) first=mid+1;
            else last=mid;
        }
    }
    while(first<n&&field(store,stride*first)==hole) ++first;
    return first;
}
V forEach(VM &vm,V &self,Slots args,bool) {
    check(self);
    if(!callable(at(args))) throw GuestError(ErrorKind::Type,"invalid callback");
    Roots r(vm.ctx);
    Slots p=r.slots(3);
    p[2]=self;
    V serial=fix(0);
    for(;;) {
        size_t i=nextPosition(self,serial);
        if(i==used(self)) return undef;
        serial=field(field(self,Storage),stride*i+2)+fix(1);
        p[0]=entry(self,i,true);
        p[1]=entry(self,i);
        vm.call(args[0],at(args,1),p);
    }
}
// Both Map and WeakMap normalize and validate the key before invoking
// the callback. An existing undefined is a hit. The callback can clear,
// rehash or write the map, so no lookup result survives the call.
template<bool computed>
V getOrInsert(VM &vm,V &self,Slots args,bool) {
    if(computed&&!callable(at(args,1))) throw GuestError(ErrorKind::Type,"invalid callback");
    if(weak(self)) requireWeakKey(vm,at(args));
    Roots r(vm.ctx);
    Slots item=r.slots(2);
    item[0]=canonicalKey(at(args));
    Lookup hit=find(vm,self,item[0]);
    if(hit.pos!=missing) return entry(self,hit.pos,true);
    item[1]=computed?vm.call(args[1],undef,item.first(1)):at(args,1);
    insert(vm,self,item,false);
    return item[1];
}

struct InputIterator {
    V &iter, &advance, &step;
    InputIterator(VM &vm,Roots &r,V &source,V method)
        :iter(r.keep(vm.call(method,source,{}))),advance(r.keep(undef)),step(r.keep(undef)) {
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        advance=vm.read(iter,vm.nextKey);
    }
    bool next(VM &vm,V &value) {
        step=vm.call(advance,iter,{});
        if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
        if(truthy(vm.get(step,U"done"))) return false;
        value=vm.get(step,U"value");
        return true;
    }
    void close(VM &vm) {
        V method=vm.get(iter,U"return");
        if(!nullish(method)&&!jsObject(vm.call(method,iter,{})))
            throw GuestError(ErrorKind::Type,"iterator.return must return an object");
    }
};

template<bool map>
V groupBy(VM &vm,V &,Slots args,bool) {
    if(nullish(at(args))) throw GuestError(ErrorKind::Type,"invalid groupBy source");
    if(!callable(at(args,1))) throw GuestError(ErrorKind::Type,"invalid groupBy callback");
    Roots r(vm.ctx);
    V &source=args[0];
    V method=vm.read(source,vm.iteratorKey);
    InputIterator input(vm,r,source,method);
    V &result=r.keep(map?vm.emptyCollection(Type::Map):vm.object());
    if(!map) field(result,Proto)=nil;
    Slots p=r.slots(2), group=r.slots(2);
    size_t index=0;
    for(;;) {
        if(index==9007199254740991ULL) {
            vm.closeOnThrow(input.iter);
            throw GuestError(ErrorKind::Type,"too many elements");
        }
        if(!input.next(vm,p[0])) break;
        p[1]=fix(index++);
        vm.iteratorBody(input.iter,[&] {
            group[0]=vm.call(args[1],undef,p);
            if constexpr(map) {
                auto hit=lookup(vm,result,group[0]);
                if(hit.pos!=missing) group[1]=entry(result,hit.pos,true);
                else {
                    group[1]=vm.array(0);
                    insert(vm,result,group,false);
                }
            } else {
                Key name=vm.keyOf(group[0]);
                int slot=vm.locate(result,name);
                if(slot>=0) group[1]=vm.slot(result,slot);
                else {
                    group[1]=vm.array(0);
                    vm.define(result,name,group[1]);
                }
            }
            vm.indexSet(group[1],length(group[1]),p[0]);
        });
    }
    return result;
}

enum class SetOp { Union, Difference, Intersection, SymmetricDifference, Disjoint, Subset, Superset };

// Work directly on Set data, independent of overrides of the receiver's
// constructor, species, add, delete and has. GetSetRecord observes the
// other side's properties in order and captures both method values.
template<SetOp op>
V setOperation(VM &vm,V &self,Slots args,bool) {
    constexpr bool disjoint=op==SetOp::Disjoint, subset=op==SetOp::Subset, superset=op==SetOp::Superset;
    constexpr bool predicate=disjoint||subset||superset;
    constexpr bool difference=op==SetOp::Difference, intersection=op==SetOp::Intersection;
    constexpr bool combine=op==SetOp::Union||op==SetOp::SymmetricDifference;
    if(!hasType(self,Type::Set)) throw GuestError(ErrorKind::Type,"invalid Set receiver");
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"expected set-like object");
    Roots r(vm.ctx);
    V &other=args[0];
    double n=vm.numeric(vm.get(other,U"size"));
    if(std::isnan(n)) throw GuestError(ErrorKind::Type,"invalid set size");
    n=integral(n);
    if(n<0) throw GuestError(ErrorKind::Range,"negative set size");
    V &has=r.keep(vm.get(other,U"has"));
    if(!callable(has)) throw GuestError(ErrorKind::Type,"expected has method");
    V &keys=r.keep(vm.get(other,U"keys"));
    if(!callable(keys)) throw GuestError(ErrorKind::Type,"expected keys method");
    if((subset&&length(self)>n)||(superset&&length(self)<n)) return no;
    V &out=r.keep(predicate?undef:vm.emptyCollection(Type::Set));
    Slots item=r.slots(1);
    auto copy=[&] {
        for(size_t i=0;i<used(self);++i) {
            item[0]=entry(self,i);
            if(item[0]!=hole) insert(vm,out,item,false);
        }
    };
    if constexpr(difference) copy();
    if(subset||((difference||disjoint||intersection)&&length(self)<=n)) {
        // Difference traverses its snapshot. Other operations must see
        // deletions and additions made by has(), even after compaction.
        V &scan=difference?out:self;
        V serial=fix(0);
        for(;;) {
            size_t pos=nextPosition(scan,serial);
            if(pos==used(scan)) break;
            serial=field(field(scan,Storage),pos*stride+2)+fix(1);
            item[0]=entry(scan,pos);
            bool matches=truthy(vm.call(has,other,item));
            if((disjoint&&matches)||(subset&&!matches)) return no;
            if(intersection&&matches) insert(vm,out,item,false);
            if(difference&&matches) removeEntry(vm,out,item,false);
        }
    } else {
        InputIterator input(vm,r,other,keys);
        // keys() and its next getter run before the copy for union
        // and symmetric difference and after the copy for difference.
        if constexpr(combine) copy();
        while(input.next(vm,item[0])) {
            if constexpr(difference) removeEntry(vm,out,item,false);
            else if constexpr(op==SetOp::Union) insert(vm,out,item,false);
            else {
                bool present=lookup(vm,self,item[0]).pos!=missing;
                if((disjoint&&present)||(superset&&!present)) {
                    input.close(vm);
                    return no;
                }
                if(intersection&&present) insert(vm,out,item,false);
                if constexpr(op==SetOp::SymmetricDifference) {
                    if(present) removeEntry(vm,out,item,false);
                    else insert(vm,out,item,false);
                }
            }
        }
    }
    return predicate?yes:out;
}
template<int which>
V iterate(VM &vm,V &self,Slots,bool) {
    check(self);
    V it=vm.object(hasType(self,Type::Map)?Type::MapIterator:Type::SetIterator);
    field(it,Storage)=self;
    field(it,Extra)=fix(which);
    return it;
}
}
V VM::collectionNext(V &iterator) {
    Roots r(ctx);
    V &src=r.keep(field(iterator,Storage)), &value=r.keep(undef);
    size_t pos=nextPosition(src,field(iterator,Length));
    bool done=pos==used(src);
    if(done) field(iterator,Storage)=undef;
    else {
        field(iterator,Length)=field(field(src,Storage),pos*stride+2)+fix(1);
        auto kind=integer(field(iterator,Extra));
        if(kind==2) {
            Slots entries=r.slots(2);
            entries[0]=entry(src,pos);
            entries[1]=entry(src,pos,true);
            value=arrayOf(entries);
        } else value=entry(src,pos,kind==1);
    }
    V &result=r.keep(object(Type::Object,0,2));
    define(result,U"value",value);
    define(result,U"done",boolean(done));
    return result;
}
// Structured clone copies the internal slots, independent of overrides
// of the public iterator, add or set methods.
// Bypass JavaScript methods for the private map of sparse indices.
// A missing entry is a hole, distinct from a stored undefined value.
V VM::sparseElement(V x,uint32_t index) {
    V map=field(x,Payload);
    if(map==undef) return hole;
    auto hit=lookup(*this,map,fix(index));
    return hit.pos==missing?hole:entry(map,hit.pos,true);
}
void VM::storeSparse(V &x,uint32_t index,V value) {
    V map=field(x,Payload);
    if(value==hole) {
        if(map==undef) return;
        auto hit=lookup(*this,map,fix(index));
        if(hit.pos!=missing) erase(*this,map,hit);
        if(!length(map)) field(x,Payload)=undef;
        return;
    }
    Roots r(ctx);
    Slots items=r.slots(2);
    items[0]=fix(index);
    items[1]=value;
    V &target=r.keep(map);
    if(target==undef) {
        target=emptyCollection(Type::Map);
        ctx->write(x,field(x,Payload),target);
    }
    insertEntry(target,items);
}
void VM::sparseIndices(V x,std::vector<uint32_t> &out,uint32_t from) {
    V map=field(x,Payload);
    if(map==undef) return;
    for(size_t i=0,n=used(map);i<n;++i) {
        V k=entry(map,i);
        if(k!=hole&&integer(k)>=from) out.push_back(uint32_t(integer(k)));
    }
}
V VM::collectionSnapshot(V source) {
    Roots r(ctx);
    const bool iterator=hasType(source,Type::SetIterator)||hasType(source,Type::MapIterator);
    V &src=r.keep(iterator ? field(source,Storage) : source);
    if(src==undef) return array(0);
    const int mode=iterator ? int(integer(field(source,Extra))) : (isMap(src)?2:0);
    const size_t from=iterator ? nextPosition(src,field(source,Length)) : 0;
    V &out=r.keep(array(length(src)*(mode==2?2:1)));
    size_t j=0;
    for(size_t i=from;i<used(src);i++) {
        if(field(field(src,Storage),i*stride)==hole) continue;
        V key=entry(src,i);
        if(weak(src)&&key==undef) continue;
        indexSet(out,j++,mode==1&&isMap(src)?entry(src,i,true):key);
        if(mode==2) indexSet(out,j++,isMap(src)?entry(src,i,true):key);
    }
    if(j!=length(out)) resizeArray(out,j,true);
    return out;
}
// A receiver owns its private elements through an ephemeron. A value
// (including a method's closure) may itself refer back to the receiver.
// Never consult the public WeakMap methods or invoke any proxy trap.
V VM::privateList(V receiver) {
    if(!jsObject(receiver)) throw GuestError(ErrorKind::Type,"private name requires an object");
    if(!privateTable) return undef;
    auto pos=lookup<true>(*this,*privateTable,receiver).pos;
    return pos==missing?undef:entry(*privateTable,pos,true);
}
// Each class evaluation has an independent layout. A receiver can be
// initialized by several classes in the same inheritance chain or by
// constructors which return an existing object. Only the layouts are
// searched. Within one layout every private name has a constant offset.
// The hole distinguishes an absent element from a field set to undefined.
enum PrivateEntry { Link, Environment, Contents };
static V privateStorage(V cell,V env) {
    if(cell!=undef)
        for(V node=field(cell,0);node!=undef;node=field(node,Link))
            if(field(node,Environment)==env) return node;
    return undef;
}
static V &privateValue(V node,V name) {
    return field(node,Contents+integer(field(name,PrivateIndex)));
}
V VM::privateSlot(V receiver,V name) {
    V node=privateStorage(privateList(receiver),field(name,PrivateEnvironment));
    return node!=undef&&privateValue(node,name)!=hole?node:undef;
}
V VM::ensurePrivate(V receiver,V environment) {
    Roots r(ctx);
    V &obj=r.keep(receiver), &env=r.keep(environment);
    // The private-extensibility proposal changes the semantics of
    // stamping an object returned by a base constructor. Opt in per VM
    // process, leaving existing ECMAScript code free to stamp frozen data.
    static const bool checkExtensibility=std::getenv("SCHEME_JS_PRIVATE_EXTENSIBILITY")!=nullptr;
    if(checkExtensibility&&!extensible(obj))
        throw GuestError(ErrorKind::Type,"cannot add a private element to a non-extensible object");
    V &cell=r.keep(privateList(obj));
    if(cell==undef) {
        if(!privateTable) {
            V unused=undef;
            privateTable=scheme_root(ctx);
            *privateTable=undef;
            V table=construct<Type::WeakMap>(*this,unused,{},true);
            ctx->write(V(privateTable),*privateTable,table);
        }
        cell=ctx->vector(1);
        Slots pair=r.slots(2);
        pair[0]=obj;
        pair[1]=cell;
        insert(*this,*privateTable,pair,false);
    }
    V node=privateStorage(cell,env);
    if(node==undef) {
        node=ctx->vector(Contents+size(env),hole);
        field(node,Link)=field(cell,0);
        field(node,Environment)=env;
        ctx->write(cell,field(cell,0),node);
    }
    return node;
}
void VM::addPrivateDefaults(V receiver,V env,size_t first,size_t count) {
    if(first>size(env)||count>size(env)-first)
        throw std::logic_error("private fields outside class layout");
    V node=ensurePrivate(receiver,env);
    for(size_t i=first;i<first+count;i++) {
        V &slot=field(node,Contents+i);
        if(slot!=hole) throw GuestError(ErrorKind::Type,"duplicate private element");
        slot=undef;
    }
}
void VM::addPrivate(V receiver,V name,V value) {
    Roots r(ctx);
    V &key=r.keep(name), &v=r.keep(value);
    V node=ensurePrivate(receiver,field(key,PrivateEnvironment));
    if(privateValue(node,key)!=hole) {
        throw GuestError(ErrorKind::Type,"duplicate private element");
    }
    ctx->write(node,privateValue(node,key),v);
}
// Private identifiers retain their lexical owner. Looking at the
// receiver here would invoke traps or describe an unrelated class.
static GuestError privateReceiverError(V name,bool writing) {
    if(field(name,PrivateFunction)!=undef || field(name,PrivateGetter)!=undef ||
       field(name,PrivateSetter)!=undef) {
        auto owner=utf8(text(field(name,PrivateOwner)));
        return GuestError(ErrorKind::Type,(field(name,PrivateStatic)==yes?
            "Receiver must be class ":"Receiver must be an instance of class ")+owner);
    }
    auto label=utf8(text(field(name,PrivateLabel)));
    return GuestError(ErrorKind::Type,(writing?"Cannot write private member "+label+" to ":
        "Cannot read private member "+label+" from ")+"an object whose class did not declare it");
}
V VM::getPrivate(V receiver,V name) {
    V node=privateSlot(receiver,name);
    if(node==undef) throw privateReceiverError(name,false);
    if(field(name,PrivateFunction)!=undef) return field(name,PrivateFunction);
    if(field(name,PrivateGetter)!=undef) return call(field(name,PrivateGetter),receiver,{});
    if(field(name,PrivateSetter)!=undef) throw GuestError(ErrorKind::Type,"'"+utf8(text(field(name,PrivateLabel)))+"' was defined without a getter");
    return privateValue(node,name);
}
V VM::setPrivate(V receiver,V name,V value) {
    V node=privateSlot(receiver,name);
    if(node==undef) throw privateReceiverError(name,true);
    if(field(name,PrivateSetter)!=undef) {
        Roots r(ctx);
        V &v=r.keep(value);
        call(field(name,PrivateSetter),receiver,{&v,1});
        return v;
    }
    if(field(name,PrivateFunction)!=undef)
        throw GuestError(ErrorKind::Type,"Private method '"+utf8(text(field(name,PrivateLabel)))+"' is not writable");
    if(field(name,PrivateGetter)!=undef)
        throw GuestError(ErrorKind::Type,"'"+utf8(text(field(name,PrivateLabel)))+"' was defined without a setter");
    ctx->write(node,privateValue(node,name),value);
    return value;
}

V VM::emptyCollection(Type t) {
    V receiver=undef;
    return t==Type::Map?construct<Type::Map>(*this,receiver,{},true):
                        construct<Type::Set>(*this,receiver,{},true);
}
bool VM::hasEntry(V collection,V key) {
    return lookup(*this,collection,canonicalKey(key)).pos!=missing;
}
void VM::insertEntry(V &target,Slots entry) { insert(*this,target,entry,false); }
// A WeakRef must keep its target alive through the current job and
// its microtasks. Deduplicate repeated dereferences in an internal Set.
// The ephemeron itself retains no strong edge to the target.
void VM::keepAlive(V &target) {
    if(*keptAlive==undef) {
        V set=emptyCollection(Type::Set);
        ctx->write(V(keptAlive),*keptAlive,set);
    }
    insert(*this,*keptAlive,{&target,1},false);
}
namespace {
enum Registration { Target, Held, Token, CellSize };

// Registry storage and the VM's list of weak registry references are
// private dense arrays. Removal may permute the remaining registrations.
void eraseCell(VM &vm,V list,size_t i) {
    V elements=field(list,Storage);
    size_t last=length(list)-1;
    if(i!=last) vm.ctx->write(elements,field(elements,i),field(elements,last));
    field(elements,last)=hole;
    field(list,Length)=fix(last);
}

V newRegistry(VM &vm,V &,Slots args,bool construct) {
    if(!construct||!callable(at(args)))
        throw GuestError(ErrorKind::Type,"invalid FinalizationRegistry constructor");
    Roots r(vm.ctx);
    V &registry=r.keep(vm.object(Type::FinalizationRegistry));
    field(registry,Payload)=args[0];
    V cells=vm.array(0);
    vm.ctx->write(registry,field(registry,Storage),cells);
    if(!vm.registries) {
        vm.registries=scheme_root(vm.ctx);
        V list=vm.array(0);
        vm.ctx->write(V(vm.registries),*vm.registries,list);
    }
    // A cleanup callback is retained by its registry, never by the VM
    // after the registry itself becomes unreachable.
    V weak=scheme_ephemeron(vm.ctx,registry,yes);
    vm.indexSet(*vm.registries,length(*vm.registries),weak);
    return registry;
}

V registerTarget(VM &vm,V &self,Slots args,bool) {
    if(!hasType(self,Type::FinalizationRegistry))
        throw GuestError(ErrorKind::Type,"invalid FinalizationRegistry receiver");
    requireWeakKey(vm,at(args));
    if(args[0]==at(args,1)) throw GuestError(ErrorKind::Type,"target cannot be held directly");
    if(at(args,2)!=undef) requireWeakKey(vm,args[2]);
    Roots r(vm.ctx);
    V &target=r.keep(scheme_ephemeron(vm.ctx,args[0],yes));
    V &token=r.keep(at(args,2)==undef?undef:scheme_ephemeron(vm.ctx,args[2],yes));
    V cell=vm.ctx->vector(CellSize);
    field(cell,Target)=target;
    field(cell,Held)=at(args,1);
    field(cell,Token)=token;
    V list=field(self,Storage);
    vm.indexSet(list,length(list),cell);
    return undef;
}

V unregisterTarget(VM &vm,V &self,Slots args,bool) {
    if(!hasType(self,Type::FinalizationRegistry))
        throw GuestError(ErrorKind::Type,"invalid FinalizationRegistry receiver");
    requireWeakKey(vm,at(args));
    V list=field(self,Storage);
    size_t before=length(list);
    for(size_t i=0;i<length(list);) {
        V token=field(field(field(list,Storage),i),Token);
        if(token!=undef&&scheme_weak_key(token)==args[0]) eraseCell(vm,list,i);
        else ++i;
    }
    return boolean(before!=length(list));
}
}

// Run cleanup jobs only after a microtask checkpoint. The collector
// clears weak references atomically and never calls guest code itself.
void VM::cleanupRegistries() {
    size_t remaining=length(*registries);
    for(size_t i=0;remaining&&i<length(*registries);--remaining) {
        Roots roots(ctx);
        V weak=field(field(*registries,Storage),i);
        V &registry=roots.keep(scheme_weak_key(weak));
        if(registry==undef) {
            eraseCell(*this,*registries,i);
            continue;
        }
        ++i;
        V &list=roots.keep(field(registry,Storage)), &held=roots.keep(undef);
        bool ran=false;
        // Remove each cell before invoking its callback. The callback
        // can unregister other cells, append cells or trigger another GC.
        size_t budget=length(list);
        for(size_t j=0;budget&&j<length(list);--budget) {
            V cell=field(field(list,Storage),j);
            if(scheme_weak_key(field(cell,Target))!=undef) { ++j; continue; }
            held=field(cell,Held);
            eraseCell(*this,list,j);
            call(field(registry,Payload),undef,{&held,1});
            held=undef;
            ran=true;
        }
        if(ran) microtaskCheckpoint();
    }
}

void VM::installCollections() {
    constructor(Type::FinalizationRegistry,U"FinalizationRegistry",newRegistry,1);
    V &registry=*protos[int(Type::FinalizationRegistry)];
    V label=ascii("FinalizationRegistry");
    define(registry,tagKey,label,ReadOnly|Hidden);
    method(registry,U"register",registerTarget,2);
    method(registry,U"unregister",unregisterTarget,1);
    if(primary()) {
        keptAlive=scheme_root(ctx);
        *keptAlive=undef;
    } else keptAlive=agent.primary->keptAlive;
    constructor(Type::WeakRef,U"WeakRef",[](VM &vm,V &,Slots args,bool construct) {
        if(!construct) throw GuestError(ErrorKind::Type,"WeakRef requires new");
        requireWeakKey(vm,at(args));
        vm.keepAlive(args[0]);
        Roots r(vm.ctx);
        V &ref=r.keep(vm.object(Type::WeakRef));
        V cell=scheme_ephemeron(vm.ctx,args[0],yes);
        vm.ctx->write(ref,field(ref,Storage),cell);
        return ref;
    },1);
    V &weakRef=*protos[int(Type::WeakRef)];
    V tag=ascii("WeakRef");
    define(weakRef,tagKey,tag,ReadOnly|Hidden);
    method(weakRef,U"deref",[](VM &vm,V &self,Slots,bool) {
        if(!hasType(self,Type::WeakRef)) throw GuestError(ErrorKind::Type,"invalid WeakRef receiver");
        Roots r(vm.ctx);
        V &target=r.keep(scheme_weak_key(field(self,Storage)));
        if(target!=undef) vm.keepAlive(target);
        return target;
    });
    auto install=[&]<Type t>(Text name) {
        constexpr bool map=t==Type::Map||t==Type::WeakMap;
        constexpr bool strong=t==Type::Map||t==Type::Set;
        Roots r(ctx);
        V &ctor=r.keep(constructor(t,name,construct<t>,0));
        V &p=*protos[int(t)];
        V label=string(name);
        define(p,tagKey,label,ReadOnly|Hidden);
        method(p,map?U"set":U"add",checked<t,insert>,map?2:1,strong?probe<t,Action::Insert>:nullptr);
        if constexpr(map) {
            method(p,U"get",checked<t,fetch>,1,strong?probe<t,Action::Get>:nullptr);
            method(p,U"getOrInsert",checked<t,getOrInsert<false>>,2);
            method(p,U"getOrInsertComputed",checked<t,getOrInsert<true>>,2);
        }
        method(p,U"has",[](VM &vm,V &self,Slots args,bool){
            if(!hasType(self,t)) throw GuestError(ErrorKind::Type,"incompatible collection receiver");
            return boolean(find(vm,self,at(args)).pos!=missing);
        },1,strong?probe<t,Action::Has>:nullptr);
        method(p,U"delete",checked<t,removeEntry>,1,strong?probe<t,Action::Delete>:nullptr);
        if constexpr(!strong) return;
        V getter=builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){return self;});
        accessor(ctor,speciesKey,getter,undef,Hidden);
        if constexpr(map) method(ctor,U"groupBy",groupBy<true>,2);
        else {
            method(p,U"difference",setOperation<SetOp::Difference>,1);
            method(p,U"intersection",setOperation<SetOp::Intersection>,1);
            method(p,U"union",setOperation<SetOp::Union>,1);
            method(p,U"symmetricDifference",setOperation<SetOp::SymmetricDifference>,1);
            method(p,U"isSubsetOf",setOperation<SetOp::Subset>,1);
            method(p,U"isSupersetOf",setOperation<SetOp::Superset>,1);
            method(p,U"isDisjointFrom",setOperation<SetOp::Disjoint>,1);
        }
        V sz=builtin(U"get size",[](VM &,V &self,Slots,bool){
            if(!hasType(self,t)) throw GuestError(ErrorKind::Type,"incompatible collection receiver");
            return field(self,Length);
        });
        accessor(p,key(U"size"),sz,undef,Hidden);
        method(p,U"clear",[](VM &,V &self,Slots,bool) {
            if(!hasType(self,t)) throw GuestError(ErrorKind::Type,"incompatible collection receiver");
            std::fill_n(data(field(self,Storage)),used(self)*stride,undef);
            V index=field(self,Payload);
            if(index!=undef) {
                std::fill_n(data(index)+1,size(index)-1,undef);
                field(index,0)=fix(0);
            }
            field(self,Length)=fix(0);
            return undef;
        });
        method(p,U"forEach",checked<t,forEach>,1);
        method(p,U"entries",checked<t,iterate<2>>);
        method(p,U"values",checked<t,iterate<1>>);
        V iter=get(p,map?U"entries":U"values");
        define(p,iteratorKey,iter,Hidden);
        if constexpr(map) method(p,U"keys",checked<t,iterate<0>>);
        else define(p,U"keys",iter,Hidden);
    };
    method(get(*global,U"Object"),U"groupBy",groupBy<false>,2);
    install.operator()<Type::Map>(U"Map");
    install.operator()<Type::Set>(U"Set");
    install.operator()<Type::WeakMap>(U"WeakMap");
    install.operator()<Type::WeakSet>(U"WeakSet");
}
}

namespace js {
extern "C" void scheme_js_collections(VM &vm) { vm.installCollections(); }
}
