#include "links.hh"
#include <cstring>
#include <stdexcept>

namespace js {
V VM::moduleExports(V ns,Key key) {
    if(field(ns,Payload)==undef||
       (key!=UINT32_MAX&&(symbols.contains(key)||names[key]==U"then"))) return ns;
    return moduleLinks().resolve(*this,ns);
}

static std::string assignmentReceiver(VM&,V);
Key VM::intern(Text s) {
    if(auto it=ids.find(s);it!=ids.end()) return it->second;
    Key k=Key(names.size());
    ids.emplace(s,k);
    names.emplace_back(s);
    return k;
}
int VM::transition(int from,Key k,unsigned flags) {
    // Once a program defines @@hasInstance, all later instanceof sites
    // must perform the observable method lookup, including on prototypes.
    if(k==spreadableKey) spreadableChanged=true;
    if(k==hasInstanceKey) field(*instanceGuard,0)=no;
    // Invalidate before consulting the transition cache, including
    // changes to an object that may become a prototype in the future.
    if(flags&(Accessor|ReadOnly)) blockAddition(k);
    uint64_t code=(uint64_t(k)<<32)|flags;
    if(unsigned state=shapes[from].state) {
        int layout=transition(shapes[from].basis,k,flags);
        return restrictedShape(layout,state);
    }
    auto &edges=shapes[from].transitions;
    if(auto it=edges.find(code);it!=edges.end()) return it->second;
    int i=shapes[from].find(k);
    if(i>=0) {
        // Rebuild only the affected suffix along the same canonical
        // addition edges used by literals and constructors. A change
        // preserves position. Deletion closes the gap, so re-adding
        // the key later appends it at the end. No tombstones accumulate.
        if(shapes[from].props[i].flags==flags) return from;
        int result=from;
        int count=int(shapes[from].props.size());
        // Replaying an entire suffix after each deletion in a large
        // dictionary would create quadratically many intermediate
        // shapes. Intern just the final compact layout on this edge.
        // Its inherited key mask may overestimate, never miss a key.
        if(count-(flags==Deleted)>64) {
            if(flags==Deleted&&i==count-1&&shapes[from].prefix>=0)
                return shapes[from].prefix;
            const Shape &source=shapes[from];
            std::vector<Property> entries(source.props.begin(),source.props.end());
            if(flags==Deleted) entries.erase(entries.begin()+i);
            else entries[i].flags=flags;
            Shape next;
            next.props.assign(std::move(entries));
            next.prefix=-1;
            next.hasSymbols=source.hasSymbols;
            next.hasEnumerable=source.hasEnumerable||!(flags&Hidden);
            if(fix(shapes.size())>=specialArrayBit) throw std::overflow_error("too many object shapes");
            next.tag=fix(shapes.size())|(source.tag&~(specialArrayBit-1));
            int id=int(shapes.size());
            edges.emplace(code,id);
            shapes.push_back(std::move(next));
            return id;
        }
        for(int j=count;j>i&&result>=0;--j) result=shapes[result].prefix;
        if(result<0) {
            // Crossing back to a small shape re-enters the canonical
            // transition tree, even if this layout had no prefix.
            result=0;
            for(int j=0;j<i;j++) {
                Property prop=shapes[from].props[j];
                result=transition(result,prop.key,prop.flags);
            }
        }
        if(flags!=Deleted) result=transition(result,k,flags);
        for(int j=i+1;j<count;++j) {
            Property prop=shapes[from].props[j];
            result=transition(result,prop.key,prop.flags);
        }
        // Recursive additions can have relocated the shapes vector.
        shapes[from].transitions.emplace(code,result);
        return result;
    }
    if(flags==Deleted) return from;
    Shape next;
    next.prefix=from;
    next.props=shapes[from].props;
    if(fix(shapes.size())>=specialArrayBit) throw std::overflow_error("too many object shapes");
    next.tag=fix(shapes.size())|(shapes[from].tag&~(specialArrayBit-1))|keyMask(k);
    const auto &name=names[k];
    if(name==U"push"||name==U"length"||(!name.empty()&&(name[0]=='-'||(name[0]>='0'&&name[0]<='9'))))
        next.tag|=specialArrayBit;
    next.props.append({k,flags});
    next.hasEnumerable=shapes[from].hasEnumerable||!(flags&Hidden);
    next.hasSymbols=shapes[from].hasSymbols||symbols.contains(k);
    edges.emplace(code,int(shapes.size()));
    shapes.push_back(std::move(next));
    return int(shapes.size()-1);
}
V VM::object(Type t,int shape,size_t space) {
    size_t count=std::max(space,shapes[shape].props.size());
    V obj=ctx->allocate(SC_KIND_HOST_OBJECT,count,1+Fields+count);
    if(count) std::fill_n(data(obj)+Fields,count,undef);
    field(obj,Properties)=field(obj,Storage)=field(obj,Payload)=field(obj,Extra)=undef;
    field(obj,Class)=fix(int(t));
    field(obj,ShapeId)=shapes[shape].tag;
    field(obj,Proto)=prototype(t);
    field(obj,Length)=fix(0);
    return obj;
}
V VM::array(size_t n,size_t capacity,int id) {
    capacity=std::max(n,capacity);
    size_t slots=shapes[id].props.size();
    size_t total=1+Fields+slots+std::max<size_t>(2,1+capacity);
    if(ctx->available()>=total) {
        V arr=freshArray(n,capacity,id,slots);
        std::fill_n(data(arr)+Fields,slots,undef);
        std::fill_n(data(field(arr,Storage)),capacity,hole);
        return arr;
    }
    Roots roots(ctx);
    V &arr=roots.keep(object(Type::Array,id));
    V v=ctx->vector(capacity,hole);
    ctx->write(arr,field(arr,Storage),v);
    field(arr,Length)=fix(n);
    return arr;
}
namespace {
// Changing representation must preserve the identity hash in the high
// word. Neither the object's shape nor its prototype changes.
void arrayClass(V a,Type t) {
    field(a,Class)=(field(a,Class)&~V(UINT32_MAX))|fix(int(t));
}
constexpr size_t initialDenseLimit=1<<20;
}
V VM::holeyArray(size_t n,size_t capacity) {
    if(n>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid array length");
    if(n<=initialDenseLimit) return array(n,capacity<=initialDenseLimit?capacity:0);
    V result=array(0);
    arrayClass(result,Type::SparseArray);
    field(result,Length)=fix(n);
    return result;
}
V VM::arrayOf(Slots args) {
    V arr=array(args.size()), storage=field(arr,Storage);
    std::copy(args.begin(),args.end(),data(storage));
    return arr;
}
void VM::putSlot(V x,size_t i,V v) {
    invalidateWatch(x);
    V props=field(x,Properties);
    if(props==undef) ctx->write(x,field(x,Fields+i),v);
    else ctx->write(props,field(props,i),v);
}
// Restricted layouts are separate shapes. A formerly writable site or a
// cached property addition must miss immediately after sealing or freezing.
// Keep the ordinary layout as a basis for a later descriptor change.
int VM::restrictedShape(int id,unsigned state) {
    if(!state||shapes[id].state==state) return id;
    int basis=shapes[id].state?shapes[id].basis:id;
    uint64_t code=(uint64_t(basis)<<8)|state;
    if(auto it=restricted.find(code);it!=restricted.end()) return it->second;
    Shape layout;
    layout.basis=basis;
    layout.state=state;
    layout.props=shapes[basis].props;
    layout.hasEnumerable=shapes[basis].hasEnumerable;
    layout.hasSymbols=shapes[basis].hasSymbols;
    if(fix(shapes.size())>=specialArrayBit) throw std::overflow_error("too many object shapes");
    layout.tag=fix(shapes.size())|specialArrayBit|(shapes[basis].tag&~V(UINT32_MAX));
    if((state&Sealed)&&!layout.props.empty()) {
        std::vector<Property> properties(layout.props.begin(),layout.props.end());
        for(auto &p:properties) {
            p.flags|=Permanent;
            if((state&Frozen)&&(p.flags&Mapped)) p.flags&=~(Accessor|Mapped);
            if((state&Frozen)&&!(p.flags&Accessor)) {
                p.flags|=ReadOnly;
                blockAddition(p.key);
            }
        }
        layout.props.assign(std::move(properties));
    }
    int result=int(shapes.size());
    shapes.push_back(std::move(layout));
    restricted.emplace(code,result);
    return result;
}
V VM::restrictObject(V obj,unsigned state) {
    if(!jsObject(obj)) return obj;
    if(isProxy(obj)) return restrictProxy(obj,state);
    if(isView(obj)&&!fixedLengthView(obj))
        throw GuestError(ErrorKind::Type,"cannot prevent extensions on a variable-length typed array");
    if(hasType(obj,Type::ModuleNamespace)&&(state&Sealed)) {
        Roots roots(ctx);
        V &ns=roots.keep(moduleExports(obj));
        // SetIntegrityLevel visits string exports in namespace order.
        // Reading the descriptor can throw before a binding initializes.
        for(auto prop:shape(ns).props) if(prop.flags&Accessor) {
            ownData(ns,prop.key);
            if(state&Frozen) throw GuestError(ErrorKind::Type,"cannot freeze a module export");
        }
        return ns;
    }
    Roots r(ctx);
    V &x=r.keep(obj);
    if(lazyPrototype(x)) get(x,U"prototype");
    if(isView(x)&&length(x)&&!immutableView(x)&&(state&Frozen)) {
        restrictObject(x,NonExtensible);
        throw GuestError(ErrorKind::Type,"cannot freeze typed array with elements");
    }
    state|=shape(x).state;
    if(arrayObject(x)&&(state&Frozen)) state|=LengthLocked;
    // Freezing disconnects each mapped parameter at its current
    // value. Sealing alone must retain the two-way binding.
    if((state&Frozen)&&hasType(x,Type::Arguments)) {
        for(size_t i=0;i<shape(x).props.size();i++) {
            Property prop=shape(x).props[i];
            if(prop.flags&Mapped) {
                V value=ownData(x,prop.key);
                putSlot(x,i,value);
            }
        }
    }
    int next=restrictedShape(shapeIndex(field(x,ShapeId)),state);
    changeLayout(x,shapes[next].tag);
    if(state&Frozen) words(x)[0]|=SC_FLAG_IMMUTABLE;
    return x;
}
bool VM::locked(V x,bool frozen) {
    if(!jsObject(x)) return true;
    if(isProxy(x)) return proxyLocked(x,frozen);
    if(hasType(x,Type::ModuleNamespace)) {
        Roots roots(ctx);
        V &ns=roots.keep(moduleExports(x));
        for(auto prop:shape(ns).props) if(prop.flags&Accessor) {
            ownData(ns,prop.key);
            if(frozen) return false;
        }
        return true;
    }
    const Shape &s=shape(x);
    if(!(s.state&NonExtensible)) return false;
    if(frozen&&isView(x)&&length(x)&&!immutableView(x)) return false;
    if(s.state&(frozen?Frozen:Sealed)) return true;
    if(arrayObject(x)) {
        if(frozen&&!(s.state&LengthLocked)) return false;
        if(field(x,Payload)!=undef) return false;
        V store=field(x,Storage);
        for(size_t i=0;i<std::min(length(x),size(store));++i) if(field(store,i)!=hole) return false;
    }
    for(auto p:s.props)
        if(!(p.flags&Permanent)||(frozen&&((p.flags&Mapped)||!(p.flags&(Accessor|ReadOnly))))) return false;
    return true;
}

// The receiver must be rooted. All logical slots live in a vector
// exactly while the shape has more properties than the inline space.
static size_t inlineSlots(V x) {
    return hasType(x,Type::Function)?functionSlots:size(x);
}
void VM::growProperties(V &x,size_t capacity) {
    V storage=ctx->vector(std::max<size_t>(4,capacity*2));
    if(field(x,Properties)==undef) {
        std::copy_n(data(x)+Fields,capacity,data(storage));
        std::fill_n(data(x)+Fields,capacity,undef);
    } else std::copy_n(data(field(x,Properties)),capacity,data(storage));
    ctx->write(x,field(x,Properties),storage);
}

void VM::define(V obj,Key k,V value,unsigned flags) {
    if(!isObj(obj)) throw GuestError(ErrorKind::Type,"defineProperty on non-object");
    if(isProxy(obj)&&!privateSymbol(k)) {
        Roots r(ctx);
        V &x=r.keep(obj);
        Slots d=r.slots(DescriptorSize,hole);
        d[Enumerable]=boolean(!(flags&Hidden));
        d[Configurable]=boolean(!(flags&Permanent));
        if(flags&Accessor) {
            d[Getter]=field(value,0);
            d[Setter]=field(value,1);
        } else {
            d[Value]=value;
            d[Writable]=boolean(!(flags&ReadOnly));
        }
        applyDescriptor(*this,x,k,d);
        return;
    }
    uint32_t index;
    if(isView(obj)&&numericIndex(k,index)) {
        if(index>=length(obj)||flags) throw GuestError(ErrorKind::Type,"invalid typed array index");
        typedSet(obj,index,value);
        return;
    }
    if(flags==0&&type(obj)==Type::Object&&!shape(obj).state) {
        auto edge=dataEdge(shapeIndex(field(obj,ShapeId)),k);
        V props=field(obj,Properties);
        size_t capacity=props==undef?size(obj):size(props);
        if(edge.slot>=capacity) {
            Roots r(ctx);
            V &x=r.keep(obj), &v=r.keep(value);
            growProperties(x,capacity);
            obj=x;
            value=v;
        }
        changeLayout(obj,shapes[edge.to].tag);
        putSlot(obj,edge.slot,value);
        return;
    }
    if(shape(obj).state&Frozen) throw GuestError(ErrorKind::Type,"cannot define property on frozen object");
    Roots r(ctx);
    V &x=r.keep(obj), &v=r.keep(value);
    int i=locate(x,k);
    if(arrayObject(x)&&i<0) {
        uint32_t index;
        if(indexText(names[k],index)) {
            bool dense=arrayElement(x,index)!=hole;
            if(!dense&&(shape(x).state&NonExtensible))
                throw GuestError(ErrorKind::Type,"Cannot add property "+utf8(names[k])+", object is not extensible");
            if(index>=length(x)&&(shape(x).state&LengthLocked))
                throw GuestError(ErrorKind::Type,"array length is not writable");
            if(!flags) { indexSet(x,index,v); return; }
            // Attributes and accessors live in the shape. Keep a hole
            // in dense storage so all indexed reads see the descriptor.
            indexSet(x,index,hole);
        } else if(shape(x).state&NonExtensible)
            throw GuestError(ErrorKind::Type,"Cannot add property "+utf8(names[k])+", object is not extensible");
    } else if(i<0&&(shape(x).state&NonExtensible))
        throw GuestError(ErrorKind::Type,"Cannot add property "+utf8(names[k])+", object is not extensible");
    if(i<0 || shape(x).props[i].flags!=flags) {
        int next=transition(shapeIndex(field(x,ShapeId)),k,flags);
        if(i<0) i=int(shapes[next].props.size()-1);
        size_t count=i+1;
        V props=field(x,Properties);
        size_t capacity=props==undef?inlineSlots(x):size(props);
        if(count>capacity) growProperties(x,capacity);
        changeLayout(x,shapes[next].tag);
    }
    putSlot(x,i,v);
}

V VM::keyValue(Key k) {
    if(auto it=symbols.find(k);it!=symbols.end()) return *it->second;
    auto [it,added]=internedNames.try_emplace(k,nullptr);
    if(added) {
        V *cell=it->second=scheme_root(ctx);
        ctx->write(V(cell),*cell,string(names[k]));
    }
    return *it->second;
}
V VM::symbol(V description) {
    Roots r(ctx);
    V &desc=r.keep(description);
    if(desc!=undef) desc=stringOf(desc);
    V sym=object(Type::Symbol);
    field(sym,Payload)=desc;
    return sym;
}
// Intern a symbol only when it becomes a property name or a registry
// entry. Merely storing it in a weak collection must not create a root.
Key VM::symbolKey(V sym) {
    if(field(sym,Extra)!=undef) return integer(field(sym,Extra));
    V desc=field(sym,Payload);
    Key k=Key(names.size());
    names.push_back(desc==undef?String():String(text(desc)));
    V *cell=scheme_root(ctx);
    field(sym,Extra)=fix(k);
    ctx->write(V(cell),*cell,sym);
    symbols.emplace(k,cell);
    return k;
}
bool VM::registeredSymbol(V sym) {
    if(field(sym,Extra)==undef) return false;
    Key k=integer(field(sym,Extra));
    auto it=symbolRegistry.find(names[k]);
    return it!=symbolRegistry.end()&&it->second==k;
}
V VM::box(V x) {
    if(jsObject(x)) return x;
    if(nullish(x)) throw GuestError(ErrorKind::Type,"cannot convert null or undefined to object");
    Roots r(ctx);
    V &value=r.keep(x);
    Type t=isStr(x)?Type::String:isNum(x)?Type::Number:(x==yes||x==no)?Type::Boolean:Type::Object;
    V &obj=r.keep(object(t,0,t==Type::String));
    field(obj,Payload)=value;
    if(t==Type::String) define(obj,U"length",fix(size(value)),ReadOnly|Hidden|Permanent);
    if(t==Type::Object) field(obj,Proto)=prototype(type(value));
    return obj;
}
V VM::protoOf(V x) {
    if(isProxy(x)) return proxyProto(x);
    if(hasType(x,Type::Symbol)||hasType(x,Type::BigInt)) return prototype(type(x));
    if(isObj(x)) return field(x,Proto);
    if(nullish(x)) throw GuestError(ErrorKind::Type,"Cannot convert undefined or null to object");
    return prototype(isStr(x)?Type::String:isNum(x)?Type::Number:Type::Boolean);
}
V VM::setProto(V x,V proto) {
    if(!jsObject(proto)&&proto!=nil) throw GuestError(ErrorKind::Type,"invalid prototype");
    if(nullish(x)) throw GuestError(ErrorKind::Type,"cannot set prototype of null or undefined");
    Roots r(ctx);
    V &target=r.keep(x);
    if(jsObject(target)&&!trySetProto(target,proto)) throw GuestError(ErrorKind::Type,"cannot set prototype");
    return target;
}
bool VM::trySetProto(V x,V proto) {
    if(!jsObject(proto)&&proto!=nil) throw GuestError(ErrorKind::Type,"invalid prototype");
    if(isProxy(x)) return proxySetProto(x,proto);
    if(field(x,Proto)==proto) return true;
    if(x==prototype(Type::Object)||(shape(x).state&NonExtensible)) return false;
    for(V cur=proto;isObj(cur);cur=field(cur,Proto)) if(cur==x) return false;
    if(arrayGuard) invalidatePrototype(x);
    invalidateWatch(x);
    ctx->write(x,field(x,Proto),proto);
    return true;
}
bool VM::inherits(V x,V proto) {
    if(!jsObject(proto)) throw GuestError(ErrorKind::Type,"invalid instanceof prototype");
    Roots r(ctx);
    V &expected=r.keep(proto);
    for(V cur=protoOf(x);isObj(cur);cur=protoOf(cur)) if(cur==expected) return true;
    return false;
}
bool VM::instanceOf(V x,V ctor) {
    Roots r(ctx);
    V &target=r.keep(x), &fn=r.keep(ctor);
    if(jsObject(fn)&&field(*instanceGuard,0)==no) {
        V method=read(fn,hasInstanceKey);
        if(!nullish(method)) return truthy(call(method,fn,{&target,1}));
    }
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"instanceof needs a constructor");
    return ordinaryInstanceOf(target,fn);
}
bool VM::ordinaryInstanceOf(V x,V ctor) {
    if(!callable(ctor)) return false;
    if(!isProxy(ctor)&&callable(field(ctor,Payload))) return instanceOf(x,field(ctor,Payload));
    if(!jsObject(x)) return false;
    Roots r(ctx);
    V &target=r.keep(x), &fn=r.keep(ctor);
    V proto=get(fn,U"prototype");
    return inherits(target,proto);
}
void VM::accessor(V obj,Key k,V getter,V setter,unsigned flags) {
    // Replacing one accessor by another can retain the same shape.
    // After user changes to RegExp flag getters take the observable path.
    if(regexpAccessorsIntact||!agent.children.empty()) invalidatePrototype(obj);
    Roots r(ctx);
    V &x=r.keep(obj), &get=r.keep(getter), &set=r.keep(setter);
    V pair=ctx->vector(2);
    field(pair,0)=get;
    field(pair,1)=set;
    define(x,k,pair,flags|Accessor);
}
bool indexText(Text s,uint32_t &i) {
    if(s.empty()||s.size()>10||(s.size()>1&&s[0]=='0')) return false;
    uint64_t n=0;
    for(char32_t c:s) {
        if(c<'0'||c>'9') return false;
        n=n*10+c-'0';
    }
    if(n>=UINT32_MAX) return false;
    i=uint32_t(n); return true;
}
// CanonicalNumericIndexString includes out-of-range indices. An invalid
// numeric key never falls through to a prototype or creates a property.
// Noncanonical strings ("01", "+2", "1.0") are ordinary property names.
bool VM::numericIndex(Key k,uint32_t &index) {
    Text name=names[k];
    if(name.empty()||symbols.contains(k)) return false;
    if(indexText(name,index)) return true;
    index=UINT32_MAX;
    if(name==U"-0"||name==U"NaN"||name==U"Infinity"||name==U"-Infinity") return true;
    if((name.front()<'0'||name.front()>'9')&&name.front()!='-') return false;
    return decimal(parseNumeric(name,true))==utf8(name);
}
bool VM::own(V x,Key k,unsigned *attrs) {
    if(!attrs&&hasType(x,Type::Object)) return locate(x,k)>=0;
    if(hasType(x,Type::ModuleNamespace)) x=moduleExports(x,k);
    if(isProxy(x)) {
        Roots r(ctx);
        Slots d=r.slots(DescriptorSize);
        if(!proxyOwn(x,k,d)) return false;
        if(attrs) *attrs=(d[Getter]!=hole?Accessor:d[Writable]==no?ReadOnly:0)|
                         (d[Configurable]==no?Permanent:0)|(d[Enumerable]==no?Hidden:0);
        return true;
    }
    if(nullish(x)) throw GuestError(ErrorKind::Type,"hasOwnProperty on null or undefined");
    unsigned f=0;
    uint32_t i;
    if(isView(x)&&numericIndex(k,i)) {
        if(attrs) *attrs=immutableView(x)?Permanent|ReadOnly:0;
        return i<length(x);
    }
    if((arrayObject(x)||isStr(x))&&names[k]==U"length") f=Hidden|Permanent|(isStr(x)?ReadOnly:0);
    else if(arrayObject(x)&&indexText(names[k],i)&&arrayElement(x,i)!=hole) f=0;
    else if(isStr(x)&&indexText(names[k],i)&&i<size(x)) f=Permanent|ReadOnly;
    else if(hasType(x,Type::String)&&indexText(names[k],i)&&i<size(field(x,Payload))) f=Permanent|ReadOnly;
    else if(isObj(x)) {
        auto pos=locate(x,k);
        if(pos>=0) f=shape(x).props[pos].flags;
        else if(lazyPrototype(x)&&names[k]==U"prototype") f=Hidden|Permanent;
        else return false;
    } else return false;
    if(arrayObject(x)) {
        unsigned state=shape(x).state;
        if(state&Sealed) f|=Permanent;
        if(((state&Frozen)&&!(f&Accessor))||((state&LengthLocked)&&names[k]==U"length")) f|=ReadOnly;
    }
    if((f&Accessor)&&hasType(x,Type::ModuleNamespace)) {
        ownData(x,k);
        f&=~Accessor;
    }
    if(attrs) *attrs=(f&Mapped)?f&~Accessor:f;
    return true;
}
// A mapped data property reads its private lexical cell. Never call a
// user accessor or perform a second conversion of the original key.
V VM::ownData(V x,Key k) {
    if(isObj(x)) {
        int i=locate(x,k);
        if(i>=0) {
            V value=slot(x,i);
            unsigned flags=shape(x).props[i].flags;
            if((flags&Mapped)||((flags&Accessor)&&hasType(x,Type::ModuleNamespace)))
                return call(field(value,0),x,{});
            return value;
        }
    }
    uint32_t index;
    if(indexText(names[k],index)) return indexGet(x,index);
    return read(x,k); // implicit length or lazy function prototype
}
bool VM::has(V x,Key k) {
    if(!jsObject(x)) throw GuestError(ErrorKind::Type,"right-hand side of in is not an object");
    if(privateSymbol(k)) return locate(x,k)>=0;
    for(V cur=x;isObj(cur);cur=field(cur,Proto)) {
        uint32_t index;
        if(isProxy(cur)) return proxyHas(cur,k);
        if(hasType(cur,Type::ModuleNamespace)) return locate(moduleExports(cur,k),k)>=0;
        if(isView(cur)&&numericIndex(k,index)) return index<length(cur);
        if(own(cur,k)) return true;
    }
    return false;
}
bool VM::remove(V obj,Key k,bool strict) {
    if(isProxy(obj)) {
        bool removed=proxyDelete(obj,k);
        if(!removed&&strict) throw GuestError(ErrorKind::Type,"proxy rejected property deletion");
        return removed;
    }
    unsigned flags;
    if(hasType(obj,Type::ModuleNamespace)) {
        if(locate(moduleExports(obj,k),k)<0) return true;
        if(strict) throw GuestError(ErrorKind::Type,"cannot delete a module property");
        return false;
    }
    if(!own(obj,k,&flags)) return true;
    uint32_t element;
    if((flags&Permanent)||(isView(obj)&&numericIndex(k,element))) {
        if(strict) throw GuestError(ErrorKind::Type,"Cannot delete property '"+utf8(names[k])+"' of "+assignmentReceiver(*this,obj));
        return false;
    }
    uint32_t i;
    if(arrayObject(obj)&&indexText(names[k],i)&&arrayElement(obj,i)!=hole)
        indexSet(obj,i,hole);
    else {
        size_t index=shape(obj).find(k);
        size_t count=shape(obj).props.size();
        if(index>=count) throw std::logic_error("missing property slot on delete");
        int next=transition(shapeIndex(field(obj,ShapeId)),k,Deleted);
        for(size_t j=index;j+1<count;++j) putSlot(obj,j,slot(obj,j+1));
        putSlot(obj,count-1,undef);
        // Re-entering an earlier shape must restore its storage class.
        // A checked layout can survive arbitrary calls and a collection.
        if(count-1==inlineSlots(obj)&&field(obj,Properties)!=undef) {
            V store=field(obj,Properties);
            for(size_t j=0;j+1<count;++j)
                ctx->write(obj,field(obj,Fields+j),field(store,j));
            field(obj,Properties)=undef;
        }
        changeLayout(obj,shapes[next].tag);
    }
    return true;
}
// A private vector suffices when the initial ordinary prototype
// chain contributes no keys. The generated loop compares the shape
// again before each step. A changed shape comes back here for a
// descriptor check, without restarting the enumeration.
V VM::forInKeys(V obj) {
    if(nullish(obj)) return ctx->vector(0);
    if(hasType(obj,Type::Object)) {
        V parent=field(obj,Proto);
        while(hasType(parent,Type::Object)&&!shape(parent).hasEnumerable)
            parent=field(parent,Proto);
        if(parent==nil) return keys(obj,false,true);
    }
    return forInCursor(obj);
}

V VM::forInCursor(V obj) {
    // Keep the slow iterator in the traced heap. It can outlive the
    // current call frame when the loop body suspends a generator.
    Roots r(ctx);
    V &base=r.keep(nullish(obj)?nil:box(obj));
    V &visited=r.keep(emptyCollection(Type::Set));
    V cursor=object(Type::Iterator);
    field(cursor,Payload)=base;
    field(cursor,Extra)=visited;
    return cursor;
}

V VM::forInNext(V obj,V cursor,size_t index) {
    if(is(cursor,SC_KIND_VECTOR)) {
        if(index>=size(cursor)) return no;
        V name=field(cursor,index);
        unsigned flags;
        return own(obj,keyOf(name),&flags)&&!(flags&Hidden)?name:hole;
    }
    // EnumerateObjectProperties considers each prototype only after
    // the preceding object is exhausted. Only existing descriptors
    // shadow names, including non-enumerable own properties. Never
    // invoke [[HasProperty]] or read ahead across a break or throw.
    Roots r(ctx);
    V &it=r.keep(cursor), &current=r.keep(field(it,Payload));
    V &seen=r.keep(field(it,Extra)), &names=r.keep(field(it,Storage));
    Slots item=r.slots(1);
    while(current!=nil) {
        if(names==undef) {
            names=keys(current,true,true);
            ctx->write(it,field(it,Storage),names);
            field(it,Length)=fix(0);
        }
        while(length(it)<size(names)) {
            item[0]=field(names,length(it));
            field(it,Length)+=fix(1);
            if(hasEntry(seen,item[0])) continue;
            unsigned flags;
            if(!own(current,keyOf(item[0]),&flags)) continue;
            insertEntry(seen,item);
            if(!(flags&Hidden)) return item[0];
        }
        names=undef;
        current=protoOf(current);
        ctx->write(it,field(it,Payload),current);
    }
    return no;
}

// A snapshot is a private Scheme vector. JS-visible arrays must get
// their own writable storage even when the keys come from a shape.
V VM::keys(V obj,bool hidden,bool snapshot,bool includeSymbols,bool symbolsOnly,bool skipIndices) {
    if(nullish(obj)) throw GuestError(ErrorKind::Type,"cannot enumerate null or undefined");
    Roots r(ctx);
    // Index storage, string indices and lazy built-in fields only
    // contribute string keys. Symbols can only be in the named shape.
    if(symbolsOnly&&!isProxy(obj)&&(!isObj(obj)||!shape(obj).hasSymbols)) return array(0);
    V &base=r.keep(obj);
    bool ordinary=!skipIndices&&!hidden&&!hasType(obj,Type::ModuleNamespace)&&!isProxy(obj)&&!includeSymbols&&!symbolsOnly&&isObj(obj)&&!arrayObject(obj)&&!isView(obj)&&!hasType(obj,Type::String);
    // Reflect.ownKeys includes non-enumerable names and symbols. An
    // ordinary object's exact shape determines the complete key order.
    bool all=!skipIndices&&hidden&&includeSymbols&&!symbolsOnly&&hasType(obj,Type::Object);
    auto fromShape=[&](V source) {
        if(all) return snapshot?source:arrayOf(r.copy(data(source),size(source)));
        V tag=field(base,ShapeId);
        V *slot=data(*enumCache)+2*(tag&2046);
        slot[0]=tag;
        ctx->write(*enumCache,slot[1],source);
        slot[2]=boolean(shape(base).enumerationInSlotOrder);
        return snapshot?source:arrayOf(r.copy(data(source),size(source)));
    };
    if(all&&shape(obj).ownNames) return fromShape(*shape(obj).ownNames);
    if(ordinary&&shape(obj).enumerableNames) return fromShape(*shape(obj).enumerableNames);
    std::vector<Key> ordered;
    if(hasType(base,Type::ModuleNamespace)) {
        moduleExports(base);
        // The linker supplies sorted UTF-16 names, including strings
        // that would sort as array indices on an ordinary object.
        for(auto prop:shape(base).props) {
            if(symbols.contains(prop.key)?!includeSymbols&&!symbolsOnly:symbolsOnly) continue;
            if(!hidden&&((prop.flags&Hidden)||!own(base,prop.key))) continue;
            ordered.push_back(prop.key);
        }
    } else if(isProxy(base)) {
        // Keep trap order even for canonical indices. Reflect.ownKeys
        // and getOwnPropertyNames do not consult enumerability.
        for(Key k:proxyKeys(base)) {
            if(symbols.contains(k)?!includeSymbols&&!symbolsOnly:symbolsOnly) continue;
            unsigned flags=0;
            if(!hidden&&!own(base,k,&flags)) continue;
            if(!(flags&Hidden)) ordered.push_back(k);
        }
    } else {
        std::vector<std::pair<uint32_t,Key>> indices;
        std::vector<Key> strings,syms;
        auto take=[&](Key k,unsigned flags) {
            if(!hidden&&(flags&Hidden)) return;
            if(symbols.contains(k)) {
                if(includeSymbols||symbolsOnly) syms.push_back(k);
            } else if(!symbolsOnly) {
                uint32_t i;
                if(indexText(names[k],i)) {
                    if(!skipIndices) indices.emplace_back(i,k);
                }
                else strings.push_back(k);
            }
        };
        if(hasType(base,Type::String)&&!skipIndices) {
            size_t n=size(field(base,Payload));
            for(size_t i=0;i<n;i++) take(keyOf(fix(i)),0);
        }
        if(isView(base)&&!symbolsOnly&&!skipIndices)
            for(size_t i=0;i<length(base);i++) take(keyOf(fix(i)),0);
        if(arrayObject(base)||isStr(base)) {
            size_t n=isStr(base)?size(base):std::min(length(base),size(field(base,Storage)));
            if(!symbolsOnly&&!skipIndices) {
                for(size_t i=0;i<n;i++) if(isStr(base)||field(field(base,Storage),i)!=hole)
                    take(keyOf(fix(i)),0);
                if(hasType(base,Type::SparseArray)) {
                    std::vector<uint32_t> sparse;
                    sparseIndices(base,sparse);
                    for(uint32_t i:sparse) take(keyOf(fix(i)),0);
                }
            }
            take(key(U"length"),Hidden);
        }
        if(isObj(base)) {
            if(hidden&&lazyPrototype(base)) get(base,U"prototype");
            for(auto prop:shape(base).props) take(prop.key,prop.flags);
        }
        std::sort(indices.begin(),indices.end());
        for(auto [i,k]:indices) ordered.push_back(k);
        ordered.insert(ordered.end(),strings.begin(),strings.end());
        ordered.insert(ordered.end(),syms.begin(),syms.end());
    }
    // A proxy must still perform all invariant checks, even if a
    // consumer such as an inspector only wants non-index properties.
    if(skipIndices && (isProxy(base)||hasType(base,Type::ModuleNamespace))) {
        std::erase_if(ordered,[&](Key k) {
            uint32_t i;
            return !symbols.contains(k)&&indexText(names[k],i);
        });
    }
    // Embedders can create private names for internal slots. Such a
    // name is never exposed by reflection, including through a proxy.
    if(symbolsOnly||includeSymbols) std::erase_if(ordered,[&](Key k) {
        return privateSymbol(k);
    });
    if(ordinary||all) {
        // Object.keys sorts indices before names, skips hidden
        // slots and includes accessors. Only an exact correspondence
        // permits the compiler to use a key's ordinal for a data read.
        auto &layout=shape(base);
        if(ordinary) layout.enumerationInSlotOrder=ordered.size()==layout.props.size()&&
            std::equal(ordered.begin(),ordered.end(),layout.props.begin(),
                [](Key k,Property p){return k==p.key&&!(p.flags&Accessor);});
        V *cell=scheme_root(ctx);
        (all?layout.ownNames:layout.enumerableNames)=cell;
        ctx->write(V(cell),*cell,ctx->vector(ordered.size()));
        for(size_t i=0;i<ordered.size();i++) {
            V name=keyValue(ordered[i]);
            ctx->write(*cell,field(*cell,i),name);
        }
        return fromShape(*cell);
    }
    base=snapshot?ctx->vector(ordered.size()):array(ordered.size());
    for(size_t i=0;i<ordered.size();i++) {
        V name=keyValue(ordered[i]);
        if(snapshot) ctx->write(base,field(base,i),name);
        else indexSet(base,uint32_t(i),name);
    }
    return base;
}
size_t VM::lengthOf(V x) {
    if(arrayObject(x)) return length(x);
    if(isStr(x)) return size(x);
    double len=integral(numeric(get(x,U"length")));
    return size_t(std::clamp(len,0.,9007199254740991.));
}
size_t VM::count(V x) {
    size_t len=lengthOf(x);
    if(len>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid array-like length");
    return len;
}
V VM::arguments(Slots args) {
    Roots r(ctx);
    V &o=r.keep(object(Type::Arguments,0,2+args.size()));
    field(o,Proto)=prototype(Type::Object);
    define(o,U"length",fix(args.size()),Hidden);
    // Arguments objects have their own %Array.prototype.values%, even
    // after user code replaces the prototype's iterator method.
    define(o,iteratorKey,field(*arrayGuard,4),Hidden);
    for(size_t i=0;i<args.size();i++) {
        Key k=keyOf(fix(i));
        define(o,k,args[i]);
    }
    return o;
}
V VM::apply(V fn,V receiver,V list,V newConstructor) {
    if(nullish(list)) return call(fn,receiver,{},newConstructor);
    Roots r(ctx);
    V &proc=r.keep(fn), &self=r.keep(receiver), &src=r.keep(list), &target=r.keep(newConstructor);
    if(is(src,SC_KIND_VECTOR)) return call(proc,self,r.copy(data(src),size(src)),target);
    size_t n=count(src);
    if(n>size_t(ctx->ptr<SC_CTX_STACK_LIMIT>()-ctx->top())/2)
        throw GuestError(ErrorKind::Range,"too many arguments");
    Slots values=r.slots(n);
    for(size_t i=0;i<n;i++) values[i]=indexGet(src,i);
    return call(proc,self,values,target);
}

bool indexOf(V k,uint32_t &i) {
    if(isFix(k) && uint64_t(integer(k))<UINT32_MAX) { i=uint32_t(integer(k)); return true; }
    return isStr(k)&&indexText(text(k),i);
}
uint32_t VM::arrayLength(V value) {
    Roots r(ctx);
    V &v=r.keep(value);
    // ArraySetLength calls ToUint32 and then ToNumber. An object can
    // have a different conversion the second time.
    double number=numeric(v);
    uint32_t n=uint32_t(int32(number));
    if((jsObject(v)?numeric(v):number)!=double(n))
        throw GuestError(ErrorKind::Range,"invalid array length");
    return n;
}
bool VM::resizeArray(V &obj,uint32_t n,bool strict,bool lock) {
    size_t count=length(obj);
    unsigned state=shape(obj).state;
    if(state&LengthLocked) {
        if(strict) throw GuestError(ErrorKind::Type,"read-only array length");
        return false;
    }
    bool blocked=false;
    if(n>count) {
        if(isArray(obj)) indexSet(obj,n-1,hole);
        else field(obj,Length)=fix(n);
    } else if(n<count) {
        V storage=field(obj,Storage);
        size_t end=std::min(count,size(storage));
        // ArraySetLength deletes in descending order, stopping at the
        // first non-configurable element. There are no traps on an
        // array's own deletion. Compute that boundary using only live
        // indices so the cost never depends on the size of a gap.
        if((state&Sealed)&&n<end) {
            for(size_t j=end;j>n;--j) if(field(storage,j-1)!=hole) {
                n=uint32_t(j);
                blocked=true;
                break;
            }
        }
        std::vector<uint32_t> sparse;
        if(!isArray(obj)) {
            sparseIndices(obj,sparse,n);
            if((state&Sealed)&&!sparse.empty()) {
                n=*std::max_element(sparse.begin(),sparse.end())+1;
                blocked=true;
            }
        }
        std::vector<std::pair<uint32_t,Key>> props;
        for(auto p:shape(obj).props) {
            uint32_t i;
            if(!indexText(names[p.key],i)||i<n) continue;
            if((p.flags&Permanent)||(state&Sealed)) { n=i+1; blocked=true; }
            else props.emplace_back(i,p.key);
        }
        if(n<end) std::fill(data(storage)+n,data(storage)+end,hole);
        for(uint32_t i:sparse) if(i>=n) storeSparse(obj,i,hole);
        std::sort(props.rbegin(),props.rend());
        for(auto [i,k]:props) if(i>=n) remove(obj,k,true);
        field(obj,Length)=fix(n);
        if(n<=size(field(obj,Storage))) arrayClass(obj,Type::Array);
    }
    if(lock) restrictObject(obj,LengthLocked);
    if(blocked&&strict) throw GuestError(ErrorKind::Type,"cannot delete non-configurable element");
    return !blocked;
}

V VM::reserveArray(V &obj,size_t capacity) {
    V store=field(obj,Storage);
    if(size(store)>=capacity) return store;
    V next=ctx->vector(capacity,hole);
    store=field(obj,Storage);
    std::copy_n(data(store),std::min(size(store),length(obj)),data(next));
    ctx->write(obj,field(obj,Storage),next);
    return next;
}
void VM::indexSet(V x,uint32_t i,V v) {
    if(isView(x)) { typedSet(x,i,v); return; }
    // Array.prototype can gain a dense element without a shape change.
    if(arrayGuard&&(x==prototype(Type::Array)||!agent.children.empty())) invalidatePrototype(x);
    if(shape(x).state&Frozen) throw GuestError(ErrorKind::Type,"cannot modify frozen array");
    V store=field(x,Storage);
    if(i<size(store)) {
        ctx->write(store,field(store,i),v);
        if(i>=length(x)) field(x,Length)=fix(int64_t(i)+1);
        return;
    }
    Roots r(ctx);
    V &obj=r.keep(x), &value=r.keep(v);
    // Keep adjacent growth dense. Once a high element exists the
    // prefix stays fixed, so no index can ever occur in both stores.
    if(field(obj,Payload)!=undef||i-size(store)>=65536) {
        arrayClass(obj,Type::SparseArray);
        storeSparse(obj,i,value);
    } else {
        size_t capacity=std::max<size_t>({8,size(store)*2,size_t(i)+1});
        store=reserveArray(obj,capacity);
        ctx->write(store,field(store,i),value);
        if(length(obj)<=capacity) arrayClass(obj,Type::Array);
    }
    if(i>=length(obj)) field(obj,Length)=fix(int64_t(i)+1);
}
V VM::indexGet(V x,size_t i) {
    if(isView(x)) return i<UINT32_MAX?typedGet(x,i):undef;
    if(arrayObject(x)&&i<length(x)) {
        V v=arrayElement(x,i);
        if(v!=hole) return v;
    }
    if(arrayObject(x)&&i<UINT32_MAX&&field(x,ShapeId)==0&&ordinaryIndices(x)) return undef;
    if(isStr(x)||hasType(x,Type::String)) {
        V str=isStr(x)?x:field(x,Payload);
        if(i<size(str)) {
            char32_t c=unitAt(str,i);
            return string({&c,1});
        }
    }
    Roots r(ctx);
    V &obj=r.keep(x);
    Key k=keyOf(fix(i));
    return read(obj,k);
}
// The first three own layouts have inline shape/slot pairs. Keep
// those stable when the site becomes megamorphic. A write site must
// additionally rule out read-only descriptors before publishing a pair.
static bool cacheOwnSlot(V cache,V tag,int index) {
    if(field(cache,21)!=no) return false;
    field(cache,21)=field(cache,11);
    field(cache,22)=field(cache,12);
    field(cache,11)=field(cache,1);
    field(cache,12)=field(cache,2);
    field(cache,1)=tag;
    field(cache,2)=fix(index);
    return true;
}
// Allocate a small, direct-mapped extension only for sites that have
// outgrown their inline cases. Cache data slots, never values or
// object identities. A negative slot addresses the immediate prototype.
// The receiver and parent tags are both required even for inherited
// matches with different child shapes.
static V extendRead(VM &vm,V cache,V x,V parent,int index,V value) {
    if(!isObj(parent)) return value;
    V child=field(x,ShapeId), owner=field(parent,ShapeId);
    V table=field(cache,13);
    if(table==no) {
        Roots roots(vm.ctx);
        V &site=roots.keep(cache), &saved=roots.keep(value);
        table=vm.ctx->vector(4*32,no);
        vm.ctx->write(site,field(site,13),table);
        value=saved;
    }
    // Match cached-overflow's hash of the two tagged shape ids.
    V *entry=data(table)+4*(((child*5+owner)>>1)&31);
    entry[0]=child;
    entry[1]=owner;
    entry[2]=fix(index);
    return value;
}
// The legacy caller extension applies only to ordinary sloppy functions
// inheriting the original restricted property. A user descriptor must
// still run normally, as must %ThrowTypeError% on strict functions.
static bool legacyCaller(VM &vm,V receiver,V holder,Key key,V accessor) {
    if(!hasType(receiver,Type::Function)||!sloppySource(functionSourceOf(receiver))
       ||vm.names[key]!=U"caller") return false;
    auto &realm=vm.functionRealm(receiver);
    return holder==realm.prototype(Type::Function)&&accessor==*realm.throwTypeError;
}

// Compiler-managed delimiters and their identities occupy adjacent GC
// roots. This walk is paid only when the property is observed. The stack
// already accounts for inlining and unwinding through a JS exception.
static V callerOf(VM &vm,V fn) {
    auto *base=vm.ctx->ptr<SC_CTX_STACK_BASE>();
    bool found=false;
    for(auto *p=vm.ctx->top();p>base;) {
        --p;
        if(*p==SC_HOST_PRIVATE_FRAME&&found) return nil;
        if(*p!=SC_HOST_FRAME||p+1>=vm.ctx->top()) continue;
        V who=p[1];
        if(found) {
            if(!hasType(who,Type::Function)||&vm.functionRealm(who)!=&vm.functionRealm(fn)) return nil;
            return who;
        }
        if(who==fn) found=true;
    }
    return nil;
}

// The base of a super reference can change between evaluations. Cache
// data slots on that base only. Accessors and exotic objects require
// the original receiver, which can differ even for the same base.
V VM::getSuperName(V base,V cache,V receiver) {
    if(nullish(base)) throw GuestError(ErrorKind::Type,"null super base");
    Key k=integer(field(cache,0));
    if(hasType(base,Type::Object)) {
        int i=locate(base,k);
        if(i>=0&&!(shape(base).props[i].flags&Accessor)) {
            if(!cacheOwnSlot(cache,field(base,ShapeId),i))
                return extendRead(*this,cache,base,field(base,Proto),i,slot(base,i));
            return slot(base,i);
        }
    }
    return read(base,k,receiver);
}

V VM::getName(V x,V cache) {
    Key k=integer(field(cache,0));
    if(isProxy(x)) return proxyRead(x,k,x);
    if(hasType(x,Type::ModuleNamespace)) return read(x,k);
    if(!jsObject(x)) {
        if(isStr(x)&&names[k]!=U"length") {
            V parent=prototype(Type::String);
            int i=locate(parent,k);
            if(i>=0&&!(shape(parent).props[i].flags&Accessor)) {
                field(cache,3)=hole;
                field(cache,4)=field(parent,ShapeId);
                field(cache,5)=fix(i);
                ctx->write(cache,field(cache,6),parent);
                return slot(parent,i);
            }
        }
        return read(x,k);
    }
    // Accessor caches describe the descriptor's address. Never cache
    // the getter itself. Redefining a getter need not change the layout,
    // and two objects with identical layouts can have different getters.
    auto getAccessor=[&](V owner,size_t index) {
        V getter=field(slot(owner,index),0);
        if(legacyCaller(*this,x,owner,k,getter)) return callerOf(*this,x);
        // A class getter with a compiler-verified body may be inlined on
        // future reads. Watch the owner so even a same-shape redefinition
        // invalidates the guard before it can invoke a stale getter.
        if(owner!=x&&hasType(x,Type::Object)&&hasType(owner,Type::Object)&&
           owner!=prototype(Type::Object)&&hasType(getter,Type::Function)&&
           field(getter,Extra)==fix(NonConstructor)) {
            V info=field(getter,Storage);
            if(is(info,SC_KIND_VECTOR)&&size(info)==1&&isFix(field(info,0))&&integer(field(info,0))<0) {
                V version=watch(owner);
                if(version!=no) {
                    field(cache,18)=field(x,ShapeId);
                    field(cache,19)=version;
                    ctx->write(cache,field(cache,20),info);
                }
            }
        }
        return getter==undef?undef:call(getter,x,{});
    };
    auto rememberAccessor=[&](V owner,int index) {
        field(cache,14)=field(x,ShapeId);
        field(cache,15)=owner==x?no:field(owner,ShapeId);
        field(cache,16)=fix(index);
        return getAccessor(owner,index);
    };
    {
        V shapeId=field(x,ShapeId);
        if(shapeId==field(cache,14)) {
            V owner=field(cache,15),parent=field(x,Proto);
            if(owner==no) return getAccessor(x,integer(field(cache,16)));
            if(isObj(parent)&&owner==field(parent,ShapeId))
                return getAccessor(parent,integer(field(cache,16)));
        }
        if(shapeId==field(cache,1)) return slot(x,integer(field(cache,2)));
        if(shapeId==field(cache,11)) return slot(x,integer(field(cache,12)));
        if(shapeId==field(cache,21)) return slot(x,integer(field(cache,22)));
        int i=locate(x,k);
        if(i>=0) {
            if(shape(x).props[i].flags&Accessor) return rememberAccessor(x,i);
            if(!cacheOwnSlot(cache,shapeId,i)) return extendRead(*this,cache,x,field(x,Proto),i,slot(x,i));
            return slot(x,i);
        }
    }
    // A slot in the grandparent uses a negative displacement (-2-index).
    // Reserve -1 for misses on a chain ending at the immediate parent.
    if(names[k]!=U"length"&&names[k]!=U"prototype") {
        V parent=protoOf(x);
        if(isObj(parent)) {
            if(isProxy(parent)) return proxyRead(parent,k,x);
            if(hasType(parent,Type::ModuleNamespace)) return read(parent,k,x);
            V owner=parent;
            int index=locate(parent,k);
            if(index<0&&isObj(field(parent,Proto))) {
                owner=field(parent,Proto);
                if(hasType(owner,Type::ModuleNamespace)) return read(owner,k,x);
                index=locate(owner,k);
                if(index<0) return read(x,k);
            }
            if(index>=0&&owner==parent&&(shape(owner).props[index].flags&Accessor))
                return rememberAccessor(parent,index);
            if((index>=0&&!(shape(owner).props[index].flags&Accessor))||
               (index<0&&field(parent,Proto)==nil)) {
                // An inherited method with a private prefix descriptor
                // can use a versioned prototype guard at the next call.
                if(index>=0&&owner==parent&&hasType(owner,Type::Object)&&
                   owner!=prototype(Type::Object)) {
                    V fn=slot(parent,index);
                    if(callable(fn)&&field(fn,Extra)==fix(NonConstructor)&&
                       is(field(fn,Storage),SC_KIND_VECTOR)&&size(field(fn,Storage))==2&&
                       isFix(field(field(fn,Storage),0))&&integer(field(field(fn,Storage),0))<0) {
                        V version=watch(parent);
                        if(version!=no) {
                            field(cache,18)=field(x,ShapeId);
                            field(cache,19)=version;
                            ctx->write(cache,field(cache,20),field(fn,Storage));
                        }
                    }
                }
                if(index>=0&&owner==parent&&field(cache,9)!=no)
                    return extendRead(*this,cache,x,parent,-index-1,slot(parent,index));
                field(cache,3)=field(x,ShapeId);
                if(field(cache,4)!=field(parent,ShapeId)&&integer(field(cache,5))>=-1) {
                    field(cache,9)=field(cache,4);
                    field(cache,10)=field(cache,5);
                }
                field(cache,4)=field(parent,ShapeId);
                field(cache,5)=fix(owner==parent?index:-2-index);
                if(owner!=parent) field(cache,8)=field(owner,ShapeId);
                return index<0?undef:slot(owner,index);
            }
        }
    }
    return read(x,k);
}
V VM::putName(V x,V cache,V value,bool strict) {
    Key k=integer(field(cache,0));
    if(!jsObject(x)||isProxy(x)) return set(x,k,value,strict);
    invalidateWatch(x);
    V shapeId=field(x,ShapeId);
    int i;
    // A write site is distinct from a read site, even in a compound
    // assignment. Its three pairs hold only writable own data slots.
    // Cache full shape tags so a watcher never takes the unchecked path.
    if(shapeId==field(cache,1)) i=integer(field(cache,2));
    else if(shapeId==field(cache,11)) i=integer(field(cache,12));
    else if(shapeId==field(cache,21)) i=integer(field(cache,22));
    else {
        // A previous addition at this site identifies a transition.
        // The write guard certifies all possible prototypes. A blocked
        // key instead needs an exact chain check, as in host-transition.
        if(shapeId==field(cache,3)&&hasType(x,Type::Object)) {
            V parent=field(x,Proto);
            V grand=isObj(parent)?field(parent,Proto):nil;
            if(field(field(cache,17),0)==yes||
               ((isObj(parent)?field(parent,ShapeId):nil)==field(cache,4)&&
                (isObj(grand)?field(grand,ShapeId):nil)==field(cache,8)&&
                (!isObj(grand)||field(grand,Proto)==nil))) {
                size_t slot=integer(field(cache,5));
                V store=field(x,Properties);
                size_t capacity=store==undef?size(x):size(store);
                V next=field(cache,6);
                if(slot>=capacity) {
                    Roots roots(ctx);
                    V &target=roots.keep(x), &saved=roots.keep(value);
                    growProperties(target,capacity);
                    x=target;
                    value=saved;
                }
                putSlot(x,slot,value);
                changeLayout(x,next);
                return value;
            }
        }
        i=locate(x,k);
        if(i<0||(shape(x).props[i].flags&(Accessor|ReadOnly))) return set(x,k,value,strict,cache);
        if(!cacheOwnSlot(cache,shapeId,i)) {
            // Keep the inline cases stable at megamorphic sites. This
            // table is private to the store and contains only fixnums.
            V table=field(cache,13);
            if(table==no) {
                Roots roots(ctx);
                V &site=roots.keep(cache), &obj=roots.keep(x), &saved=roots.keep(value);
                table=ctx->vector(2*32,no);
                ctx->write(site,field(site,13),table);
                x=obj;
                value=saved;
            }
            auto entry=data(table)+(shapeId&62);
            entry[0]=shapeId;
            entry[1]=fix(i);
        }
    }
    putSlot(x,i,value);
    return value;
}
// Test a proposed assignment of property keys to fixed slots. A
// positive result is a shape tag, not a reference to this mutable
// cache. Callbacks may therefore reenter the same code on another shape.
// Cache two successes and two misses. Never inspect a property value.
V VM::fieldCache(Slots args) {
    V plan=ctx->vector(4+args.size(),no);
    std::copy(args.begin(),args.end(),data(plan)+4);
    return plan;
}
V VM::enterLayout(V x,V plan) {
    if(!isObj(x)||(field(x,ShapeId)&watchBit)) return no;
    const Shape &s=shape(x);
    for(size_t j=4;j<size(plan);j+=2) {
        Key k=integer(field(field(plan,j),0));
        int encoded=integer(field(plan,j+1));
        size_t i=encoded<0?-1-encoded:encoded;
        unsigned reject=encoded<0?Accessor|ReadOnly:Accessor;
        if(i>=s.props.size()||s.props[i].key!=k||(s.props[i].flags&reject)) {
            field(plan,3)=field(plan,2);
            field(plan,2)=s.tag;
            return no;
        }
    }
    field(plan,1)=field(plan,0);
    field(plan,0)=s.tag;
    // The low 32 bits uniquely identify a shape. Flip one high bit
    // only in the lexical token to distinguish out-of-line storage.
    return field(x,Properties)==undef?s.tag:s.tag^(V(1)<<32);
}
// A sequence of plain additions to a fresh object can use its
// canonical final layout from the first allocation. Invalidate the
// whole group before a conflicting descriptor becomes visible. A
// disabled group falls back to sequential strict property assignment.
V VM::initialShape(Slots sites) {
    std::vector<Key> keys;
    int id=0;
    for(V site:sites) {
        Key k=integer(field(site,0));
        uint32_t index;
        if(proxyShape||writeGuards[k].blocked||names[k]==U"length"||indexText(names[k],index)||
           shapes[id].find(k)>=0) return ctx->vector(1,no);
        keys.push_back(k);
        id=transition(id,k,0);
    }
    V *cell=scheme_root(ctx);
    ctx->write(V(cell),*cell,ctx->vector(1,shapes[id].tag));
    for(Key k:keys) writeGuards[k].initialShapes.push_back(cell);
    return *cell;
}
// For an initializer that also tests membership, a writable inherited
// property is observable. Cache absence on the actual prototype chain,
// including both links, independently of the global assignment guard.
V VM::prefixShape(Slots sites) {
    int id=0;
    for(V site:sites) {
        Key k=integer(field(site,0));
        uint32_t index;
        if(names[k]==U"length"||indexText(names[k],index)||shapes[id].find(k)>=0)
            return ctx->vector(3,no);
        id=transition(id,k,0);
    }
    V descriptor=ctx->vector(3,no);
    field(descriptor,0)=shapes[id].tag;
    return descriptor;
}
V VM::probeShape(V parent,V descriptor) {
    V tag=field(descriptor,0);
    if(tag==no||!hasType(parent,Type::Object)) return no;
    V base=field(parent,Proto);
    if(!hasType(base,Type::Object)||field(base,Proto)!=nil) return no;
    for(auto prop:shapes[shapeIndex(tag)].props) {
        if(shape(parent).find(prop.key)>=0||shape(base).find(prop.key)>=0) return no;
    }
    field(descriptor,1)=field(parent,ShapeId);
    field(descriptor,2)=field(base,ShapeId);
    return tag;
}
V VM::makeSite(Key k) {
    static_assert(SC_CACHE_WORDS==24);
    auto &guard=writeGuards[k];
    if(!guard.cell) {
        guard.cell=scheme_root(ctx);
        V cell=ctx->vector(1,boolean(!proxyShape&&!guard.blocked));
        ctx->write(V(guard.cell),*guard.cell,cell);
    }
    V site=ctx->allocate(SC_KIND_HOST_CACHE,0,SC_CACHE_WORDS);
    std::fill_n(data(site),SC_CACHE_WORDS-1,no);
    field(site,0)=fix(k);
    field(site,2)=fix(0);
    field(site,7)=keyMask(k);
    field(site,17)=*guard.cell;
    return site;
}
// Computed reads, writes and hasOwnProperty share shape information.
// A fixnum policy gives own data attributes. A site identifies a guarded
// addition. Negative entries can also record a complete ordinary chain
// with no matching descriptor. Never cache an inherited value here.
static size_t propertyOffset(V tag,Text t) {
    // Use both ends of the key. Keys sharing a suffix and length
    // would otherwise evict each other on each visit to the layout.
    V hash=((tag*17)^(tag>>9))+t.size()*8+t.front()*32+t.back();
    return VM::propertyWords*(hash&(VM::propertyEntries-1));
}
int VM::cachedProperty(V obj,V name) {
    Text t=text(name);
    if(t.empty()) return shape(obj).find(key(t));
    V tag=field(obj,ShapeId);
    V *entry=data(*lookupCache)+propertyOffset(tag,t);
    if(entry[0]==tag&&(entry[1]==name||text(entry[1])==t)) return integer(entry[2]);
    Key id=key(t);
    int i=shape(obj).find(id);
    if(i>=0&&(shape(obj).props[i].flags&Accessor)) return i;
    entry[0]=tag;
    ctx->write(*lookupCache,entry[1],name);
    entry[2]=fix(i);
    entry[3]=i>=0&&!(tag&watchBit)?fix(shape(obj).props[i].flags):no;
    // For own data, the prototype tags are unused. Keep the actual
    // key inline as two four-unit spans and the length, so the generated
    // code can check the whole key without following the name pointer.
    // The units are UTF-16 in 32-bit slots. Use a tagged immediate for
    // each pair to keep the entire entry visible to the precise GC.
    if(i>=0&&t.size()>=4&&t.size()<=8) {
        auto pair=[&](size_t start) {
            uint64_t word;
            std::memcpy(&word,t.data()+start,sizeof(word));
            return word<<1;
        };
        entry[4]=pair(0)|(uint64_t(t.size())<<56);
        entry[5]=pair(2);
        entry[6]=pair(t.size()-4);
        entry[7]=pair(t.size()-2);
    } else {
        entry[4]=entry[5]=entry[7]=no;
        entry[6]=i<0?keyMask(id):no;
    }
    return i;
}
// Only called immediately after an own miss from cachedProperty. Array
// elements, string wrappers and lazy function properties have additional
// state, so accept ordinary objects exclusively. A changed prototype of
// the same shape is interchangeable after checking the entire chain.
bool VM::cacheMissing(V obj,V name) {
    Text t=text(name);
    if(t.empty()) return false;
    V parent=field(obj,Proto);
    if(parent==nil) return true;
    if(!hasType(parent,Type::Object)) return false;
    Key id=key(t);
    if(locate(parent,id)>=0) return false;
    V grand=field(parent,Proto);
    if(grand!=nil&&(!hasType(grand,Type::Object)||field(grand,Proto)!=nil||locate(grand,id)>=0))
        return false;
    V *entry=data(*lookupCache)+propertyOffset(field(obj,ShapeId),t);
    entry[4]=field(parent,ShapeId);
    entry[5]=grand==nil?nil:field(grand,ShapeId);
    return true;
}
V VM::get(V x,V k) {
    if(is(k,SC_KIND_HOST_PRIVATE)) return getPrivate(x,k);
    // An embedder's private symbol denotes a slot on the receiver. It
    // cannot be inherited or intercepted by a user Proxy.
    if(hasType(k,Type::Symbol)&&field(k,Storage)==yes&&!nullish(x)) {
        if(!jsObject(x)||field(k,Extra)==undef) return undef;
        int i=locate(x,integer(field(k,Extra)));
        if(i<0) return undef;
        V value=slot(x,i);
        if(!(shape(x).props[i].flags&Accessor)) return value;
        V getter=field(value,0);
        return getter==undef?undef:call(getter,x,{});
    }
    if(nullish(x)) throw GuestError(ErrorKind::Type,"cannot read property of null or undefined");
    if(isStr(k)&&hasType(x,Type::Object)) {
        int i=cachedProperty(x,k);
        if(i>=0&&!(shape(x).props[i].flags&Accessor)) return slot(x,i);
        if(i<0&&cacheMissing(x,k)) return undef;
        return read(x,key(text(k)));
    }
    uint32_t i;
    if(indexOf(k,i)) return indexGet(x,i);
    Roots r(ctx);
    V &obj=r.keep(x);
    Key id=keyOf(k);
    return read(obj,id);
}
V VM::read(V x,Key k,V receiver) {
    if(nullish(x)) throw GuestError(ErrorKind::Type,"cannot read "+utf8(names[k])+" on "+(x==undef?"undefined":"null"));
    V cur=x;
    if(isStr(x)) {
        uint32_t index;
        if(indexText(names[k],index)&&index<size(x)) return indexGet(x,index);
        if(names[k]==U"length") return fix(size(x));
        cur=prototype(Type::String);
    } else if(isNum(x)) cur=prototype(Type::Number);
    else if(x==yes || x==no) cur=prototype(Type::Boolean);
    else if(hasType(x,Type::Symbol)||hasType(x,Type::BigInt)) cur=prototype(type(x));
    for(;isObj(cur);cur=field(cur,Proto)) {
        uint32_t ix;
        if(isProxy(cur)) return proxyRead(cur,k,receiver);
        if(hasType(cur,Type::ModuleNamespace)) {
            // Namespace getters read lexical cells and never see the
            // caller's receiver. Evaluation can move the entire heap.
            cur=moduleExports(cur,k);
            receiver=cur;
        }
        if(isView(cur)&&numericIndex(k,ix)) return typedGet(cur,ix);
        if(hasType(cur,Type::String)&&indexText(names[k],ix)&&ix<size(field(cur,Payload))) return indexGet(cur,ix);
        if(arrayObject(cur)) {
            if(names[k]==U"length") return field(cur,Length);
            uint32_t index;
            if(indexText(names[k],index)&&index<length(cur)) {
                V element=arrayElement(cur,index);
                if(element!=hole) return element;
            }
        }
        int i=locate(cur,k);
        if(i<0) {
            // An ordinary function owns a prototype from creation. Even
            // an inherited read must materialize it on that function.
            if(names[k]!=U"prototype"||!lazyPrototype(cur)) continue;
            Roots r(ctx);
            V &fn=r.keep(cur);
            V &proto=r.keep(functionRealm(fn).object(Type::Object,0,4));
            define(proto,U"constructor",fn,Hidden);
            define(fn,k,proto,Hidden|Permanent);
            return proto;
        }
        V value=slot(cur,i);
        if(shape(cur).props[i].flags&Accessor) {
            V getter=field(value,0);
            if(legacyCaller(*this,receiver,cur,k,getter)) return callerOf(*this,receiver);
            return getter==undef ? undef : call(getter,receiver,{});
        }
        return value;
    }
    return undef;
}
// Reflect.set separates the object searched for a descriptor from
// the receiver on which a data property would actually be defined.
// Rejection returns false. Exceptions from conversion or a setter propagate.
bool VM::reflectSet(V target,Key k,V value,V receiver) {
    uint32_t index;
    for(V cur=target;isObj(cur);cur=field(cur,Proto)) {
        if(isProxy(cur)) return proxySet(cur,k,value,receiver);
        if(hasType(cur,Type::ModuleNamespace)) return false;
        if(isView(cur)&&numericIndex(k,index)) {
            if(immutableView(cur)) return false;
            if(cur==receiver) {
                typedSet(cur,index,value);
                return true;
            }
            if(index>=length(cur)) return true;
            break;
        }
        unsigned attrs;
        if(!own(cur,k,&attrs)) continue;
        if(attrs&Accessor) {
            V setter=field(slot(cur,locate(cur,k)),1);
            if(legacyCaller(*this,receiver,cur,k,setter)) return true;
            if(!callable(setter)) return false;
            call(setter,receiver,{&value,1});
            return true;
        }
        if(attrs&ReadOnly) return false;
        break;
    }
    if(!jsObject(receiver)) return false;
    if(isProxy(receiver)) {
        // OrdinarySetWithOwnDescriptor uses a partial descriptor for
        // an existing property and creates a normal data property otherwise.
        Roots r(ctx);
        V &obj=r.keep(receiver), &v=r.keep(value);
        unsigned flags;
        bool exists=own(obj,k,&flags);
        if(exists&&(flags&(ReadOnly|Accessor))) return false;
        Slots d=r.slots(DescriptorSize,hole);
        d[Value]=v;
        if(!exists) d[Enumerable]=d[Configurable]=d[Writable]=yes;
        return proxyDefine(obj,k,d);
    }
    if(hasType(receiver,Type::ModuleNamespace)) {
        Roots roots(ctx);
        V &rhs=roots.keep(value), &ns=roots.keep(receiver);
        return own(ns,k)&&sameValue(*this,ownData(ns,k),rhs);
    }
    unsigned flags;
    bool exists=own(receiver,k,&flags);
    if(exists&&(flags&(ReadOnly|Accessor))) return false;
    if(isView(receiver)&&numericIndex(k,index)) {
        if(!exists) return false;
        typedSet(receiver,index,value);
        return true;
    }
    if(!exists&&(shape(receiver).state&NonExtensible)) return false;
    if(arrayObject(receiver)) {
        if(names[k]==U"length") {
            Roots r(ctx);
            V &array=r.keep(receiver);
            uint32_t n=arrayLength(value);
            return resizeArray(array,n,false);
        }
        if(indexText(names[k],index)&&index>=length(receiver)&&(shape(receiver).state&LengthLocked)) return false;
    }
    int pos=locate(receiver,k);
    if(exists&&(flags&Mapped)) call(field(slot(receiver,pos),1),receiver,{&value,1});
    else if(pos>=0) putSlot(receiver,pos,value);
    else define(receiver,k,value,exists?flags:0);
    return true;
}

V VM::put(V x,V k,V value,bool strict) {
    if(is(k,SC_KIND_HOST_PRIVATE)) return setPrivate(x,k,value);
    if(hasType(k,Type::Symbol)&&field(k,Storage)==yes&&jsObject(x)) {
        Key id=symbolKey(k);
        if(locate(x,id)<0) {
            Roots r(ctx);
            V &v=r.keep(value);
            define(x,id,v,Hidden);
            return v;
        }
        if(isProxy(x)) {
            putSlot(x,locate(x,id),value);
            return value;
        }
    }
    if(nullish(x)) throw GuestError(ErrorKind::Type,"cannot set property of null or undefined");
    Roots r(ctx);
    V &obj=r.keep(x), &v=r.keep(value);
    if(hasType(x,Type::Object)&&isStr(k)&&size(k)) {
        int i=cachedProperty(obj,k);
        if(i<0) {
            size_t offset=propertyOffset(field(obj,ShapeId),text(k))+3;
            V site=field(*lookupCache,offset);
            if(site==no) {
                site=makeSite(key(text(k)));
                ctx->write(*lookupCache,field(*lookupCache,offset),site);
            }
            return putName(obj,site,v,strict);
        }
        if(!(shape(obj).props[i].flags&(ReadOnly|Accessor))) {
            putSlot(obj,i,v);
            return v;
        }
    }
    uint32_t index;
    if(isView(x)&&indexOf(k,index)) {
        if(!strict&&immutableView(obj)) return v;
        typedSet(obj,index,v);
        return v;
    }
    if(hasType(x,Type::String)&&indexOf(k,index)&&index<size(field(x,Payload))) {
        if(strict) throw GuestError(ErrorKind::Type,"read-only string index");
        return v;
    }
    if(arrayObject(x)&&indexOf(k,index)) {
        unsigned state=shape(x).state;
        bool dense=arrayElement(x,index)!=hole;
        if(!dense&&(field(x,ShapeId)!=0||!ordinaryIndices(x))) {
            Key id=keyOf(k);
            for(V cur=obj;isObj(cur);cur=field(cur,Proto)) {
                if(isProxy(cur)||isView(cur)) return set(obj,id,v,strict);
                if(arrayObject(cur)&&arrayElement(cur,index)!=hole) {
                    if(shape(cur).state&Frozen) {
                        if(strict) throw GuestError(ErrorKind::Type,"read-only array index");
                        return v;
                    }
                    break;
                }
                int i=locate(cur,id);
                if(i<0) continue;
                if(cur==obj||(shape(cur).props[i].flags&(Accessor|ReadOnly))) return set(obj,id,v,strict);
                break;
            }
        }
        if((state&Frozen)||(!dense&&(state&NonExtensible))||((state&LengthLocked)&&index>=length(obj))) {
            if(strict) {
                if(!dense&&(state&NonExtensible))
                    throw GuestError(ErrorKind::Type,"Cannot add property "+std::to_string(index)+", object is not extensible");
                throw GuestError(ErrorKind::Type,"Cannot assign to read only property '"+
                    (dense?std::to_string(index):"length")+"' of object '[object Array]'");
            }
            return v;
        }
        indexSet(obj,index,v);
        return v;
    }
    Key id=keyOf(k);
    return set(obj,id,v,strict);
}
// Formatting a strict-assignment error must not run a user getter
// or a proxy trap. Only consult ordinary data properties on prototypes.
static std::string assignmentReceiver(VM& vm,V obj) {
    for(V p=obj;isObj(p)&&!isProxy(p);p=field(p,Proto)) {
        int index=vm.locate(p,vm.tagKey);
        if(index<0) continue;
        if(!(vm.shape(p).props[index].flags&(Accessor|Mapped))) {
            V tag=vm.slot(p,index);
            if(isStr(tag)) return "[object "+utf8(text(tag))+"]";
        }
        break;
    }
    const Key constructor=vm.key(U"constructor"),name=vm.key(U"name");
    for(V p=field(obj,Proto);isObj(p)&&!isProxy(p);p=field(p,Proto)) {
        int index=vm.locate(p,constructor);
        if(index<0) continue;
        if(vm.shape(p).props[index].flags&(Accessor|Mapped)) break;
        V fn=vm.slot(p,index);
        if(!hasType(fn,Type::Function)) break;
        index=vm.locate(fn,name);
        if(index<0||vm.shape(fn).props[index].flags&(Accessor|Mapped)) break;
        V label=vm.slot(fn,index);
        if(isStr(label)&&size(label)) return "#<"+utf8(text(label))+">";
        break;
    }
    return "#<Object>";
}
V VM::set(V x,Key id,V value,bool strict,V cache) {
    Roots r(ctx);
    V &obj=r.keep(x), &v=r.keep(value);
    if(!jsObject(obj)) {
        // OrdinarySet on the wrapper still uses the primitive receiver.
        // This permits inherited setters, never an own data assignment.
        V wrapper=box(obj);
        if(!reflectSet(wrapper,id,v,obj)&&strict)
            throw GuestError(ErrorKind::Type,"cannot create property on primitive");
        return v;
    }
    uint32_t element;
    if(isView(obj)&&numericIndex(id,element)) {
        if(!strict&&immutableView(obj)) return v;
        typedSet(obj,element,v);
        return v;
    }
    if(arrayObject(obj)&&names[id]==U"length") {
        if(shape(obj).state&LengthLocked) {
            if(strict) throw GuestError(ErrorKind::Type,"read-only array length");
            return v;
        }
        uint32_t n=arrayLength(v);
        resizeArray(obj,n,strict);
        return v;
    }
    for(V cur=obj;isObj(cur);cur=field(cur,Proto)) {
        if(hasType(cur,Type::ModuleNamespace)) {
            if(strict) throw GuestError(ErrorKind::Type,"cannot assign to a module namespace");
            return v;
        }
        if(isProxy(cur)) {
            if(!proxySet(cur,id,v,obj)&&strict) throw GuestError(ErrorKind::Type,"proxy rejected assignment");
            return v;
        }
        // A typed array in the prototype chain handles a canonical
        // numeric key itself. An invalid index succeeds without creating
        // a property on the original receiver, even in strict mode.
        if(isView(cur)&&numericIndex(id,element)) {
            if(immutableView(cur)) {
                if(strict) throw GuestError(ErrorKind::Type,"immutable ArrayBuffer");
                return v;
            }
            if(element>=length(cur)) return v;
            break;
        }
        int i=locate(cur,id);
        if(i<0) {
            // A lazy prototype shadows a non-writable inherited property
            // just as an ordinary writable own data property would.
            if(names[id]==U"prototype"&&lazyPrototype(cur)) break;
            // Dense elements and array length do not have named slots.
            // Frozen prototype elements still reject an inherited write.
            unsigned attrs;
            if(cur!=obj&&(arrayObject(cur)||hasType(cur,Type::String))&&own(cur,id,&attrs)) {
                if(!(attrs&ReadOnly)) break;
                if(strict) throw GuestError(ErrorKind::Type,"Cannot assign to read only property '"+utf8(names[id])+
                "' of object '"+assignmentReceiver(*this,obj)+"'");
                return v;
            }
            continue;
        }
        unsigned flags=shape(cur).props[i].flags;
        // An inherited mapped property behaves like writable data. Its
        // private setter belongs to the arguments object alone.
        if((flags&Mapped)&&cur!=obj) break;
        if(flags&Accessor) {
            V setter=field(slot(cur,i),1);
            if(legacyCaller(*this,obj,cur,id,setter)) return v;
            if(callable(setter)) call(setter,obj,{&v,1});
            else if(strict) throw GuestError(ErrorKind::Type,"Cannot set property "+utf8(names[id])+
                " of "+assignmentReceiver(*this,obj)+" which has only a getter");
            return v;
        }
        if(flags&ReadOnly) {
            if(strict) throw GuestError(ErrorKind::Type,"Cannot assign to read only property '"+utf8(names[id])+
                "' of object '"+assignmentReceiver(*this,obj)+"'");
            return v;
        }
        if(cur==obj) { putSlot(obj,i,v); return v; }
        break;
    }
    if(shape(obj).state&NonExtensible) {
        if(strict) throw GuestError(ErrorKind::Type,"Cannot add property "+utf8(names[id])+", object is not extensible");
        return v;
    }
    // A tag does not encode the length or presence of implicit elements.
    // Cache only additions whose entire policy is described by shapes.
    uint32_t index;
    if(cache!=no&&hasType(obj,Type::Object)&&!watchedShape(field(obj,ShapeId))&&
       names[id]!=U"length"&&!numericIndex(id,index)) {
        V &site=r.keep(cache);
        V old=field(obj,ShapeId);
        define(obj,id,v);
        V parent=field(obj,Proto), grand=isObj(parent)?field(parent,Proto):nil;
        if(!isObj(grand)||field(grand,Proto)==nil) {
            field(site,3)=old;
            field(site,4)=isObj(parent)?field(parent,ShapeId):nil;
            field(site,5)=fix(shape(obj).props.size()-1);
            field(site,6)=field(obj,ShapeId);
            field(site,8)=isObj(grand)?field(grand,ShapeId):nil;
        }
    } else define(obj,id,v,lazyPrototype(obj)&&names[id]==U"prototype"?Hidden|Permanent:0);
    return v;
}
}
