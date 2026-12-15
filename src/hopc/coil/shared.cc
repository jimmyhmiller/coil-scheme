#include "node.hh"
#include <atomic>
#include <mutex>
#include <bitset>
#include <cerrno>
#include <chrono>
#include <thread>
#include <filesystem>
#include <fcntl.h>
#include <os/os_sync_wait_on_address.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/event.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

namespace js::node {
namespace {
// A wait is tied to a byte offset in the shared data block. A separate
// notification word avoids both false wakeups on an ordinary store and
// the lost wakeup between checking the value and blocking in the kernel.
struct Waiter {
    uint64_t ticket;
    uint32_t offset,ready;
    pid_t pid;
    bool asynchronous;
    double deadline;
};
struct alignas(64) WaitList {
    uint64_t serial;
    uint64_t byteLength;
    bool growable;
    bool linear;
    uint8_t pulse;
    Waiter slots[256];
};
[[noreturn]] void systemError(const char *what,int err=errno) {
    throw GuestError(ErrorKind::Error,std::string(what)+": "+std::strerror(err));
}
// POSIX record locks are per process. Serialize same-process agents
// as well, including those using different mappings of the same block.
std::mutex waiterMutex;
struct Lock {
    std::unique_lock<std::mutex> guard{waiterMutex};
    int fd;
    struct flock lock{};
    explicit Lock(int file):fd(file) {
        if(fd<0) return; // The block has a single owner until first export.
        lock.l_type=F_WRLCK;
        lock.l_whence=SEEK_SET;
        lock.l_len=1;
        while(fcntl(fd,F_SETLKW,&lock)<0)
            if(errno!=EINTR) systemError("locking SharedArrayBuffer");
    }
    ~Lock() {
        if(fd<0) return;
        lock.l_type=F_UNLCK;
        while(fcntl(fd,F_SETLK,&lock)<0&&errno==EINTR) {}
    }
};
int createFile(size_t n) {
    auto path=(std::filesystem::temp_directory_path()/"coil-shared.XXXXXX").string();
    int fd=mkstemp(path.data());
    if(fd<0) systemError("creating SharedArrayBuffer");
    if(unlink(path.c_str())<0||ftruncate(fd,sizeof(WaitList)+n)<0) {
        int e=errno;
        close(fd);
        systemError("sizing SharedArrayBuffer",e);
    }
    return fd;
}
}
struct Mapping {
    int fd;
    WaitList *wait=nullptr;
    size_t size=0;
    dev_t device{};
    ino_t inode{};
    explicit Mapping(int file):fd(file) {}
    std::shared_ptr<BufferAudit> audit;
    std::bitset<std::extent_v<decltype(WaitList::slots)>> pending;
    ~Mapping() {
        // Worker teardown can discard outstanding waitAsync promises.
        if(pending.any()) {
            Lock lock(fd);
            for(size_t i=0;i<pending.size();++i)
                if(pending.test(i)) wait->slots[i].ticket=0;
        }
        if(audit) audit->remove(wait,size);
        if(wait) munmap(wait,size);
        if(fd>=0) close(fd);
    }
    // Most small blocks never leave this VM. Until another agent can
    // observe one, the wait list and bytes may remain anonymous. Keep
    // their addresses stable for every view and growable length cell.
    void publish() {
        if(fd>=0) return;
        Mapping file(createFile(size-sizeof(WaitList)));
        struct stat st{};
        if(fcntl(file.fd,F_SETFD,FD_CLOEXEC)<0 || fstat(file.fd,&st)<0)
            systemError("preparing shared memory");
        size_t pos=0;
        while(pos<size) {
            ssize_t n=pwrite(file.fd,reinterpret_cast<char*>(wait)+pos,size-pos,pos);
            if(n<0&&errno==EINTR) continue;
            if(n<=0) systemError("publishing shared memory",n<0?errno:EIO);
            pos+=n;
        }
        if(mmap(wait,size,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_FIXED,file.fd,0)==MAP_FAILED)
            systemError("remapping shared memory");
        fd=std::exchange(file.fd,-1);
        device=st.st_dev;
        inode=st.st_ino;
    }
};
static SharedMapping mapStorage(int fd,size_t n) {
    auto mapping=std::make_shared<Mapping>(fd);
    struct stat stat{};
    if(fd>=0 && (fcntl(fd,F_SETFD,FD_CLOEXEC)<0||fstat(fd,&stat)<0)) systemError("mapping SharedArrayBuffer");
    constexpr uint64_t max=uint64_t(1)<<32;
    if(n>max || (fd>=0 && (uint64_t(stat.st_size)<sizeof(WaitList)+n ||
                            uint64_t(stat.st_size)>sizeof(WaitList)+max)))
        throw GuestError(ErrorKind::Range,"invalid shared memory length");
    size_t bytes=fd<0 ? n+sizeof(WaitList) : size_t(stat.st_size);
    int flags=fd<0 ? MAP_ANON|MAP_PRIVATE : MAP_SHARED;
    void *ptr=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,flags,fd,0);
    if(ptr==MAP_FAILED) systemError("mapping SharedArrayBuffer");
    mapping->wait=static_cast<WaitList *>(ptr);
    mapping->size=bytes;
    mapping->device=stat.st_dev;
    mapping->inode=stat.st_ino;
    if(mapping->wait->linear) {
        auto length=std::atomic_ref(mapping->wait->byteLength).load();
        if(mapping->wait->growable || length>bytes-sizeof(WaitList) || n>length)
            throw GuestError(ErrorKind::Range,"invalid linear memory view");
    } else if(bytes!=sizeof(WaitList)+n)
        throw GuestError(ErrorKind::Range,"invalid shared memory length");
    return mapping;
}
static V wrapBlock(VM& vm,SharedMapping mapping,size_t n) {
    if(vm.agent.bufferAudit && !mapping->audit) {
        vm.agent.bufferAudit->add(mapping->wait,mapping->size);
        mapping->audit=vm.agent.bufferAudit;
    }
    Roots r(vm.ctx);
    V &buffer=r.keep(vm.object(Type::SharedArrayBuffer));
    auto &loop=*vm.loop;
    if(!loop.mappingKeys) {
        loop.mappingKeys=scheme_root(vm.ctx);
        vm.ctx->write(V(loop.mappingKeys),*loop.mappingKeys,vm.array(0));
    }
    V &keys=*loop.mappingKeys;
    // The weak keys track the wrappers without keeping their views or
    // data alive. Recycle mappings at allocation time, outside the GC.
    size_t id=loop.mappings.size();
    for(size_t i=0;i<loop.mappings.size();i++) {
        if(loop.mappings[i]&&scheme_weak_key(vm.indexGet(keys,i))==undef)
            loop.mappings[i].reset();
        if(!loop.mappings[i]) id=i;
    }
    if(id==loop.mappings.size()) loop.mappings.emplace_back();
    V weak=scheme_ephemeron(vm.ctx,buffer,undef);
    vm.indexSet(keys,id,weak);
    // Aligned addresses are immediate words to the moving collector.
    field(buffer,Storage)=V(mapping->wait+1);
    field(buffer,Length)=fix(n);
    if(mapping->wait->growable)
        field(buffer,Payload)=V(&mapping->wait->byteLength);
    field(buffer,Extra)=fix(id);
    loop.mappings[id]=std::move(mapping);
    return buffer;
}
V mapShared(VM &vm,int fd,size_t n) {
    if(fd<0) throw GuestError(ErrorKind::Range,"invalid shared memory descriptor");
    return wrapBlock(vm,mapStorage(fd,n),n);
}
static V newBlock(VM& vm,size_t capacity,V initial) {
    // Map large buffers directly so exporting a sparse block never
    // requires touching every page of its reserved capacity.
    int fd=capacity<=65536 ? -1 : createFile(capacity);
    auto mapping=mapStorage(fd,capacity);
    if(isFix(initial)) {
        mapping->wait->growable=true;
        mapping->wait->byteLength=integer(initial);
    }
    return wrapBlock(vm,std::move(mapping),capacity);
}
SharedMapping linearMemory(size_t initial,size_t capacity) {
    if(initial>capacity || capacity>(uint64_t(1)<<32))
        throw GuestError(ErrorKind::Range,"invalid linear memory limits");
    auto mapping=mapStorage(createFile(capacity),capacity);
    mapping->wait->linear=true;
    mapping->wait->byteLength=initial;
    return mapping;
}
SharedMapping linearMemoryOf(VM &vm,V buffer) {
    if(!hasType(buffer,Type::SharedArrayBuffer)) return {};
    auto mapping=vm.loop->mappings.at(integer(field(buffer,Extra)));
    return mapping->wait->linear ? mapping : SharedMapping{};
}
V linearView(VM &vm,const SharedMapping& m) {
    return wrapBlock(vm,m,linearLength(*m));
}
uint8_t* linearData(Mapping& m) {
    return reinterpret_cast<uint8_t*>(m.wait+1);
}
size_t linearLength(Mapping& m) {
    return std::atomic_ref(m.wait->byteLength).load();
}
size_t linearCapacity(Mapping& m) {
    return m.size-sizeof(WaitList);
}
int64_t linearGrow(Mapping& m,size_t bytes) {
    // The mapping is zero-filled to capacity. Atomically publish the
    // new extent and return the size immediately preceding this grow.
    std::atomic_ref length(m.wait->byteLength);
    auto current=length.load();
    do {
        if(bytes>linearCapacity(m)-current) return -1;
    } while(!length.compare_exchange_weak(current,current+bytes));
    return int64_t(current);
}
static Mapping &mappingOf(VM &vm,V buffer) {
    return *vm.loop->mappings[integer(field(buffer,Extra))];
}
int shareDescriptor(VM &vm,V buffer) {
    auto& mapping=mappingOf(vm,buffer);
    mapping.publish();
    int fd=fcntl(mapping.fd,F_DUPFD_CLOEXEC,0);
    if(fd<0) systemError("sharing buffer");
    return fd;
}
// Atomics.waitAsync uses the same ordered wait list as Atomics.wait.
// Register before returning to JS so an immediate notify sees the waiter.
int enqueueSharedWait(VM& vm,V buffer,uint32_t offset,bool wide,uint64_t expected,double timeout) {
    if(!hasType(buffer,Type::SharedArrayBuffer) || offset%(wide?8:4) ||
       uint64_t(offset)+(wide?8:4)>bufferByteLength(buffer))
        throw GuestError(ErrorKind::Range,"invalid shared buffer offset");
    auto& m=mappingOf(vm,buffer);
    Lock lock(m.fd);
    auto* ptr=reinterpret_cast<uint8_t*>(m.wait+1)+offset;
    auto value=wide?std::atomic_ref(*reinterpret_cast<uint64_t*>(ptr)).load():
                    std::atomic_ref(*reinterpret_cast<uint32_t*>(ptr)).load();
    if(value!=expected) return -1;
    if(timeout<=0) return -2;
    const double deadline=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now().time_since_epoch()).count()+timeout;
    for(auto& w:m.wait->slots) {
        if(w.ticket && !(kill(w.pid,0)<0 && errno==ESRCH)) continue;
        w={++m.wait->serial,offset,0,getpid(),true,deadline};
        auto slot=&w-m.wait->slots;
        m.pending.set(slot);
        return int(slot);
    }
    throw GuestError(ErrorKind::Range,"too many waiters on one SharedArrayBuffer");
}
int checkSharedWait(VM& vm,V buffer,uint32_t slot,bool cancel) {
    auto& m=mappingOf(vm,buffer);
    Lock lock(m.fd);
    if(slot>=std::size(m.wait->slots)) throw GuestError(ErrorKind::Range,"invalid waiter");
    auto& w=m.wait->slots[slot];
    if(!w.ticket || !w.asynchronous || w.pid!=getpid()) throw GuestError(ErrorKind::Type,"inactive waiter");
    if(!w.ready && (cancel || std::chrono::duration<double,std::milli>(
          std::chrono::steady_clock::now().time_since_epoch()).count()>=w.deadline)) std::atomic_ref(w.ready).store(2);
    if(w.ready) { w.ticket=0; m.pending.reset(slot); }
    return w.ready;
}
namespace {
void validate(V v,bool wait=false) {
    if(isView(v)) checkedViewLength(v);
    if(isView(v)) switch(element(v)) {
    case Element::Int32: case Element::BigInt64: return;
    case Element::Int8: case Element::Uint8: case Element::Int16:
    case Element::Uint16: case Element::Uint32: case Element::BigUint64:
        if(!wait) return;
        break;
    default: break;
    }
    throw GuestError(ErrorKind::Type,"invalid array type for Atomics");
}
size_t position(VM &vm,V &view,V value) {
    size_t size=checkedViewLength(view);
    size_t i=bufferIndex(vm,value);
    if(i>=size) throw GuestError(ErrorKind::Range,"Atomics index out of bounds");
    return i;
}
uint8_t *start(V v) {
    return storageBytes(field(v,Storage))+integer(field(v,Payload));
}
enum class Operation { Load, Store, Add, Sub, And, Or, Xor, Exchange, Compare };
template<Operation op,class T> V perform(VM &vm,V &view,size_t i,Slots args) {
    Roots r(vm.ctx);
    V &input=r.keep(undef);
    auto convert=[&](V value) -> T {
        if constexpr(sizeof(T)==8) {
            input=vm.toBigInt(value,false);
            return T(bigBits(vm,input));
        } else {
            if(isFix(value)) {
                input=value;
                return T(integer(value));
            }
            double n=integral(vm.numeric(value));
            input=vm.ctx->number(n==0?0:n);
            return T(int32(n));
        }
    };
    T a=0,b=0;
    if constexpr(op!=Operation::Load) a=convert(at(args,2));
    if constexpr(op==Operation::Compare) b=convert(at(args,3));
    // Index and operand coercions may have resized or detached the buffer.
    if(i>=checkedViewLength(view)) throw GuestError(ErrorKind::Type,"invalidated atomic index");
    static_assert(std::atomic_ref<T>::is_always_lock_free);
    std::atomic_ref<T> cell(reinterpret_cast<T *>(start(view))[i]);
    T value;
    if constexpr(op==Operation::Load) value=cell.load();
    if constexpr(op==Operation::Store) { cell.store(a); return input; }
    if constexpr(op==Operation::Add) value=cell.fetch_add(a);
    if constexpr(op==Operation::Sub) value=cell.fetch_sub(a);
    if constexpr(op==Operation::And) value=cell.fetch_and(a);
    if constexpr(op==Operation::Or) value=cell.fetch_or(a);
    if constexpr(op==Operation::Xor) value=cell.fetch_xor(a);
    if constexpr(op==Operation::Exchange) value=cell.exchange(a);
    if constexpr(op==Operation::Compare) {
        cell.compare_exchange_strong(a,b);
        value=a;
    }
    if constexpr(sizeof(T)==8) return readBig(vm,value,std::is_signed_v<T>);
    return fix(value);
}
template<Operation op> V atomic(VM &vm,V &,Slots args,bool) {
    validate(at(args));
    if constexpr(op!=Operation::Load) requireWritableView(args[0]);
    V &v=args[0];
    size_t i=position(vm,v,at(args,1));
    switch(element(v)) {
    case Element::Int8: return perform<op,int8_t>(vm,v,i,args);
    case Element::Uint8: return perform<op,uint8_t>(vm,v,i,args);
    case Element::Int16: return perform<op,int16_t>(vm,v,i,args);
    case Element::Uint16: return perform<op,uint16_t>(vm,v,i,args);
    case Element::Int32: return perform<op,int32_t>(vm,v,i,args);
    case Element::Uint32: return perform<op,uint32_t>(vm,v,i,args);
    case Element::BigInt64: return perform<op,int64_t>(vm,v,i,args);
    case Element::BigUint64: return perform<op,uint64_t>(vm,v,i,args);
    default: throw std::logic_error("invalid atomic element");
    }
}
enum class Result { Changed, TimedOut, Woken };
Result waitFor(Context *ctx,Mapping &m,uint32_t offset,bool big,uint64_t expected,double millis) {
    using namespace std::chrono;
    Waiter *w=nullptr;
    {
        Lock lock(m.fd);
        auto ptr=reinterpret_cast<uint8_t *>(m.wait+1)+offset;
        uint64_t current=big?std::atomic_ref(*reinterpret_cast<uint64_t *>(ptr)).load():
                             std::atomic_ref(*reinterpret_cast<uint32_t *>(ptr)).load();
        if(current!=expected) return Result::Changed;
        if(millis<=0) return Result::TimedOut;
        for(auto &slot:m.wait->slots) {
            if(!slot.ticket||(kill(slot.pid,0)<0&&errno==ESRCH)) {
                w=&slot;
                break;
            }
        }
        if(!w) throw GuestError(ErrorKind::Range,"too many waiters on one SharedArrayBuffer");
        w->asynchronous=false;
        w->offset=offset;
        w->pid=getpid();
        w->ready=0;
        w->ticket=++m.wait->serial;
    }
    auto begin=steady_clock::now();
    int error=0;
    while(!std::atomic_ref(w->ready).load()) {
        int result;
        if(ctx->interrupted()) break;
        if(!workerBoundary&&!std::isfinite(millis)) {
            result=os_sync_wait_on_address(&w->ready,0,4,OS_SYNC_WAIT_ON_ADDRESS_SHARED);
        } else {
            // Bound the time to observe worker termination even for
            // infinite waits. A slice timeout is invisible to the guest.
            double left=std::isfinite(millis)?millis-duration<double,std::milli>(steady_clock::now()-begin).count():INFINITY;
            if(workerBoundary) left=std::min(left,10.);
            if(left<=0) break;
            auto timeout=uint64_t(std::clamp(left*1e6,1.,double(INT64_MAX)));
            result=os_sync_wait_on_address_with_timeout(&w->ready,0,4,OS_SYNC_WAIT_ON_ADDRESS_SHARED,
                                                        OS_CLOCK_MACH_ABSOLUTE_TIME,timeout);
        }
        if(result>=0||errno==EINTR||(workerBoundary&&errno==ETIMEDOUT)) continue;
        if(errno!=ETIMEDOUT) error=errno;
        break;
    }
    Lock lock(m.fd);
    w->ticket=0;
    if(ctx->interrupted()) throw WorkerExit{1};
    if(error) systemError("waiting on SharedArrayBuffer",error);
    return w->ready?Result::Woken:Result::TimedOut;
}
// A waitAsync registration participates in the same ordered waiter list
// as wait(). The vnode write only wakes the event loop. The waiter ticket
// under the mapping lock decides whether the result was a timeout or notify.
struct AsyncWait final:Handle {
    VM *realm;
    SharedMapping mapping;
    int slot;
    double deadline;
    static double now() {
        using namespace std::chrono;
        return duration<double,std::milli>(steady_clock::now().time_since_epoch()).count();
    }
    void watch(int64_t ident,int16_t filter,uint32_t flags,int64_t data,uint16_t options) {
        struct kevent change;
        EV_SET(&change,ident,filter,EV_ADD|options,flags,data,nullptr);
        while(kevent(fd,&change,1,nullptr,0,nullptr)<0)
            if(errno!=EINTR) systemError("watching shared wait");
    }
    void timer() {
        if(!std::isfinite(deadline)) return;
        auto ns=int64_t(std::clamp((deadline-now())*1e6,1.,86400e9));
        watch(1,EVFILT_TIMER,NOTE_NSECONDS,ns,EV_ONESHOT);
    }
    AsyncWait(VM &vm,V buffer,int id)
        :Handle(kqueue()),realm(&vm),mapping(vm.loop->mappings.at(integer(field(buffer,Extra)))),
         slot(id),deadline(mapping->wait->slots[id].deadline) {
        if(fd<0||fcntl(fd,F_SETFD,FD_CLOEXEC)<0) systemError("creating async wait queue");
        mapping->publish();
        watch(mapping->fd,EVFILT_VNODE,NOTE_WRITE,0,EV_CLEAR);
        timer();
        events=POLLIN;
        // An idle Node program may exit with unresolved promises. Test
        // agents run until their waits are settled or the host stops them.
        referenced=vm.loop->testAgent || (vm.loop->agents && std::isfinite(deadline));
    }
    bool buffered() const override {
        return std::atomic_ref(mapping->wait->slots[slot].ready).load() || now()>=deadline;
    }
    bool keepsAlive() const override { return referenced||buffered(); }
    void ready(VM &,V &owner,short) override {
        struct kevent changes[2];
        timespec zero{};
        int count;
        do { count=kevent(fd,nullptr,0,changes,2,&zero); } while(count<0&&errno==EINTR);
        if(count<0) systemError("checking shared wait");
        auto &vm=*realm;
        int outcome=checkSharedWait(vm,field(owner,0),slot,false);
        if(!outcome) {
            for(int i=0;i<count;++i) if(changes[i].filter==EVFILT_TIMER) timer();
            return;
        }
        events=0;
        vm.loop->remove(vm,id);
        V value=vm.ascii(outcome==1?"ok":"timed-out");
        vm.fulfill(field(owner,1),value);
    }
};
V asyncResult(VM &vm,V buffer,uint32_t offset,bool big,uint64_t expected,double millis) {
    Roots roots(vm.ctx);
    V &source=roots.keep(buffer);
    V &obj=roots.keep(vm.object()), &value=roots.keep(undef);
    int ticket=enqueueSharedWait(vm,source,offset,big,expected,millis);
    if(ticket<0) value=vm.ascii(ticket==-1?"not-equal":"timed-out");
    else {
        try {
            auto watcher=std::make_shared<AsyncWait>(vm,source,ticket);
            value=vm.pendingPromise();
            V owner=vm.ctx->vector(2);
            field(owner,0)=source;
            field(owner,1)=value;
            vm.loop->add(vm,owner,std::move(watcher));
        } catch(...) {
            checkSharedWait(vm,source,ticket,true);
            throw;
        }
    }
    vm.define(obj,U"async",boolean(ticket>=0));
    vm.define(obj,U"value",value);
    return obj;
}
template<bool async>
V wait(VM &vm,V &,Slots args,bool) {
    validate(at(args),true);
    V &v=args[0];
    if(!hasType(field(v,Storage),Type::SharedArrayBuffer))
        throw GuestError(ErrorKind::Type,"Atomics.wait requires shared storage");
    size_t i=position(vm,v,at(args,1));
    bool big=element(v)==Element::BigInt64;
    uint64_t expected=big?bigBits(vm,at(args,2)):uint32_t(int32(vm.numeric(at(args,2))));
    double millis=vm.numeric(at(args,3));
    uint32_t offset=integer(field(v,Payload))+i*(big?8:4);
    if(std::isnan(millis)) millis=INFINITY;
    if constexpr(async) return asyncResult(vm,field(v,Storage),offset,big,expected,millis);
    if(!vm.loop->canBlock) throw GuestError(ErrorKind::Type,"this agent cannot suspend");
    auto outcome=waitFor(vm.ctx,mappingOf(vm,field(v,Storage)),offset,big,expected,millis);
    return vm.ascii(outcome==Result::Woken?"ok":outcome==Result::Changed?"not-equal":"timed-out");
}
int notifyAt(Mapping&,uint32_t,double);
V notify(VM &vm,V &,Slots args,bool) {
    validate(at(args),true);
    V &v=args[0];
    size_t i=position(vm,v,at(args,1));
    double count=at(args,2)==undef?INFINITY:integral(vm.numeric(args[2]));
    if(!hasType(field(v,Storage),Type::SharedArrayBuffer)||count<=0) return fix(0);
    uint32_t offset=integer(field(v,Payload))+i*(element(v)==Element::Int32?4:8);
    return fix(notifyAt(mappingOf(vm,field(v,Storage)),offset,count));
}
int notifyAt(Mapping& m,uint32_t offset,double count) {
    Lock lock(m.fd);
    int n=0;
    while(n<count) {
        Waiter *head=nullptr;
        for(auto &slot:m.wait->slots)
            if(slot.ticket&&slot.offset==offset&&!slot.ready&&(!head||slot.ticket<head->ticket)) head=&slot;
        if(!head) break;
        if(kill(head->pid,0)<0&&errno==ESRCH) {
            head->ticket=0;
            continue;
        }
        if(head->asynchronous && std::chrono::duration<double,std::milli>(
              std::chrono::steady_clock::now().time_since_epoch()).count()>=head->deadline) {
            // Don't reuse the slot: the timed-out promise still owns it.
            std::atomic_ref(head->ready).store(2);
            continue;
        }
        std::atomic_ref(head->ready).store(1);
        if(head->asynchronous) {
            const uint8_t pulse=1;
            while(pwrite(m.fd,&pulse,1,offsetof(WaitList,pulse))<0)
                if(errno!=EINTR) systemError("notifying async SharedArrayBuffer");
        } else if(os_sync_wake_by_address_any(&head->ready,4,OS_SYNC_WAKE_BY_ADDRESS_SHARED)<0&&errno!=ENOENT)
            systemError("notifying SharedArrayBuffer");
        ++n;
    }
    return n;
}
V shared(VM &vm,V &target,Slots args,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"SharedArrayBuffer requires new");
    auto [n,max]=bufferLimits(vm,args);
    Roots r(vm.ctx);
    V &proto=r.keep(vm.constructorPrototype(target,Type::SharedArrayBuffer));
    size_t capacity=max==nil?n:size_t(integer(max));
    if(capacity>UINT32_MAX) throw GuestError(ErrorKind::Range,"invalid shared memory length");
    V result=newBlock(vm,capacity,max==nil?nil:fix(n));
    if(jsObject(proto)) vm.ctx->write(result,field(result,Proto),proto);
    return result;
}
V grow(VM &vm,V &self,Slots args,bool) {
    if(!growable(self)) throw GuestError(ErrorKind::Type,"growable SharedArrayBuffer expected");
    size_t requested=bufferIndex(vm,at(args));
    if(requested>rawLength(self)) throw GuestError(ErrorKind::Range,"size exceeds maximum");
    auto length=sharedLength(self);
    uint64_t current=length.load();
    // A racing grow can invalidate the lower bound. Recheck after
    // every failed exchange and never publish a shorter length.
    do {
        if(requested<current) throw GuestError(ErrorKind::Range,"cannot shrink a shared buffer");
        if(requested==current) return undef;
    } while(!length.compare_exchange_weak(current,requested));
    return undef;
}
V slice(VM &vm,V &self,Slots args,bool) {
    if(!hasType(self,Type::SharedArrayBuffer))
        throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer");
    size_t n=length(self);
    auto limit=[&](V v,size_t fallback) {
        if(v==undef) return fallback;
        double i=integral(vm.numeric(v));
        return size_t(std::clamp(i<0?i+n:i,0.,double(n)));
    };
    size_t first=limit(at(args),0);
    size_t last=limit(at(args,1),n);
    size_t count=std::max(last,first)-first;
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.get(self,U"constructor"));
    if(ctor!=undef) {
        if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer constructor");
        ctor=vm.read(ctor,vm.speciesKey);
    }
    V bytes=fix(count);
    V out=nullish(ctor)?newBlock(vm,count,nil):vm.call(ctor,undef,{&bytes,1},ctor);
    if(!hasType(out,Type::SharedArrayBuffer)||length(out)<count||out==self)
        throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer species");
    auto &src=mappingOf(vm,self), &dst=mappingOf(vm,out);
    if(src.fd>=0 && dst.fd>=0 && src.device==dst.device && src.inode==dst.inode)
        throw GuestError(ErrorKind::Type,"shared buffer species returned the same data block");
    std::memcpy(storageBytes(out),storageBytes(self)+first,count);
    return out;
}
}
uint32_t linearWait(Context* ctx,Mapping& m,uint32_t offset,bool wide,uint64_t expected,int64_t timeout) {
    size_t width=wide?8:4;
    if((offset&(width-1)) || uint64_t(offset)+width>linearLength(m))
        throw GuestError(ErrorKind::Range,"invalid atomic wait offset");
    auto result=waitFor(ctx,m,offset,wide,expected,timeout<0?INFINITY:double(timeout)/1e6);
    return result==Result::Woken?0:result==Result::Changed?1:2;
}
uint32_t linearNotify(Mapping& m,uint32_t offset,uint32_t count) {
    if((offset&3) || uint64_t(offset)+4>linearLength(m))
        throw GuestError(ErrorKind::Range,"invalid atomic notify offset");
    return notifyAt(m,offset,count);
}

