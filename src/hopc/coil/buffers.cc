#include "js.hh"
#include <sys/mman.h>

namespace js {
BufferAudit::~BufferAudit() {
    if(!allocations.empty()) std::terminate();
}
void BufferAudit::add(const void* address,size_t bytes) {
    if(!allocations.emplace(address,bytes).second) std::terminate();
}
void BufferAudit::remove(const void* address,size_t bytes) {
    auto it=allocations.find(address);
    if(it==allocations.end()||it->second!=bytes) std::terminate();
    allocations.erase(it);
}
size_t bufferIndex(VM &vm,V value) {
    double n=integral(vm.numeric(value));
    // ToIndex accepts the full safe integer range. The implementation's
    // storage bound belongs to allocation, after observable coercions.
    if(n<0||n>9007199254740991.) throw GuestError(ErrorKind::Range,"invalid buffer size or offset");
    return size_t(n);
}
std::pair<size_t,V> bufferLimits(VM &vm,Slots args) {
    size_t n=bufferIndex(vm,at(args));
    V options=at(args,1);
    V value=jsObject(options)?vm.get(options,U"maxByteLength"):undef;
    if(value==undef) return {n,nil};
    size_t max=bufferIndex(vm,value);
    if(n>max) throw GuestError(ErrorKind::Range,"initial length exceeds maximum");
    return {n,fix(max)};
}
size_t relativeIndex(VM &vm,V value,size_t n,size_t fallback) {
    if(value==undef) return fallback;
    double i=integral(vm.numeric(value));
    return size_t(std::clamp(i<0?i+n:i,0.,double(n)));
}
// Keep large backing stores out of both semispaces. The weak key is a
// token, so ArrayBuffer.transfer() can move ownership without allocating
// another mapping. No address is retained after its token dies.
size_t VM::externalBufferBytes() {
    size_t live=0;
    for(size_t i=0;i<agent.largeBuffers.size();++i) {
        auto& block=agent.largeBuffers[i];
        if(!block.data) continue;
        if(scheme_weak_key(indexGet(*agent.bufferKeys,i))==undef) block={};
        else live+=block.size;
    }
    return live;
}
void VM::discardBacking(V buffer) {
    V key=field(buffer,Payload);
    if(is(key,SC_KIND_VECTOR)) {
        agent.largeBuffers.at(integer(field(key,0)))={};
        field(buffer,Payload)=undef;
    }
}
namespace {
V externalBlock(VM& vm,V& buffer,size_t n,uint8_t* borrowed=nullptr,V owner=undef,
                std::shared_ptr<uint8_t> store={}) {
    Roots roots(vm.ctx);
    V& lease=roots.keep(owner);
    auto& a=vm.agent;
    // External pressure is invisible to the bump allocator. Bound the
    // amount allocated between opportunities to reclaim dead stores.
    if(a.bytesSinceCollection>=128u*1024*1024) {
        scheme_collect(vm.ctx);
        a.bytesSinceCollection=0;
    }
    vm.externalBufferBytes();
    if(borrowed) {
        // The embedder owns this span. Retain its JS lease through a
        // transfer, releasing it only when the last backing store dies.
        store=std::shared_ptr<uint8_t>(std::shared_ptr<uint8_t>{},borrowed);
    } else if(!store) {
        if(n>=32u*1024*1024) {
            void* memory=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
            if(memory==MAP_FAILED) throw GuestError(ErrorKind::Range,"Array buffer allocation failed");
            store={static_cast<uint8_t*>(memory),[n](uint8_t* p){munmap(p,n);}};
        } else {
            store={new uint8_t[std::max(n,size_t(1))](),std::default_delete<uint8_t[]>()};
        }
        if(auto audit=a.bufferAudit) {
            auto p=store.get();
            audit->add(p,n);
            store={p,[audit,n,owner=std::move(store)](uint8_t* address) {
                audit->remove(address,n);
            }};
        }
        auto copy=std::min(rawLength(buffer),n);
        if(copy) std::memcpy(store.get(),storageBytes(buffer),copy);
    }
    auto memory=store.get();
    if(!a.bufferKeys) {
        a.bufferKeys=scheme_root(vm.ctx);
        vm.ctx->write(V(a.bufferKeys),*a.bufferKeys,vm.array(0));
    }
    size_t id=0;
    while(id<a.largeBuffers.size()&&a.largeBuffers[id].data) ++id;
    if(id==a.largeBuffers.size()) a.largeBuffers.emplace_back();
    V& key=roots.keep(vm.ctx->vector(borrowed?2:1));
    field(key,0)=fix(id);
    if(borrowed) vm.ctx->write(key,field(key,1),lease);
    V weak=scheme_ephemeron(vm.ctx,key,undef);
    vm.indexSet(*a.bufferKeys,id,weak);
    vm.discardBacking(buffer);
    vm.ctx->write(buffer,field(buffer,Payload),key);
    a.largeBuffers[id]={std::move(store),n};
    a.bytesSinceCollection+=n;
    return V(memory);
}
void requireBuffer(V v) {
    if(!hasType(v,Type::ArrayBuffer)) throw GuestError(ErrorKind::Type,"ArrayBuffer receiver expected");
}
void attached(V v) {
    if(detached(v)) throw GuestError(ErrorKind::Type,"detached ArrayBuffer");
}
void requireView(V v) {
    if(!hasType(v,Type::DataView)) throw GuestError(ErrorKind::Type,"DataView receiver expected");
}
void resizeBlock(VM &vm,V &buffer,size_t n) {
    // Obtain both addresses after allocation. Shrinking drops the old
    // tail, so later growth cannot expose bytes beyond the old length.
    if(n>=32u*1024*1024 || vm.agent.bufferAudit) {
        V memory=externalBlock(vm,buffer,n);
        field(buffer,Storage)=memory;
        field(buffer,Length)=fix(n);
        return;
    }
    V block=vm.ctx->allocate(SC_KIND_BYTEVECTOR,n,1+(n+7)/8);
    auto p=reinterpret_cast<uint8_t *>(data(block));
    size_t copy=std::min(rawLength(buffer),n);
    if(copy) std::memcpy(p,storageBytes(buffer),copy);
    std::memset(p+copy,0,n-copy);
    vm.discardBacking(buffer);
    vm.ctx->write(buffer,field(buffer,Storage),block);
    field(buffer,Length)=fix(n);
}
V createBuffer(VM &vm,V &target,Slots args,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"ArrayBuffer constructor requires new");
    auto [n,max]=bufferLimits(vm,args);
    Roots r(vm.ctx);
    V &proto=r.keep(vm.constructorPrototype(target,Type::ArrayBuffer));
    V obj=vm.newBuffer(n,max);
    if(jsObject(proto)) vm.ctx->write(obj,field(obj,Proto),proto);
    return obj;
}
V resize(VM &vm,V &self,Slots args,bool) {
    if(!resizable(self)) throw GuestError(ErrorKind::Type,"resizable ArrayBuffer expected");
    size_t n=bufferIndex(vm,at(args));
    attached(self);
    if(n>size_t(integer(field(self,Extra)))) throw GuestError(ErrorKind::Range,"size exceeds maximum");
    if(n!=rawLength(self)) resizeBlock(vm,self,n);
    return undef;
}
template<bool fixed,bool immutable=false>
V transfer(VM &vm,V &self,Slots args,bool) {
    requireBuffer(self);
    size_t n=at(args)==undef?rawLength(self):bufferIndex(vm,args[0]);
    attached(self);
    if(immutableBuffer(self)) throw GuestError(ErrorKind::Type,"immutable ArrayBuffer");
    if(keyedBuffer(self))
        throw GuestError(ErrorKind::Type,"ArrayBuffer is not detachable and could not be cloned.");
    V max=immutable?yes:!fixed&&resizable(self)?field(self,Extra):nil;
    V out;
    if(n==rawLength(self)) {
        out=vm.object(Type::ArrayBuffer);
        field(out,Storage)=field(self,Storage);
        field(out,Payload)=field(self,Payload);
        field(self,Payload)=undef;
        field(out,Extra)=max;
        field(out,Length)=fix(n);
    } else {
        out=vm.newBuffer(n,max);
        size_t copy=std::min(n,rawLength(self));
        if(copy) std::memcpy(storageBytes(out),storageBytes(self),copy);
    }
    vm.discardBacking(self);
    field(self,Storage)=undef;
    field(self,Length)=fix(0);
    return out;
}
V sliceBuffer(VM &vm,V &self,Slots args,bool) {
    requireBuffer(self);
    attached(self);
    Roots r(vm.ctx);
    size_t n=rawLength(self),start=relativeIndex(vm,at(args),n,0);
    size_t end=relativeIndex(vm,at(args,1),n,n);
    size_t count=std::max(start,end)-start;
    V &ctor=r.keep(vm.get(self,U"constructor"));
    if(ctor!=undef) {
        if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"invalid ArrayBuffer constructor");
        ctor=vm.read(ctor,vm.speciesKey);
    }
    V size=fix(count);
    V out=nullish(ctor)?vm.newBuffer(count):vm.call(ctor,undef,{&size,1},ctor);
    if(!hasType(out,Type::ArrayBuffer)||detached(out)||immutableBuffer(out)||rawLength(out)<count||out==self)
        throw GuestError(ErrorKind::Type,"invalid ArrayBuffer species");
    attached(self);
    if(start<rawLength(self))
        std::memcpy(storageBytes(out),storageBytes(self)+start,std::min(count,rawLength(self)-start));
    return out;
}
V sliceImmutable(VM &vm,V &self,Slots args,bool) {
    requireBuffer(self);
    attached(self);
    size_t n=rawLength(self),start=relativeIndex(vm,at(args),n,0);
    size_t end=relativeIndex(vm,at(args,1),n,n);
    attached(self);
    if(end>rawLength(self)) throw GuestError(ErrorKind::Range,"ArrayBuffer shrank during slice");
    size_t count=std::max(start,end)-start;
    V out=vm.newBuffer(count,yes);
    if(count) std::memcpy(storageBytes(out),storageBytes(self)+start,count);
    return out;
}
V createView(VM &vm,V &target,Slots args,bool construct) {
    if(!construct||!isBuffer(at(args))) throw GuestError(ErrorKind::Type,"DataView requires a buffer and new");
    V &buffer=args[0];
    size_t start=bufferIndex(vm,at(args,1));
    attached(buffer);
    const size_t initial=bufferByteLength(buffer);
    if(start>initial) throw GuestError(ErrorKind::Range,"invalid DataView offset");
    bool automatic=at(args,2)==undef;
    size_t count=automatic?initial-start:bufferIndex(vm,args[2]);
    if(count>initial-start) throw GuestError(ErrorKind::Range,"DataView exceeds buffer");
    // ToIndex(byteLength) and GetPrototypeFromConstructor can each
    // resize or detach. Validate first against the original length,
    // then re-read both the detachment state and length after lookup.
    Roots r(vm.ctx);
    V &proto=r.keep(vm.constructorPrototype(target,Type::DataView));
    attached(buffer);
    bool tracking=automatic&&variableLength(buffer);
    if(start+(tracking?0:count)>bufferByteLength(buffer))
        throw GuestError(ErrorKind::Range,"DataView exceeds buffer");
    V v=vm.object(Type::DataView);
    if(jsObject(proto)) field(v,Proto)=proto;
    field(v,Storage)=buffer;
    field(v,Payload)=fix(start);
    field(v,Length)=tracking?fix(-1):fix(count);
    return v;
}
// DataView reads and writes are unaligned. Work with a local copy so
// conversion, including a BigInt allocation, never retains a heap address.
template<Element e,bool store>
V access(VM &vm,V &self,Slots args,bool) {
    requireView(self);
    if constexpr(store) requireWritableView(self);
    size_t index=bufferIndex(vm,at(args));
    constexpr size_t w=elementWidth(e);
    constexpr bool big=e==Element::BigInt64||e==Element::BigUint64;
    uint8_t bytes[w];
    if constexpr(store) {
        if constexpr(big) {
            auto bits=bigBits(vm,at(args,1));
            std::memcpy(bytes,&bits,w);
        } else writeNumber(e,bytes,vm.numeric(at(args,1)));
    }
    bool little=truthy(at(args,store?2:1));
    bool swap=w>1&&little!=(std::endian::native==std::endian::little);
    if(index+w>checkedViewLength(self)) throw GuestError(ErrorKind::Range,"DataView access out of bounds");
    auto p=storageBytes(field(self,Storage))+integer(field(self,Payload))+index;
    if constexpr(store) {
        if(swap) std::reverse(bytes,bytes+w);
        std::memcpy(p,bytes,w);
        return undef;
    } else {
        std::memcpy(bytes,p,w);
        if(swap) std::reverse(bytes,bytes+w);
        if constexpr(big) {
            uint64_t bits;
            std::memcpy(&bits,bytes,w);
            return readBig(vm,bits,e==Element::BigInt64);
        } else return vm.ctx->number(readNumber(e,bytes));
    }
}
}

