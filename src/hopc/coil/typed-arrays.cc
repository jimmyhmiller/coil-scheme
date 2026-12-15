#include "js.hh"
#include "sort.hh"

namespace js {
namespace {
using E=Element;
constexpr Text elements[]={
    U"Int8Array", U"Uint8Array", U"Uint8ClampedArray",
    U"Int16Array", U"Uint16Array", U"Int32Array", U"Uint32Array",
    U"Float32Array", U"Float64Array", U"BigInt64Array", U"BigUint64Array", U"Float16Array"
};
static_assert(std::size(elements)==size_t(E::Count));
static_assert(fix(int(Type::TypedArray))==42&&fix(int(E::Float64))==16);
constexpr size_t width(E e) { return elementWidth(e); }
constexpr bool big(E e) { return e==E::BigInt64||e==E::BigUint64; }
size_t offset(V view) { return integer(field(view,Payload)); }
// A view owns a bytevector or shares an ArrayBuffer. Either the owner or
// the backing bytes can move during a collection. Compute the
// address after all conversions and use it only until the next safepoint.
uint8_t *bytes(V view) {
    V buffer=field(view,Storage);
    return storageBytes(buffer)+offset(view);
}
template<class T> T load(const uint8_t *p) {
    T n;
    std::memcpy(&n,p,sizeof n);
    return n;
}
template<class T> void store(uint8_t *p,T n) { std::memcpy(p,&n,sizeof n); }
}
double readNumber(E type,const uint8_t *p) {
    switch(type) {
    case E::Int8: return load<int8_t>(p);
    case E::Uint8: case E::Clamped: return *p;
    case E::Int16: return load<int16_t>(p);
    case E::Uint16: return load<uint16_t>(p);
    case E::Int32: return load<int32_t>(p);
    case E::Uint32: return load<uint32_t>(p);
    case E::Float16: return load<_Float16>(p);
    case E::Float32: return load<float>(p);
    case E::Float64: return load<double>(p);
    default: throw std::logic_error("non-numeric element");
    }
}
static uint8_t clamp(double n) {
    if(!(n>0)) return 0;
    if(n>=255) return 255;
    uint8_t i=uint8_t(n);
    return i+(n-i>0.5||(n-i==0.5&&(i&1)));
}
void writeNumber(E type,uint8_t *p,double n) {
    switch(type) {
    case E::Float16: store(p,_Float16(n)); break;
    case E::Float32: store(p,float(n)); break;
    case E::Float64: store(p,n); break;
    case E::Clamped: *p=clamp(n); break;
    default: {
        uint32_t low=n>=-2147483648.&&n<=4294967295.?uint32_t(int64_t(n)):uint32_t(int32(n));
        switch(width(type)) {
        case 1: *p=uint8_t(low); break;
        case 2: store(p,uint16_t(low)); break;
        case 4: store(p,low); break;
        default: throw std::logic_error("non-numeric conversion");
        }
    }
    }
}
V readBig(VM &vm,uint64_t n,bool sign) {
    // Build the Scheme integer from two exact limbs even for values that
    // cannot round-trip through a double.
    int64_t high=sign?int64_t(int32_t(n>>32)):int64_t(n>>32);
    V scaled=vm.integerOp(Op::Shl,fix(high),fix(32));
    return vm.bigint(vm.integerOp(Op::Add,scaled,fix(uint32_t(n))));
}
uint64_t bigBits(VM &vm,V value) {
    V n=field(vm.toBigInt(value,false),Payload);
    if(isFix(n)) return uint64_t(integer(n));
    uint64_t low=field(n,0);
    return words(n)[0]&SC_FLAG_NEGATIVE?-low:low;
}
namespace {
void requireTyped(V v) {
    if(!isView(v)) throw GuestError(ErrorKind::Type,"typed array receiver expected");
}
void check(V v) {
    requireTyped(v);
    checkedViewLength(v);
}
V newView(VM &vm,E e,V buffer,size_t start,size_t n,bool automatic=false,V parent=undef) {
    Roots r(vm.ctx);
    V &owner=r.keep(buffer);
    V &proto=r.keep(jsObject(parent)?parent:*vm.typedPrototypes[size_t(e)]);
    if(owner==undef) {
        const size_t count=n*width(e);
        if(count<=64&&!vm.agent.bufferAudit) {
            owner=vm.ctx->allocate(SC_KIND_BYTEVECTOR,count,1+(count+7)/8);
            std::memset(data(owner),0,count);
        } else owner=vm.newBuffer(count);
    }
    V view=vm.object(Type::TypedArray);
    field(view,Proto)=proto;
    field(view,Extra)=fix(int(e));
    field(view,Payload)=fix(start);
    field(view,Storage)=owner;
    field(view,Length)=automatic?fix(-1):fix(n);
    return view;
}
// Dispatch once per view, then convert a contiguous span with fixed
// element types. memcpy loads/stores keep offset views alias-safe and
// let the compiler vectorize widening, truncation and float conversion.
template<class From,class To>
void convert(uint8_t *target,const uint8_t *source,size_t n) {
    for(size_t i=0;i<n;i++) {
        From x=load<From>(source+i*sizeof(From));
        To y;
        if constexpr(std::is_integral_v<To>&&!std::is_integral_v<From>) {
            // ToInt32 supplies the low bits for all unclamped integers,
            // including NaN, infinities and values outside machine range.
            double d=double(x);
            uint32_t bits=d>=-2147483648.&&d<=4294967295.?uint32_t(int64_t(d)):uint32_t(int32(d));
            y=To(bits);
        } else {
            y=To(x);
        }
        store(target+i*sizeof(To),y);
    }
}
template<class From>
void convertTo(E to,uint8_t *target,const uint8_t *source,size_t n) {
    switch(to) {
    case E::Int8: case E::Uint8: return convert<From,uint8_t>(target,source,n);
    case E::Int16: case E::Uint16: return convert<From,uint16_t>(target,source,n);
    case E::Int32: case E::Uint32: return convert<From,uint32_t>(target,source,n);
    case E::Float16: return convert<From,_Float16>(target,source,n);
    case E::Float32: return convert<From,float>(target,source,n);
    case E::Float64: return convert<From,double>(target,source,n);
    case E::Clamped:
        for(size_t i=0;i<n;i++) {
            From x=load<From>(source+i*sizeof(From));
            if constexpr(std::is_integral_v<From>)
                target[i]=uint8_t(std::clamp<int64_t>(x,0,255));
            else {
                // NaN maps to zero. Rounding is nearest, ties to even,
                // independent of the process floating-point environment.
                using T=std::conditional_t<std::is_same_v<From,double>,double,float>;
                T bounded=std::min(T(255),std::max(T(0),T(x)));
                if constexpr(std::is_same_v<T,float>) target[i]=uint8_t(__builtin_roundevenf(bounded));
                else target[i]=uint8_t(__builtin_roundeven(bounded));
            }
        }
        return;
    default: throw std::logic_error("non-numeric destination");
    }
}
void copyElements(V dst,size_t start,V src,size_t first,size_t n) {
    E from=element(src),to=element(dst);
    if(big(from)!=big(to)) throw GuestError(ErrorKind::Type,"cannot mix BigInt and Number arrays");
    if(!n) return;
    if(start+n>checkedViewLength(dst)||first+n>checkedViewLength(src))
        throw GuestError(ErrorKind::Range,"copy exceeds view");
    uint8_t *target=bytes(dst)+width(to)*start;
    const uint8_t *source=bytes(src)+width(from)*first;
    bool integerCopy=to<=E::Uint32&&from<=E::Uint32&&width(to)==width(from)&&
                     (to!=E::Clamped||from!=E::Int8);
    if(to==from||big(from)||integerCopy) {
        std::memmove(target,source,n*width(to));
        return;
    }
    std::vector<uint8_t> snapshot;
    if(field(dst,Storage)==field(src,Storage)) {
        snapshot.assign(source,source+n*width(from));
        source=snapshot.data();
    }
    switch(from) {
    case E::Int8: return convertTo<int8_t>(to,target,source,n);
    case E::Uint8: case E::Clamped: return convertTo<uint8_t>(to,target,source,n);
    case E::Int16: return convertTo<int16_t>(to,target,source,n);
    case E::Uint16: return convertTo<uint16_t>(to,target,source,n);
    case E::Int32: return convertTo<int32_t>(to,target,source,n);
    case E::Uint32: return convertTo<uint32_t>(to,target,source,n);
    case E::Float16: return convertTo<_Float16>(to,target,source,n);
    case E::Float32: return convertTo<float>(to,target,source,n);
    case E::Float64: return convertTo<double>(to,target,source,n);
    default: throw std::logic_error("non-numeric source");
    }
}
// Sort a native snapshot for the default comparison. Use memcpy because
// the buffer can be offset and contains bytes rather than C++ objects.
template<class T,bool floating=false>
void sortElements(V result,V source,size_t count) {
    if(!count) return;
    std::vector<T> values(count);
    std::memcpy(values.data(),bytes(source),count*sizeof(T));
    if constexpr(floating) {
        std::stable_sort(values.begin(),values.end(),[](T lhs,T rhs) {
            double x=lhs,y=rhs;
            if(std::isnan(y)) return !std::isnan(x);
            if(x==0&&y==0) return std::signbit(x)&&!std::signbit(y);
            return x<y;
        });
    } else std::sort(values.begin(),values.end());
    std::memcpy(bytes(result),values.data(),count*sizeof(T));
}

template<bool copying>
V sortView(VM &vm,V &self,Slots args,bool) {
    if(at(args)!=undef&&!callable(args[0])) throw GuestError(ErrorKind::Type,"invalid sort comparator");
    check(self);
    if constexpr(!copying) requireWritableView(self);
    size_t n=length(self);
    E e=element(self);
    Roots r(vm.ctx);
    V &out=r.keep(copying?newView(vm,e,undef,0,n):self);
    if(at(args)==undef) {
        switch(e) {
        case E::Uint8: case E::Clamped: sortElements<uint8_t>(out,self,n); break;
        case E::Int8: sortElements<int8_t>(out,self,n); break;
        case E::Uint16: sortElements<uint16_t>(out,self,n); break;
        case E::Int16: sortElements<int16_t>(out,self,n); break;
        case E::Uint32: sortElements<uint32_t>(out,self,n); break;
        case E::Int32: sortElements<int32_t>(out,self,n); break;
        case E::BigUint64: sortElements<uint64_t>(out,self,n); break;
        case E::BigInt64: sortElements<int64_t>(out,self,n); break;
        case E::Float16: sortElements<_Float16,true>(out,self,n); break;
        case E::Float32: sortElements<float,true>(out,self,n); break;
        case E::Float64: sortElements<double,true>(out,self,n); break;
        default: throw std::logic_error("invalid element type");
        }
        return out;
    }
    // A comparator can resize or detach the source. Capture all values
    // before the first call, then write back only after a successful sort.
    V &values=r.keep(vm.ctx->vector(n,undef));
    std::vector<size_t> order(n);
    for(size_t i=0;i<n;i++) {
        V value=vm.typedGet(self,i);
        vm.ctx->write(values,field(values,i),value);
        order[i]=i;
    }
    Slots pair=r.slots(2);
    sortIndices(order,[&](size_t i,size_t j) {
        pair[0]=field(values,i);
        pair[1]=field(values,j);
        return vm.numeric(vm.call(args[0],undef,pair))<0;
    });
    for(size_t i=0;i<std::min(n,length(out));i++) vm.typedSet(out,i,field(values,order[i]));
    return out;
}

V reverseCopy(VM &vm,V &self,Slots,bool) {
    check(self);
    size_t n=length(self),w=width(element(self));
    V out=newView(vm,element(self),undef,0,n);
    if(n) {
        auto *src=bytes(self),*dst=bytes(out);
        for(size_t i=0;i<n;i++) std::memcpy(dst+w*i,src+w*(n-1-i),w);
    }
    return out;
}

V replaceCopy(VM &vm,V &self,Slots args,bool) {
    check(self);
    size_t n=length(self);
    E e=element(self);
    // Resolve the index against the original extent, coerce the
    // replacement, then validate against the current extent.
    double index=integral(vm.numeric(at(args)));
    if(index<0) index+=n;
    uint8_t value[8];
    if(big(e)) store(value,bigBits(vm,at(args,1)));
    else writeNumber(e,value,vm.numeric(at(args,1)));
    size_t now=length(self);
    if(!(index>=0&&index<double(now))) throw GuestError(ErrorKind::Range,"index out of range");
    V out=newView(vm,e,undef,0,n);
    copyElements(out,0,self,0,std::min(n,now));
    if(now<n) {
        // The tail reads as undefined. Converting that to BigInt fails.
        if(big(e)) throw GuestError(ErrorKind::Type,"cannot convert undefined to BigInt");
        for(size_t i=now;i<n;i++) writeNumber(e,bytes(out)+i*width(e),NAN);
    }
    if(index<double(n)) std::memcpy(bytes(out)+size_t(index)*width(e),value,width(e));
    return out;
}

V create(VM &vm,V &ctor,Slots args,bool writing=true) {
    V result=vm.call(ctor,undef,args,ctor);
    check(result);
    if(writing) requireWritableView(result);
    if(args.size()==1&&isNum(args[0])&&length(result)<real(args[0]))
        throw GuestError(ErrorKind::Type,"typed array result too short");
    return result;
}

V from(VM &vm,V &ctor,Slots args,bool) {
    if(!constructible(ctor)) throw GuestError(ErrorKind::Type,"expected a typed array constructor");
    bool mapping=at(args,1)!=undef;
    if(mapping&&!callable(args[1])) throw GuestError(ErrorKind::Type,"invalid mapper");
    Roots r(vm.ctx);
    V &input=r.keep(at(args));
    V method=vm.read(input,vm.iteratorKey);
    // Iterables are exhausted before construction and mapping. An
    // array-like source instead performs each Get after construction.
    if(!nullish(method)) input=vm.iterateValues(input,undef,*vm.global,undef,false,method);
    else input=vm.box(input);
    size_t count=vm.lengthOf(input);
    V &n=r.keep(fix(count));
    V &view=r.keep(create(vm,ctor,{&n,1}));
    Slots pair=r.slots(2);
    for(size_t i=0;i<count;i++) {
        pair[0]=vm.indexGet(input,i);
        pair[1]=fix(i);
        V value=mapping?vm.call(args[1],at(args,2),pair):pair[0];
        vm.typedSet(view,i,value);
    }
    return view;
}

V of(VM &vm,V &ctor,Slots args,bool) {
    if(!constructible(ctor)) throw GuestError(ErrorKind::Type,"expected a typed array constructor");
    Roots r(vm.ctx);
    V &n=r.keep(fix(args.size()));
    V &view=r.keep(create(vm,ctor,{&n,1}));
    for(size_t i=0;i<args.size();i++) vm.typedSet(view,i,args[i]);
    return view;
}
template<E e>
V construct(VM &vm,V &target,Slots args,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"typed array constructor requires new");
    Roots r(vm.ctx);
    V &input=r.keep(at(args));
    // A primitive length is converted before allocating the view.
    // Object sources are inspected only after prototype lookup. The
    // built-in constructor's own prototype is permanent and read-only.
    bool primitive=!jsObject(input);
    size_t count=0;
    if(primitive) {
        double n=integral(vm.numeric(input));
        if(n<0 || n>9007199254740991.)
            throw GuestError(ErrorKind::Range,"Invalid typed array length: "+utf8(text(vm.stringOf(input))));
        count=size_t(n);
    }
    V &parent=r.keep(target==*vm.typedConstructors[size_t(e)]?undef:vm.constructorPrototype(target,Type::TypedArray,size_t(e)));
    if(primitive) {
        // ToIndex precedes GetPrototypeFromConstructor, but testing the
        // allocation's byte length is part of AllocateTypedArrayBuffer.
        if(count>9007199254740991ULL/width(e))
            throw GuestError(ErrorKind::Range,"Invalid typed array length: "+utf8(text(vm.stringOf(input))));
        return newView(vm,e,undef,0,count,false,parent);
    }
    if(isBuffer(input)) {
        size_t start=bufferIndex(vm,at(args,1));
        if(start%width(e)) throw GuestError(ErrorKind::Range,"unaligned byte offset");
        bool explicitSize=at(args,2)!=undef;
        size_t n=explicitSize?bufferIndex(vm,args[2]):0;
        if(detached(input)) throw GuestError(ErrorKind::Type,"detached ArrayBuffer");
        const size_t bytes=bufferByteLength(input);
        if(start>bytes) throw GuestError(ErrorKind::Range,"byte offset out of range");
        size_t remaining=bytes-start;
        if(!explicitSize) {
            if(variableLength(input)) return newView(vm,e,input,start,0,true,parent);
            if(remaining%width(e)) throw GuestError(ErrorKind::Range,"unaligned buffer length");
            n=remaining/width(e);
        }
        if(n>remaining/width(e)) throw GuestError(ErrorKind::Range,"view exceeds buffer");
        return newView(vm,e,input,start,n,false,parent);
    }
    if(isView(input)) {
        check(input);
        V view=newView(vm,e,undef,0,length(input),false,parent);
        copyElements(view,0,input,0,length(input));
        return view;
    }
    V iterator=vm.read(input,vm.iteratorKey);
    if(!nullish(iterator)) input=vm.iterateValues(input,undef,*vm.global,undef,false,iterator);
    size_t n=vm.count(input);
    V &view=r.keep(newView(vm,e,undef,0,n,false,parent));
    for(size_t i=0;i<n;i++) {
        V value=vm.indexGet(input,i);
        vm.typedSet(view,i,value);
    }
    return view;
}
V species(VM &vm,V &self,Slots args,bool writing=true) {
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.get(self,U"constructor"));
    if(ctor!=undef) {
        if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"invalid typed array constructor");
        ctor=vm.read(ctor,vm.speciesKey);
    }
    if(nullish(ctor)) ctor=*vm.typedConstructors[size_t(element(self))];
    V result=create(vm,ctor,args,writing);
    if(big(element(result))!=big(element(self)))
        throw GuestError(ErrorKind::Type,"incompatible typed array species");
    return result;
}
template<bool share>
V slice(VM &vm,V &self,Slots args,bool) {
    if(share) requireTyped(self); else check(self);
    Roots r(vm.ctx);
    size_t len=length(self);
    size_t start=relativeIndex(vm,at(args),len,0);
    size_t end=relativeIndex(vm,at(args,1),len,len);
    size_t n=std::max(start,end)-start;
    if(share) {
        Slots params=r.slots(3);
        params[0]=vm.viewBuffer(self);
        params[1]=fix(offset(self)+start*width(element(self)));
        if(tracksLength(self)&&at(args,1)==undef) return species(vm,self,params.first(2),false);
        params[2]=fix(n);
        return species(vm,self,params,false);
    }
    V count=fix(n);
    V &result=r.keep(species(vm,self,{&count,1}));
    if(n) {
        size_t now=checkedViewLength(self);
        if(start>=now) return result;
        n=std::min(n,now-start);
        if(field(result,Storage)!=field(self,Storage)) copyElements(result,0,self,start,n);
        else if(element(self)==element(result)) {
            // A species constructor can return an overlapping view.
            // slice copies forwards, observing previous writes. Identical
            // element types preserve the original bytes, including NaNs.
            size_t w=width(element(self));
            auto src=bytes(self)+start*w, dst=bytes(result);
            for(size_t i=0;i<n*w;i++) dst[i]=src[i];
        } else {
            for(size_t i=0;i<n;i++) {
                V value=vm.typedGet(self,start+i);
                vm.typedSet(result,i,value);
            }
        }
    }
    return result;
}
V setElements(VM &vm,V &self,Slots args,bool) {
    requireTyped(self);
    requireWritableView(self);
    Roots r(vm.ctx);
    double offset=integral(vm.numeric(at(args,1)));
    if(offset<0) throw GuestError(ErrorKind::Range,"negative target offset");
    size_t capacity=checkedViewLength(self);
    V &input=r.keep(at(args));
    size_t n=isView(input)?checkedViewLength(input):vm.count(input);
    if(offset>capacity) throw GuestError(ErrorKind::Range,"target offset out of range");
    size_t start=size_t(offset);
    if(n>capacity-start) throw GuestError(ErrorKind::Range,"source exceeds view");
    if(isView(input)) copyElements(self,start,input,0,n);
    else for(size_t i=0;i<n;i++) {
        V value=vm.indexGet(input,i);
        vm.typedSet(self,start+i,value);
    }
    return undef;
}
V fill(VM &vm,V &self,Slots args,bool) {
    check(self);
    requireWritableView(self);
    size_t n=length(self);
    E e=element(self);
    uint8_t encoded[8];
    if(big(e)) store(encoded,bigBits(vm,at(args)));
    else writeNumber(e,encoded,vm.numeric(at(args)));
    size_t start=relativeIndex(vm,at(args,1),n,0);
    size_t end=relativeIndex(vm,at(args,2),n,n);
    end=std::min(end,checkedViewLength(self));
    uint8_t *p=bytes(self);
    if(end>start) {
        size_t stride=width(e);
        if(stride==1) std::memset(p+start,encoded[0],end-start);
        else for(size_t i=start;i<end;i++) std::memcpy(p+i*stride,encoded,stride);
    }
    return self;
}
enum class Visit { Map, Filter, ForEach, Some, Every, Find, FindIndex, Reduce, ReduceRight, FindLast, FindLastIndex };
template<Visit op> V visit(VM &vm,V &self,Slots args,bool) {
    check(self);
    if(!callable(at(args))) throw GuestError(ErrorKind::Type,"invalid typed array callback");
    Roots r(vm.ctx);
    size_t n=length(self),i=0;
    V &out=r.keep(undef);
    if(op==Visit::Map) {
        V size=fix(n);
        out=species(vm,self,{&size,1});
    }
    // Keep the selected values themselves. Later callbacks and the
    // species constructor may replace or detach the original storage.
    if(op==Visit::Filter) out=vm.array(0);
    constexpr size_t extra=op==Visit::Reduce||op==Visit::ReduceRight;
    constexpr bool reverse=op==Visit::ReduceRight||op==Visit::FindLast||op==Visit::FindLastIndex;
    auto index=[&](size_t pos){return reverse?n-pos-1:pos;};
    if(extra) {
        if(args.size()>1) out=args[1];
        else if(!n) throw GuestError(ErrorKind::Type,"reduce of empty typed array");
        else out=vm.typedGet(self,index(i++));
    }
    Slots p=r.slots(3+extra);
    p[extra+2]=self;
    for(;i<n;i++) {
        if(extra) p[0]=out;
        size_t k=index(i);
        p[extra]=vm.typedGet(self,k);
        p[extra+1]=fix(k);
        V value=vm.call(args[0],extra?undef:at(args,1),p);
        if(op==Visit::Map) vm.typedSet(out,i,value);
        if(op==Visit::Filter&&truthy(value)) vm.indexSet(out,length(out),p[0]);
        if(extra) out=value;
        if(op==Visit::Some&&truthy(value)) return yes;
        if(op==Visit::Every&&!truthy(value)) return no;
        if((op==Visit::Find||op==Visit::FindLast)&&truthy(value)) return p[0];
        if((op==Visit::FindIndex||op==Visit::FindLastIndex)&&truthy(value)) return fix(k);
    }
    if(op==Visit::Some) return no;
    if(op==Visit::Every) return yes;
    if(op==Visit::FindIndex||op==Visit::FindLastIndex) return fix(-1);
    if(op==Visit::Filter) {
        size_t count=length(out);
        V size=fix(count);
        V &filtered=r.keep(species(vm,self,{&size,1}));
        for(size_t j=0;j<count;j++) vm.typedSet(filtered,j,field(field(out,Storage),j));
        return filtered;
    }
    return out;
}
}

