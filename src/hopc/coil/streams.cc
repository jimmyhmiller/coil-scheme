#include "node.hh"
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace js::node {
namespace {
// Reading and writing use the same FIFO layout. The count is in bytes,
// except for object-mode streams where each enqueue counts as one item.
enum { Chunks, Count, HighWater, Objects, Scheduled, Eof, Finished, Closed,
       Reading, Flowing, Readable, Wanted, File, ReadFields };
enum { Busy=Reading, NeedDrain, Pending, Completing, WriteFields };
V option(VM &vm,V options,Text name) {
    return jsObject(options)?vm.get(options,name):undef;
}
V stream(VM &vm,Kind kind,V options) {
    Roots r(vm.ctx);
    V &opts=r.keep(options);
    bool readable=kind==Kind::Readable;
    V proto=emitterProto(vm,U"stream",readable?U"Readable":U"Writable");
    V &out=r.keep(emitter(vm,kind,readable?int(ReadFields):int(WriteFields),proto));
    V queue=vm.array(0);
    setState(vm,out,Chunks,queue);
    state(out,Count)=fix(0);
    bool objects=truthy(option(vm,opts,U"objectMode"));
    state(out,Objects)=boolean(objects);
    V high=option(vm,opts,U"highWaterMark");
    if(high==undef) high=fix(objects?16:65536);
    if(!isFix(high)||integer(high)<0||integer(high)>UINT32_MAX)
        throw GuestError(ErrorKind::Range,"invalid highWaterMark");
    state(out,HighWater)=high;
    if(!readable) state(out,Pending)=fix(0);
    V handler=option(vm,opts,readable?U"read":U"write");
    if(callable(handler)) vm.define(out,readable?U"_read":U"_write",handler);
    return out;
}
V pump(VM &,V &,Slots,bool);
V flush(VM &,V &,Slots,bool);
void schedule(VM &vm,V obj) {
    if(state(obj,Scheduled)==yes||state(obj,Closed)==yes) return;
    state(obj,Scheduled)=yes;
    vm.queueTask(vm.capture(emitterIs(obj,Kind::Readable)?pump:flush,obj,0));
}
void close(VM &vm,V &obj) {
    if(state(obj,Closed)==yes) return;
    state(obj,Closed)=yes;
    if(emitterIs(obj,Kind::Readable)&&isFix(state(obj,File))) {
        vm.loop->remove(vm,integer(state(obj,File)));
        state(obj,File)=undef;
    }
    emit(vm,obj,U"close");
}
void fail(VM &vm,V &obj,V error) {
    Roots r(vm.ctx);
    V &reason=r.keep(error);
    emit(vm,obj,U"error",{&reason,1});
    close(vm,obj);
}
void normalize(VM &vm,V &chunk,V encoding) {
    if(isStr(chunk)) chunk=vm.makeBuffer(encode(text(chunk),node::encoding(encoding)));
    else if(isView(chunk)) {
        V proto=vm.get(*vm.bufferConstructor,U"prototype");
        if(!vm.inherits(chunk,proto)) {
            auto b=bytes(chunk);
            chunk=vm.makeBuffer({reinterpret_cast<char *>(b.data()),b.size()});
        }
    } else throw GuestError(ErrorKind::Type,"stream chunk must be a string or typed array");
}
V push(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Readable);
    if(state(self,Closed)==yes) return no;
    state(self,Reading)=no;
    if(at(args)==nil) {
        state(self,Eof)=yes;
        schedule(vm,self);
        return no;
    }
    if(state(self,Eof)==yes) throw GuestError(ErrorKind::Error,"push after EOF");
    Roots r(vm.ctx);
    V &chunk=r.keep(at(args));
    bool objects=state(self,Objects)==yes;
    if(!objects) normalize(vm,chunk,at(args,1));
    size_t n=objects?1:length(chunk);
    if(n) {
        enqueue(vm,state(self,Chunks),chunk);
        state(self,Count)+=fix(n);
        if(state(self,Flowing)==yes||state(self,Readable)==yes) schedule(vm,self);
    }
    return boolean(state(self,Count)<state(self,HighWater));
}
V first(V q) { return field(field(q,Storage),length(q)-queued(q)); }
V consume(VM &vm,V &self,size_t take) {
    Roots r(vm.ctx);
    V &q=r.keep(state(self,Chunks));
    state(self,Count)-=fix(take);
    if(state(self,Objects)==yes||take==length(first(q))) return dequeue(vm,q);
    // An explicit size may span several buffers or leave part of a
    // buffer queued. Never hold a span across a Scheme allocation.
    std::string result;
    result.reserve(take);
    while(take) {
        auto view=bytes(first(q));
        size_t n=std::min(take,view.size());
        result.append(reinterpret_cast<char *>(view.data()),n);
        if(n==view.size()) dequeue(vm,q);
        else {
            V tail=vm.makeBuffer({reinterpret_cast<char *>(view.data()+n),view.size()-n});
            vm.indexSet(q,length(q)-queued(q),tail);
        }
        take-=n;
    }
    return vm.makeBuffer(result);
}
void pull(VM &vm,V &self) {
    if(state(self,Reading)==yes||state(self,Eof)==yes||state(self,Closed)==yes) return;
    state(self,Reading)=yes;
    if(state(self,File)==nil) return;
    if(isFix(state(self,File))) {
        vm.loop->handles[integer(state(self,File))]->events=POLLIN;
    } else {
        Roots r(vm.ctx);
        V &size=r.keep(state(self,HighWater));
        V fn=vm.get(self,U"_read");
        if(!callable(fn)) throw GuestError(ErrorKind::Error,"read method is not implemented");
        vm.call(fn,self,{&size,1});
    }
}
V readChunk(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Readable);
    auto n=at(args)==undef?NAN:vm.numeric(args[0]);
    bool objects=state(self,Objects)==yes;
    size_t wanted=std::isnan(n)?0:size_t(std::clamp(integral(n),0.,double(UINT32_MAX)));
    if(wanted&&objects) wanted=1;
    if(!std::isnan(n)&&n<=0) {
        if(!state(self,Count)) pull(vm,self);
        return nil;
    }
    if(wanted>size_t(integer(state(self,HighWater)))) state(self,HighWater)=fix(wanted);
    if(state(self,Count)<fix(std::max<size_t>(wanted,1))) pull(vm,self);
    size_t available=integer(state(self,Count));
    if(!available||(wanted>available&&state(self,Eof)!=yes)) {
        state(self,Wanted)=yes;
        if(state(self,Eof)==yes) schedule(vm,self);
        return nil;
    }
    Roots r(vm.ctx);
    V &chunk=r.keep(consume(vm,self,objects?1:wanted?std::min(wanted,available):available));
    if(!state(self,Count)||state(self,Count)<state(self,HighWater)) schedule(vm,self);
    emit(vm,self,U"data",{&chunk,1});
    return chunk;
}
V pump(VM &vm,V &self,Slots,bool) {
    state(self,Scheduled)=no;
    if(state(self,Closed)==yes||state(self,Finished)==yes) return undef;
    if(state(self,Readable)==yes&&state(self,Wanted)!=no&&
       (state(self,Count)||state(self,Eof)==yes)) {
        state(self,Wanted)=no;
        emit(vm,self,U"readable");
    }
    while(state(self,Flowing)==yes&&state(self,Count)&&state(self,Closed)!=yes) {
        Roots r(vm.ctx);
        size_t take=state(self,Objects)==yes?1:length(first(state(self,Chunks)));
        V &chunk=r.keep(consume(vm,self,take));
        emit(vm,self,U"data",{&chunk,1});
    }
    if(!state(self,Count)&&state(self,Eof)==yes) {
        state(self,Finished)=yes;
        emit(vm,self,U"end");
        close(vm,self);
    } else if((state(self,Flowing)==yes||state(self,Readable)==yes)&&
              (!state(self,Count)||state(self,Count)<state(self,HighWater))) {
        pull(vm,self);
    }
    return undef;
}
void streamChanged(VM &vm,V &obj,Key event) {
    if(event==vm.key(U"readable")) {
        state(obj,Readable)=boolean(listeners(vm,obj,U"readable")!=0);
        state(obj,Wanted)=yes;
        if(state(obj,Readable)==yes) state(obj,Flowing)=no;
        schedule(vm,obj);
    } else if(event==vm.key(U"data")&&listeners(vm,obj,U"data")&&state(obj,Flowing)==undef) {
        state(obj,Flowing)=yes;
        schedule(vm,obj);
    }
}
struct FileReader final:Handle {
    explicit FileReader(int fd):Handle(fd) {}
    void ready(VM &vm,V &self,short) override {
        events=0;
        std::string data(std::clamp<int64_t>(integer(state(self,HighWater)),1,1<<20),'\0');
        ssize_t n;
        do { n=::read(fd,data.data(),data.size()); } while(n<0&&errno==EINTR);
        if(n<0) {
            if(errno==EAGAIN) { events=POLLIN; return; }
            fail(vm,self,vm.error(GuestError(ErrorKind::Error,std::strerror(errno))));
            return;
        }
        Roots r(vm.ctx);
        V &chunk=r.keep(n?vm.makeBuffer({data.data(),size_t(n)}):nil);
        push(vm,self,{&chunk,1},false);
    }
};
V openStream(VM &vm,V &self,Slots,bool) {
    auto p=path(vm.get(self,U"path"));
    int fd=::open(p.c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK);
    if(fd<0) {
        fail(vm,self,vm.error(GuestError(ErrorKind::Error,p+": "+std::strerror(errno))));
        return undef;
    }
    size_t id=vm.loop->add(vm,self,std::make_shared<FileReader>(fd));
    state(self,File)=fix(id);
    Roots r(vm.ctx);
    V &file=r.keep(fix(fd));
    emit(vm,self,U"open",{&file,1});
    emit(vm,self,U"ready");
    if(state(self,Reading)==yes||state(self,Flowing)==yes||state(self,Readable)==yes) {
        state(self,Reading)=no;
        pull(vm,self);
    }
    return undef;
}