V VM::newBuffer(size_t n,V max) {
    // The length in a managed backing-store header occupies 48 bits.
    // A resizable buffer must have a representable capacity even when
    // the initial allocation is empty. Check after prototype lookup.
    constexpr size_t largest=UINT64_MAX>>16;
    if(n>largest||(isFix(max)&&(size_t(integer(max))<n||size_t(integer(max))>largest)))
        throw GuestError(ErrorKind::Range,"invalid ArrayBuffer length");
    Roots r(ctx);
    V &buffer=r.keep(object(Type::ArrayBuffer));
    field(buffer,Extra)=max;
    field(buffer,Length)=fix(0);
    resizeBlock(*this,buffer,n);
    return buffer;
}
// Native callers can hold a byte address across re-entrant allocations.
// Move a small managed block once and redirect all views via the buffer.
uint8_t* VM::pinBuffer(V& buffer) {
    if(detached(buffer)) return nullptr;
    if(!isFix(field(buffer,Storage))) {
        V memory=externalBlock(*this,buffer,rawLength(buffer));
        field(buffer,Storage)=memory;
    }
    return storageBytes(buffer);
}
V VM::borrowedBuffer(uint8_t* data,size_t n,V owner) {
    if(!data||!isFix(V(data))) throw GuestError(ErrorKind::Type,"invalid native buffer address");
    Roots roots(ctx);
    V& lease=roots.keep(owner);
    V& buffer=roots.keep(object(Type::ArrayBuffer));
    field(buffer,Extra)=nil;
    field(buffer,Length)=fix(n);
    V memory=externalBlock(*this,buffer,n,data,lease);
    field(buffer,Storage)=memory;
    return buffer;
}
V VM::mappedBuffer(std::shared_ptr<uint8_t> data,size_t n) {
    if(!data||!isFix(V(data.get()))) throw GuestError(ErrorKind::Type,"invalid mapped buffer address");
    Roots roots(ctx);
    V& buffer=roots.keep(object(Type::ArrayBuffer));
    field(buffer,Extra)=no;
    field(buffer,Length)=fix(n);
    V memory=externalBlock(*this,buffer,n,nullptr,undef,std::move(data));
    field(buffer,Storage)=memory;
    return buffer;
}
void VM::installBuffers() {
    Roots r(ctx);
    V &buffer=r.keep(constructor(Type::ArrayBuffer,U"ArrayBuffer",createBuffer));
    field(buffer,Extra)=fix(NativeConstructor|UsesTarget);
    V &proto=*protos[int(Type::ArrayBuffer)];
    auto getter=[&](V &target,Text name,Native impl) {
        V fn=builtin(U"get "+String(name),impl);
        accessor(target,key(name),fn,undef,Hidden);
    };
    V species=builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){return self;});
    accessor(buffer,speciesKey,species,undef,Hidden);
    V tag=ascii("ArrayBuffer");
    define(proto,tagKey,tag,ReadOnly|Hidden);
    getter(proto,U"byteLength",[](VM &,V &self,Slots,bool){
        requireBuffer(self); return field(self,Length);
    });
    getter(proto,U"detached",[](VM &,V &self,Slots,bool){
        requireBuffer(self); return boolean(detached(self));
    });
    getter(proto,U"resizable",[](VM &,V &self,Slots,bool){
        requireBuffer(self); return boolean(resizable(self));
    });
    getter(proto,U"immutable",[](VM &,V &self,Slots,bool){
        requireBuffer(self); return boolean(immutableBuffer(self));
    });
    getter(proto,U"maxByteLength",[](VM &,V &self,Slots,bool){
        requireBuffer(self);
        return resizable(self)&&!detached(self)?field(self,Extra):field(self,Length);
    });
    method(buffer,U"isView",[](VM &,V &,Slots args,bool){
        return boolean(isView(at(args))||hasType(at(args),Type::DataView));
    },1);
    method(proto,U"slice",sliceBuffer,2);
    method(proto,U"sliceToImmutable",sliceImmutable,2);
    method(proto,U"resize",resize,1);
    method(proto,U"transfer",transfer<false>);
    method(proto,U"transferToFixedLength",transfer<true>);
    method(proto,U"transferToImmutable",transfer<true,true>);
    V viewCtor=constructor(Type::DataView,U"DataView",createView);
    field(viewCtor,Extra)=fix(NativeConstructor|UsesTarget);
    V &view=*protos[int(Type::DataView)];
    tag=ascii("DataView");
    define(view,tagKey,tag,ReadOnly|Hidden);
    getter(view,U"buffer",[](VM &,V &self,Slots,bool){
        requireView(self); return field(self,Storage);
    });
    getter(view,U"byteLength",[](VM &,V &self,Slots,bool){
        requireView(self); return fix(checkedViewLength(self));
    });
    getter(view,U"byteOffset",[](VM &,V &self,Slots,bool){
        requireView(self); checkedViewLength(self); return field(self,Payload);
    });
    auto install=[&]<Element e>(Text suffix) {
        method(view,U"get"+String(suffix),access<e,false>,1);
        method(view,U"set"+String(suffix),access<e,true>,2);
    };
    install.operator()<Element::Int8>(U"Int8");
    install.operator()<Element::Uint8>(U"Uint8");
    install.operator()<Element::Int16>(U"Int16");
    install.operator()<Element::Uint16>(U"Uint16");
    install.operator()<Element::Int32>(U"Int32");
    install.operator()<Element::Uint32>(U"Uint32");
    install.operator()<Element::Float16>(U"Float16");
    install.operator()<Element::Float32>(U"Float32");
    install.operator()<Element::Float64>(U"Float64");
    install.operator()<Element::BigInt64>(U"BigInt64");
    install.operator()<Element::BigUint64>(U"BigUint64");
}
}
