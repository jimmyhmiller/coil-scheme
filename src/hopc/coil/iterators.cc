#include "overrides.hh"
#include "links.hh"

namespace js {
namespace {
// The public next method and its receiver are captured together. Do not
// cache return. IteratorClose always looks it up at the point of closing.
void requireObject(V v) {
    if(!jsObject(v)) throw GuestError(ErrorKind::Type,"iterator must be an object");
}

V result(VM &vm,V value=hole) {
    Roots r(vm.ctx);
    V &v=r.keep(value);
    V out=vm.object(Type::Object,vm.iteratorShape);
    field(out,Fields)=v==hole?undef:v;
    field(out,Fields+1)=boolean(v==hole);
    return out;
}

V flattenable(VM &vm,V &v,bool strings=false) {
    if(!(strings&&isStr(v))) requireObject(v);
    V method=vm.read(v,vm.iteratorKey);
    V iter=nullish(method)?v:vm.call(method,v,{});
    requireObject(iter);
    return iter;
}

V step(VM &vm,V iter,V advance,bool readValue=true) {
    Roots r(vm.ctx);
    V &rec=r.keep(vm.call(advance,iter,{}));
    requireObject(rec);
    if(truthy(vm.get(rec,U"done"))) return hole;
    return readValue?vm.get(rec,U"value"):undef;
}

void close(VM &vm,V &iter) {
    V fn=vm.get(iter,U"return");
    if(!nullish(fn)) requireObject(vm.call(fn,iter,{}));
}

V from(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &source=r.keep(at(args));
    V &iter=r.keep(flattenable(vm,source,true));
    V &advance=r.keep(vm.read(iter,vm.nextKey));
    if(vm.inherits(iter,vm.prototype(Type::Iterator))) return iter;
    V wrapper=vm.object(Type::IteratorWrapper);
    field(wrapper,Storage)=iter;
    field(wrapper,Payload)=advance;
    return wrapper;
}

template<bool finish>
V forward(VM &vm,V &self,Slots,bool) {
    if(!hasType(self,Type::IteratorWrapper)) throw GuestError(ErrorKind::Type,"invalid wrapped iterator");
    Roots r(vm.ctx);
    V &iter=r.keep(field(self,Storage));
    V method=finish?vm.get(iter,U"return"):field(self,Payload);
    if(finish&&nullish(method)) return result(vm);
    return vm.call(method,iter,{});
}

constexpr double maxCount=9007199254740991.0;
constexpr int64_t infinity=INT64_MAX>>2;
int64_t limit(VM &vm,V value,bool exact) {
    if(exact&&(!isNum(value)||std::trunc(real(value))!=real(value)))
        throw GuestError(ErrorKind::Type,"expected an integral number");
    double n=std::trunc(vm.numeric(value));
    if(std::isinf(n)&&n>0) return infinity;
    if(!(n>=0&&n<=maxCount)) throw GuestError(ErrorKind::Range,"invalid iterator limit");
    return int64_t(n);
}

void requireCallback(V fn) {
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"iterator callback must be callable");
}

enum Operation { Map, Filter, Take, Drop, FlatMap, Chunks, Windows, Concat, Zip, ZipKeyed,
                 Find, Some, Every, ForEach, Reduce, ToArray, Join, Includes };

// Eager methods do not create an intermediate iterator or read @@iterator.
// The callback can replace .next, so hold the original across the loop.
template<Operation op>
V consume(VM &vm,V &self,Slots args,bool) {
    requireObject(self);
    Roots r(vm.ctx);
    V &arg=r.keep(at(args)), &out=r.keep(undef);
    int64_t skip=0;
    String separator,joined;
    vm.iteratorBody(self,[&] {
        if constexpr(op==Includes) {
            if(at(args,1)!=undef) skip=limit(vm,args[1],true);
        } else if constexpr(op==Join) {
            separator=arg==undef?U",":String(text(vm.stringOf(arg)));
        } else if constexpr(op!=ToArray) requireCallback(arg);
    });
    V &advance=r.keep(vm.read(self,vm.nextKey));
    if constexpr(op==ToArray) out=vm.array(0);
    if constexpr(op==Reduce) out=at(args,1);
    Slots call=r.slots(op==Reduce?3:2);
    V &v=call[op==Reduce?1:0];
    int64_t index=0;
    while((v=step(vm,self,advance))!=hole) {
        if constexpr(op==ToArray) {
            vm.indexSet(out,index,v);
        } else if constexpr(op==Join) {
            if(index) joined+=separator;
            if(!nullish(v)) vm.iteratorBody(self,[&]{joined+=text(vm.stringOf(v));});
        } else if constexpr(op==Includes) {
            if(index>=skip&&(vm.strictEqual(v,arg)||
                (isNum(v)&&isNum(arg)&&std::isnan(real(v))&&std::isnan(real(arg))))) {
                close(vm,self);
                return yes;
            }
        } else if constexpr(op==Reduce) {
            if(!index&&args.size()<2) out=v;
            else {
                call[0]=out;
                call[2]=fix(index);
                vm.iteratorBody(self,[&]{out=vm.call(arg,undef,call);});
            }
        } else {
            call[1]=fix(index);
            bool found=false;
            vm.iteratorBody(self,[&]{found=truthy(vm.call(arg,undef,call));});
            if(op!=ForEach&&found!=(op==Every)) {
                close(vm,self);
                return op==Find?v:boolean(found);
            }
        }
        ++index;
    }
    if constexpr(op==Reduce) {
        if(!index&&args.size()<2) throw GuestError(ErrorKind::Type,"reduce of empty iterator");
    }
    if constexpr(op==Join) return vm.string(joined);
    if constexpr(op==Every) return yes;
    if constexpr(op==Some||op==Includes) return no;
    return out;
}

// All references kept across suspension are traced by the Scheme heap.
// A helper stores ordinary and inner iterator records separately so an
// abrupt inner step closes only the outer iterator.
enum Slot { Kind, Source, Advance, Argument, Counter, Remaining, Inner,
            InnerNext, Buffer, Offset, Partial, StateSize };
enum Status { Start, Suspended, Executing, Completed };

V state(VM &vm,Operation op) {
    V s=vm.ctx->vector(StateSize);
    field(s,Kind)=fix(op);
    field(s,Counter)=fix(0);
    field(s,Offset)=fix(0);
    return s;
}

V helper(VM &vm,V &s) {
    V obj=vm.object(Type::IteratorHelper);
    field(obj,Storage)=s;
    field(obj,Extra)=fix(Start);
    return obj;
}

template<Operation op>
V transform(VM &vm,V &self,Slots args,bool) {
    requireObject(self);
    Roots r(vm.ctx);
    V &arg=r.keep(at(args));
    int64_t n=0;
    bool partial=false;
    vm.iteratorBody(self,[&] {
        if constexpr(op==Drop||op==Take) n=limit(vm,arg,false);
        else if constexpr(op==Windows||op==Chunks) {
            if(!isNum(arg)||!std::isfinite(real(arg))||std::trunc(real(arg))!=real(arg))
                throw GuestError(ErrorKind::Type,"expected an integral size");
            if(real(arg)<1||real(arg)>UINT32_MAX)
                throw GuestError(ErrorKind::Range,"invalid iterator group size");
            n=int64_t(real(arg));
            if(op==Windows&&at(args,1)!=undef) {
                V mode=args[1];
                if(!isStr(mode)||(text(mode)!=U"only-full"&&text(mode)!=U"allow-partial"))
                    throw GuestError(ErrorKind::Type,"invalid window policy");
                partial=text(mode)==U"allow-partial";
            }
        } else requireCallback(arg);
    });
    V &advance=r.keep(vm.read(self,vm.nextKey));
    V &s=r.keep(state(vm,op));
    field(s,Source)=self;
    field(s,Advance)=advance;
    field(s,Argument)=arg;
    field(s,Remaining)=fix(n);
    field(s,Partial)=boolean(partial);
    return helper(vm,s);
}

V concat(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &items=r.keep(vm.ctx->vector(args.size()*2));
    for(size_t i=0;i<args.size();i++) {
        requireObject(args[i]);
        V fn=vm.read(args[i],vm.iteratorKey);
        if(!callable(fn)) throw GuestError(ErrorKind::Type,"expected iterable");
        vm.ctx->write(items,field(items,2*i),args[i]);
        vm.ctx->write(items,field(items,2*i+1),fn);
    }
    V &s=r.keep(state(vm,Concat));
    field(s,Buffer)=items;
    return helper(vm,s);
}

void save(VM &vm,V &s,Slot key,V v) {
    vm.ctx->write(s,field(s,key),v);
}

V concatStep(VM &vm,V &s) {
    Roots r(vm.ctx);
    V &iter=r.keep(undef);
    for(;;) {
        if(field(s,Source)==undef) {
            V items=field(s,Buffer);
            size_t pos=integer(field(s,Counter));
            if(pos==size(items)) return hole;
            iter=vm.call(field(items,pos+1),field(items,pos),{});
            requireObject(iter);
            save(vm,s,Advance,vm.read(iter,vm.nextKey));
            save(vm,s,Source,iter);
            field(s,Counter)=fix(pos+2);
        }
        V v=step(vm,field(s,Source),field(s,Advance));
        if(v!=hole) return v;
        field(s,Source)=undef;
    }
}

// Do not allocate the requested width up front. Very large windows on
// short iterators need only store the values actually encountered.
V group(VM &vm,V &s,V &source,V &advance,Operation op) {
    Roots r(vm.ctx);
    V &items=r.keep(field(s,Buffer)), &v=r.keep(undef);
    if(items==undef) {
        items=vm.array(0);
        if(op==Windows) save(vm,s,Buffer,items);
    }
    size_t width=integer(field(s,Remaining)), offset=integer(field(s,Offset));
    for(;;) {
        v=step(vm,source,advance);
        if(v==hole) {
            field(s,Source)=undef;
            return length(items)&&length(items)<width&&(op==Chunks||field(s,Partial)==yes)?items:hole;
        }
        if(length(items)<width) vm.indexSet(items,length(items),v);
        else {
            vm.indexSet(items,offset,v);
            offset=(offset+1)%width;
            field(s,Offset)=fix(offset);
        }
        if(length(items)==width) {
            if(op==Chunks) return items;
            V &out=r.keep(vm.array(width));
            for(size_t i=0;i<width;i++)
                vm.indexSet(out,i,field(field(items,Storage),(i+offset)%width));
            return out;
        }
    }
}

// Zip owns an ordered list of iterator records. The list stays rooted
// during user callbacks, including proxy traps and nested IteratorClose.
enum ZipField { Iter, Next, KeyName, Padding, ZipFields };
enum ZipMode { Shortest, Longest, Strict };

V recordAt(V records,size_t i) {
    return field(field(records,Storage),i);
}

void closeRecords(VM &vm,V &records,V reason=hole) {
    Roots r(vm.ctx);
    V &first=r.keep(reason), &iter=r.keep(undef);
    for(size_t i=length(records);i>0;--i) {
        V rec=recordAt(records,i-1);
        iter=field(rec,Iter);
        if(iter==undef) continue;
        field(rec,Iter)=undef;
        if(first==hole) vm.attempt(first,[&]{close(vm,iter);});
        else vm.closeOnThrow(iter);
    }
    if(first!=hole) throw Signal{fix(0),first};
}

void appendRecord(VM &vm,V &records,V &value,V name=undef) {
    Roots r(vm.ctx);
    V &key=r.keep(name);
    V &iter=r.keep(flattenable(vm,value));
    V &next=r.keep(vm.read(iter,vm.nextKey));
    V record=vm.ctx->vector(ZipFields);
    field(record,Iter)=iter;
    field(record,Next)=next;
    field(record,KeyName)=key;
    vm.indexSet(records,length(records),record);
}

V iterable(VM &vm,V &source) {
    V fn=vm.read(source,vm.iteratorKey);
    V it=vm.call(fn,source,{});
    requireObject(it);
    return it;
}

template<bool keyed>
V zip(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &source=r.keep(at(args)), &options=r.keep(at(args,1)), &padding=r.keep(undef);
    requireObject(source);
    ZipMode mode=Shortest;
    if(options!=undef) {
        requireObject(options);
        V value=vm.get(options,U"mode");
        if(value!=undef) {
            if(isStr(value)&&text(value)==U"longest") mode=Longest;
            else if(isStr(value)&&text(value)==U"strict") mode=Strict;
            else if(!isStr(value)||text(value)!=U"shortest")
                throw GuestError(ErrorKind::Type,"invalid zip mode");
        }
        if(mode==Longest) {
            padding=vm.get(options,U"padding");
            if(padding!=undef) requireObject(padding);
        }
    }
    V &records=r.keep(vm.array(0));
    V &reason=r.keep(undef), &pending=r.keep(undef), &item=r.keep(undef);
    if(!vm.attempt(reason,[&]{
        if constexpr(keyed) {
            V &names=r.keep(vm.keys(source,true,false,true));
            Slots desc=r.slots(DescriptorSize);
            V &name=r.keep(undef);
            for(size_t i=0;i<length(names);i++) {
                name=vm.indexGet(names,i);
                Key key=vm.keyOf(name);
                if(ownDescriptor(vm,source,key,desc)&&desc[Enumerable]==yes) {
                    item=vm.read(source,key);
                    if(item!=undef) appendRecord(vm,records,item,name);
                }
            }
        } else {
            V &iter=r.keep(iterable(vm,source));
            V &next=r.keep(vm.read(iter,vm.nextKey));
            while((item=step(vm,iter,next))!=hole) {
                pending=iter;
                appendRecord(vm,records,item);
                pending=undef;
            }
        }
        if(padding==undef) return;
        V &iter=r.keep(undef), &next=r.keep(undef), &rec=r.keep(undef);
        if constexpr(!keyed) {
            iter=iterable(vm,padding);
            next=vm.read(iter,vm.nextKey);
        }
        for(size_t i=0;i<length(records);i++) {
            rec=recordAt(records,i);
            if constexpr(keyed) item=vm.read(padding,vm.keyOf(field(rec,KeyName)));
            else {
                item=step(vm,iter,next);
                if(item==hole) return;
            }
            vm.ctx->write(rec,field(rec,Padding),item);
        }
        if constexpr(!keyed) close(vm,iter);
    })) {
        // If acquiring an inner record fails, close the outer iterable
        // last. A failure in its own step never closes it.
        if(pending!=undef) vm.iteratorBody(pending,[&]{closeRecords(vm,records,reason);});
        else closeRecords(vm,records,reason);
    }
    V &s=r.keep(state(vm,keyed?ZipKeyed:Zip));
    field(s,Buffer)=records;
    field(s,Argument)=fix(mode);
    return helper(vm,s);
}

V zipStep(VM &vm,V &s) {
    Roots r(vm.ctx);
    V &records=r.keep(field(s,Buffer)), &reason=r.keep(undef);
    V &rec=r.keep(undef), &iter=r.keep(undef), &value=r.keep(undef);
    bool keyed=field(s,Kind)==fix(ZipKeyed);
    ZipMode mode=ZipMode(integer(field(s,Argument)));
    size_t n=length(records);
    if(!n) return hole;
    V &row=r.keep(keyed?vm.object(Type::Object,0,n):vm.array(n));
    if(keyed) field(row,Proto)=nil;
    bool any=false,checking=false;
    if(!vm.attempt(reason,[&]{
        for(size_t i=0;i<n;i++) {
            rec=recordAt(records,i);
            iter=field(rec,Iter);
            if(iter!=undef) {
                // If this step throws, that iterator is no longer open.
                field(rec,Iter)=undef;
                value=step(vm,iter,field(rec,Next),!checking);
                if(value!=hole) {
                    vm.ctx->write(rec,field(rec,Iter),iter);
                    if(checking) throw GuestError(ErrorKind::Type,"zip length mismatch");
                    any=true;
                } else if(mode==Shortest) {
                    closeRecords(vm,records);
                    any=false;
                    return;
                } else if(mode==Strict) {
                    if(any) throw GuestError(ErrorKind::Type,"zip length mismatch");
                    checking=true;
                    continue;
                } else value=field(rec,Padding);
            } else value=field(rec,Padding);
            if(keyed) vm.define(row,vm.keyOf(field(rec,KeyName)),value);
            else vm.indexSet(row,i,value);
        }
    })) closeRecords(vm,records,reason);
    return any?row:hole;
}

V resume(VM &vm,V &s) {
    Operation op=Operation(integer(field(s,Kind)));
    if(op==Concat) return concatStep(vm,s);
    if(op==Zip||op==ZipKeyed) return zipStep(vm,s);
    Roots r(vm.ctx);
    V &source=r.keep(field(s,Source)), &advance=r.keep(field(s,Advance));
    if(source==undef) return hole;
    if(op==Chunks||op==Windows) return group(vm,s,source,advance,op);
    if(op==Take||op==Drop) {
        int64_t left=integer(field(s,Remaining));
        if(op==Take) {
            if(!left) {
                close(vm,source);
                return hole;
            }
            if(left!=infinity) field(s,Remaining)=fix(left-1);
        } else {
            while(left) {
                if(step(vm,source,advance,false)==hole) return hole;
                if(left!=infinity) --left;
            }
            field(s,Remaining)=fix(0);
        }
        return step(vm,source,advance);
    }
    Slots args=r.slots(2);
    V &mapped=r.keep(undef), &inner=r.keep(field(s,Inner));
    for(;;) {
        if(inner!=undef) {
            vm.iteratorBody(source,[&]{mapped=step(vm,inner,field(s,InnerNext));});
            if(mapped!=hole) return mapped;
            inner=field(s,Inner)=field(s,InnerNext)=undef;
        }
        args[0]=step(vm,source,advance);
        if(args[0]==hole) return hole;
        args[1]=field(s,Counter);
        field(s,Counter)+=fix(1);
        vm.iteratorBody(source,[&]{
            mapped=vm.call(field(s,Argument),undef,args);
            if(op==FlatMap) {
                inner=flattenable(vm,mapped);
                save(vm,s,InnerNext,vm.read(inner,vm.nextKey));
                save(vm,s,Inner,inner);
            }
        });
        if(op==Map) return mapped;
        if(op==Filter&&truthy(mapped)) return args[0];
    }
}

void finishHelper(VM &vm,V &s) {
    Roots r(vm.ctx);
    if(field(s,Kind)==fix(Zip)||field(s,Kind)==fix(ZipKeyed)) {
        V &records=r.keep(field(s,Buffer));
        return closeRecords(vm,records);
    }
    V &source=r.keep(field(s,Source));
    if(source==undef) return;
    if(field(s,Inner)!=undef) {
        V &inner=r.keep(field(s,Inner));
        vm.iteratorBody(source,[&]{close(vm,inner);});
    }
    close(vm,source);
}

template<bool finish>
V advanceHelper(VM &vm,V &self,Slots,bool) {
    if(!hasType(self,Type::IteratorHelper)) throw GuestError(ErrorKind::Type,"invalid iterator helper");
    V status=field(self,Extra);
    if(status==fix(Executing)) throw GuestError(ErrorKind::Type,"iterator helper is already running");
    if(status==fix(Completed)) return result(vm);
    Roots r(vm.ctx);
    V &s=r.keep(field(self,Storage));
    V value=hole;
    // A return before the first step has no suspended code to resume.
    // Its close hooks therefore observe an already-completed iterator.
    field(self,Extra)=fix(finish&&status==fix(Start)?Completed:Executing);
    ProtectedCall protect;
    try {
        if constexpr(finish) finishHelper(vm,s);
        else value=resume(vm,s);
    } catch(...) {
        field(self,Extra)=fix(Completed);
        field(self,Storage)=undef;
        throw;
    }
    field(self,Extra)=fix(value==hole?Completed:Suspended);
    if(value==hole) field(self,Storage)=undef;
    return result(vm,value);
}

template<bool tag>
V overrideProperty(VM &vm,V &self,Slots args,bool) {
    return overridePrototype(vm,self,Type::Iterator,tag?vm.tagKey:vm.key(U"constructor"),args);
}
}

