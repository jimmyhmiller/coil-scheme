#include "links.hh"
#include <zlib.h>

namespace js {
// The Coil frontend can store one shared UTF-8 bytevector or a table
// of individually compressed chunks. Decode the requested range in byte
// space before converting to JS code units. A chunk can end mid-scalar.
V VM::originalText(V bytes,size_t begin,size_t end) {
    if(begin>end) throw std::logic_error("invalid compiled source range");
    if(is(bytes,SC_KIND_BYTEVECTOR)) {
        if(end>size(bytes)) throw std::logic_error("invalid compiled source range");
        return string(decode({reinterpret_cast<const char*>(data(bytes))+begin,end-begin}));
    }
    if(!is(bytes,SC_KIND_VECTOR)||size(bytes)<2||!isFix(field(bytes,0))||!isFix(field(bytes,1)))
        throw std::logic_error("invalid compiled source table");
    size_t length=integer(field(bytes,0)), block=integer(field(bytes,1));
    if(!block||block>65536||end>length||size(bytes)-2!=length/block+(length%block!=0))
        throw std::logic_error("invalid compiled source dimensions");
    std::string out;
    out.reserve(end-begin);
    std::vector<Bytef> scratch(block);
    while(begin<end) {
        size_t i=begin/block, offset=i*block;
        V chunk=field(bytes,i+2);
        uLongf expected=std::min(length-offset,block), written=expected;
        if(!is(chunk,SC_KIND_BYTEVECTOR)||
           uncompress(scratch.data(),&written,reinterpret_cast<const Bytef*>(data(chunk)),size(chunk))!=Z_OK||
           written!=expected)
            throw std::logic_error("invalid compressed source block");
        size_t stop=std::min(end,offset+expected);
        out.append(reinterpret_cast<const char*>(scratch.data())+(begin-offset),stop-begin);
        begin=stop;
    }
    return string(decode(out));
}

void VM::method(V x,Text name,Native impl,int arity,Probe probe) {
    Roots r(ctx);
    V &receiver=r.keep(x);
    V fn=builtin(name,impl,arity);
    if(probe) {
        probes.resize(natives.size(),nullptr);
        probes[integer(field(fn,Payload))]=probe;
    }
    define(receiver,name,fn,Hidden);
}
V VM::constructor(Type type,Text name,Native impl,int arity) {
    Roots r(ctx);
    V &fn=r.keep(builtin(name,impl,arity));
    field(fn,Extra)=fix(NativeConstructor);
    if(type==Type::Object) objectConstructorId=field(fn,Payload);
    define(fn,U"prototype",prototype(type),Hidden|Permanent|ReadOnly);
    define(prototype(type),U"constructor",fn,Hidden);
    define(*global,name,fn,Hidden);
    return fn;
}
V objectToString(VM &vm,V &self,Slots,bool) {
    if(self==undef) return vm.ascii("[object Undefined]");
    if(self==nil) return vm.ascii("[object Null]");
    bool array=arrayBrand(self);
    V tag=vm.read(self,vm.tagKey);
    if(isStr(tag)) return vm.string(U"[object "+String(text(tag))+U"]");
    // Only the internal slots named by Object.prototype.toString
    // supply a fallback tag. Collections and other newer builtins get
    // their names entirely from the ordinary @@toStringTag lookup.
    if(array) return vm.ascii("[object Array]");
    if(callable(self)) return vm.ascii("[object Function]");
    Type t=isStr(self)?Type::String:isNum(self)?Type::Number:isObj(self)?type(self):Type::Boolean;
    switch(t) {
    case Type::Arguments: return vm.ascii("[object Arguments]");
    case Type::Error: return vm.ascii("[object Error]");
    case Type::Boolean: return vm.ascii("[object Boolean]");
    case Type::Number: return vm.ascii("[object Number]");
    case Type::String: return vm.ascii("[object String]");
    case Type::Date: return vm.ascii("[object Date]");
    case Type::RegExp: return vm.ascii("[object RegExp]");
    default: return vm.ascii("[object Object]");
    }
}
void readDescriptor(VM &vm,V &desc,Slots out) {
    if(!jsObject(desc)) throw GuestError(ErrorKind::Type,"invalid property descriptor");
    constexpr Text names[]={U"enumerable",U"configurable",U"value",U"writable",U"get",U"set"};
    for(size_t i=0;i<DescriptorSize;++i) {
        Key key=vm.key(names[i]);
        if(!vm.has(desc,key)) { out[i]=hole; continue; }
        V v=vm.read(desc,key);
        if(i==Enumerable||i==Configurable||i==Writable) v=boolean(truthy(v));
        if((i==Getter||i==Setter)&&v!=undef&&!callable(v)) throw GuestError(ErrorKind::Type,"invalid accessor");
        out[i]=v;
    }
    if((out[Getter]!=hole||out[Setter]!=hole)&&(out[Value]!=hole||out[Writable]!=hole))
        throw GuestError(ErrorKind::Type,"invalid mixed property descriptor");
}

bool sameValue(VM &vm,V a,V b) {
    if(isNum(a)&&isNum(b)) {
        double x=real(a), y=real(b);
        if(x==0&&y==0) return std::signbit(x)==std::signbit(y);
        return x==y||(std::isnan(x)&&std::isnan(y));
    }
    return vm.strictEqual(a,b);
}

bool applyDescriptor(VM &vm,V &obj,Key k,Slots d,bool strict) {
    auto reject=[strict](const char *reason) {
        if(strict) throw GuestError(ErrorKind::Type,reason);
        return false;
    };
    if(isProxy(obj)) return vm.proxyDefine(obj,k,d)||reject("proxy rejected property definition");
    // The descriptor's own getters could have modified the target.
    // Inspect its current shape only after reading all the new fields.
    uint32_t index;
    if(isView(obj)&&vm.numericIndex(k,index)) {
        if(immutableView(obj)) {
            if(index>=length(obj)||d[Getter]!=hole||d[Setter]!=hole||d[Configurable]==yes||
               d[Enumerable]==no||d[Writable]==yes||
               (d[Value]!=hole&&!sameValue(vm,vm.typedGet(obj,index),d[Value])))
                return reject("incompatible immutable element descriptor");
            return true;
        }
        if(index>=length(obj)||d[Getter]!=hole||d[Setter]!=hole||
           d[Configurable]==no||d[Enumerable]==no||d[Writable]==no)
            return reject("invalid typed array descriptor");
        if(d[Value]!=hole) vm.typedSet(obj,index,d[Value]);
        return true;
    }
    bool isLength=arrayObject(obj)&&vm.names[k]==U"length";
    if(isLength&&d[Value]!=hole) d[Value]=fix(vm.arrayLength(d[Value]));
    unsigned old=0;
    const bool exists=vm.own(obj,k,&old);
    if(!exists&&(vm.shape(obj).state&NonExtensible)) return reject("object is not extensible");
    if(!exists&&arrayObject(obj)&&(vm.shape(obj).state&LengthLocked)&&
       indexText(vm.names[k],index)&&index>=length(obj))
        return reject("array length is not writable");
    const bool wasAccessor=old&Accessor;
    const bool requestsAccessor=d[Getter]!=hole||d[Setter]!=hole;
    const bool requestsData=d[Value]!=hole||d[Writable]!=hole;
    const bool access=requestsAccessor||(!requestsData&&wasAccessor);
    const bool sameKind=exists&&access==wasAccessor;
    auto attribute=[&](size_t slot,unsigned mask,bool reuse) {
        if(d[slot]!=hole) return d[slot]==yes?0u:mask;
        return reuse?old&mask:mask;
    };
    unsigned flags=attribute(Enumerable,Hidden,exists)|attribute(Configurable,Permanent,exists);
    if(access) flags|=Accessor;
    else flags|=attribute(Writable,ReadOnly,sameKind);
    auto cannotRedefine=[&]() {
        if(strict) throw GuestError(ErrorKind::Type,"Cannot redefine property: "+utf8(vm.names[k]));
        return false;
    };
    if(exists&&(old&Permanent)&&(!sameKind||((flags^old)&(Hidden|Permanent))))
        return cannotRedefine();

    if(hasType(obj,Type::ModuleNamespace)&&!vm.symbols.contains(k)) {
        if((flags&ReadOnly)||(d[Value]!=hole&&!sameValue(vm,vm.ownData(obj,k),d[Value])))
            return cannotRedefine();
        return true;
    }
    if(access) {
        V pair=sameKind?vm.slot(obj,vm.locate(obj,k)):undef;
        V get=sameKind?field(pair,0):undef, set=sameKind?field(pair,1):undef;
        V nextGet=d[Getter]==hole?get:d[Getter], nextSet=d[Setter]==hole?set:d[Setter];
        if(sameKind&&get==nextGet&&set==nextSet&&old==flags) return true;
        if(old&Permanent) return cannotRedefine();
        vm.accessor(obj,k,nextGet,nextSet,flags);
        return true;
    }
    if(old&Mapped) {
        // Descriptor checks have succeeded. A replacement value first
        // updates the parameter. Making it non-writable snapshots the
        // value, even when no explicit value was supplied.
        int pos=vm.locate(obj,k);
        if(d[Value]!=hole)
            vm.call(field(vm.slot(obj,pos),1),obj,d.subspan(Value,1));
        if(flags&ReadOnly) {
            V value=d[Value]==hole?vm.ownData(obj,k):d[Value];
            vm.define(obj,k,value,flags);
        } else if((old&~Mapped)!=flags) {
            vm.define(obj,k,vm.slot(obj,pos),flags|Mapped|Accessor);
        }
        return true;
    }
    // A conversion from an accessor to a data property never calls the
    // old getter. An omitted value becomes undefined in the new slot.
    V prior=sameKind?vm.ownData(obj,k):undef;
    V value=d[Value]==hole?prior:d[Value];
    if(sameKind&&old==flags&&sameValue(vm,value,prior)) return true;
    if((old&(Permanent|ReadOnly))==(Permanent|ReadOnly))
        return cannotRedefine();
    if(isLength) return vm.resizeArray(obj,uint32_t(integer(value)),strict,flags&ReadOnly);
    vm.define(obj,k,value,flags);
    return true;
}

template<bool reflect> static V defineProperty(VM &vm,V &,Slots args,bool) {
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"invalid property target");
    Key k=vm.keyOf(at(args,1));
    Roots r(vm.ctx);
    Slots d=r.slots(DescriptorSize);
    V &desc=r.keep(at(args,2));
    readDescriptor(vm,desc,d);
    bool applied=applyDescriptor(vm,args[0],k,d,!reflect);
    return reflect?boolean(applied):args[0];
}
bool ownDescriptor(VM &vm,V obj,Key k,Slots out) {
    if(isProxy(obj)) return vm.proxyOwn(obj,k,out);
    if(hasType(obj,Type::ModuleNamespace)&&!vm.symbols.contains(k)) {
        obj=vm.moduleExports(obj,k);
        if(vm.locate(obj,k)<0) return false;
        out[Enumerable]=out[Writable]=yes;
        out[Configurable]=no;
        out[Getter]=out[Setter]=hole;
        out[Value]=vm.ownData(obj,k);
        return true;
    }
    unsigned flags;
    if(!vm.own(obj,k,&flags)) return false;
    std::fill(out.begin(),out.end(),hole);
    out[Enumerable]=boolean(!(flags&Hidden));
    out[Configurable]=boolean(!(flags&Permanent));
    if(flags&Accessor) {
        V accessor=vm.slot(obj,vm.shape(obj).find(k));
        out[Getter]=field(accessor,0);
        out[Setter]=field(accessor,1);
    } else {
        out[Writable]=boolean(!(flags&ReadOnly));
        out[Value]=vm.ownData(obj,k);
    }
    return true;
}
V descriptorObject(VM &vm,Slots d) {
    // Complete descriptors have one of two immutable property layouts.
    // Proxy traps can also receive partial descriptors. Those still
    // need to omit every absent field.
    if(d[Enumerable]!=hole&&d[Configurable]!=hole) {
        bool accessor=d[Getter]!=hole&&d[Setter]!=hole;
        if(accessor||(d[Value]!=hole&&d[Writable]!=hole)) {
            V obj=vm.object(Type::Object,accessor?vm.accessorDescriptorShape:vm.dataDescriptorShape);
            field(obj,Fields)=d[accessor?Getter:Value];
            field(obj,Fields+1)=d[accessor?Setter:Writable];
            field(obj,Fields+2)=d[Enumerable];
            field(obj,Fields+3)=d[Configurable];
            return obj;
        }
    }
    Roots r(vm.ctx);
    V &desc=r.keep(vm.object(Type::Object,0,4));
    auto add=[&](DescriptorSlot i,Text name) {
        if(d[i]!=hole) vm.define(desc,name,d[i]);
    };
    add(Value,U"value");
    add(Writable,U"writable");
    add(Getter,U"get");
    add(Setter,U"set");
    add(Enumerable,U"enumerable");
    add(Configurable,U"configurable");
    return desc;
}
static V descriptor(VM &vm,V &,Slots args,bool) {
    if(nullish(at(args))) throw GuestError(ErrorKind::Type,"invalid property target");
    V name=at(args,1);
    if(hasType(args[0],Type::Object)&&isStr(name)) {
        int i=vm.cachedProperty(args[0],name);
        if(i<0) return undef;
        unsigned flags=vm.shape(args[0]).props[i].flags;
        if(!(flags&Accessor)) {
            V obj=vm.object(Type::Object,vm.dataDescriptorShape);
            field(obj,Fields)=vm.slot(args[0],i);
            field(obj,Fields+1)=boolean(!(flags&ReadOnly));
            field(obj,Fields+2)=boolean(!(flags&Hidden));
            field(obj,Fields+3)=boolean(!(flags&Permanent));
            return obj;
        }
    }
    Key k=vm.keyOf(name);
    Roots r(vm.ctx);
    Slots d=r.slots(DescriptorSize);
    return ownDescriptor(vm,args[0],k,d)?descriptorObject(vm,d):undef;
}
// Annex B accessors use descriptor operations, including proxy traps.
// A data property or an accessor lacking the requested side shadows
// any accessor further up the prototype chain.
template<DescriptorSlot side,bool define>
static V legacyAccessor(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &object=r.keep(vm.box(self));
    Slots desc=r.slots(DescriptorSize,hole);
    if constexpr(define) {
        V fn=at(args,1);
        if(!callable(fn)) throw GuestError(ErrorKind::Type,"accessor must be callable");
        desc[side]=fn;
        desc[Configurable]=desc[Enumerable]=yes;
        Key key=vm.keyOf(at(args));
        applyDescriptor(vm,object,key,desc);
    } else {
        Key key=vm.keyOf(at(args));
        while(object!=nil) {
            if(ownDescriptor(vm,object,key,desc)) return desc[side]==hole?undef:desc[side];
            object=vm.protoOf(object);
        }
    }
    return undef;
}

