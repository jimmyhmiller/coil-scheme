#include "js.hh"

namespace js {
namespace {
// The Coil emitter owns evaluation and installation order. These are
// unobservable records containing the replacement and initializer lists.
enum Kind { Method=1, Get, Set, Field, Auto, Class };
enum Record { Replacement, Secondary, Initial, ExtraHead, ExtraTail, Count };
enum Link { Fn, Next };
constexpr Text kinds[]={U"",U"method",U"getter",U"setter",U"field",U"accessor",U"class"};

void save(VM &vm,V record,size_t i,V value) {
    vm.ctx->write(record,field(record,i),value);
}
// Decorators are invoked inside out. Returned transformations run in
// source order. addInitializer callbacks run in registration order.
void enqueue(VM &vm,V state,V fn,bool extra) {
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"expected an initializer function");
    Roots r(vm.ctx);
    V &record=r.keep(state), &function=r.keep(fn);
    V link=vm.ctx->vector(2,undef);
    field(link,Fn)=function;
    if(extra) {
        V tail=field(record,ExtraTail);
        if(tail==undef) save(vm,record,ExtraHead,link);
        else save(vm,tail,Next,link);
        save(vm,record,ExtraTail,link);
    } else {
        field(link,Next)=field(record,Initial);
        save(vm,record,Initial,link);
    }
}
V addInitializer(VM &vm,V &active,Slots args,bool) {
    if(field(active,0)==undef)
        throw GuestError(ErrorKind::Type,"decorator has finished");
    enqueue(vm,field(active,0),at(args),true);
    return undef;
}
V has(VM &vm,V &name,Slots args,bool) {
    V target=at(args);
    if(!jsObject(target)) throw GuestError(ErrorKind::Type,"decorator access requires an object");
    return boolean(is(name,SC_KIND_HOST_PRIVATE)?vm.privateSlot(target,name)!=undef:vm.has(target,vm.keyOf(name)));
}
V getValue(VM &vm,V &name,Slots args,bool) { return vm.get(at(args),name); }
V setValue(VM &vm,V &name,Slots args,bool) {
    vm.put(at(args),name,at(args,1),true);
    return undef;
}
V context(VM &vm,Slots args,V &active,int kind) {
    Roots r(vm.ctx);
    V &ctx=r.keep(vm.object(Type::Object,0,7));
    V &key=args[0];
    bool priv=is(key,SC_KIND_HOST_PRIVATE);
    V tag=vm.string(kinds[kind]);
    vm.define(ctx,U"kind",tag);
    vm.define(ctx,U"name",priv?field(key,PrivateLabel):key);
    if(kind!=Class) {
        vm.define(ctx,U"static",boolean(integer(args[1])&16));
        vm.define(ctx,U"private",boolean(priv));
        V &access=r.keep(vm.object(Type::Object,0,3));
        auto member=[&](Text label,Native impl,int arity) {
            V fn=vm.capture(impl,key,arity);
            vm.define(access,label,fn);
        };
        member(U"has",has,1);
        if(kind!=Set) member(U"get",getValue,1);
        if(kind==Set||kind==Field||kind==Auto) member(U"set",setValue,2);
        vm.define(ctx,U"access",access);
    }
    vm.define(ctx,U"metadata",args[4]);
    V add=vm.capture(addInitializer,active,1);
    vm.define(ctx,U"addInitializer",add);
    return ctx;
}

V invoke(VM &vm,Slots args,V &record,size_t i,int kind) {
    Roots r(vm.ctx);
    auto params=r.slots(2);
    if(kind==Auto) {
        params[0]=vm.object(Type::Object,0,2);
        vm.define(params[0],U"get",field(record,Replacement));
        vm.define(params[0],U"set",field(record,Secondary));
    } else params[0]=field(record,Replacement);
    V &active=r.keep(vm.ctx->vector(1));
    field(active,0)=record;
    params[1]=context(vm,args,active,kind);
    V site=field(args[3],i);
    // Invalidate this particular addInitializer capability even on
    // abrupt completion. It may have been retained by user code.
    struct Close {
        V &active;
        ~Close() { field(active,0)=undef; }
    } close{active};
    return vm.call(field(site,0),field(site,1),params);
}
V decorate(VM &vm,Slots args) {
    int kind=integer(args[1])&15;
    if(kind<Method||kind>Class) throw std::logic_error("invalid decorator kind");
    Roots r(vm.ctx);
    V &record=r.keep(vm.ctx->vector(Count,undef));
    V &input=args[2];
    if(kind==Auto) {
        field(record,Replacement)=field(input,0);
        field(record,Secondary)=field(input,1);
    } else field(record,Replacement)=input;
    if(kind!=Field&&kind!=Class) {
        Key k=vm.keyOf(is(args[0],SC_KIND_HOST_PRIVATE)?field(args[0],PrivateLabel):args[0]);
        V &fn=r.keep(field(record,Replacement));
        vm.nameMethod(fn,k,kind==Get||kind==Auto?U"get ":kind==Set?U"set ":U"");
        if(kind==Auto) {
            V &setter=r.keep(field(record,Secondary));
            vm.nameMethod(setter,k,U"set ");
        }
    }
    V &result=r.keep(undef);
    for(size_t i=size(args[3]);i>0;) {
        result=invoke(vm,args,record,--i,kind);
        if(result==undef) continue;
        if(kind==Field) enqueue(vm,record,result,false);
        else if(kind==Auto) {
            if(!jsObject(result)) throw GuestError(ErrorKind::Type,"expected an accessor descriptor");
            for(auto label:{U"get",U"set",U"init"}) {
                V value=vm.get(result,Text(label));
                if(value==undef) continue;
                if(!callable(value)) throw GuestError(ErrorKind::Type,"expected an accessor function");
                if(Text(label)==U"init") enqueue(vm,record,value,false);
                else save(vm,record,Text(label)==U"get"?Replacement:Secondary,value);
            }
        } else {
            if(!callable(result)) throw GuestError(ErrorKind::Type,"expected a callable decorator result");
            save(vm,record,Replacement,result);
        }
    }
    return record;
}
}

V VM::decoratorOperation(Op op,Slots args) {
    if(op==Op::Decorate) return decorate(*this,args);
    Roots r(ctx);
    if(op==Op::DecoratorMetadata) {
        Key name=agent.wellKnown.at(U"metadata");
        if(args.size()==2) {
            define(args[0],name,args[1]);
            return undef;
        }
        V &parent=r.keep(jsObject(args[0])?read(args[0],name):nil);
        V metadata=object();
        field(metadata,Proto)=jsObject(parent)?parent:nil;
        return metadata;
    }
    bool extras=args.size()==2;
    V &item=r.keep(field(args[0],extras?ExtraHead:Initial));
    auto arg=r.slots(extras?0:1);
    if(!extras) arg[0]=args[2];
    while(item!=undef) {
        V result=call(field(item,Fn),args[1],arg);
        if(!extras) arg[0]=result;
        item=field(item,Next);
    }
    return extras?undef:arg[0];
}
}
