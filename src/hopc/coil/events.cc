#include "node.hh"
#include "links.hh"
#include <cerrno>
#include <poll.h>
#include <unistd.h>

namespace js::node {
Handle::~Handle() { if(fd>=0) ::close(fd); }
Loop::Loop(VM &vm):owners(scheme_root(vm.ctx)) {
    vm.ctx->write(V(owners),*owners,vm.array(0));
    tasks=scheme_root(vm.ctx);
    vm.ctx->write(V(tasks),*tasks,vm.array(0));
}
void Loop::post(VM &vm,V task) {
    enqueue(vm,*tasks,task);
}
size_t Loop::add(VM &vm,V owner,std::shared_ptr<Handle> h) {
    size_t id=0;
    while(id<handles.size()&&handles[id]) ++id;
    if(id==handles.size()) handles.emplace_back();
    vm.indexSet(*owners,id,owner);
    h->id=id;
    handles[id]=std::move(h);
    return id;
}
void Loop::remove(VM &vm,size_t id) {
    vm.indexSet(*owners,id,undef);
    handles[id].reset();
}
void Loop::run(VM &vm) {
    std::vector<struct pollfd> pollfds;
    std::vector<std::shared_ptr<Handle>> active;
    for(;;) {
        // Message events start a new turn, after the current microtask
        // queue. Poll between batches so a busy port cannot starve I/O.
        for(size_t i=0;i<256&&queued(*tasks);i++) {
            V callback=dequeue(vm,*tasks);
            vm.call(callback,undef,{});
            vm.drainJobs();
        }
        bool live=false,pending=false;
        for(auto &h:handles) if(h&&h->events) {
            live|=h->keepsAlive();
            pending|=(h->events&POLLIN)&&h->buffered();
            pollfds.push_back({h->fd,h->events,0});
            active.push_back(h);
        }
        if(!live&&!queued(*tasks)) return;
        if(active.empty()) continue;
        int n;
        do { n=::poll(pollfds.data(),pollfds.size(),pending||queued(*tasks)?0:-1); } while(n<0&&errno==EINTR);
        if(n<0) throw GuestError(ErrorKind::Error,std::strerror(errno));
        for(size_t i=0;i<active.size();i++) {
            auto &h=active[i];
            // A previous callback can close or replace another handle.
            if(!h->events||handles[h->id]!=h) continue;
            short flags=pollfds[i].revents;
            if((h->events&POLLIN)&&h->buffered()) flags|=POLLIN;
            if(!flags) continue;
            Roots r(vm.ctx);
            V &obj=r.keep(owner(h->id));
            h->ready(vm,obj,flags);
            vm.drainJobs();
        }
        active.clear();
        pollfds.clear();
    }
}
void enqueue(VM &vm,V q,V value) {
    vm.indexSet(q,length(q),value);
}
size_t queued(V q) {
    return length(q)-(field(q,Payload)==undef?0:integer(field(q,Payload)));
}
V dequeue(VM &vm,V q) {
    size_t n=queued(q);
    if(!n) return undef;
    size_t head=length(q)-n;
    V store=field(q,Storage);
    V item=field(store,head);
    field(store,head++)=undef;
    if(!--n) head=0;
    else if(head>=1024&&head>=n) {
        for(size_t i=0;i<n;i++) {
            vm.ctx->write(store,field(store,i),field(store,head+i));
            field(store,head+i)=undef;
        }
        head=0;
    }
    field(q,Payload)=fix(head);
    field(q,Length)=fix(head+n);
    return item;
}

V emitter(VM &vm,Kind kind,size_t n,V proto) {
    Roots r(vm.ctx);
    V &parent=r.keep(proto);
    moduleLinks().require(vm,U"events",false);
    V &obj=r.keep(vm.object(Type::EventEmitter));
    field(obj,Extra)=fix(int(kind));
    if(parent!=undef) field(obj,Proto)=parent;
    V &table=r.keep(vm.object());
    field(table,Proto)=nil;
    vm.ctx->write(obj,field(obj,Storage),table);
    if(n) {
        V v=vm.ctx->vector(n);
        vm.ctx->write(obj,field(obj,Payload),v);
    }
    return obj;
}
V emitterClass(VM &vm,V &exports,Text name,Native constructor,int arity) {
    Roots r(vm.ctx);
    V &parent=r.keep(moduleLinks().require(vm,U"events",false));
    V &ctor=r.keep(vm.builtin(name,constructor,arity));
    field(ctor,Extra)=fix(NativeConstructor);
    vm.setProto(ctor,parent);
    V &proto=r.keep(vm.object());
    vm.setProto(proto,vm.prototype(Type::EventEmitter));
    vm.define(ctor,U"prototype",proto,Hidden|Permanent);
    vm.define(proto,U"constructor",ctor,Hidden);
    vm.define(exports,name,ctor);
    return proto;
}
V emitterProto(VM &vm,Text module,Text name) {
    V exports=moduleLinks().require(vm,module,false);
    return vm.get(vm.get(exports,name),U"prototype");
}
namespace {
void check(V obj) {
    if(!hasType(obj,Type::EventEmitter))
        throw GuestError(ErrorKind::Type,"expected an EventEmitter");
}
void changed(VM &vm,V &obj,Key k) {
    if(auto callback=vm.loop->change[integer(field(obj,Extra))]) callback(vm,obj,k);
}
V list(VM &vm,V obj,Key k) {
    check(obj);
    V table=field(obj,Storage);
    int slot=vm.locate(table,k);
    return slot<0?undef:vm.slot(table,slot);
}
// Listener lists are immutable snapshots. An emit in progress must
// finish the same listeners even when a callback mutates the list.
// A one-shot registration has its own cell for nested emit calls.
V target(V entry) {
    return is(entry,SC_KIND_VECTOR)?field(entry,0):entry;
}
void add(VM &vm,V &obj,Key k,V fn,bool once,bool prepend) {
    if(!callable(fn)) throw GuestError(ErrorKind::Type,"listener must be a function");
    Roots r(vm.ctx);
    V &entry=r.keep(fn), &old=r.keep(list(vm,obj,k));
    size_t n=old==undef?0:size(old);
    if(once) {
        V cell=vm.ctx->vector(1);
        field(cell,0)=entry;
        entry=cell;
    }
    V next=vm.ctx->vector(n+1);
    if(n) std::copy_n(data(old),n,data(next)+prepend);
    field(next,prepend?0:n)=entry;
    vm.define(field(obj,Storage),k,next);
    changed(vm,obj,k);
}
void del(VM &vm,V &obj,Key k,V fn,bool exact) {
    Roots r(vm.ctx);
    V &old=r.keep(list(vm,obj,k));
    if(old==undef) return;
    size_t n=size(old);
    for(size_t i=n;i--;) {
        V item=field(old,i);
        if((exact?item:target(item))!=fn) continue;
        V next=undef;
        if(n>1) {
            next=vm.ctx->vector(n-1);
            std::copy_n(data(old),i,data(next));
            std::copy(data(old)+i+1,data(old)+n,data(next)+i);
        }
        vm.define(field(obj,Storage),k,next);
        changed(vm,obj,k);
        return;
    }
}
bool dispatch(VM &vm,V &obj,Key k,Slots args) {
    Roots r(vm.ctx);
    V &entries=r.keep(list(vm,obj,k));
    if(entries==undef) {
        if(k==vm.key(U"error")) {
            if(hasType(at(args),Type::Error)) throw Signal{0,args[0]};
            throw GuestError(ErrorKind::Error,"unhandled 'error' event");
        }
        return false;
    }
    for(size_t i=0;i<size(entries);i++) {
        Roots iteration(vm.ctx);
        V &entry=iteration.keep(field(entries,i));
        V &fn=iteration.keep(target(entry));
        if(fn==undef) continue;
        if(entry!=fn) {
            field(entry,0)=undef;
            del(vm,obj,k,entry,true);
        }
        vm.call(fn,obj,args);
    }
    return true;
}
template<bool once,bool prepend> V addMethod(VM &vm,V &self,Slots args,bool) {
    Key k=vm.keyOf(at(args));
    add(vm,self,k,at(args,1),once,prepend);
    return self;
}
V removeMethod(VM &vm,V &self,Slots args,bool) {
    if(!callable(at(args,1))) throw GuestError(ErrorKind::Type,"listener must be a function");
    Key k=vm.keyOf(at(args));
    del(vm,self,k,args[1],false);
    return self;
}
}
void listen(VM &vm,V &obj,Text event,V fn,bool once) {
    add(vm,obj,vm.key(event),fn,once,false);
}
bool emit(VM &vm,V &obj,Text event,Slots args) {
    return dispatch(vm,obj,vm.key(event),args);
}
size_t listeners(VM &vm,V obj,Text event) {
    V v=list(vm,obj,vm.key(event));
    return v==undef?0:size(v);
}
void installEvents(VM &vm,V &exports) {
    V &proto=*vm.protos[int(Type::EventEmitter)];
    exports=vm.builtin(U"EventEmitter",[](VM &vm,V &,Slots,bool) {
        return emitter(vm);
    },1);
    field(exports,Extra)=fix(NativeConstructor);
    vm.define(exports,U"prototype",proto,Hidden|Permanent);
    vm.define(exports,U"EventEmitter",exports);
    vm.define(proto,U"constructor",exports,Hidden);
    vm.method(proto,U"on",addMethod<false,false>,2);
    vm.define(proto,U"addListener",vm.get(proto,U"on"),Hidden);
    vm.method(proto,U"once",addMethod<true,false>,2);
    vm.method(proto,U"prependListener",addMethod<false,true>,2);
    vm.method(proto,U"prependOnceListener",addMethod<true,true>,2);
    vm.method(proto,U"off",removeMethod,2);
    vm.define(proto,U"removeListener",vm.get(proto,U"off"),Hidden);
    vm.method(proto,U"removeAllListeners",[](VM &vm,V &self,Slots args,bool) {
        check(self);
        Roots r(vm.ctx);
        V &keys=r.keep(args.empty()?vm.keys(field(self,Storage),false,false,true):vm.arrayOf(args.first(1)));
        for(size_t i=0;i<length(keys);i++) {
            Key k=vm.keyOf(vm.indexGet(keys,i));
            vm.define(field(self,Storage),k,undef);
            changed(vm,self,k);
        }
        return self;
    },1);
    vm.method(proto,U"listenerCount",[](VM &vm,V &self,Slots args,bool) {
        Key k=vm.keyOf(at(args));
        V v=list(vm,self,k);
        if(v==undef) return fix(0);
        if(!callable(at(args,1))) return fix(size(v));
        size_t n=0;
        for(size_t i=0;i<size(v);i++) n+=target(field(v,i))==args[1];
        return fix(n);
    },1);
    vm.method(proto,U"emit",[](VM &vm,V &self,Slots args,bool) {
        Key k=vm.keyOf(at(args));
        return boolean(dispatch(vm,self,k,args.empty()?args:args.subspan(1)));
    },1);
}
}