JS_NATIVE(Iterator,from,from,1);
JS_NATIVE(Iterator,concat,concat);
JS_NATIVE(Iterator,zip,zip<false>,1);
JS_NATIVE(Iterator,zipKeyed,zip<true>,1);
JS_NATIVE(IteratorPrototype,map,transform<Map>,1);
JS_NATIVE(IteratorPrototype,filter,transform<Filter>,1);
JS_NATIVE(IteratorPrototype,take,transform<Take>,1);
JS_NATIVE(IteratorPrototype,drop,transform<Drop>,1);
JS_NATIVE(IteratorPrototype,flatMap,transform<FlatMap>,1);
JS_NATIVE(IteratorPrototype,chunks,transform<Chunks>,1);
JS_NATIVE(IteratorPrototype,windows,transform<Windows>,1);
JS_NATIVE(IteratorPrototype,toArray,consume<ToArray>);
JS_NATIVE(IteratorPrototype,reduce,consume<Reduce>,1);
JS_NATIVE(IteratorPrototype,forEach,consume<ForEach>,1);
JS_NATIVE(IteratorPrototype,some,consume<Some>,1);
JS_NATIVE(IteratorPrototype,every,consume<Every>,1);
JS_NATIVE(IteratorPrototype,find,consume<Find>,1);
JS_NATIVE(IteratorPrototype,includes,consume<Includes>,1);
JS_NATIVE(IteratorPrototype,join,consume<Join>,1);