// Object.assign between ordinary records with existing data slots.
// Preflight every key before writing. Fallback may have to perform
// earlier writes before a later getter, setter or failure is observed.
static bool assignExisting(VM &vm,V target,V source) {
    if(!hasType(source,Type::Object)||!hasType(target,Type::Object)) return false;
    const Shape &from=vm.shape(source), &to=vm.shape(target);
    if((to.state&Frozen)||vm.watchedShape(field(target,ShapeId))) return false;
    struct Move { unsigned src,dst; };
    std::array<Move,16> moves;
    size_t count=0;
    for(size_t i=0;i<from.props.size();++i) {
        auto [name,flags]=from.props[i];
        if(flags&Hidden) continue;
        if((flags&Accessor)||count==moves.size()) return false;
        int dest=vm.locate(target,name);
        if(dest<0||(to.props[dest].flags&(ReadOnly|Accessor))) return false;
        moves[count++]={unsigned(i),unsigned(dest)};
    }
    // There is no observable work between these distinct keys. In
    // particular, a self-copy never changes a later source value.
    for(size_t i=0;i<count;++i)
        vm.putSlot(target,moves[i].dst,vm.slot(source,moves[i].src));
    return true;
}

enum class Copy { Assign, Descriptors, Spread };
static V copyProperties(VM &vm,V target,V source,Copy mode,V excluded=undef) {
    if(mode==Copy::Assign&&assignExisting(vm,target,source)) return target;
    const bool descriptors=mode==Copy::Descriptors;
    if(nullish(source)) {
        if(descriptors) throw GuestError(ErrorKind::Type,"invalid descriptors");
        return target;
    }
    Roots r(vm.ctx);
    V &out=r.keep(target), &src=r.keep(source);
    std::unordered_set<Key> omit;
    if(excluded!=undef) {
        V &keys=r.keep(excluded);
        for(size_t i=0;i<size(keys);i++) omit.insert(vm.keyOf(field(keys,i)));
    }
    V &ks=r.keep(vm.keys(src,true,false,true));
    // DefineProperties reads and validates every descriptor before
    // changing the target. Assign instead writes each value immediately.
    constexpr size_t width=1+DescriptorSize;
    Slots pending=r.slots(descriptors?length(ks)*width:0);
    size_t count=0;
    V &name=r.keep(undef), &value=r.keep(undef);
    for(size_t i=0;i<length(ks);i++) {
        name=vm.indexGet(ks,i);
        Key k=vm.keyOf(name);
        if(!omit.empty()&&omit.contains(k)) continue;
        unsigned attrs;
        if(!vm.own(src,k,&attrs)||(attrs&Hidden)) continue;
        value=vm.get(src,name);
        // A spread creates own data properties, including "__proto__".
        // Object.assign instead uses [[Set]] and may call a setter.
        if(mode==Copy::Spread) vm.define(out,k,value);
        else if(!descriptors) vm.put(out,name,value,true);
        else {
            pending[count]=fix(k);
            readDescriptor(vm,value,pending.subspan(count+1,DescriptorSize));
            count+=width;
        }
    }
    for(size_t i=0;i<count;i+=width)
        applyDescriptor(vm,out,integer(pending[i]),pending.subspan(i+1,DescriptorSize));
    return out;
}
V VM::copyDataProperties(V target,V source,V excluded) {
    return copyProperties(*this,target,source,Copy::Spread,excluded);
}
void captureStack(VM &vm,V &obj,ErrorKind type);
void installStack(VM &vm);
V VM::error(ErrorKind kind,V message) {
    Roots r(ctx);
    V &msg=r.keep(message);
    V &obj=r.keep(object(Type::Error,0,2));
    field(obj,Proto)=*errors[size_t(kind)];
    if(agent.captureException) agent.captureException(*this,obj);
    else captureStack(*this,obj,kind);
    if(msg!=undef) define(obj,U"message",msg,Hidden);
    return obj;
}
template<ErrorKind kind>
static V errorCtor(VM &vm,V &target,Slots args,bool construct) {
    constexpr size_t index=kind==ErrorKind::Aggregate?1:kind==ErrorKind::Suppressed?2:0;
    Roots r(vm.ctx);
    V &proto=r.keep(construct?vm.constructorPrototype(target,Type::Error,size_t(kind)):undef);
    V &obj=r.keep(vm.error(kind,undef));
    if(jsObject(proto)) vm.setProto(obj,proto);
    if(at(args,index)!=undef) {
        if(hasType(args[index],Type::Symbol)) throw GuestError(ErrorKind::Type,"invalid error message");
        V msg=vm.stringOf(args[index]);
        vm.define(obj,U"message",msg,Hidden);
    }
    if constexpr(kind==ErrorKind::Suppressed) {
        vm.define(obj,U"error",at(args),Hidden);
        vm.define(obj,U"suppressed",at(args,1),Hidden);
    } else {
        V &options=r.keep(at(args,index+1));
        if(jsObject(options)&&vm.has(options,vm.key(U"cause"))) {
            V cause=vm.get(options,U"cause");
            vm.define(obj,U"cause",cause,Hidden);
        }
    }
    if constexpr(kind==ErrorKind::Aggregate) {
        V &cursor=r.keep(vm.openIterator(at(args),false));
        V &items=r.keep(vm.array(0));
        while(cursor!=no) {
            V value=vm.iteratorStep(cursor);
            if(value==hole) break;
            vm.indexSet(items,length(items),value);
        }
        vm.define(obj,U"errors",items,Hidden);
    }
    return obj;
}