void installShared(VM &vm) {
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.constructor(Type::SharedArrayBuffer,U"SharedArrayBuffer",shared));
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    V &proto=*vm.protos[int(Type::SharedArrayBuffer)];
    V species=vm.builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){ return self; });
    vm.accessor(ctor,vm.speciesKey,species,undef,Hidden);
    V tag=vm.ascii("SharedArrayBuffer");
    vm.define(proto,vm.tagKey,tag,ReadOnly|Hidden);
    auto getter=[&](Text name,Native impl) {
        V fn=vm.builtin(U"get "+String(name),impl);
        vm.accessor(proto,vm.key(name),fn,undef,Hidden);
    };
    getter(U"byteLength",[](VM &,V &self,Slots,bool) {
        if(!hasType(self,Type::SharedArrayBuffer)) throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer");
        return fix(bufferByteLength(self));
    });
    getter(U"maxByteLength",[](VM &,V &self,Slots,bool) {
        if(!hasType(self,Type::SharedArrayBuffer)) throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer");
        return field(self,Length);
    });
    getter(U"growable",[](VM &,V &self,Slots,bool) {
        if(!hasType(self,Type::SharedArrayBuffer)) throw GuestError(ErrorKind::Type,"invalid SharedArrayBuffer");
        return boolean(growable(self));
    });
    vm.method(proto,U"grow",grow,1);
    vm.method(proto,U"slice",slice,2);
    V &ops=r.keep(vm.object());
    vm.define(*vm.global,U"Atomics",ops,Hidden);
    tag=vm.ascii("Atomics");
    vm.define(ops,vm.tagKey,tag,Hidden|ReadOnly);
    vm.method(ops,U"load",atomic<Operation::Load>,2);
    vm.method(ops,U"store",atomic<Operation::Store>,3);
    vm.method(ops,U"add",atomic<Operation::Add>,3);
    vm.method(ops,U"sub",atomic<Operation::Sub>,3);
    vm.method(ops,U"and",atomic<Operation::And>,3);
    vm.method(ops,U"or",atomic<Operation::Or>,3);
    vm.method(ops,U"xor",atomic<Operation::Xor>,3);
    vm.method(ops,U"exchange",atomic<Operation::Exchange>,3);
    vm.method(ops,U"compareExchange",atomic<Operation::Compare>,4);
    vm.method(ops,U"wait",wait<false>,4);
    vm.method(ops,U"waitAsync",wait<true>,4);
    vm.method(ops,U"notify",notify,3);
    vm.method(ops,U"pause",[](VM &,V &,Slots,bool) {
#if defined(__aarch64__)
        __builtin_arm_yield();
#elif defined(__x86_64__) || defined(__i386__)
        __builtin_ia32_pause();
#else
        std::this_thread::yield();
#endif
        return undef;
    });
    vm.method(ops,U"isLockFree",[](VM &vm,V &,Slots args,bool) {
        double size=integral(vm.numeric(at(args)));
        return boolean(size==1||size==2||size==4||size==8);
    },1);
}
}