V VM::viewBuffer(V view) {
    if(!directBytes(field(view,Storage))) return field(view,Storage);
    Roots roots(ctx);
    V &v=roots.keep(view);
    V buffer=object(Type::ArrayBuffer);
    V bytes=field(v,Storage);
    field(buffer,Length)=fix(size(bytes));
    field(buffer,Extra)=nil;
    field(buffer,Storage)=bytes;
    ctx->write(v,field(v,Storage),buffer);
    return buffer;
}

V VM::typedSpecies(V &source,Slots args) {
    return species(*this,source,args);
}

V VM::newUint8Array(size_t n) {
    return newView(*this,Element::Uint8,undef,0,n);
}
V VM::bytesModule(V literal) {
    if(!is(literal,SC_KIND_BYTEVECTOR)) throw std::logic_error("invalid bytes module literal");
    Roots r(ctx);
    V &src=r.keep(literal);
    size_t n=size(src);
    V buffer=newBuffer(n,yes);
    if(n) std::memcpy(storageBytes(buffer),data(src),n);
    return newView(*this,Element::Uint8,buffer,0,n);
}
V VM::typedGet(V view,uint32_t index) {
    if(index>=length(view)) return undef;
    E e=element(view);
    auto p=bytes(view)+index*width(e);
    if(big(e)) return readBig(*this,load<uint64_t>(p),e==E::BigInt64);
    return ctx->number(readNumber(e,p));
}
void VM::typedSet(V view,uint32_t index,V value) {
    requireWritableView(view);
    // ToNumber/ToBigInt occurs even for an out-of-bounds assignment.
    E e=element(view);
    if(isNum(value)&&!big(e)) {
        if(index<length(view)) writeNumber(e,bytes(view)+index*width(e),real(value));
        return;
    }
    Roots r(ctx);
    V &target=r.keep(view);
    if(big(e)) {
        uint64_t n=bigBits(*this,value);
        if(index<length(target)) store(bytes(target)+8*size_t(index),n);
    } else {
        double n=numeric(value);
        if(index<length(target)) writeNumber(e,bytes(target)+index*width(e),n);
    }
}
void VM::installTypedArrays() {
    Roots roots(ctx);
    installBuffers();
    auto getter=[&](V &target,Text name,Native impl) {
        V fn=builtin(U"get "+String(name),impl);
        if(name==U"length") typedLengthId=field(fn,Payload);
        accessor(target,key(name),fn,undef,Hidden);
    };
    V &speciesGetter=roots.keep(builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){return self;}));
    V &proto=*protos[int(Type::TypedArray)];
    V &base=roots.keep(builtin(U"TypedArray",[](VM &,V &,Slots,bool)->V{
        throw GuestError(ErrorKind::Type,"TypedArray is an abstract constructor");
    },0));
    field(base,Extra)=fix(NativeConstructor);
    define(base,U"prototype",proto,Hidden|Permanent|ReadOnly);
    define(proto,U"constructor",base,Hidden);
    accessor(base,speciesKey,speciesGetter,undef,Hidden);
    method(base,U"from",from,1);
    method(base,U"of",of);
    getter(proto,U"length",[](VM &,V &self,Slots,bool){requireTyped(self);return fix(length(self));});
    getter(proto,U"buffer",[](VM &vm,V &self,Slots,bool){requireTyped(self);return vm.viewBuffer(self);});
    getter(proto,U"byteOffset",[](VM &,V &self,Slots,bool){
        requireTyped(self);
        size_t n;
        return viewBounds(self,n)?field(self,Payload):fix(0);
    });
    getter(proto,U"byteLength",[](VM &,V &self,Slots,bool){requireTyped(self);return fix(length(self)*width(element(self)));});
    V tag=builtin(U"get [Symbol.toStringTag]",[](VM &vm,V &self,Slots,bool){
        return isView(self)?vm.string(elements[size_t(element(self))]):undef;
    });
    accessor(proto,tagKey,tag,undef,Hidden);
    method(proto,U"subarray",slice<true>,2);
    method(proto,U"slice",slice<false>,2);
    method(proto,U"set",setElements,1);
    method(proto,U"sort",sortView<false>,1);
    method(proto,U"toSorted",sortView<true>,1);
    method(proto,U"toReversed",reverseCopy);
    method(proto,U"with",replaceCopy,2);
    method(proto,U"fill",fill,1);
    method(proto,U"map",visit<Visit::Map>,1);
    method(proto,U"forEach",visit<Visit::ForEach>,1);
    method(proto,U"some",visit<Visit::Some>,1);
    method(proto,U"every",visit<Visit::Every>,1);
    method(proto,U"reduce",visit<Visit::Reduce>,1);
    method(proto,U"reduceRight",visit<Visit::ReduceRight>,1);
    method(proto,U"filter",visit<Visit::Filter>,1);
    method(proto,U"findLast",visit<Visit::FindLast>,1);
    method(proto,U"findLastIndex",visit<Visit::FindLastIndex>,1);
    method(proto,U"find",visit<Visit::Find>,1);
    method(proto,U"findIndex",visit<Visit::FindIndex>,1);
    method(proto,U"at",[](VM &vm,V &self,Slots args,bool){
        check(self);
        size_t n=length(self);
        double i=integral(vm.numeric(at(args)));
        if(i<0) i+=n;
        return i>=0&&i<double(n)?vm.typedGet(self,uint32_t(i)):undef;
    },1);
    method(proto,U"join",[](VM &vm,V &self,Slots args,bool){
        check(self);
        size_t n=length(self);
        String sep=at(args)==undef?U",":String(text(vm.stringOf(at(args))));
        String out;
        for(size_t i=0;i<n;i++) {
            if(i) out.append(sep);
            V value=vm.typedGet(self,i);
            if(value!=undef) out.append(text(vm.stringOf(value)));
        }
        return vm.string(out);
    },1);
    V toString=get(prototype(Type::Array),U"toString");
    define(proto,U"toString",toString,Hidden);
    method(proto,U"copyWithin",[](VM &vm,V &self,Slots args,bool){
        check(self);
        requireWritableView(self);
        size_t n=length(self),target=relativeIndex(vm,at(args),n,0);
        size_t from=relativeIndex(vm,at(args,1),n,0);
        size_t to=relativeIndex(vm,at(args,2),n,n);
        if(to>from&&target<n) {
            size_t now=checkedViewLength(self);
            if(target<now&&from<now)
                copyElements(self,target,self,from,std::min({to-from,n-target,now-target,now-from}));
        }
        return self;
    },2);
    method(proto,U"reverse",[](VM &,V &self,Slots,bool){
        check(self);
        requireWritableView(self);
        size_t n=length(self),w=width(element(self));
        uint8_t *p=bytes(self);
        for(size_t i=0;i<n/2;i++) std::swap_ranges(p+i*w,p+(i+1)*w,p+(n-1-i)*w);
        return self;
    });

    auto install=[&]<E e>() {
        Roots r(ctx);
        Text name=elements[size_t(e)];
        V &ctor=r.keep(builtin(name,construct<e>,3));
        field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
        ctx->write(ctor,field(ctor,Proto),base);
        auto root=typedConstructors[size_t(e)]=scheme_root(ctx);
        ctx->write(V(root),*root,ctor);
        V &p=r.keep(object(Type::Object,0,2));
        field(p,Proto)=proto;
        auto parent=typedPrototypes[size_t(e)]=scheme_root(ctx);
        ctx->write(V(parent),*parent,p);
        define(ctor,U"prototype",p,Hidden|Permanent|ReadOnly);
        define(ctor,U"BYTES_PER_ELEMENT",fix(width(e)),Hidden|Permanent|ReadOnly);
        define(p,U"constructor",ctor,Hidden);
        define(p,U"BYTES_PER_ELEMENT",fix(width(e)),Hidden|Permanent|ReadOnly);
        define(*global,name,ctor,Hidden);
    };
    [&]<size_t... i>(std::index_sequence<i...>){(install.operator()<E(i)>(),...);}
        (std::make_index_sequence<size_t(E::Count)>{});
    installByteConversions();
}
}