// Snapshot own keys once, then re-check each descriptor. An earlier
// getter may delete a later property or change its enumerability.
template<bool pairs>
static V enumerableValues(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &source=r.keep(vm.box(at(args)));
    V &keys=r.keep(vm.keys(source,true));
    V &out=r.keep(vm.array(0,length(keys)));
    Slots item=r.slots(2);
    for(size_t i=0;i<length(keys);i++) {
        item[0]=vm.indexGet(keys,i);
        Key key=vm.keyOf(item[0]);
        unsigned flags;
        if(!vm.own(source,key,&flags)||(flags&Hidden)) continue;
        item[1]=vm.read(source,key);
        V value=pairs?vm.arrayOf(item):item[1];
        vm.indexSet(out,length(out),value);
    }
    return out;
}
// A compiled function body must produce a fresh closure each time.
// Match the actual strings only after ToString and its side effects.
V VM::runSource(Text kind,Text parameters,Text body,V importer,V locals) {
    if(locals==undef) for(const auto &entry:agent.primary->sources) {
        // The context adapter runs scripts using indirect global scope.
        // Eval strings must never install permanent Script declarations.
        const bool script=scriptDeclarations&&kind==U"indirect"&&entry.kind==U"script";
        if((entry.kind!=kind&&!script)||entry.parameters!=parameters||entry.body!=body) continue;
        if(*entry.factory==no) throw GuestError(ErrorKind::Syntax,"invalid JavaScript source");
        if(primary()&&importer==undef) return call(*entry.factory,undef,{});
        Roots roots(ctx);
        auto context=roots.slots(2);
        context[0]=*global;
        context[1]=importer;
        V fn=invokeWorker(*entry.instantiate,context);
        return call(fn,undef,{});
    }
    // Captured direct eval is an ABI between the frontend that produced
    // the lexical packet and its source compiler. An embedder may supply
    // a separate evaluator for strings without a lexical environment.
    auto &owner=*agent.primary;
    if(agent.dynamicSource&&(locals==undef||!owner.sourceCompiler)) {
        // Parameters and body may be views into the moving Scheme heap.
        // Materialize them before the first allocation.
        String kindCopy(kind),parametersCopy(parameters),bodyCopy(body);
        Roots roots(ctx);
        auto args=roots.slots(5);
        args[0]=*global;
        args[4]=locals;
        args[1]=string(kindCopy);
        args[2]=string(parametersCopy);
        args[3]=string(bodyCopy);
        if(args[4]!=undef) {
            Slots values=roots.copy(data(args[4]),size(args[4]));
            args[4]=arrayOf(values);
        }
        return agent.primary->call(*agent.dynamicSource,undef,args);
    }
    if(owner.sourceCompiler&&links().translate) {
        Text environment=locals==undef?Text():text(field(locals,0));
        auto hash=std::hash<Text>{};
        size_t index=hash(kind);
        for(Text component:{parameters,body,environment}) index=index*31+hash(component);
        auto &cache=owner.compiledSources;
        if(cache.empty()) cache.resize(256);
        auto &entry=cache[index%cache.size()];
        Roots roots(ctx);
        auto invocation=roots.slots(3);
        invocation[0]=*global;
        invocation[1]=locals;
        if(entry.code&&entry.kind==kind&&entry.parameters==parameters&&
           entry.body==body&&entry.layout==environment) {
            invocation[2]=*entry.literals;
            return invokeWorker(*entry.code,invocation);
        }
        // Materialize all four views before the first guest allocation.
        CompiledSource next{String(kind),String(parameters),String(body),String(environment)};
        {
            auto inputs=roots.slots(4);
            inputs[0]=string(next.kind);
            inputs[1]=string(next.parameters);
            inputs[2]=string(next.body);
            inputs[3]=string(next.layout);
            inputs[0]=links().translate(ctx,inputs[0],inputs[1],inputs[2],inputs[3],&invocation[2]);
            if(!isStr(inputs[0])) throw GuestError(ErrorKind::Syntax,"invalid JavaScript source");
            String translated(text(inputs[0]));
            auto &workers=owner.compiledWorkers;
            if(auto it=workers.find(translated);it!=workers.end()) {
                next.code=it->second;
            } else {
                V worker=owner.invokeWorker(*owner.sourceCompiler,inputs.subspan(0,1));
                next.code=scheme_root(ctx);
                ctx->write(V(next.code),*next.code,worker);
                workers.emplace(std::move(translated),next.code);
            }
        }
        // The source cache owns a bounded set of replaceable roots.
        // Previous closures capture their actual data vector and remain
        // valid even after an unrelated source evicts its cache entry.
        next.literals=entry.literals ? entry.literals : scheme_root(ctx);
        ctx->write(V(next.literals),*next.literals,invocation[2]);
        entry=std::move(next);
        return invokeWorker(*entry.code,invocation);
    }
    throw GuestError(ErrorKind::Eval,"source unavailable in this AOT image");
}
V VM::evaluate(V input,bool strict) {
    if(!isStr(input)) return input;
    if(!allowStringCode) throw GuestError(ErrorKind::Eval,"Code generation from strings disallowed for this context");
    return runSource(strict?U"strict":U"eval",U"",text(input));
}
template<Type kind>
static V functionConstructor(VM &vm,V &target,Slots args,bool construct) {
    constexpr Text syntax=kind==Type::AsyncGeneratorFunction?U"async function*":
                          kind==Type::GeneratorFunction?U"function*":
                          kind==Type::AsyncFunction?U"async function":U"function";
    String parameters,body;
    for(size_t i=0;i<args.size();i++) {
        if(hasType(args[i],Type::Symbol)) throw GuestError(ErrorKind::Type,"invalid function source");
        V textArg=vm.stringOf(args[i]);
        if(i+1==args.size()) body=text(textArg);
        else {
            if(i) parameters.push_back(',');
            parameters+=text(textArg);
        }
    }
    Roots r(vm.ctx);
    if(!vm.allowStringCode) throw GuestError(ErrorKind::Eval,"Code generation from strings disallowed for this context");
    V &fn=r.keep(vm.runSource(syntax,parameters,body));
    if(!callable(fn)) throw std::logic_error("invalid compiled function");
    if(construct) {
        V parent=vm.constructorPrototype(target,kind);
        vm.setProto(fn,jsObject(parent)?parent:vm.prototype(kind));
    }
    V &source=r.keep(vm.string(String(syntax)+U" anonymous("+parameters+U"\n) {\n"+body+U"\n}"));
    if(sloppySource(functionSourceOf(fn))) {
        V boxed=vm.ctx->vector(1);
        field(boxed,0)=source;
        source=boxed;
    }
    vm.ctx->write(fn,field(fn,functionSource),source);
    V name=vm.ascii("anonymous");
    vm.define(fn,U"name",name,Hidden|ReadOnly);
    return fn;
}