enum { Value, Encoding, Callback, Size, Owner, Error, WriteRecord };
void startWrite(VM &,V &);
V afterWrite(VM &vm,V &record,Slots,bool) {
    Roots r(vm.ctx);
    V &self=r.keep(field(record,Owner));
    state(self,Pending)-=fix(1);
    if(!state(self,Count)&&state(self,NeedDrain)==yes&&state(self,Eof)!=yes) {
        state(self,NeedDrain)=no;
        emit(vm,self,U"drain");
    }
    V &error=r.keep(field(record,Error));
    V cb=field(record,Callback);
    if(callable(cb)) vm.call(cb,undef,nullish(error)?Slots{}:Slots{&error,1});
    if(!nullish(error)) fail(vm,self,error);
    else if(state(self,Eof)==yes&&!state(self,Pending)) schedule(vm,self);
    return undef;
}
V written(VM &vm,V &record,Slots args,bool) {
    Roots r(vm.ctx);
    V &self=r.keep(field(record,Owner));
    if(state(self,Busy)!=record) throw GuestError(ErrorKind::Error,"write callback called more than once");
    state(self,Busy)=undef;
    state(self,Count)-=field(record,Size);
    vm.ctx->write(record,field(record,Error),at(args));
    // Never invoke the user's completion callback inside a synchronous
    // write. A slow writer instead releases the queued chunks here.
    if(state(self,Completing)==yes) vm.queueTask(vm.capture(afterWrite,record,0));
    else afterWrite(vm,record,{},false);
    if(state(self,Completing)!=yes&&nullish(at(args))) startWrite(vm,self);
    return undef;
}
void startWrite(VM &vm,V &self) {
    if(state(self,Busy)!=undef||state(self,Closed)==yes||state(self,Completing)==yes) return;
    while(queued(state(self,Chunks))) {
        Roots r(vm.ctx);
        V &record=r.keep(dequeue(vm,state(self,Chunks)));
        setState(vm,self,Busy,record);
        Slots args=r.slots(3);
        args[0]=field(record,Value);
        args[1]=field(record,Encoding);
        args[2]=vm.capture(written,record,1);
        V fn=vm.get(self,U"_write");
        if(!callable(fn)) throw GuestError(ErrorKind::Error,"write method is not implemented");
        state(self,Completing)=yes;
        vm.call(fn,self,args);
        state(self,Completing)=no;
        if(state(self,Busy)!=undef||!nullish(field(record,Error))) return;
    }
}
V writeChunk(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Writable);
    if(state(self,Eof)==yes) throw GuestError(ErrorKind::Error,"write after end");
    if(at(args)==nil) throw GuestError(ErrorKind::Type,"cannot write null");
    Roots r(vm.ctx);
    V &chunk=r.keep(at(args));
    V &enc=r.keep(isStr(at(args,1))?args[1]:undef);
    bool objects=state(self,Objects)==yes;
    if(!objects) normalize(vm,chunk,enc);
    V &record=r.keep(vm.ctx->vector(WriteRecord));
    V encoding=objects?(enc==undef?vm.ascii("utf8"):enc):vm.ascii("buffer");
    vm.ctx->write(record,field(record,Encoding),encoding);
    vm.ctx->write(record,field(record,Value),chunk);
    V cb=callable(at(args,1))?args[1]:at(args,2);
    vm.ctx->write(record,field(record,Callback),cb);
    vm.ctx->write(record,field(record,Owner),self);
    field(record,Size)=fix(objects?1:length(chunk));
    state(self,Pending)+=fix(1);
    state(self,Count)+=field(record,Size);
    enqueue(vm,state(self,Chunks),record);
    startWrite(vm,self);
    bool room=!state(self,Count)||state(self,Count)<state(self,HighWater);
    if(!room) state(self,NeedDrain)=yes;
    return boolean(room);
}
V flush(VM &vm,V &self,Slots,bool) {
    state(self,Scheduled)=no;
    if(!state(self,Pending)&&state(self,Eof)==yes&&state(self,Finished)!=yes&&state(self,Closed)!=yes) {
        state(self,Finished)=yes;
        emit(vm,self,U"finish");
        close(vm,self);
    }
    return undef;
}
V endWrite(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Writable);
    if(!nullish(at(args))&&!callable(args[0])) {
        size_t count=isStr(at(args,1))?2:1;
        writeChunk(vm,self,args.first(count),false);
    }
    state(self,Eof)=yes;
    if(!args.empty()&&callable(args.back())) {
        if(state(self,Finished)==yes) vm.queueTask(args.back());
        else listen(vm,self,U"finish",args.back(),true);
    }
    schedule(vm,self);
    return self;
}
V resume(VM &vm,V &self,Slots,bool) {
    checkKind(self,Kind::Readable);
    state(self,Flowing)=yes;
    schedule(vm,self);
    return self;
}
V pipeWrite(VM &vm,V &link,Slots args,bool) {
    Roots r(vm.ctx);
    V &out=r.keep(field(link,1)), &input=r.keep(field(link,0));
    V write=vm.get(out,U"write");
    if(vm.call(write,out,args)==no) {
        state(input,Flowing)=no;
        V ready=vm.capture(resume,input,0);
        listen(vm,out,U"drain",ready,true);
    }
    return undef;
}
V pipeEnd(VM &vm,V &out,Slots,bool) {
    V fn=vm.get(out,U"end");
    return vm.call(fn,out,{});
}
V pipe(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Readable);
    if(!hasType(at(args),Type::EventEmitter)) throw GuestError(ErrorKind::Type,"expected a destination stream");
    V &out=args[0];
    Roots r(vm.ctx);
    V &link=r.keep(vm.ctx->vector(2));
    field(link,0)=self;
    field(link,1)=out;
    listen(vm,self,U"data",vm.capture(pipeWrite,link,1));
    if(option(vm,at(args,1),U"end")!=no) listen(vm,self,U"end",vm.capture(pipeEnd,out,0),true);
    emit(vm,out,U"pipe",{&self,1});
    resume(vm,self,{},false);
    return out;
}
template<int index,bool flag=false> V streamField(VM &,V &self,Slots,bool) {
    if(!emitterIs(self,Kind::Readable)&&!emitterIs(self,Kind::Writable))
        throw GuestError(ErrorKind::Type,"incompatible stream receiver");
    return flag?boolean(state(self,index)==yes):state(self,index);
}
void getter(VM &vm,V &proto,Text name,Native func) {
    V fn=vm.builtin(name,func);
    vm.accessor(proto,vm.key(name),fn,undef,Hidden);
}
}
V createReadStream(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &obj=r.keep(stream(vm,Kind::Readable,at(args,1)));
    vm.define(obj,U"path",at(args));
    state(obj,File)=nil;
    vm.queueTask(vm.capture(openStream,obj,0));
    return obj;
}
void installStreams(VM &vm,V &exports) {
    vm.loop->change[int(Kind::Readable)]=streamChanged;
    Roots r(vm.ctx);
    V &in=r.keep(emitterClass(vm,exports,U"Readable",[](VM &vm,V &,Slots args,bool) {
        return stream(vm,Kind::Readable,at(args));
    }));
    V &out=r.keep(emitterClass(vm,exports,U"Writable",[](VM &vm,V &,Slots args,bool) {
        return stream(vm,Kind::Writable,at(args));
    }));
    vm.method(in,U"push",push,2);
    vm.method(in,U"read",readChunk,1);
    vm.method(in,U"pipe",pipe,2);
    vm.method(in,U"pause",[](VM &,V &self,Slots,bool) {
        checkKind(self,Kind::Readable);
        state(self,Flowing)=no;
        return self;
    });
    vm.method(in,U"resume",resume);
    vm.method(in,U"isPaused",[](VM &,V &self,Slots,bool) {
        checkKind(self,Kind::Readable);
        return boolean(state(self,Flowing)==no);
    });
    getter(vm,in,U"readableLength",streamField<Count>);
    getter(vm,in,U"readableObjectMode",streamField<Objects>);
    getter(vm,in,U"readableHighWaterMark",streamField<HighWater>);
    getter(vm,in,U"readableEnded",streamField<Finished,true>);
    vm.method(out,U"write",writeChunk,3);
    vm.method(out,U"end",endWrite,3);
    getter(vm,out,U"writableLength",streamField<Count>);
    getter(vm,out,U"writableObjectMode",streamField<Objects>);
    getter(vm,out,U"writableHighWaterMark",streamField<HighWater>);
    getter(vm,out,U"writableNeedDrain",streamField<NeedDrain,true>);
    getter(vm,out,U"writableEnded",streamField<Eof,true>);
    getter(vm,out,U"writableFinished",streamField<Finished,true>);
}
}
