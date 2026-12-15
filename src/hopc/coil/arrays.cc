#include "links.hh"
#include "sort.hh"
#include <charconv>
namespace js {
static V arrayConstructor(VM &vm,V &,Slots args,bool) {
    if(args.size()==1&&isNum(args[0])) {
        double d=real(args[0]);
        if(!(d>=0&&d<=UINT32_MAX&&std::floor(d)==d)) throw GuestError(ErrorKind::Range,"invalid array length");
        return vm.holeyArray(size_t(d));
    }
    return vm.arrayOf(args);
}
static constexpr size_t maxLength=9007199254740991ULL;
static V push(VM &vm,V &input,Slots args,bool) {
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    if(args.size()>maxLength-n) throw GuestError(ErrorKind::Type,"array-like length overflow");
    for(V value:args) {
        if(isArray(self)&&n<UINT32_MAX&&field(self,ShapeId)==0&&vm.ordinaryIndices(self))
            vm.indexSet(self,n++,value);
        else vm.put(self,fix(n++),value,true);
    }
    if(!isArray(self)||length(self)!=n||vm.shape(self).state&LengthLocked)
        vm.set(self,vm.key(U"length"),fix(n),true);
    return fix(n);
}
// Array, string, Map and Set iterators have distinct brands. Their
// respective next methods may only operate on the corresponding slots.
static V iterator(VM &vm,V &self,Slots,bool) {
    Roots r(vm.ctx);
    V &source=r.keep(vm.box(self));
    V iter=vm.object(Type::ArrayIterator);
    field(iter,Storage)=source;
    field(iter,Extra)=fix(0);
    return iter;
}
static V stringIterator(VM &vm,V &self,Slots,bool) {
    if(nullish(self)) throw GuestError(ErrorKind::Type,"missing string iterator receiver");
    Roots r(vm.ctx);
    V &source=r.keep(vm.stringOf(self));
    V iter=vm.object(Type::StringIterator);
    field(iter,Storage)=source;
    return iter;
}
static size_t pointWidth(Text s,size_t i) {
    return s[i]>=0xd800&&s[i]<0xdc00&&i+1<s.size()&&s[i+1]>=0xdc00&&s[i+1]<0xe000?2:1;
}
template<Type kind>
static V nextOf(VM &vm,V &self,Slots,bool) {
    if(!hasType(self,kind)) throw GuestError(ErrorKind::Type,"invalid iterator");
    Roots r(vm.ctx);
    V &src=r.keep(field(self,Storage)), &value=r.keep(undef);
    bool done=src==undef;
    if(!done) {
        if constexpr(kind==Type::MapIterator||kind==Type::SetIterator) {
            return vm.collectionNext(self);
        } else if constexpr(kind==Type::StringIterator) {
            size_t pos=length(self);
            auto s=text(src);
            done=pos>=s.size();
            if(!done) {
                size_t width=pointWidth(s,pos);
                value=vm.string(s.substr(pos,width));
                field(self,Length)=fix(pos+width);
            }
        } else {
            size_t pos=length(self);
            done=pos>=(isView(src)?checkedViewLength(src):vm.lengthOf(src));
            if(!done) {
                field(self,Length)=fix(pos+1);
                if(field(self,Extra)==fix(1)) value=fix(pos);
                else {
                    if(pos<UINT32_MAX) value=vm.indexGet(src,pos);
                    else {
                        Key k=vm.keyOf(fix(pos));
                        value=vm.read(src,k);
                    }
                    if(field(self,Extra)==fix(2)) {
                        Slots pair=r.slots(2);
                        pair[0]=fix(pos);
                        pair[1]=value;
                        value=vm.arrayOf(pair);
                    }
                }
            }
        }
        if(done) field(self,Storage)=undef;
    }
    V result=vm.object(Type::Object,vm.iteratorShape);
    field(result,Fields)=value;
    field(result,Fields+1)=boolean(done);
    return result;
}
static constexpr Native next=nextOf<Type::ArrayIterator>;
// For an inlined for-of, the cursor is a private traced record. A
// built-in array iterator only needs a source and the next index until
// a return method has to see the iterator object. For custom iterators,
// capture the next method once before the first step.
enum CursorField { Previous, Source, Position, Iterator, Advance, Close, CursorFields };
static_assert(SC_ITERATION_WORDS==CursorFields+1);

V VM::openIterator(V items,bool close,Iteration mode) {
    Roots r(ctx);
    V &source=r.keep(items);
    if(is(source,SC_KIND_VECTOR)) source=arrayOf(r.copy(data(source),size(source)));
    V &iter=r.keep(undef), &advance=r.keep(undef), &position=r.keep(fix(0));
    V method=read(source,iteratorKey);
    auto native=[&](V fn,Native target) {
        return callable(fn)&&field(fn,Extra)==fix(0)&&isFix(field(fn,Payload))&&
               natives[integer(field(fn,Payload))]==target;
    };
    bool str=isStr(source);
    V proto=prototype(str?Type::StringIterator:Type::ArrayIterator);
    int i=locate(proto,nextKey);
    if(!((str||isArray(source))&&native(method,str?stringIterator:iterator)&&i>=0&&
        !(shape(proto).props[i].flags&Accessor)&&native(slot(proto,i),str?nextOf<Type::StringIterator>:next))) {
        iter=call(method,source,{});
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        advance=read(iter,nextKey);
        source=undef;
        // A native Generator.prototype.next only exposes its own fresh
        // result to this cursor. A generator needs no numeric position,
        // so reuse that slot for a private result across all resumes.
        if(hasType(iter,Type::Generator)&&hasType(advance,Type::Function)&&
           field(advance,Payload)==generatorNextId&&field(advance,Extra)==fix(0))
            position=object(Type::Object,iteratorShape);
    } else if(mode!=Iteration::Pattern&&!(str?size(source):length(source))) return no;
    V cursor=ctx->allocate(SC_KIND_HOST_ITERATION,0,SC_ITERATION_WORDS);
    field(cursor,Previous)=mode==Iteration::Suspended?undef:field(*iterationStack,0);
    field(cursor,Source)=source;
    field(cursor,Position)=position;
    field(cursor,Iterator)=iter;
    field(cursor,Advance)=advance;
    field(cursor,Close)=boolean(close);
    return cursor;
}
static void leave(Context *ctx,V cursor) {
    V stack=*iterationStack;
    ctx->write(stack,field(stack,0),field(cursor,Previous));
    field(stack,1)-=fix(1);
}
V VM::iteratorStep(V cell,bool suspended,bool readValue) {
    if(suspended&&cell==no) return hole;
    if(!is(cell,SC_KIND_HOST_ITERATION)) throw std::logic_error("invalid iteration cursor");
    Roots r(ctx);
    V &cursor=r.keep(cell);
    // Only an abrupt completion of the body closes this iterator. A
    // throwing next(), done or value getter must skip it on unwind.
    if(suspended) field(cursor,Close)=no;
    else if(field(*iterationStack,0)==cursor) leave(ctx,cursor);
    V item;
    if(V list=field(cursor,Source);list!=undef) {
        size_t pos=integer(field(cursor,Position));
        if(isStr(list)) {
            if(pos>=size(list)) return hole;
            auto s=text(list);
            size_t width=pointWidth(s,pos);
            field(cursor,Position)=fix(pos+width);
            item=string(s.substr(pos,width));
        } else {
            if(pos>=length(list)) return hole;
            field(cursor,Position)=fix(pos+1);
            item=indexGet(list,pos);
        }
    } else {
        V result=field(cursor,Position);
        V &step=r.keep(isFix(result)
            ?call(field(cursor,Advance),field(cursor,Iterator),{})
            :stepGenerator(field(cursor,Iterator),GeneratorRequest::Next,undef,result));
        if(step==field(cursor,Position)&&!isFix(step)) {
            item=readValue?field(step,Fields):undef;
            field(step,Fields)=undef;
            if(field(step,Fields+1)==yes) return hole;
        } else {
            // A delegated yield* can forward an arbitrary iterator result,
            // including accessors. Never consume or mutate it as private.
            if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
            if(truthy(get(step,U"done"))) return hole;
            item=readValue?get(step,U"value"):undef;
        }
    }
    if(suspended) {
        // This cursor may outlive the whole call stack at a yield.
        // Its CPS finalizer owns cleanup until the next step begins.
        field(cursor,Close)=yes;
        return item;
    }
    V stack=*iterationStack;
    ctx->write(stack,field(stack,0),cursor);
    field(stack,1)+=fix(1);
    return item;
}
// A generator can suspend while evaluating an assignment target or a
// default expression. Move the live pattern frames off the caller's
// stack. A resumed generator may have an entirely different caller.
// Length holds the generator's cleanup chain. The suspended pattern
// frames form a prefix of iteration cursors, followed by the generator's
// for-of cleanup links (vectors) or the empty chain. A pattern that has
// already exhausted its source contributes no cursor at all.
void VM::suspendPatterns(V generator,V depth) {
    V stack=*iterationStack,head=field(stack,0),last=head;
    size_t n=integer(iterationDepth()-depth);
    if(!n) return;
    while(--n) last=field(last,Previous);
    ctx->write(stack,field(stack,0),field(last,Previous));
    field(stack,1)=depth;
    ctx->write(last,field(last,Previous),field(generator,Length));
    ctx->write(generator,field(generator,Length),head);
}

void VM::resumePatterns(V generator,V mode) {
    V head=field(generator,Length);
    if(!is(head,SC_KIND_HOST_ITERATION)) return;
    V stack=*iterationStack,depth=iterationDepth(),last=head;
    size_t n=1;
    while(is(field(last,Previous),SC_KIND_HOST_ITERATION)) {
        last=field(last,Previous);
        ++n;
    }
    ctx->write(generator,field(generator,Length),field(last,Previous));
    ctx->write(last,field(last,Previous),field(stack,0));
    ctx->write(stack,field(stack,0),head);
    field(stack,1)+=fix(n);
    // Enter here inside the continuation's handler, so a close error
    // is visible to the enclosing JS try. A thrown value takes priority.
    if(mode!=no) {
        Signal result=closeTo(depth,{mode==yes?fix(0):no,undef});
        if(mode!=yes&&result.target!=no) throw result;
    }
}

// Binding patterns interleave advancement, default expressions and
// writes. Keep the cursor active even before the first step so an empty
// pattern closes the iterator without calling next. After exhaustion,
// further bindings receive undefined without any additional calls.
V VM::pattern(Op op,V &value) {
    if(op==Op::PatternOpen) {
        V cursor=openIterator(value,true,Iteration::Pattern);
        V stack=*iterationStack;
        ctx->write(stack,field(stack,0),cursor);
        field(stack,1)+=fix(1);
        return cursor;
    }
    if(!is(value,SC_KIND_HOST_ITERATION)) throw std::logic_error("invalid binding pattern cursor");
    Roots r(ctx);
    V &out=r.keep(op==Op::PatternRest?array(0):undef);
    while(field(value,Close)==yes) {
        if(field(*iterationStack,0)!=value) throw std::logic_error("binding pattern stack mismatch");
        if(op==Op::PatternClose) {
            leave(ctx,value);
            closeIterator(value,false);
            break;
        }
        V item=iteratorStep(value,false,op!=Op::PatternSkip);
        if(item==hole) {
            field(value,Close)=no;
            break;
        }
        if(op!=Op::PatternRest) return op==Op::PatternSkip?undef:item;
        indexSet(out,length(out),item);
    }
    return out;
}

void VM::closeIterator(V cell,bool throwing) {
    if(cell==no||field(cell,Close)!=yes) return;
    Roots r(ctx);
    V &cursor=r.keep(cell), &iter=r.keep(field(cell,Iterator));
    field(cursor,Close)=no;
    if(iter==undef) {
        // Materialize an optimized iterator at its current position.
        iter=field(cursor,Source);
        iter=isStr(iter)?stringIterator(*this,iter,{},false):iterator(*this,iter,{},false);
        field(iter,Length)=field(cursor,Position);
    }
    if(throwing) return closeOnThrow(iter);
    V done=get(iter,U"return");
    if(!nullish(done)&&!jsObject(call(done,iter,{})))
        throw GuestError(ErrorKind::Type,"iterator.return must return an object");
}
Signal VM::closeTo(V depth,Signal signal) {
    if(iterationDepth()==depth) return signal;
    Roots r(ctx);
    V &value=r.keep(signal.value);
    V &cursor=r.keep(undef);
    while(iterationDepth()>depth) {
        cursor=field(*iterationStack,0);
        leave(ctx,cursor);
        if(field(cursor,Close)==hole) {
            // The direct continuation threw out of next(). It has no
            // C++ execute frame to complete the generator on its behalf.
            abortGenerator(field(cursor,Iterator));
            field(cursor,Close)=no;
            field(cursor,Previous)=undef;
            continue;
        }
        if(field(cursor,Close)!=yes) continue;
        // Pop first. A nested throw in return must not close us again.
        // IteratorClose preserves an original throw, but a cleanup error
        // overrides a nonlocal break or return.
        ProtectedCall protect;
        try {
            closeIterator(cursor,signal.target==fix(0));
        } catch(Signal other) {
            if(signal.target!=fix(0)) { signal.target=other.target; value=other.value; }
        } catch(const GuestError &err) {
            if(signal.target!=fix(0)) { signal.target=fix(0); value=error(err); }
        }
    }
    return {signal.target,value};
}

// The iterator has not escaped. Establish one exception boundary around
// a sequence of direct Scheme calls. All moving values live in the caller's
// roots. The caller also owns the position, so an abrupt completion can
// expose an iterator whose next() is already past the value just visited.
// Stop before holes, where a prototype getter may run arbitrary JS.
[[gnu::noinline]] static Signal arrayBody(Context *ctx,V &list,V &callback,
                                         Slots args,size_t &pos) {
    Boundary local;
    local.previous=boundary;
    boundary=&local;
    V *fp=ctx->top();
    if(_setjmp(local.registers)) {
        boundary=local.previous;
        ctx->top()=fp;
        return pendingSignal;
    }
    Entry entry=*reinterpret_cast<Entry *>(callback+SC_CLOSURE_CODE);
    while(pos<length(list)) {
        V v=field(field(list,Storage),pos);
        if(v==hole) break;
        ++pos;
        args[0]=v;
        enter(entry,ctx,fp,callback,args);
        ctx->top()=fp;
    }
    boundary=local.previous;
    return {no,undef};
}

// Spread segments are private snapshots, evaluated left to right before
// this operation. Only literal segments of an array can contain holes.
// Function arguments can be copied straight to the Scheme root stack.
V VM::spread(Op operation,Slots args) {
    bool literal=operation==Op::SpreadArray;
    bool construct=operation==Op::SpreadConstruct;
    bool directEval=operation==Op::SpreadEval;
    Slots parts=args.subspan(literal?0:construct?1:directEval?4:2);
    size_t n=0;
    for(V part:parts) {
        if(!isArray(part)) throw std::logic_error("expected a spread segment");
        n+=length(part);
    }
    if(n>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid spread length");
    Roots r(ctx);
    V result=literal?array(n):undef;
    V *dst=literal?data(field(result,Storage)):r.slots(directEval?std::max<size_t>(6,n+4):n).data();
    if(directEval) dst=std::copy_n(args.data(),4,dst);
    for(V part:parts) {
        V src=field(part,Storage);
        if(length(part)) dst=std::copy_n(data(src),length(part),dst);
    }
    if(literal) return result;
    if(directEval) return scheme_js_op_EvalCaptured(*this,{dst-n-4,n+4});
    return call(args[0],construct?undef:args[1],{dst-n,n},construct?args[0]:undef,false,operation==Op::TailSpread);
}

void VM::closeOnThrow(V &iter) {
    ProtectedCall protect;
    try {
        V done=get(iter,U"return");
        if(!nullish(done)) call(done,iter,{});
    } catch(Signal) {
        // A pending throw takes precedence over the cleanup completion.
    } catch(const GuestError &) {
    }
}
V VM::iterateValues(V items,V body,V globalObject,V limit,bool close,V captured) {
    Roots r(ctx);
    V &source=r.keep(items), &callback=r.keep(body), &method=r.keep(captured);
    if(is(source,SC_KIND_VECTOR)) source=arrayOf(r.copy(data(source),size(source)));
    Slots args=r.slots(2);
    args[1]=globalObject;
    bool collect=callback==undef;
    size_t count=collect&&limit!=undef?size_t(integer(limit)):SIZE_MAX;
    V &result=r.keep(undef), &iter=r.keep(undef), &advance=r.keep(undef), &step=r.keep(undef);
    size_t pos=0;
    auto finish=[&](){
        if(iter==undef) {
            iter=iterator(*this,source,{},false);
            field(iter,Length)=fix(pos);
        }
        V done=get(iter,U"return");
        if(!nullish(done)&&!jsObject(call(done,iter,{})))
            throw GuestError(ErrorKind::Type,"iterator.return must return an object");
    };
    auto abrupt=[&](Signal signal) {
        V &saved=r.keep(signal.value);
        if(close) {
            ProtectedCall protect;
            try { finish(); }
            catch(Signal) { if(signal.target!=fix(0)) throw; }
            catch(const GuestError &) { if(signal.target!=fix(0)) throw; }
        }
        throw Signal{signal.target,saved};
    };
    auto native=[&](V fn,Native target) {
        return callable(fn)&&field(fn,Extra)==fix(0)&&isFix(field(fn,Payload))&&
               natives[integer(field(fn,Payload))]==target;
    };
    // Initial shapes establish data descriptors and slot offsets, not
    // function identities. Recheck the current values even on a shape hit.
    V parent=prototype(Type::Array);
    bool plain=isArray(source)&&field(source,ShapeId)==0&&field(source,Proto)==parent&&
        field(parent,ShapeId)==arrayProtoShape;
    if(method==hole) method=plain?slot(parent,iteratorSlot):read(source,iteratorKey);
    // The iterator getter above can move or modify either prototype.
    bool str=isStr(source);
    V proto=prototype(str?Type::StringIterator:Type::ArrayIterator);
    int index=!str&&field(proto,ShapeId)==iteratorProtoShape?nextSlot:shape(proto).find(nextKey);
    bool builtin=native(method,str?stringIterator:iterator)&&index>=0&&
        !(shape(proto).props[index].flags&Accessor)&&
        native(slot(proto,index),str?nextOf<Type::StringIterator>:next);
    // Unbounded spread of a primitive string exhausts the iterator.
    // With both functions checked, it cannot call user code or close
    // early. A surrogate pair contributes one element. Unpaired units
    // are preserved just as in the ordinary next() implementation.
    if(builtin&&collect&&limit==undef&&isStr(source)) {
        size_t n=size(source), used=0;
        result=array(0,n);
        for(size_t i=0;i<n;) {
            auto s=text(source);
            char32_t c=s[i];
            size_t width=pointWidth(s,i);
            V value=c<256?field(*codeUnits,c):string(s.substr(i,width));
            V store=field(result,Storage);
            ctx->write(store,field(store,used++),value);
            i+=width;
        }
        field(result,Length)=fix(used);
        return result;
    }
    bool direct=isArray(source)&&builtin;
    bool arrayLoop=direct;
    if(direct) {
        if(!collect) {
            if(length(source)==0) return undef;
            Signal exit=arrayBody(ctx,source,callback,args,pos);
            if(exit.target!=no) abrupt(exit);
            if(pos>=length(source)) return undef;
        } else if(ordinaryIndices(source)&&field(source,ShapeId)==0) {
            size_t n=length(source);
            pos=std::min(n,count);
            size_t words=1+Fields+std::max<size_t>(2,pos+1);
            result=ctx->available()>=words?freshArray(pos,pos,0,0):array(pos);
            auto src=data(field(source,Storage)),dst=data(field(result,Storage));
            for(size_t i=0;i<pos;i++) dst[i]=src[i]==hole?undef:src[i];
            if(close&&count<=n) finish();
            return result;
        }
        // The next method has already been captured. Do not look it up
        // again after a callback has had an opportunity to replace it.
        iter=iterator(*this,source,{},false);
        field(iter,Length)=fix(pos);
    } else {
        iter=call(method,source,{});
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        advance=read(iter,nextKey);
        arrayLoop=hasType(iter,Type::ArrayIterator)&&field(iter,Extra)==fix(0)&&isArray(field(iter,Storage))&&native(advance,next);
    }
    if(collect) result=array(0,std::min<size_t>(count,16));
    for(size_t i=0;i<count;i++) {
        if(arrayLoop) {
            V list=field(iter,Storage);
            size_t current=length(iter);
            if(list==undef||current>=length(list)) {
                field(iter,Storage)=undef;
                return result;
            }
            field(iter,Length)=fix(current+1);
            args[0]=indexGet(list,current);
        } else {
            step=call(advance,iter,{});
            if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
            if(truthy(get(step,U"done"))) return result;
            args[0]=get(step,U"value");
        }
        if(collect) indexSet(result,i,args[0]);
        else {
            Signal exit=handled(ctx,callback,args);
            if(exit.target!=no) abrupt(exit);
        }
    }
    if(close) finish();
    return result;
}
// Keep rooted receivers for nested conversions, including indirect
// cycles. Re-entering an active join contributes an empty string.
template<bool locale>
static V joinValues(VM &vm,V &self,size_t n,Text sep) {
    for(V *parent:vm.joining) if(*parent==self) return vm.ascii("");
    vm.joining.push_back(&self);
    struct Pop {
        VM &vm;
        ~Pop(){vm.joining.pop_back();}
    } pop{vm};
    Roots r(vm.ctx);
    V &value=r.keep(undef);
    String result;
    for(size_t i=0;i<n;i++) {
        if(i) result+=sep;
        value=vm.indexGet(self,i);
        if(nullish(value)) continue;
        if constexpr(locale) {
            V fn=vm.get(value,U"toLocaleString");
            value=vm.call(fn,value,{});
        }
        result+=text(vm.stringOf(value));
    }
    return vm.string(result);
}
static V localeString(VM &vm,V &self,Slots,bool) {
    Roots r(vm.ctx);
    V &receiver=r.keep(vm.box(self));
    size_t n=vm.lengthOf(receiver);
    return joinValues<true>(vm,receiver,n,U",");
}
template<bool probe=false>
static V join(VM &vm,V &self,Slots args,bool) {
    if(probe&&!isArray(self)) return retryCall;
    // The probe runs before the Scheme frame is published. It may
    // reserve heap space, but cannot use the shadow stack or trigger GC.
    size_t n=isArray(self)?length(self):0;
    if(isArray(self)&&(at(args)==undef||isStr(at(args)))) {
        // Primitive strings and safe integers can be measured without
        // coercion or allocation. Reload all references after reserving
        // the final string. A hole may have an inherited getter.
        size_t sepSize=at(args)==undef?1:size(args[0]), total=0;
        V store=field(self,Storage);
        size_t i=0;
        for(;i<n;i++) {
            V item=field(store,i);
            if(isStr(item)) total+=size(item);
            else if(isFix(item)&&item<=fix(9)) ++total;
            else if(isFix(item)&&integer(item)>=-9007199254740991&&integer(item)<=9007199254740991) {
                char digits[24];
                total+=std::to_chars(digits,digits+sizeof digits,integer(item)).ptr-digits;
            } else if(!nullish(item)) break;
        }
        if(i==n) {
            if(n==1&&isStr(field(store,0))) return field(store,0);
            if(n>1) total+=(n-1)*sepSize;
            if(total>VM::maxStringUnits) throw GuestError(ErrorKind::Range,"Invalid string length");
            // For a few long pieces, defer copying until contiguous text
            // is requested. Joins of many short strings keep the flat path.
            if(n>1 && total>=VM::ropeThreshold && total/n>=128) {
                bool strings=true;
                for(size_t j=0;j<n;++j) if(!isStr(field(store,j))) { strings=false; break; }
                if(strings) {
                    if(probe) return retryCall;
                    Roots roots(vm.ctx);
                    V& source=roots.keep(store);
                    V& sep=roots.keep(at(args)==undef?vm.string(U","):args[0]);
                    V& result=roots.keep(field(source,0));
                    for(size_t j=1;j<n;++j) {
                        if(sepSize) result=vm.concatenate(result,sep);
                        result=vm.concatenate(result,field(source,j));
                    }
                    return result;
                }
            }
            if(probe&&vm.ctx->available()<std::max<size_t>(2,1+(total+1)/2)) return retryCall;
            V out=vm.ctx->newString(total);
            auto p=reinterpret_cast<char32_t *>(data(out));
            Text sep=at(args)==undef?Text(U","):text(args[0]);
            store=field(self,Storage);
            for(size_t j=0;j<n;j++) {
                if(j&&sepSize) p=std::copy(sep.begin(),sep.end(),p);
                V item=field(store,j);
                if(isStr(item)) {
                    Text piece=text(item);
                    p=std::copy(piece.begin(),piece.end(),p);
                } else if(isFix(item)&&item<=fix(9)) *p++='0'+integer(item);
                else if(isFix(item)) {
                    char digits[24];
                    char *end=std::to_chars(digits,digits+sizeof digits,integer(item)).ptr;
                    p=std::copy(digits,end,p);
                }
            }
            return out;
        }
    }
    if(probe) return retryCall;
    Roots r(vm.ctx);
    V &receiver=r.keep(vm.box(self));
    n=vm.lengthOf(receiver);
    String sep=at(args)==undef?String(U","):String(text(vm.stringOf(args[0])));
    return joinValues<false>(vm,receiver,n,sep);
}
static size_t relative(double d,size_t len) {
    d=integral(d);
    if(d<0) d+=len;
    return size_t(std::clamp(d,0.,double(len)));
}
static bool present(VM &vm,V &self,size_t i) {
    if(arrayObject(self)&&i<UINT32_MAX) {
        if(vm.arrayElement(self,i)!=hole) return true;
        if(!(field(self,ShapeId)&specialArrayBit)&&vm.ordinaryIndices(self)) return false;
    }
    if(isView(self)) return i<length(self);
    if(isStr(self)) return i<size(self);
    Key k=vm.keyOf(fix(i));
    return vm.has(self,k);
}
static void erase(VM &vm,V &self,size_t i) {
    if(isArray(self)&&field(self,ShapeId)==0&&i<length(self)) { field(field(self,Storage),i)=hole; return; }
    Key k=vm.keyOf(fix(i));
    vm.remove(self,k,true);
}
static void setItem(VM &vm,V self,size_t i,V value) {
    if(isArray(self)&&field(self,ShapeId)==0&&i<UINT32_MAX&&vm.ordinaryIndices(self)) vm.indexSet(self,i,value);
    else vm.put(self,fix(i),value,true);
}
static void resize(VM &vm,V &self,size_t len) {
    if(isArray(self)&&field(self,ShapeId)==0&&len<=length(self)) {
        V store=field(self,Storage);
        std::fill(data(store)+len,data(store)+length(self),hole);
        field(self,Length)=fix(len);
        return;
    }
    vm.set(self,vm.key(U"length"),fix(len),true);
}
static void transfer(VM &vm,V &src,size_t from,V &dst,size_t to) {
    if(present(vm,src,from)) {
        V value=vm.indexGet(src,from);
        setItem(vm,dst,to,value);
    } else erase(vm,dst,to);
}
// On an ordinary array a missing element stays a hole when shifted.
// The remembered set tracks addresses, so old backing stores need a
// barrier at each new destination, even if the value was already in
// the same vector. No allocation can occur during this move.
static void moveElements(VM &vm,V store,size_t dst,size_t src,size_t count) {
    if(!count||dst==src) return;
    V *p=data(store);
    if(vm.ctx->young(store)) std::memmove(p+dst,p+src,count*sizeof(V));
    else if(dst<src) for(size_t i=0;i<count;i++) vm.ctx->write(store,p[dst+i],p[src+i]);
    else for(size_t i=count;i>0;i--) vm.ctx->write(store,p[dst+i-1],p[src+i-1]);
}
static bool ordinaryArray(VM &vm,V x,size_t n) {
    return isArray(x)&&field(x,ShapeId)==0&&length(x)==n&&vm.ordinaryIndices(x);
}
// Species is an accessor on the constructor. Both a data property and a
// getter may be replaced while retaining the same shape. Check the actual
// functions before allocating the result without running JavaScript.
static bool defaultSpecies(VM &vm,V self) {
    if(!isArray(self)||field(self,ShapeId)!=0||!vm.ordinaryIndices(self)) return false;
    V ctor=*vm.arrayCtor, proto=vm.prototype(Type::Array);
    if(vm.slot(proto,vm.arrayConstructorSlot)!=ctor||
       field(ctor,ShapeId)!=vm.arrayCtorShape) return false;
    V getter=field(vm.slot(ctor,vm.arraySpeciesSlot),0);
    return callable(getter)&&field(getter,Payload)==vm.arraySpeciesId;
}
static V speciesCreate(VM &vm,V &self,size_t n,size_t capacity=0) {
    if(!arrayBrand(self)||defaultSpecies(vm,self)) return vm.holeyArray(n,capacity);
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.get(self,U"constructor"));
    if(constructible(ctor)) {
        VM &owner=vm.functionRealm(ctor);
        if(&owner!=&vm&&ctor==*owner.arrayCtor) ctor=undef;
    }
    if(jsObject(ctor)) {
        ctor=vm.read(ctor,vm.speciesKey);
        if(ctor==nil) ctor=undef;
    }
    if(ctor==undef||ctor==*vm.arrayCtor) return vm.holeyArray(n,capacity);
    if(!constructible(ctor)) throw GuestError(ErrorKind::Type,"invalid Array species");
    V &count=r.keep(fix(n));
    return vm.call(ctor,undef,{&count,1},ctor);
}
// Array copy methods create own data properties, bypassing inherited
// setters. A species constructor can even return an existing object.
static void createItem(VM &vm,V &out,size_t i,V value) {
    if(arrayObject(out)&&field(out,ShapeId)==0&&i<UINT32_MAX) {
        vm.indexSet(out,i,value);
        return;
    }
    Roots roots(vm.ctx);
    V &saved=roots.keep(value);
    Key key=vm.keyOf(fix(i));
    unsigned flags=0;
    if(!isProxy(out)&&vm.own(out,key,&flags)&&(flags&Permanent))
        throw GuestError(ErrorKind::Type,"cannot redefine a non-configurable element");
    vm.define(out,key,saved);
}
// Construct with no arguments for an iterable, or with the converted
// length for an array-like object. An ordinary result is still observable
// to a custom constructor, which can return a proxy or a non-array.
static V arrayOutput(VM &vm,V &ctor,V length) {
    if(ctor==*vm.arrayCtor||!constructible(ctor)) {
        size_t n=length==undef?0:size_t(integer(length));
        if(n>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid array length");
        return vm.holeyArray(n);
    }
    Roots r(vm.ctx);
    V &n=r.keep(length);
    return vm.call(ctor,undef,length==undef?Slots{}:Slots{&n,1},ctor);
}
static V arrayOfItems(VM &vm,V &ctor,Slots args,bool) {
    if(ctor==*vm.arrayCtor||!constructible(ctor)) return vm.arrayOf(args);
    Roots r(vm.ctx);
    V &out=r.keep(arrayOutput(vm,ctor,fix(args.size())));
    for(size_t i=0;i<args.size();i++) createItem(vm,out,i,args[i]);
    resize(vm,out,args.size());
    return out;
}
static V arrayFrom(VM &vm,V &ctor,Slots args,bool) {
    Roots r(vm.ctx);
    V &list=r.keep(at(args)), &mapper=r.keep(at(args,1));
    if(mapper!=undef&&!callable(mapper)) throw GuestError(ErrorKind::Type,"invalid Array.from mapping function");
    V &method=r.keep(vm.read(list,vm.iteratorKey)), &out=r.keep(undef);
    Slots p=r.slots(2);
    size_t count=0;
    if(!nullish(method)) {
        if(!callable(method)) throw GuestError(ErrorKind::Type,"invalid iterator method");
        if(mapper==undef&&(ctor==*vm.arrayCtor||!constructible(ctor)))
            return vm.iterateValues(list,undef,undef,undef,true,method);
        out=arrayOutput(vm,ctor,undef);
        V &iter=r.keep(vm.call(method,list,{}));
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        V &advance=r.keep(vm.read(iter,vm.nextKey)), &step=r.keep(undef);
        for(;;) {
            if(count==9007199254740991ULL) {
                vm.closeOnThrow(iter);
                throw GuestError(ErrorKind::Type,"too many elements");
            }
            step=vm.call(advance,iter,{});
            if(!jsObject(step)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
            if(truthy(vm.get(step,U"done"))) break;
            p[0]=vm.get(step,U"value");
            p[1]=fix(count);
            vm.iteratorBody(iter,[&] {
                if(mapper!=undef) p[0]=vm.call(mapper,at(args,2),p);
                createItem(vm,out,count,p[0]);
            });
            ++count;
        }
    } else {
        list=vm.box(list);
        count=vm.lengthOf(list);
        out=arrayOutput(vm,ctor,fix(count));
        for(size_t i=0;i<count;i++) {
            if(i<UINT32_MAX) p[0]=vm.indexGet(list,i);
            else {
                Key k=vm.keyOf(fix(i));
                p[0]=vm.read(list,k);
            }
            p[1]=fix(i);
            if(mapper!=undef) p[0]=vm.call(mapper,at(args,2),p);
            createItem(vm,out,i,p[0]);
        }
    }
    resize(vm,out,count);
    return out;
}
// Array.fromAsync keeps exactly one step in flight. All state that can
// outlive the current call, including the original rejection during
// AsyncIteratorClose, lives in a traced vector.
namespace fromAsync {
enum Slot { Promise, Ctor, Items, Mapper, ThisArg, Output, Count, Index,
            Iterator, Advance, Sync, Phase, Reason, Size };
enum PhaseId { Start, Next, Element, Mapping, Closing };
static void resume(VM &,V &,V &,bool);
static void save(VM &vm,V &state,Slot slot,V value) {
    vm.ctx->write(state,field(state,slot),value);
}
static void fail(VM &vm,V &state,V reason) {
    save(vm,state,Reason,reason);
    if(field(state,Phase)==fix(Mapping)&&field(state,Iterator)!=undef) {
        field(state,Phase)=fix(Closing);
        try {
            ProtectedCall protect;
            Roots r(vm.ctx);
            V &iter=r.keep(field(state,Iterator));
            if(field(state,Sync)==yes) {
                V step=vm.asyncFromSync(iter,undef,GeneratorRequest::Return);
                vm.awaitValue(step,state,resume);
                return;
            }
            V method=vm.get(iter,U"return");
            if(!nullish(method)) {
                V step=vm.call(method,iter,{});
                vm.awaitValue(step,state,resume);
                return;
            }
        } catch(const GuestError &) {
            // A failure during close cannot replace the pending throw.
        } catch(Signal jump) {
            if(jump.target!=0) throw;
        }
    }
    vm.reject(field(state,Promise),field(state,Reason));
}

static void begin(VM &vm,V &state) {
    Roots r(vm.ctx);
    V &items=r.keep(field(state,Items)), &ctor=r.keep(field(state,Ctor));
    if(field(state,Mapper)!=undef&&!callable(field(state,Mapper)))
        throw GuestError(ErrorKind::Type,"invalid Array.fromAsync mapping function");
    V &method=r.keep(vm.read(items,vm.asyncIteratorKey));
    if(nullish(method)) {
        method=vm.read(items,vm.iteratorKey);
        field(state,Sync)=yes;
    }
    if(!nullish(method)) {
        V &iter=r.keep(vm.call(method,items,{}));
        if(!jsObject(iter)) throw GuestError(ErrorKind::Type,"iterator must be an object");
        save(vm,state,Iterator,iter);
        V advance=vm.read(iter,vm.nextKey);
        save(vm,state,Advance,advance);
    } else {
        items=vm.box(items);
        save(vm,state,Items,items);
        size_t n=vm.lengthOf(items);
        field(state,Count)=fix(n);
    }
    V out=arrayOutput(vm,ctor,field(state,Count));
    save(vm,state,Output,out);
}

static void drive(VM &vm,V &state,V &input) {
    Roots r(vm.ctx);
    V &value=r.keep(input);
    int phase=integer(field(state,Phase));
    if(phase==Start) begin(vm,state);
    size_t i=integer(field(state,Index));
    V &out=r.keep(field(state,Output)), &iter=r.keep(field(state,Iterator));
    if(phase==Next) {
        if(!jsObject(value)) throw GuestError(ErrorKind::Type,"iterator result must be an object");
        if(truthy(vm.get(value,U"done"))) {
            resize(vm,out,i);
            vm.fulfill(field(state,Promise),out);
            return;
        }
        // A real async iterator supplies the final value directly.
        value=vm.get(value,U"value");
    }
    if(phase!=Start) {
        field(state,Phase)=fix(Mapping);
        if(phase!=Mapping&&field(state,Mapper)!=undef) {
            Slots args=r.slots(2);
            args[0]=value;
            args[1]=fix(i);
            V mapped=vm.call(field(state,Mapper),field(state,ThisArg),args);
            vm.awaitValue(mapped,state,resume);
            return;
        }
        createItem(vm,out,i,value);
        field(state,Index)=fix(++i);
    }
    if(iter==undef) {
        field(state,Phase)=fix(Element);
        if(field(state,Count)==fix(i)) {
            resize(vm,out,i);
            vm.fulfill(field(state,Promise),out);
            return;
        }
        value=vm.indexGet(field(state,Items),i);
    } else {
        if(i==9007199254740991ULL) {
            field(state,Phase)=fix(Mapping);
            throw GuestError(ErrorKind::Type,"too many elements");
        }
        field(state,Phase)=fix(Next);
        value=field(state,Sync)==yes?vm.asyncFromSync(iter,field(state,Advance),GeneratorRequest::Next):vm.call(field(state,Advance),iter,{});
    }
    vm.awaitValue(value,state,resume);
}
static void resume(VM &vm,V &state,V &value,bool rejected) {
    if(field(state,Phase)==fix(Closing)) vm.reject(field(state,Promise),field(state,Reason));
    else if(rejected) fail(vm,state,value);
    else {
        try {
            ProtectedCall protect;
            drive(vm,state,value);
        } catch(const GuestError &err) {
            V reason=vm.error(err);
            fail(vm,state,reason);
        } catch(Signal jump) {
            if(jump.target!=0) throw;
            fail(vm,state,jump.value);
        }
    }
}
static V start(VM &vm,V &ctor,Slots args,bool) {
    Roots r(vm.ctx);
    V &promise=r.keep(vm.object(Type::Promise));
    V &state=r.keep(vm.ctx->vector(Size,undef));
    field(state,Promise)=promise;
    field(state,Ctor)=ctor;
    field(state,Items)=at(args);
    field(state,Mapper)=at(args,1);
    field(state,ThisArg)=at(args,2);
    field(state,Phase)=fix(Start);
    field(state,Index)=fix(0);
    V empty=undef;
    resume(vm,state,empty,false);
    return promise;
}
}

static V tryArraySlice(VM &vm,V self,V from,V to) {
    if(!defaultSpecies(vm,self)||(from!=undef&&!isFix(from))||(to!=undef&&!isFix(to))) return retryCall;
    size_t n=length(self);
    size_t start=from==undef?0:relative(double(integer(from)),n);
    size_t end=to==undef?n:relative(double(integer(to)),n);
    size_t count=end>start?end-start:0;
    if(vm.ctx->available()<1+Fields+std::max<size_t>(2,1+count)) return retryCall;
    V out=vm.freshArray(count,count,0,0);
    if(count) std::copy_n(data(field(self,Storage))+start,count,data(field(out,Storage)));
    return out;
}
// With both numeric arguments present there are no conversions left
// that can run user code. Check the species and reserve the entire result
// before moving any elements. A missing deleteCount uses a different rule.
static V trySplice(VM &vm,V self,V from,V count) {
    if(!isFix(from)||!isFix(count)||!defaultSpecies(vm,self)) return retryCall;
    size_t n=length(self);
    size_t start=relative(double(integer(from)),n);
    size_t del=std::clamp<int64_t>(integer(count),0,n-start);
    if(vm.ctx->available()<1+Fields+std::max<size_t>(2,1+del)) return retryCall;
    V out=vm.freshArray(del,del,0,0);
    if(del) {
        V store=field(self,Storage);
        std::copy_n(data(store)+start,del,data(field(out,Storage)));
        moveElements(vm,store,start,start+del,n-start-del);
        std::fill_n(data(store)+n-del,del,hole);
        field(self,Length)=fix(n-del);
    }
    return out;
}
// No indexed descriptors, object restrictions, or inherited indices
// can observe the swaps. A hole moves exactly like an absent own key.
// Old stores need barriers for the new locations of young references.
static V tryReverse(VM &vm,V self,V,V) {
    if(!isArray(self)||(field(self,ShapeId)&specialArrayBit)||!vm.ordinaryIndices(self)) return retryCall;
    size_t n=length(self);
    if(n<2) return self;
    V store=field(self,Storage);
    V *items=data(store);
    if(vm.ctx->young(store)) std::reverse(items,items+n);
    else for(size_t i=0;i<n/2;i++) {
        size_t j=n-1-i;
        V lower=items[i];
        vm.ctx->write(store,items[i],items[j]);
        vm.ctx->write(store,items[j],lower);
    }
    return self;
}
static V tryShift(VM &vm,V self,V,V) {
    if(!isArray(self)||!ordinaryArray(vm,self,length(self))) return retryCall;
    size_t n=length(self);
    if(!n) return undef;
    V store=field(self,Storage), first=field(store,0);
    moveElements(vm,store,0,1,n-1);
    field(store,n-1)=hole;
    field(self,Length)=fix(n-1);
    return first==hole?undef:first;
}
static V tryPop(VM &vm,V self,V,V) {
    if(!isArray(self)||!ordinaryArray(vm,self,length(self))) return retryCall;
    size_t n=length(self);
    if(!n) return undef;
    V store=field(self,Storage), last=field(store,n-1);
    field(store,n-1)=hole;
    field(self,Length)=fix(n-1);
    return last==hole?undef:last;
}
static V spliceImpl(VM &vm,V &self,size_t n,size_t start,size_t del,Slots insert,bool removed=true) {
    Roots r(vm.ctx);
    size_t k=insert.size();
    if(k>maxLength-(n-del)) throw GuestError(ErrorKind::Type,"array-like length overflow");
    bool plain=!removed||defaultSpecies(vm,self);
    V &out=r.keep(!removed?undef:plain?vm.array(del):speciesCreate(vm,self,del));
    if(plain&&ordinaryArray(vm,self,n)&&k<=UINT32_MAX-(n-del)) {
        if(del) std::copy_n(data(field(self,Storage))+start,del,data(field(out,Storage)));
        size_t end=n-del+k;
        if(end>n) {
            size_t cap=size(field(self,Storage));
            if(end>cap) vm.reserveArray(self,std::max<size_t>({8,end,cap*2}));
            field(self,Length)=fix(end);
        }
        V store=field(self,Storage);
        moveElements(vm,store,start+k,start+del,n-start-del);
        for(size_t i=0;i<k;i++) vm.ctx->write(store,field(store,start+i),insert[i]);
        if(end<n) resize(vm,self,end);
        return out;
    }
    if(removed) {
        for(size_t i=0;i<del;i++) if(present(vm,self,start+i)) {
            V value=vm.indexGet(self,start+i);
            createItem(vm,out,i,value);
        }
        resize(vm,out,del);
    }
    if(k<del) {
        for(size_t i=start+del;i<n;i++) transfer(vm,self,i,self,i-del+k);
        for(size_t i=n;i>n-del+k;i--) erase(vm,self,i-1);
    } else if(k>del) {
        for(size_t i=n;i>start+del;i--) transfer(vm,self,i-1,self,i-1-del+k);
    }
    for(size_t i=0;i<k;i++) setItem(vm,self,start+i,insert[i]);
    resize(vm,self,n-del+k);
    return out;
}
static V splice(VM &vm,V &input,Slots args,bool) {
    Roots roots(vm.ctx);
    V &self=roots.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    size_t start=relative(vm.numeric(at(args)),n);
    size_t del=args.empty()?0:args.size()==1?n-start:
        size_t(std::clamp(integral(vm.numeric(args[1])),0.,double(n-start)));
    return spliceImpl(vm,self,n,start,del,args.size()>2?args.subspan(2):Slots{});
}
static V slice(VM &vm,V &input,Slots args,bool) {
    Roots roots(vm.ctx);
    V &self=roots.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    size_t start=relative(vm.numeric(at(args)),n);
    size_t end=at(args,1)==undef?n:relative(vm.numeric(args[1]),n);
    Roots r(vm.ctx);
    bool plain=defaultSpecies(vm,self);
    size_t count=end>start?end-start:0;
    V &out=r.keep(plain?vm.array(count):speciesCreate(vm,self,count));
    if(plain&&end<=length(self)) {
        if(count) std::copy_n(data(field(self,Storage))+start,count,data(field(out,Storage)));
    } else {
        for(size_t i=start;i<end;i++) if(present(vm,self,i)) {
            V value=vm.indexGet(self,i);
            createItem(vm,out,i-start,value);
        }
        resize(vm,out,count);
    }
    return out;
}
// Sort a dense span of primitive integers without moving heap references.
// A histogram is cheaper for narrow ranges. For large, wide inputs, stable
// radix passes ignore the high bits shared by the entire input range.
static void sortIntegers(V *data,size_t n,int64_t low,int64_t high,bool reverse) {
    if(low==high) return;
    uint64_t span=high-low;
    if(n<1024) {
        if(reverse) std::sort(data,data+n,[](V a,V b){return integer(a)>integer(b);});
        else std::sort(data,data+n,[](V a,V b){return integer(a)<integer(b);});
        return;
    }
    if(span<=n/2) {
        std::vector<uint32_t> counts(span+1);
        for(size_t i=0;i<n;i++) counts[integer(data[i])-low]++;
        V *out=data;
        for(uint64_t i=0;i<=span;i++) {
            uint64_t j=reverse?span-i:i;
            out=std::fill_n(out,counts[j],fix(low+int64_t(j)));
        }
        return;
    }
    constexpr unsigned bits=10, buckets=1<<bits;
    std::unique_ptr<V[]> scratch(new V[n]);
    V *src=data,*dest=scratch.get();
    for(unsigned shift=0;(span>>shift)!=0;shift+=bits) {
        auto index=[=](V v) {
            uint64_t k=reverse?high-integer(v):integer(v)-low;
            return (k>>shift)&(buckets-1);
        };
        size_t start[buckets]={};
        for(size_t i=0;i<n;i++) start[index(src[i])]++;
        size_t offset=0;
        for(size_t &pos:start) {
            size_t count=pos;
            pos=offset;
            offset+=count;
        }
        for(size_t i=0;i<n;i++) dest[start[index(src[i])]++]=src[i];
        std::swap(src,dest);
    }
    if(src!=data) std::copy_n(src,n,data);
}

// The selector loop can only be elided if getting the iterator,
// advancing it and closing it early all still have ordinary behavior.
static bool ordinaryOrder(VM &vm,V keys) {
    if(!isArray(keys)||field(keys,ShapeId)!=0||!vm.ordinaryIndices(keys)) return false;
    V guard=*vm.arrayGuard, it=field(guard,5), base=field(guard,22);
    return vm.slot(field(guard,0),vm.iteratorSlot)==field(guard,4)&&
           field(it,ShapeId)==field(guard,6)&&vm.slot(it,vm.nextSlot)==field(guard,8)&&
           field(it,Proto)==base&&field(base,ShapeId)==field(guard,23)&&
           field(base,Proto)==vm.prototype(Type::Object);
}

// Each pass is stable. All intermediate orderings are private, so even
// a late guard failure leaves the original array intact. No JS calls or
// Scheme allocations are made before committing the finished result.
V VM::projectedSort(V self,V plan,V order,bool selectors) {
    if(!isArray(self)||(field(self,ShapeId)&specialArrayBit)||!ordinaryIndices(self)) return no;
    size_t n=length(self);
    if(n<2) return self;
    V store=field(self,Storage);
    V *items=data(store);
    struct Column { V prop; int mode; };
    std::vector<Column> columns;
    if(selectors) {
        // A numeric mode compares by subtraction. A relational mode
        // also accepts consistently string-valued keys. A true property
        // denotes a computed read using the current string selector.
        if(!ordinaryOrder(*this,order)||!length(order)||length(order)>32) return no;
        for(size_t i=0;i<length(order);++i) {
            V selector=field(field(order,Storage),i);
            if(!isStr(selector)) return no;
            size_t j=0;
            while(j<size(plan)&&field(plan,j)!=no&&text(field(plan,j))!=text(selector)) j+=3;
            if(j==size(plan)) return no;
            V prop=field(plan,j+1);
            columns.push_back({prop==yes?selector:prop,int(integer(field(plan,j+2)))});
        }
    } else if(is(plan,SC_KIND_VECTOR)) {
        for(size_t j=0;j<size(plan);j+=2)
            columns.push_back({field(plan,j),int(integer(field(plan,j+1)))});
    } else columns.push_back({plan,int(integer(order))});
    if(!selectors&&plan==no) {
        size_t i=0;
        int64_t low=INT64_MAX,high=INT64_MIN;
        for(;i<n&&isFix(items[i]);i++) {
            int64_t v=integer(items[i]);
            low=std::min(low,v);
            high=std::max(high,v);
        }
        if(i==n) {
            sortIntegers(items,n,low,high,order==fix(-1));
            return self;
        }
    }
    struct Entry { V item; union { double number; V string; }; };
    std::vector<Entry> entries(n);
    for(size_t i=0;i<n;++i) entries[i].item=items[i];
    std::vector<Entry> scratch;
    for(size_t pass=columns.size();pass>0;--pass) {
        auto [prop,mode]=columns[pass-1];
        bool descending=mode<0, strings=false;
        Key name=prop==no?0:key(text(prop));
        bool sorted=true, integral=true;
        double low=INFINITY,high=-INFINITY,previous=-INFINITY;
        for(Entry &e:entries) {
            V value=e.item;
            if(prop!=no) {
                if(!hasType(value,Type::Object)) return no;
                int j=locate(value,name);
                if(j<0||(shape(value).props[j].flags&Accessor)) return no;
                value=slot(value,j);
            }
            if(&e==entries.data()) strings=std::abs(mode)==2&&isStr(value);
            if(strings) {
                if(!isStr(value)) return no;
                e.string=value;
                continue;
            }
            // Pure numeric subtraction coerces an unmodified Date
            // with a number hint, including an explicit unary plus.
            if(!selectors&&plainDate(value)) value=field(value,Payload);
            // In a loop a NaN difference can terminate iteration even
            // on a tie (Infinity - Infinity). Require finite operands.
            if(!isNum(value)||std::isnan(real(value))||(selectors&&!std::isfinite(real(value)))) return no;
            e.number=descending?-real(value):real(value);
            sorted&=e.number>=previous;
            previous=e.number;
            integral&=isFix(value);
            low=std::min(low,e.number);
            high=std::max(high,e.number);
        }
        if(strings) {
            // Intern repeated strings within this pass. The table holds
            // non-owning views only while collection is impossible.
            std::unordered_map<Text,uint32_t,TextHash> ranks;
            const size_t limit=std::min<size_t>(4096,n/4);
            for(auto &e:entries) {
                ranks.try_emplace(text(e.string),0);
                if(ranks.size()>limit) break;
            }
            if(ranks.size()>limit) {
                std::stable_sort(entries.begin(),entries.end(),[=](const Entry &a,const Entry &b){
                    return descending?text(a.string)>text(b.string):text(a.string)<text(b.string);
                });
                continue;
            }
            std::vector<Text> keys;
            for(auto &it:ranks) keys.push_back(it.first);
            std::sort(keys.begin(),keys.end());
            for(size_t i=0;i<keys.size();i++) ranks[keys[i]]=descending?keys.size()-1-i:i;
            for(auto &e:entries) e.number=ranks.at(text(e.string));
            low=0;
            high=keys.size()-1;
            sorted=keys.size()<=1;
        }
        if(sorted) continue;
        if(integral&&high-low<=std::min<size_t>(65536,2*n)) {
            std::vector<uint32_t> next(size_t(high-low)+1);
            for(auto &e:entries) ++next[size_t(e.number-low)];
            uint32_t offset=0;
            for(auto &pos:next) {
                uint32_t count=pos;
                pos=offset;
                offset+=count;
            }
            scratch.resize(n);
            for(auto &e:entries) scratch[next[size_t(e.number-low)]++]=e;
            entries.swap(scratch);
        } else {
            std::stable_sort(entries.begin(),entries.end(),[](const Entry &a,const Entry &b){
                return a.number<b.number;
            });
        }
    }
    for(size_t i=0;i<n;i++) ctx->write(store,items[i],entries[i].item);
    return self;
}
// Change-by-copy methods always create an ordinary, dense Array. Reading
// through holes and skipping omitted elements is observable on accessors
// and proxies. The input may have a 53-bit length even when its result
// fits in a 32-bit Array (for example after a long deletion).
enum class ArrayEdit { Reverse, Replace, Splice };
template<ArrayEdit mode>
static V copyArray(VM &vm,V &input,Slots args,bool) {
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self), start=0, del=0, extra=0;
    if constexpr(mode==ArrayEdit::Replace) {
        double i=integral(vm.numeric(at(args)));
        if(i<0) i+=n;
        if(!(i>=0&&i<double(n))) throw GuestError(ErrorKind::Range,"index out of range");
        start=size_t(i);
    } else if constexpr(mode==ArrayEdit::Splice) {
        start=relative(vm.numeric(at(args)),n);
        del=args.empty()?0:args.size()==1?n-start:
            size_t(std::clamp(integral(vm.numeric(args[1])),0.,double(n-start)));
        if(args.size()>2) extra=args.size()-2;
        if(n-del+extra>9007199254740991ULL)
            throw GuestError(ErrorKind::Type,"result exceeds maximum safe length");
    }
    size_t count=n-del+extra;
    if(count>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid array length");
    V &out=r.keep(vm.holeyArray(count));
    for(size_t i=0;i<count;i++) {
        V value;
        if constexpr(mode==ArrayEdit::Reverse) {
            value=vm.indexGet(self,n-1-i);
        } else if constexpr(mode==ArrayEdit::Replace) {
            value=i==start?at(args,1):vm.indexGet(self,i);
        } else if(i>=start&&i<start+extra) {
            value=args[2+i-start];
        } else {
            value=vm.indexGet(self,i<start?i:i+del-extra);
        }
        vm.indexSet(out,i,value);
    }
    return out;
}
// No intermediate state can be observed while comparing primitive
// strings in ordinary dense slots. Reject the whole range before writing
// if even one comparison could require a conversion or prototype lookup.
static V tryStringSort(VM &vm,V self,V cmp,V) {
    if(cmp!=undef||!isArray(self)||field(self,ShapeId)!=0||length(self)>16) return retryCall;
    V store=field(self,Storage);
    size_t n=length(self);
    if(!std::all_of(data(store),data(store)+n,isStr)) return retryCall;
    for(size_t i=1;i<n;i++) {
        V v=field(store,i);
        size_t j=i;
        while(j&&text(v)<text(field(store,j-1))) {
            vm.ctx->write(store,field(store,j),field(store,j-1));
            --j;
        }
        if(i!=j) vm.ctx->write(store,field(store,j),v);
    }
    return self;
}
template<bool copying>
static V sort(VM &vm,V &input,Slots args,bool) {
    if(at(args)!=undef&&!callable(args[0])) throw GuestError(ErrorKind::Type,"invalid sort comparator");
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.count(self);
    if(!copying&&tryStringSort(vm,self,at(args),undef)!=retryCall) return self;
    // Keep the snapshot off the finite root stack. Reload the vector
    // after each access or comparison that could trigger a collection.
    V &out=r.keep(copying?vm.array(n):self);
    V &entries=r.keep(vm.ctx->vector(n,undef));
    Slots pair=r.slots(2);
    std::vector<size_t> order;
    order.reserve(n);
    for(size_t i=0;i<n;i++) if(copying||present(vm,self,i)) {
        V item=vm.indexGet(self,i);
        vm.ctx->write(entries,field(entries,i),item);
        order.push_back(i);
    }
    // Sort indices, so allocating comparators cannot leave stale references
    // in a native sort buffer. Default comparison is by UTF-16 code unit.
    sortIndices(order,[&](size_t i,size_t j){
        V a=field(entries,i),b=field(entries,j);
        if(a==undef||b==undef) return a!=undef;
        if(at(args)==undef) {
            if(isStr(a)&&isStr(b)) return text(a)<text(b);
            String first(text(vm.stringOf(a)));
            return first<text(vm.stringOf(field(entries,j)));
        }
        pair[0]=a;
        pair[1]=b;
        return vm.numeric(vm.call(args[0],undef,pair))<0;
    });
    size_t k=0;
    for(size_t i:order) {
        if constexpr(copying) vm.indexSet(out,k++,field(entries,i));
        else setItem(vm,out,k++,field(entries,i));
    }
    if constexpr(!copying) while(k<n) erase(vm,out,k++);
    return out;
}
static V concat(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &receiver=r.keep(vm.box(self));
    size_t total=0;
    bool simple=!vm.spreadableChanged&&receiver==self&&(!isArray(self)||defaultSpecies(vm,self));
    for(size_t i=0;simple&&i<=args.size();i++) {
        V item=i?args[i-1]:self;
        if(isProxy(item)||hasType(item,Type::SparseArray)) { simple=false; break; }
        if(isArray(item)) {
            if(field(item,ShapeId)!=0||!vm.ordinaryIndices(item)) { simple=false; break; }
            total+=length(item);
        } else ++total;
    }
    if(simple&&total<=UINT32_MAX) {
        V out=vm.array(total);
        V *dst=data(field(out,Storage));
        for(size_t i=0;i<=args.size();i++) {
            V item=i?args[i-1]:self;
            if(isArray(item)) {
                size_t n=length(item);
                std::copy_n(data(field(item,Storage)),n,dst);
                dst+=n;
            } else *dst++=item;
        }
        return out;
    }
    V &out=r.keep(speciesCreate(vm,receiver,0));
    size_t pos=0;
    for(size_t i=0;i<=args.size();i++) {
        V &value=i?args[i-1]:receiver;
        V spread=jsObject(value)?vm.read(value,vm.spreadableKey):undef;
        if(spread==undef?arrayBrand(value):truthy(spread)) {
            size_t n=vm.lengthOf(value);
            if(n>maxLength-pos) throw GuestError(ErrorKind::Type,"array-like length overflow");
            for(size_t j=0;j<n;j++) {
                if(present(vm,value,j)) {
                    V item=vm.indexGet(value,j);
                    createItem(vm,out,pos,item);
                }
                ++pos;
            }
        } else {
            if(pos==maxLength) throw GuestError(ErrorKind::Type,"array-like length overflow");
            createItem(vm,out,pos++,value);
        }
    }
    resize(vm,out,pos);
    return out;
}
enum class Search { IndexOf, LastIndexOf, Includes };
template<Search op,bool typed=false>
static V search(VM &vm,V &self,Slots args,bool) {
    if(typed&&!isView(self)) throw GuestError(ErrorKind::Type,"typed array receiver expected");
    Roots r(vm.ctx);
    V &obj=r.keep(vm.box(self));
    size_t n=typed?checkedViewLength(obj):vm.lengthOf(obj);
    constexpr bool back=op==Search::LastIndexOf;
    constexpr bool includes=op==Search::Includes;
    V missing=includes?no:fix(-1);
    if(!n) return missing;
    double offset=back&&args.size()<2?double(n-1):integral(vm.numeric(at(args,1)));
    if(offset<0) offset+=n;
    if(back&&offset<0) return missing;
    size_t start=size_t(std::clamp(offset,0.,double(n-1)));
    if(!back&&offset>=double(n)) return missing;
    size_t count=back?start+1:n-start;
    // On an ordinary sparse array neither the probes nor the equality
    // checks can run user code. Search only present elements beyond the
    // dense prefix. Includes also observes absent indices as undefined.
    if(hasType(obj,Type::SparseArray)&&field(obj,ShapeId)==0&&vm.ordinaryIndices(obj)) {
        size_t split=size(field(obj,Storage)), from=back?0:start, to=back?start+1:n;
        size_t best=to,seen=0;
        auto test=[&](size_t i,V v) {
            if(v==hole) return;
            ++seen;
            V x=at(args);
            if(vm.strictEqual(v,x)||(includes&&isNum(x)&&std::isnan(real(x))&&
                   isNum(v)&&std::isnan(real(v)))) {
                if(best==to||(back?i>best:i<best)) best=i;
            }
        };
        for(size_t i=from;i<std::min(to,split);++i) test(i,field(field(obj,Storage),i));
        if(to>split) {
            std::vector<uint32_t> indices;
            vm.sparseIndices(obj,indices,from);
            for(uint32_t i:indices) if(i<to) test(i,vm.sparseElement(obj,i));
        }
        if(includes) return boolean(best<to||(at(args)==undef&&seen<count));
        return best<to?fix(best):missing;
    }
    for(size_t j=0;j<count;++j) {
        size_t i=back?start-j:start+j;
        if(!includes&&!present(vm,obj,i)) continue;
        V item=vm.indexGet(obj,i), x=at(args);
        if(vm.strictEqual(item,x)||(includes&&isNum(x)&&std::isnan(real(x))&&
            isNum(item)&&std::isnan(real(item)))) return includes?yes:fix(i);
    }
    return missing;
}
static V copyWithin(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &obj=r.keep(vm.box(self));
    size_t n=vm.lengthOf(obj);
    size_t dst=relative(vm.numeric(at(args)),n);
    size_t src=relative(vm.numeric(at(args,1)),n);
    size_t end=at(args,2)==undef?n:relative(vm.numeric(args[2]),n);
    size_t count=std::min(n-dst,end>src?end-src:0);
    if(ordinaryArray(vm,obj,n)) {
        moveElements(vm,field(obj,Storage),dst,src,count);
    } else if(src<dst&&dst<src+count) {
        for(size_t i=count;i>0;--i) transfer(vm,obj,src+i-1,obj,dst+i-1);
    } else {
        for(size_t i=0;i<count;++i) transfer(vm,obj,src+i,obj,dst+i);
    }
    return obj;
}
static V fill(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &obj=r.keep(vm.box(self));
    size_t n=vm.lengthOf(obj);
    size_t first=relative(vm.numeric(at(args,1)),n);
    size_t last=at(args,2)==undef?n:relative(vm.numeric(args[2]),n);
    if(first>=last) return obj;
    if(ordinaryArray(vm,obj,n)) {
        V store=field(obj,Storage), value=at(args);
        if(!isPtr(value)||vm.ctx->young(store))
            std::fill(data(store)+first,data(store)+last,value);
        else
            for(size_t i=first;i<last;++i) vm.ctx->write(store,field(store,i),value);
    } else {
        for(size_t i=first;i<last;++i) setItem(vm,obj,i,at(args));
    }
    return obj;
}
// FlattenIntoArray walks depth-first, without using native recursion.
// Reuse one rooted slot per nesting level. Each length is captured on
// entry, while HasProperty and Get happen just before visiting an item.
static void appendFlat(VM &vm,V &out,size_t &index,V value) {
    if(index>=maxLength) throw GuestError(ErrorKind::Type,"flattened result is too long");
    createItem(vm,out,index++,value);
}
static V flat(VM &vm,V &input,Slots args,bool) {
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    double depth=at(args)==undef?1:std::max(0.,integral(vm.numeric(at(args))));
    V &out=r.keep(speciesCreate(vm,self,0)), &item=r.keep(undef);
    struct Frame { V *source; size_t n, next; };
    std::vector<Frame> stack{{&self,n,0}};
    size_t level=0, written=0;
    for(;;) {
        Frame &f=stack[level];
        if(f.next==f.n) {
            if(!level) break;
            *f.source=undef;
            --level;
            continue;
        }
        size_t i=f.next++;
        if(!present(vm,*f.source,i)) continue;
        item=vm.indexGet(*f.source,i);
        if(level<depth&&arrayBrand(item)) {
            size_t count=vm.lengthOf(item);
            if(++level==stack.size()) {
                if(vm.ctx->ptr<SC_CTX_STACK_LIMIT>()-vm.ctx->top()<128)
                    throw GuestError(ErrorKind::Range,"array nesting exceeds stack space");
                stack.push_back({&r.keep(item),count,0});
            } else {
                *stack[level].source=item;
                stack[level].n=count;
                stack[level].next=0;
            }
        } else appendFlat(vm,out,written,item);
    }
    return out;
}
enum class Visit { ForEach, Map, FlatMap, Filter, Some, Every, Find, FindIndex,
                   FindLast, FindLastIndex, Reduce, ReduceRight };
template<Visit op>
static V visit(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &receiver=r.keep(vm.box(self));
    size_t n=vm.lengthOf(receiver), step=0, written=0;
    constexpr bool reduce=op==Visit::Reduce||op==Visit::ReduceRight;
    constexpr bool find=op==Visit::Find||op==Visit::FindLast;
    constexpr bool findIndex=op==Visit::FindIndex||op==Visit::FindLastIndex;
    constexpr bool back=op==Visit::ReduceRight||op==Visit::FindLast||op==Visit::FindLastIndex;
    auto index=[&](){return back?n-1-step:step;};
    if(!callable(at(args))) throw GuestError(ErrorKind::Type,"invalid array callback");
    V &out=r.keep(undef);
    if(op==Visit::Map||op==Visit::Filter||op==Visit::FlatMap)
        out=speciesCreate(vm,receiver,op==Visit::Map?n:0,isArray(receiver)?n:0);
    V &mapped=r.keep(undef);
    if(reduce) {
        if(args.size()>1) out=args[1];
        else {
            while(step<n&&!present(vm,receiver,index())) ++step;
            if(step==n) throw GuestError(ErrorKind::Type,"reduce of empty array without initial value");
            out=vm.indexGet(receiver,index());
            ++step;
        }
    }
    constexpr size_t extra=reduce;
    Slots p=r.slots(3+extra);
    p[extra+2]=receiver;
    for(;step<n;++step) {
        size_t i=index();
        if(!find&&!findIndex&&!present(vm,receiver,i)) continue;
        if(extra) p[0]=out;
        p[extra]=vm.indexGet(receiver,i);
        p[extra+1]=fix(i);
        V value=vm.call(args[0],extra?undef:at(args,1),p);
        if(op==Visit::Map) createItem(vm,out,i,value);
        if(op==Visit::FlatMap) {
            mapped=value;
            if(arrayBrand(mapped)) {
                size_t m=vm.lengthOf(mapped);
                for(size_t j=0;j<m;j++) if(present(vm,mapped,j)) {
                    V element=vm.indexGet(mapped,j);
                    appendFlat(vm,out,written,element);
                }
            } else appendFlat(vm,out,written,mapped);
        }
        if(reduce) out=value;
        if(op==Visit::Filter&&truthy(value)) createItem(vm,out,written++,p[0]);
        if(op==Visit::Some&&truthy(value)) return yes;
        if(op==Visit::Every&&!truthy(value)) return no;
        if(find&&truthy(value)) return p[0];
        if(findIndex&&truthy(value)) return fix(i);
    }
    if(op==Visit::Some) return no;
    if(op==Visit::Every) return yes;
    if(findIndex) return fix(-1);
    return out;
}
JS_NATIVE(Array,isArray,[](VM &,V &,Slots args,bool){return boolean(arrayBrand(at(args)));},1);
JS_NATIVE(Array,from,arrayFrom,1);
JS_NATIVE(Array,fromAsync,fromAsync::start,1);
JS_NATIVE(Array,of,arrayOfItems);
JS_NATIVE(ArrayPrototype,flat,flat);
JS_NATIVE(ArrayPrototype,flatMap,visit<Visit::FlatMap>,1);
JS_NATIVE(ArrayPrototype,at,[](VM &vm,V &self,Slots args,bool){
    Roots r(vm.ctx);
    V &receiver=r.keep(vm.box(self));
    size_t n=vm.lengthOf(receiver);
    double index=integral(vm.numeric(at(args)));
    if(index<0) index+=n;
    return index>=0&&index<double(n)?vm.indexGet(receiver,size_t(index)):undef;
},1);
JS_NATIVE(ArrayPrototype,fill,fill,1);
JS_NATIVE(ArrayPrototype,copyWithin,copyWithin,2);
JS_NATIVE(ArrayPrototype,indexOf,search<Search::IndexOf>,1);
JS_NATIVE(ArrayPrototype,lastIndexOf,search<Search::LastIndexOf>,1);
JS_NATIVE(ArrayPrototype,includes,search<Search::Includes>,1);
JS_NATIVE(ArrayPrototype,pop,[](VM &vm,V &input,Slots,bool){
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    V &result=r.keep(n?vm.indexGet(self,n-1):undef);
    if(n) erase(vm,self,n-1);
    resize(vm,self,n?n-1:0);
    return result;
},0,tryPop);
JS_NATIVE(ArrayPrototype,shift,[](VM &vm,V &input,Slots,bool){
    V hit=tryShift(vm,input,undef,undef);
    if(hit!=retryCall) return hit;
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    V &first=r.keep(n?vm.indexGet(self,0):undef);
    for(size_t i=1;i<n;i++) transfer(vm,self,i,self,i-1);
    if(n) erase(vm,self,n-1);
    resize(vm,self,n?n-1:0);
    return first;
},0,tryShift);
JS_NATIVE(ArrayPrototype,unshift,[](VM &vm,V &input,Slots args,bool){
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input));
    size_t n=vm.lengthOf(self);
    spliceImpl(vm,self,n,0,0,args,false);
    return fix(n+args.size());
},1);
JS_NATIVE(ArrayPrototype,reverse,[](VM &vm,V &input,Slots,bool){
    V hit=tryReverse(vm,input,undef,undef);
    if(hit!=retryCall) return hit;
    Roots r(vm.ctx);
    V &self=r.keep(vm.box(input)), &lower=r.keep(undef), &upper=r.keep(undef);
    size_t n=vm.lengthOf(self);
    for(size_t i=0;i<n/2;i++) {
        size_t j=n-i-1;
        bool left=present(vm,self,i);
        if(left) lower=vm.indexGet(self,i);
        bool right=present(vm,self,j);
        if(right) upper=vm.indexGet(self,j);
        if(right) setItem(vm,self,i,upper);
        else if(left) erase(vm,self,i);
        if(left) setItem(vm,self,j,lower);
        else if(right) erase(vm,self,j);
    }
    return self;
},0,tryReverse);
JS_NATIVE(ArrayPrototype,splice,splice,2,trySplice);
JS_NATIVE(ArrayPrototype,slice,slice,2,tryArraySlice);
JS_NATIVE(ArrayPrototype,sort,sort<false>,1,tryStringSort);
JS_NATIVE(ArrayPrototype,toSorted,sort<true>,1);
JS_NATIVE(ArrayPrototype,toReversed,copyArray<ArrayEdit::Reverse>);
JS_NATIVE(ArrayPrototype,toSpliced,copyArray<ArrayEdit::Splice>,2);
JS_NATIVE(ArrayPrototype,with,copyArray<ArrayEdit::Replace>,2);
JS_NATIVE(ArrayPrototype,concat,concat,1);
JS_NATIVE(ArrayPrototype,forEach,visit<Visit::ForEach>,1);
JS_NATIVE(ArrayPrototype,map,visit<Visit::Map>,1);
JS_NATIVE(ArrayPrototype,filter,visit<Visit::Filter>,1);
JS_NATIVE(ArrayPrototype,some,visit<Visit::Some>,1);
JS_NATIVE(ArrayPrototype,every,visit<Visit::Every>,1);
JS_NATIVE(ArrayPrototype,find,visit<Visit::Find>,1);
JS_NATIVE(ArrayPrototype,findIndex,visit<Visit::FindIndex>,1);
JS_NATIVE(ArrayPrototype,findLast,visit<Visit::FindLast>,1);
JS_NATIVE(ArrayPrototype,findLastIndex,visit<Visit::FindLastIndex>,1);
JS_NATIVE(ArrayPrototype,reduce,visit<Visit::Reduce>,1);
JS_NATIVE(ArrayPrototype,reduceRight,visit<Visit::ReduceRight>,1);

void VM::installArrays() {
    nextKey=key(U"next");
    iteratorShape=transition(transition(0,key(U"value"),0),key(U"done"),0);
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::Array,U"Array",arrayConstructor));
    V &proto=*protos[int(Type::Array)];
    arrayCtor=scheme_root(ctx);
    ctx->write(V(arrayCtor),*arrayCtor,ctor);
    V getter=builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){ return self; });
    arraySpeciesId=field(getter,Payload);
    accessor(ctor,speciesKey,getter,undef,Hidden);
    arraySpeciesSlot=locate(ctor,speciesKey);
    arrayConstructorSlot=locate(proto,key(U"constructor"));
    V &excluded=r.keep(object());
    field(excluded,Proto)=nil;
    for(auto name:{U"at",U"copyWithin",U"entries",U"fill",U"find",U"findIndex",U"findLast",
                   U"findLastIndex",U"flat",U"flatMap",U"includes",U"keys",U"toReversed",
                   U"toSorted",U"toSpliced",U"values"})
        define(excluded,name,yes);
    define(proto,unscopablesKey,excluded,Hidden|ReadOnly);
    installMethods(*this,ctor,MethodGroup::Array);
    installMethods(*this,proto,MethodGroup::ArrayPrototype);
    method(proto,U"push",push,1);
    method(proto,U"join",join<>,1,[](VM &vm,V self,V sep,V){
        return join<true>(vm,self,{&sep,1},false);
    });
    method(proto,U"toLocaleString",localeString);
    method(proto,U"toString",[](VM &vm,V &self,Slots,bool) {
        Roots r(vm.ctx);
        V &receiver=r.keep(vm.box(self));
        V fn=vm.get(receiver,U"join");
        if(!callable(fn)) return objectToString(vm,receiver,{},false);
        return vm.call(fn,receiver,{});
    });
    V &values=r.keep(builtin(U"values",iterator));
    define(proto,U"values",values,Hidden);
    define(proto,iteratorKey,values,Hidden);
    V chars=builtin(U"[Symbol.iterator]",stringIterator);
    define(prototype(Type::String),iteratorKey,chars,Hidden);
    V &typed=*protos[int(Type::TypedArray)];
    method(typed,U"includes",search<Search::Includes,true>,1);
    method(typed,U"indexOf",search<Search::IndexOf,true>,1);
    method(typed,U"lastIndexOf",search<Search::LastIndexOf,true>,1);
    method(typed,U"toLocaleString",[](VM &vm,V &self,Slots,bool){
        if(!isView(self)) throw GuestError(ErrorKind::Type,"typed array receiver expected");
        return joinValues<true>(vm,self,checkedViewLength(self),U",");
    });
    auto installIterator=[&]<int mode>(Text name) {
        V &viewMethod=r.keep(builtin(name,[](VM &vm,V &self,Slots args,bool construct){
            if(!isView(self)) throw GuestError(ErrorKind::Type,"typed array receiver expected");
            checkedViewLength(self);
            V it=iterator(vm,self,args,construct);
            field(it,Extra)=fix(mode);
            return it;
        }));
        define(typed,name,viewMethod,Hidden);
        if constexpr(mode==0) define(typed,iteratorKey,viewMethod,Hidden);
    };
    installIterator.operator()<0>(U"values");
    installIterator.operator()<1>(U"keys");
    installIterator.operator()<2>(U"entries");
    method(proto,U"keys",[](VM &vm,V &self,Slots args,bool construct){
        V it=iterator(vm,self,args,construct);
        field(it,Extra)=fix(1);
        return it;
    });
    method(proto,U"entries",[](VM &vm,V &self,Slots args,bool construct){
        V it=iterator(vm,self,args,construct);
        field(it,Extra)=fix(2);
        return it;
    });
    V id=builtin(U"[Symbol.iterator]",[](VM &,V &self,Slots,bool){return self;});
    define(prototype(Type::Iterator),iteratorKey,id,Hidden);
    auto iteratorClass=[&]<Type kind>(Text name) {
        V &p=*protos[int(kind)];
        setProto(p,prototype(Type::Iterator));
        method(p,U"next",nextOf<kind>);
        V tag=string(name);
        define(p,tagKey,tag,ReadOnly|Hidden);
    };
    iteratorClass.operator()<Type::ArrayIterator>(U"Array Iterator");
    iteratorClass.operator()<Type::StringIterator>(U"String Iterator");
    iteratorClass.operator()<Type::MapIterator>(U"Map Iterator");
    iteratorClass.operator()<Type::SetIterator>(U"Set Iterator");
}
}