static V symbolValue(VM &,V &self,Slots,bool) {
    if(hasType(self,Type::Symbol)) return self;
    if(hasType(self,Type::Object)&&hasType(field(self,Payload),Type::Symbol)) return field(self,Payload);
    throw GuestError(ErrorKind::Type,"symbol receiver expected");
}
JS_NATIVE(Reflect,ownKeys,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.ownKeys requires an object");
    return vm.keys(args[0],true,false,true);
},1);
JS_NATIVE(Reflect,defineProperty,defineProperty<true>,3);
JS_NATIVE(Reflect,getPrototypeOf,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.getPrototypeOf requires an object");
    return vm.protoOf(args[0]);
},1);
JS_NATIVE(Reflect,setPrototypeOf,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.setPrototypeOf requires an object");
    return boolean(vm.trySetProto(args[0],at(args,1)));
},2);
JS_NATIVE(Reflect,isExtensible,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.isExtensible requires an object");
    return boolean(vm.extensible(args[0]));
},1);
JS_NATIVE(Reflect,preventExtensions,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.preventExtensions requires an object");
    return boolean(vm.preventExtensions(args[0]));
},1);
JS_NATIVE(Reflect,get,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.get requires an object");
    Key k=vm.keyOf(at(args,1));
    return vm.read(args[0],k,args.size()>2?args[2]:args[0]);
},2);
JS_NATIVE(Reflect,set,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.set requires an object");
    Key k=vm.keyOf(at(args,1));
    return boolean(vm.reflectSet(args[0],k,at(args,2),args.size()>3?args[3]:args[0]));
},3);
JS_NATIVE(Reflect,has,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.has requires an object");
    Key k=vm.keyOf(at(args,1));
    return boolean(vm.has(args[0],k));
},2);
JS_NATIVE(Reflect,deleteProperty,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.deleteProperty requires an object");
    Key k=vm.keyOf(at(args,1));
    return boolean(vm.remove(args[0],k,false));
},2);
JS_NATIVE(Reflect,getOwnPropertyDescriptor,[](VM &vm,V &self,Slots args,bool construct){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"Reflect.getOwnPropertyDescriptor requires an object");
    return descriptor(vm,self,args,construct);
},2);
JS_NATIVE(Reflect,construct,[](VM &vm,V &,Slots args,bool){
    V target=at(args),list=at(args,1),newTarget=args.size()>2?args[2]:target;
    // Both constructor checks precede any access to the array-like
    // arguments. Bound functions inherit their target's capability.
    if(!constructible(target)||!constructible(newTarget))
        throw GuestError(ErrorKind::Type,"not a constructor");
    if(!jsObject(list)) throw GuestError(ErrorKind::Type,"expected an argument list");
    return vm.apply(target,undef,list,newTarget);
},2);
JS_NATIVE(Reflect,apply,[](VM &vm,V &,Slots args,bool){
    if(!callable(at(args))) throw GuestError(ErrorKind::Type,"not callable");
    if(!jsObject(at(args,2))) throw GuestError(ErrorKind::Type,"expected an argument list");
    return vm.apply(args[0],args[1],args[2]);
},3);
JS_NATIVE(GlobalNumbers,isFinite,[](VM &vm,V &,Slots args,bool){return boolean(std::isfinite(vm.numeric(at(args))));},1);
JS_NATIVE(GlobalNumbers,isNaN,[](VM &vm,V &,Slots args,bool){return boolean(std::isnan(vm.numeric(at(args))));},1);
JS_NATIVE(Symbol,for,[](VM &vm,V &,Slots args,bool) {
    V desc=vm.stringOf(at(args));
    String name(text(desc));
    if(auto it=vm.symbolRegistry.find(name);it!=vm.symbolRegistry.end()) return vm.keyValue(it->second);
    V val=vm.symbol(desc);
    vm.symbolRegistry.emplace(std::move(name),vm.keyOf(val));
    return val;
},1);
JS_NATIVE(Symbol,keyFor,[](VM &vm,V &,Slots args,bool) {
    if(!hasType(at(args),Type::Symbol)) throw GuestError(ErrorKind::Type,"expected Symbol");
    return vm.registeredSymbol(args[0])?field(args[0],Payload):undef;
},1);
JS_NATIVE(ObjectPrototype,__defineGetter__,legacyAccessor<Getter,true>,2);
JS_NATIVE(ObjectPrototype,__defineSetter__,legacyAccessor<Setter,true>,2);
JS_NATIVE(ObjectPrototype,__lookupGetter__,legacyAccessor<Getter,false>,1);
JS_NATIVE(ObjectPrototype,__lookupSetter__,legacyAccessor<Setter,false>,1);
JS_NATIVE(ObjectPrototype,isPrototypeOf,[](VM &vm,V &self,Slots args,bool) {
    if(!jsObject(at(args))) return no;
    V proto=vm.box(self);
    return boolean(vm.inherits(args[0],proto));
},1);
JS_NATIVE(Object,hasOwn,[](VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    // Object.hasOwn coerces its first argument before the key.
    V &obj=r.keep(vm.box(at(args)));
    Key key=vm.keyOf(at(args,1));
    return boolean(vm.own(obj,key));
},2);
JS_NATIVE(ObjectPrototype,hasOwnProperty,[](VM &vm,V &self,Slots args,bool){
    if(hasType(self,Type::Object)&&isStr(at(args))) return boolean(vm.cachedProperty(self,args[0])>=0);
    Key k=vm.keyOf(at(args)); return boolean(vm.own(self,k));
},1);
JS_NATIVE(ObjectPrototype,propertyIsEnumerable,[](VM &vm,V &self,Slots args,bool){
    Key k=vm.keyOf(at(args)); unsigned f;
    return boolean(vm.own(self,k,&f)&&!(f&Hidden));
},1);
JS_NATIVE(FunctionPrototype,call,[](VM &vm,V &self,Slots args,bool){
    return vm.call(self,at(args),args.empty()?args:args.subspan(1));
},1);
JS_NATIVE(FunctionPrototype,bind,[](VM &vm,V &self,Slots args,bool) {
    if(!callable(self)) throw GuestError(ErrorKind::Type,"invalid bind receiver");
    Roots r(vm.ctx);
    size_t n=args.empty()?0:args.size()-1;
    V &proto=r.keep(vm.protoOf(self));
    V len=vm.own(self,vm.key(U"length"))?vm.get(self,U"length"):undef;
    double arity=isNum(len)?std::max(0.,integral(real(len))-double(n)):0;
    V name=vm.get(self,U"name");
    String bound=U"bound ";
    if(isStr(name)) bound+=text(name);
    // A bound function forwards its arguments unchanged. Its public
    // length is a Number and can exceed the internal arity range.
    V &fn=r.keep(vm.function(self,0,bound,Bound));
    V visible=vm.ctx->number(arity);
    vm.define(fn,U"length",visible,Hidden|ReadOnly);
    V values=vm.ctx->vector(1+n);
    field(values,0)=at(args);
    if(n) std::copy(args.begin()+1,args.end(),data(values)+1);
    vm.ctx->write(fn,field(fn,Storage),values);
    vm.setProto(fn,proto);
    return fn;
},1);
JS_NATIVE(FunctionPrototype,apply,[](VM &vm,V &self,Slots args,bool){
    if(!callable(self)) throw GuestError(ErrorKind::Type,"not callable");
    if(!nullish(at(args,1))&&!jsObject(args[1])&&!is(args[1],SC_KIND_VECTOR)) throw GuestError(ErrorKind::Type,"expected an argument list");
    return vm.apply(self,at(args),at(args,1));
},2);