void VM::installIterators() {
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::Iterator,U"Iterator",[](VM &vm,V &target,Slots,bool construct){
        if(!construct||target==*vm.iteratorCtor) throw GuestError(ErrorKind::Type,"Iterator is abstract");
        Roots r(vm.ctx);
        V &proto=r.keep(vm.constructorPrototype(target,Type::Iterator));
        V obj=vm.object(Type::Iterator);
        if(jsObject(proto)) field(obj,Proto)=proto;
        return obj;
    },0));
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    iteratorCtor=scheme_root(ctx);
    ctx->write(V(iteratorCtor),*iteratorCtor,ctor);
    installMethods(*this,ctor,MethodGroup::Iterator);
    V &base=*protos[int(Type::Iterator)];
    V &getCtor=r.keep(builtin(U"get constructor",[](VM &vm,V &,Slots,bool){return *vm.iteratorCtor;}));
    V &setCtor=r.keep(builtin(U"set constructor",overrideProperty<false>,1));
    accessor(base,key(U"constructor"),getCtor,setCtor,Hidden);
    V &getTag=r.keep(builtin(U"get [Symbol.toStringTag]",[](VM &vm,V &,Slots,bool){return vm.ascii("Iterator");}));
    V &setTag=r.keep(builtin(U"set [Symbol.toStringTag]",overrideProperty<true>,1));
    accessor(base,tagKey,getTag,setTag,Hidden);
    V dispose=builtin(U"[Symbol.dispose]",[](VM &vm,V &self,Slots,bool) {
        V method=vm.get(self,U"return");
        if(!nullish(method)) vm.call(method,self,{});
        return undef;
    });
    define(base,disposeKey,dispose,Hidden);
    installMethods(*this,base,MethodGroup::IteratorPrototype);
    V &wrapper=*protos[int(Type::IteratorWrapper)];
    setProto(wrapper,base);
    method(wrapper,U"next",forward<false>);
    method(wrapper,U"return",forward<true>);
    V &helpers=*protos[int(Type::IteratorHelper)];
    setProto(helpers,base);
    method(helpers,U"next",advanceHelper<false>);
    method(helpers,U"return",advanceHelper<true>);
    V tag=ascii("Iterator Helper");
    define(helpers,tagKey,tag,ReadOnly|Hidden);
}
}
