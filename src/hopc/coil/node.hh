#pragma once
#include "js.hh"

namespace js::node {
// Spans point into the moving Scheme heap. They are valid only until
// the next allocation, like text() and data().
std::span<uint8_t> bytes(V view);
std::string path(V value);
std::string encode(Text text,Text encoding);
String encoding(V encoding);
void consoleLine(VM &,std::ostream &,Slots args);
void installUtil(VM &,V &exports);
void installFiles(VM &,V &exports);
void installPaths(VM &,V &exports);
void installOs(VM &,V &exports);
void installEvents(VM &,V &exports);
void installStreams(VM &,V &exports);
void installLines(VM &,V &exports);
V createReadStream(VM &,V &,Slots,bool);

// File handles contain no moving Scheme pointers. While a handle is
// registered its JS owner is kept alive in the loop's traced array.
struct Handle {
    int fd=-1;
    short events=0;
    bool referenced=true;
    size_t id=0;
    explicit Handle(int fd):fd(fd) {}
    Handle(const Handle &)=delete;
    virtual ~Handle();
    virtual bool buffered() const { return false; }
    virtual bool keepsAlive() const { return referenced; }
    virtual void ready(VM &,V &owner,short events)=0;
};
enum class Kind { Emitter, Readable, Writable, Lines, Port, Worker, Server, Request, Response, Count };
using ListenerChange=void (*)(VM &,V &,Key);
struct Mapping;
void installShared(VM &);
struct Packet {
    std::string data;
    std::vector<int> descriptors;
    Packet()=default;
    Packet(const Packet &)=delete;
    ~Packet();
};
using Message=std::unique_ptr<Packet>;
Message serialize(VM &,V value);
V deserialize(VM &,Packet &);
void installClone(VM &);
void installURL(VM &);
void installWorkers(VM &,V &exports);
void initWorker(VM &);
struct AgentGroup;
void installAgents(VM &,V &host);
void startAgent(VM &);
std::string fileName(VM &,V url);
std::string requestURL(VM &,V url);
int shareDescriptor(VM &,V buffer);
int enqueueSharedWait(VM&,V buffer,uint32_t offset,bool wide,uint64_t expected,double timeout);
int checkSharedWait(VM&,V buffer,uint32_t slot,bool cancel);
V mapShared(VM &,int fd,size_t n);
// Linear memories have one stable allocation. Fixed-length SAB wrappers
// created before growth continue to refer to their original prefix.
using SharedMapping=std::shared_ptr<Mapping>;
SharedMapping linearMemory(size_t initial,size_t capacity);
SharedMapping linearMemoryOf(VM &,V buffer);
V linearView(VM &,const SharedMapping&);
uint8_t* linearData(Mapping&);
size_t linearLength(Mapping&);
size_t linearCapacity(Mapping&);
int64_t linearGrow(Mapping&,size_t bytes);
uint32_t linearWait(Context*,Mapping&,uint32_t offset,bool wide,uint64_t expected,int64_t timeout);
uint32_t linearNotify(Mapping&,uint32_t offset,uint32_t count);
struct Loop {
    std::shared_ptr<AgentGroup> agents;
    bool testAgent=false;
    bool canBlock=true;
    std::vector<std::shared_ptr<Mapping>> mappings;
    V *mappingKeys=nullptr;
    int workerId=0,nextWorker=0;
    std::string entryURL;
    V *tasks;
    void post(VM &vm,V task);
    V *owners;
    std::vector<std::shared_ptr<Handle>> handles;
    ListenerChange change[size_t(Kind::Count)]{};
    explicit Loop(VM &vm);
    size_t add(VM &vm,V owner,std::shared_ptr<Handle> handle);
    void remove(VM &vm,size_t id);
    void run(VM &vm);
    V owner(size_t id) { return field(field(*owners,Storage),id); }
};

V emitter(VM &vm,Kind kind=Kind::Emitter,size_t n=0,V proto=undef);
V emitterClass(VM &vm,V &exports,Text name,Native constructor,int arity=1);
V emitterProto(VM &vm,Text module,Text name);
void listen(VM &vm,V &obj,Text event,V fn,bool once=false);
bool emit(VM &vm,V &obj,Text event,Slots args={});
size_t listeners(VM &vm,V obj,Text event);
inline bool emitterIs(V obj,Kind k) {
    return hasType(obj,Type::EventEmitter)&&field(obj,Extra)==fix(int(k));
}
inline void checkKind(V obj,Kind k) {
    if(!emitterIs(obj,k)) throw GuestError(ErrorKind::Type,"incompatible event receiver");
}
inline V &state(V obj,size_t index) { return field(field(obj,Payload),index); }
inline void setState(VM &vm,V obj,size_t index,V value) {
    vm.ctx->write(field(obj,Payload),state(obj,index),value);
}
// Private FIFO queues use an ordinary GC-managed dense backing store.
// Consumed values stop being roots immediately. Compact only when the
// amortized copying cost is bounded.
void enqueue(VM &vm,V queue,V value);
V dequeue(VM &vm,V queue);
size_t queued(V queue);
}