JS_NATIVE(Object,preventExtensions,[](VM &vm,V &,Slots args,bool){
    return vm.restrictObject(at(args),NonExtensible);
},1);
JS_NATIVE(Object,seal,[](VM &vm,V &,Slots args,bool){
    return vm.restrictObject(at(args),NonExtensible|Sealed);
},1);
JS_NATIVE(Object,freeze,[](VM &vm,V &,Slots args,bool){
    return vm.restrictObject(at(args),NonExtensible|Sealed|Frozen);
},1);
JS_NATIVE(Object,is,[](VM &vm,V &,Slots args,bool){
    return boolean(sameValue(vm,at(args),at(args,1)));
},2);
JS_NATIVE(Object,isExtensible,[](VM &vm,V &,Slots args,bool){
    return boolean(jsObject(at(args))&&vm.extensible(args[0]));
},1);
JS_NATIVE(Object,isSealed,[](VM &vm,V &,Slots args,bool){return boolean(vm.locked(at(args),false));},1);
JS_NATIVE(Object,isFrozen,[](VM &vm,V &,Slots args,bool){return boolean(vm.locked(at(args),true));},1);
JS_NATIVE(Object,fromEntries,[](VM &vm,V &,Slots args,bool){
    Roots r(vm.ctx);
    V &out=r.keep(vm.object());
    V &cursor=r.keep(vm.openIterator(at(args),true));
    while(cursor!=no) {
        Roots step(vm.ctx);
        V &entry=step.keep(vm.iteratorStep(cursor));
        if(entry==hole) break;
        if(!jsObject(entry)) throw GuestError(ErrorKind::Type,"expected an object entry");
        V &key=step.keep(vm.indexGet(entry,0));
        V &value=step.keep(vm.indexGet(entry,1));
        Key id=vm.keyOf(key);
        vm.define(out,id,value);
    }
    return out;
},1);
JS_NATIVE(Object,values,enumerableValues<false>,1);
JS_NATIVE(Object,entries,enumerableValues<true>,1);
JS_NATIVE(Object,keys,[](VM &vm,V &,Slots args,bool){return vm.keys(at(args));},1);
JS_NATIVE(Object,getOwnPropertyNames,[](VM &vm,V &,Slots args,bool){return vm.keys(at(args),true);},1);
JS_NATIVE(Object,getOwnPropertySymbols,[](VM &vm,V &,Slots args,bool){return vm.keys(at(args),true,false,true,true);},1);
JS_NATIVE(Object,getOwnPropertyDescriptor,descriptor,2);
JS_NATIVE(Object,getOwnPropertyDescriptors,[](VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &keys=r.keep(vm.keys(at(args),true,false,true));
    V &out=r.keep(vm.object(Type::Object,0,length(keys)));
    Slots pair=r.slots(2);
    pair[0]=args[0];
    for(size_t i=0;i<length(keys);i++) {
        pair[1]=vm.indexGet(keys,i);
        Key k=vm.keyOf(pair[1]);
        V desc=descriptor(vm,self,pair,false);
        if(desc!=undef) vm.define(out,k,desc);
    }
    return out;
},1);
JS_NATIVE(Object,defineProperty,defineProperty<false>,3);
JS_NATIVE(Object,defineProperties,[](VM &vm,V &,Slots args,bool){
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"invalid property target");
    return copyProperties(vm,args[0],at(args,1),Copy::Descriptors);
},2);
JS_NATIVE(Object,getPrototypeOf,[](VM &vm,V &,Slots args,bool){return vm.protoOf(at(args));},1);
JS_NATIVE(Object,setPrototypeOf,[](VM &vm,V &,Slots args,bool){return vm.setProto(at(args),at(args,1));},2);
JS_NATIVE(Object,create,[](VM &vm,V &,Slots args,bool){
    V result=vm.object();
    vm.setProto(result,at(args));
    return at(args,1)==undef?result:copyProperties(vm,result,args[1],Copy::Descriptors);
},2);
JS_NATIVE(Object,assign,[](VM &vm,V &,Slots args,bool){
    Roots r(vm.ctx);
    V &result=r.keep(vm.box(at(args)));
    for(size_t i=1;i<args.size();i++) copyProperties(vm,result,args[i],Copy::Assign);
    return result;
},2);

// Only code that reaches a dynamic constructor, proxy or evaluator
// needs these entries. Open embedders always supply the complete set.
extern "C" void scheme_js_dynamic(VM &vm) { vm.installDynamic(); }
void VM::installDynamic() {
    Roots r(ctx);
    V &functionCtor=r.keep(constructor(Type::Function,U"Function",functionConstructor<Type::Function>));
    field(functionCtor,Extra)=fix(NativeConstructor|UsesTarget);
    // The other dynamic function constructors are reached through
    // their prototype objects and are not global bindings.
    auto dynamicFunction=[&]<Type kind>(Text name) {
        Roots inner(ctx);
        V &ctor=inner.keep(builtin(name,functionConstructor<kind>,1));
        field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
        setProto(ctor,functionCtor);
        define(ctor,U"prototype",prototype(kind),Hidden|ReadOnly|Permanent);
        define(prototype(kind),U"constructor",ctor,Hidden|ReadOnly);
    };
    dynamicFunction.template operator()<Type::GeneratorFunction>(U"GeneratorFunction");
    dynamicFunction.template operator()<Type::AsyncFunction>(U"AsyncFunction");
    dynamicFunction.template operator()<Type::AsyncGeneratorFunction>(U"AsyncGeneratorFunction");
    installProxy();
    V &eval=r.keep(builtin(U"eval",[](VM &vm,V &,Slots args,bool){
        V input=at(args);
        if(isStr(input)&&!vm.allowStringCode)
            throw GuestError(ErrorKind::Eval,"Code generation from strings disallowed for this context");
        return isStr(input)?vm.runSource(U"indirect",U"",text(input)):input;
    },1));
    evalId=field(eval,Payload);
    define(*global,U"eval",eval,Hidden);
}

void VM::installObjects() {
    auto descriptorShape=[&](Text first,Text second) {
        int id=0;
        for(Text name:{first,second,Text(U"enumerable"),Text(U"configurable")})
            id=transition(id,key(name),0);
        return id;
    };
    dataDescriptorShape=descriptorShape(U"value",U"writable");
    accessorDescriptorShape=descriptorShape(U"get",U"set");
    Roots r(ctx);
    installMethods(*this,*global,MethodGroup::GlobalNumbers);
    V &symbolCtor=r.keep(constructor(Type::Symbol,U"Symbol",[](VM &vm,V &,Slots args,bool construct) {
        if(construct) throw GuestError(ErrorKind::Type,"Symbol is not a constructor");
        return vm.symbol(at(args));
    },0));
    installMethods(*this,symbolCtor,MethodGroup::Symbol);
    for(auto name:{U"iterator",U"toStringTag",U"toPrimitive",U"species",U"isConcatSpreadable",U"match",U"replace",U"split",U"search",U"hasInstance",U"asyncIterator",U"unscopables",U"matchAll",U"dispose",U"asyncDispose",U"metadata"}) {
        auto [entry,fresh]=agent.wellKnown.try_emplace(name);
        if(fresh) entry->second=symbolKey(symbol(string(U"Symbol."+String(name))));
        V sym=keyValue(entry->second);
        if(Text(name)==U"match") matchHook.key=keyOf(sym);
        if(Text(name)==U"matchAll") matchAllHook.key=keyOf(sym);
        if(Text(name)==U"search") searchHook.key=keyOf(sym);
        if(Text(name)==U"replace") replaceHook.key=keyOf(sym);
        if(Text(name)==U"split") splitHook.key=keyOf(sym);
        if(Text(name)==U"isConcatSpreadable") spreadableKey=keyOf(sym);
        if(Text(name)==U"unscopables") unscopablesKey=keyOf(sym);
        if(Text(name)==U"species") speciesKey=keyOf(sym);
        if(Text(name)==U"dispose") disposeKey=keyOf(sym);
        if(Text(name)==U"asyncDispose") asyncDisposeKey=keyOf(sym);
        if(Text(name)==U"iterator") iteratorKey=keyOf(sym);
        if(Text(name)==U"asyncIterator") asyncIteratorKey=keyOf(sym);
        if(Text(name)==U"hasInstance") hasInstanceKey=keyOf(sym);
        if(Text(name)==U"toStringTag") tagKey=keyOf(sym);
        if(Text(name)==U"toPrimitive") primitiveKey=keyOf(sym);
        define(symbolCtor,name,sym,Hidden|ReadOnly|Permanent);
    }

    V &symbolProto=*protos[int(Type::Symbol)];
    method(symbolProto,U"valueOf",symbolValue);
    method(symbolProto,U"toString",[](VM &vm,V &self,Slots,bool) {
        V desc=field(symbolValue(vm,self,{},false),Payload);
        return vm.string(U"Symbol("+(desc==undef?String():String(text(desc)))+U")");
    });
    V &description=r.keep(builtin(U"get description",[](VM &vm,V &self,Slots,bool) {
        return field(symbolValue(vm,self,{},false),Payload);
    }));
    accessor(symbolProto,key(U"description"),description,undef,Hidden);
    V &asPrimitive=r.keep(builtin(U"[Symbol.toPrimitive]",symbolValue,1));
    define(symbolProto,primitiveKey,asPrimitive,Hidden|ReadOnly);
    V &symbolLabel=r.keep(ascii("Symbol"));
    define(symbolProto,tagKey,symbolLabel,Hidden|ReadOnly);

    V &reflect=r.keep(object());
    define(*global,U"Reflect",reflect,Hidden);
    V label=ascii("Reflect");
    define(reflect,tagKey,label,Hidden|ReadOnly);
    installMethods(*this,reflect,MethodGroup::Reflect);
    V &obj=r.keep(constructor(Type::Object,U"Object",[](VM &vm,V &,Slots args,bool) {
        return nullish(at(args))?vm.object():vm.box(args[0]);
    }));
    V &proto=*protos[int(Type::Object)];
    method(proto,U"toString",objectToString);
    method(proto,U"toLocaleString",[](VM &vm,V &self,Slots,bool) {
        V fn=vm.get(self,U"toString");
        return vm.call(fn,self,{});
    });
    method(proto,U"valueOf",[](VM &vm,V &self,Slots,bool){ return vm.box(self); });
    installMethods(*this,proto,MethodGroup::ObjectPrototype);
    V &getter=r.keep(builtin(U"get __proto__",[](VM &vm,V &self,Slots,bool){return vm.protoOf(self);}));
    V setter=builtin(U"set __proto__",[](VM &vm,V &self,Slots args,bool) {
        if(nullish(self)) throw GuestError(ErrorKind::Type,"cannot set prototype of null or undefined");
        if(jsObject(at(args))||at(args)==nil) vm.setProto(self,args[0]);
        return undef;
    },1);
    accessor(proto,key(U"__proto__"),getter,setter,Hidden);
    installMethods(*this,obj,MethodGroup::Object);
    V &fproto=*protos[int(Type::Function)];
    if(links().dynamic) links().dynamic(*this);
    V hasInstance=builtin(U"[Symbol.hasInstance]",[](VM &vm,V &self,Slots args,bool){
        return boolean(vm.ordinaryInstanceOf(at(args),self));
    },1);
    define(fproto,hasInstanceKey,hasInstance,Hidden|ReadOnly|Permanent);
    // This is the standard inherited method. Future user definitions
    // (and dynamic proxy lookups) invalidate the default guard.
    if(primary()) field(*instanceGuard,0)=yes;
    throwTypeError=scheme_root(ctx);
    V poison=builtin(U"",[](VM &,V &,Slots,bool)->V {
        throw GuestError(ErrorKind::Type,"restricted function or arguments property");
    });
    // %ThrowTypeError% is shared by the realm's restricted accessors.
    // Its own name and length are non-configurable from creation.
    ctx->write(V(throwTypeError),*throwTypeError,
               restrictObject(poison,NonExtensible|Sealed|Frozen));
    for(Text name:{U"caller",U"arguments"})
        accessor(fproto,key(name),*throwTypeError,*throwTypeError,Hidden);
    installMethods(*this,fproto,MethodGroup::FunctionPrototype);
    method(fproto,U"toString",[](VM &vm,V &self,Slots,bool){
        if(!callable(self)) throw GuestError(ErrorKind::Type,"not a function");
        if(isProxy(self)) return vm.ascii("function () { [native code] }");
        V source=functionSourceOf(self);
        if(sloppySource(source)) source=field(source,0);
        // Preserve the original spelling (including comments and line
        // terminators). Only an observed function needs a JS string.
        if(is(source,SC_KIND_VECTOR) && size(source)==3) {
            return vm.originalText(field(source,0),integer(field(source,1)),integer(field(source,2)));
        }
        if(!isStr(source)) return vm.ascii("function () { [native code] }");
        if(!isFix(field(self,Payload))) return source;
        // Accessor aliases and symbolic names need not be IdentifierNames.
        // Leave the optional name out when emitting it would break the
        // NativeFunction grammar. The configurable .name stays unchanged.
        Text original=text(source), id=original;
        if(id.starts_with(U"get ")||id.starts_with(U"set ")) id.remove_prefix(4);
        bool first=true;
        for(char32_t c:id) {
            if(c!=U'_'&&c!=U'$'&&!(c>=U'a'&&c<=U'z')&&!(c>=U'A'&&c<=U'Z')
               &&(first||c<U'0'||c>U'9'))
                return vm.ascii("function () { [native code] }");
            first=false;
        }
        return vm.string(U"function "+String(original)+U"() { [native code] }");
    });
    errors[size_t(ErrorKind::Error)]=protos[int(Type::Error)];
    V &base=r.keep(constructor(Type::Error,U"Error",errorCtor<ErrorKind::Error>));
    field(base,Extra)=fix(NativeConstructor|UsesTarget);
    // [[ErrorData]] belongs to the individual error object. Neither
    // prototype inheritance nor a proxy forwards this internal slot.
    method(base,U"isError",[](VM &,V &,Slots args,bool) {
        return boolean(hasType(at(args),Type::Error));
    },1);
    installStack(*this);
    V errorName=ascii("Error");
    define(prototype(Type::Error),U"name",errorName,Hidden);
    V msg=ascii("");
    define(prototype(Type::Error),U"message",msg,Hidden);
    method(prototype(Type::Error),U"toString",[](VM &vm,V &self,Slots,bool){
        if(!jsObject(self)) throw GuestError(ErrorKind::Type,"Error.prototype.toString requires an object");
        V n=vm.get(self,U"name");
        String name=n==undef?U"Error":String(text(vm.stringOf(n)));
        V m=vm.get(self,U"message");
        String message=m==undef?U"":String(text(vm.stringOf(m)));
        return vm.string(name.empty()?message:message.empty()?name:name+U": "+message);
    });
    auto subclass=[&](ErrorKind kind,Text name,Native entry) {
        Roots roots(ctx);
        V *cell=errors[size_t(kind)]=scheme_root(ctx);
        ctx->write(V(cell),*cell,object(Type::Object,0,3));
        field(*cell,Proto)=prototype(Type::Error);
        int arity=kind==ErrorKind::Aggregate?2:kind==ErrorKind::Suppressed?3:1;
        V &fn=roots.keep(builtin(name,entry,arity));
        field(fn,Extra)=fix(NativeConstructor|UsesTarget);
        setProto(fn,base);
        define(fn,U"prototype",*cell,Hidden|Permanent|ReadOnly);
        define(*cell,U"constructor",fn,Hidden);
        V label=string(name);
        define(*cell,U"name",label,Hidden);
        V empty=ascii("");
        define(*cell,U"message",empty,Hidden);
        define(*global,name,fn,Hidden);
    };
    subclass(ErrorKind::Type,U"TypeError",errorCtor<ErrorKind::Type>);
    subclass(ErrorKind::Range,U"RangeError",errorCtor<ErrorKind::Range>);
    subclass(ErrorKind::Reference,U"ReferenceError",errorCtor<ErrorKind::Reference>);
    subclass(ErrorKind::Syntax,U"SyntaxError",errorCtor<ErrorKind::Syntax>);
    subclass(ErrorKind::URI,U"URIError",errorCtor<ErrorKind::URI>);
    subclass(ErrorKind::Eval,U"EvalError",errorCtor<ErrorKind::Eval>);
    subclass(ErrorKind::Aggregate,U"AggregateError",errorCtor<ErrorKind::Aggregate>);
    subclass(ErrorKind::Suppressed,U"SuppressedError",errorCtor<ErrorKind::Suppressed>);
}
}
