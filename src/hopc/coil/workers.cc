#include "node.hh"
#include <cerrno>
#include <deque>
#include <map>
#include <thread>
#include <chrono>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/event.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace js::node {
namespace {
// The AOT image contains mutable Scheme global cells. A new process
// gives each worker an independent image and collector. Only explicitly
// shared mappings cross the isolation boundary, via SCM_RIGHTS.
constexpr char workerEnv[]="COIL_JS_WORKER_ID";
constexpr int parentFd=3;
enum Field { Peer, Connection, Inbox, Scheduled, Closed, Started, Unref, Termination, Fields };
enum class Command:uint32_t { Start, Online, Message, Error };
struct Header { uint32_t length,descriptors; Command command; };
constexpr size_t maxHandles=128;
struct Outgoing { Message packet; size_t offset=0; };
[[noreturn]] void error(const char *where,int code=errno) {
    throw GuestError(ErrorKind::Error,std::string(where)+": "+std::strerror(code));
}
void nonblocking(int fd) {
    int one=1;
    if(fcntl(fd,F_SETFD,FD_CLOEXEC)<0||fcntl(fd,F_SETFL,O_NONBLOCK)<0||
       setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one))<0) error("worker socket");
}
struct Pipe final:Handle {
    pid_t child=0;
    bool eof=false,terminated=false;
    std::deque<Outgoing> outgoing;
    std::deque<int> received;
    std::string input;
    size_t cursor=0;
    explicit Pipe(int fd):Handle(fd) { nonblocking(fd); }
    ~Pipe() override {
        for(int f:received) ::close(f);
        if(child>0) {
            ::kill(child,SIGKILL);
            while(waitpid(child,nullptr,0)<0&&errno==EINTR) {}
        }
    }
    void interest(V obj) {
        bool read=child>0||(state(obj,Started)==yes&&state(obj,Closed)!=yes);
        bool write=!outgoing.empty();
        events=(read?POLLIN:0)|(write?POLLOUT:0);
        referenced=state(obj,Unref)!=yes||write;
    }
    void flush() {
        while(!outgoing.empty()) {
            auto &item=outgoing.front();
            auto &packet=*item.packet;
            iovec iov{packet.data.data()+item.offset,packet.data.size()-item.offset};
            msghdr m{};
            m.msg_iov=&iov;
            m.msg_iovlen=1;
            alignas(cmsghdr) char control[CMSG_SPACE(maxHandles*sizeof(int))];
            if(!item.offset&&!packet.descriptors.empty()) {
                size_t bytes=packet.descriptors.size()*sizeof(int);
                m.msg_control=control;
                m.msg_controllen=CMSG_SPACE(bytes);
                auto *c=CMSG_FIRSTHDR(&m);
                c->cmsg_level=SOL_SOCKET;
                c->cmsg_type=SCM_RIGHTS;
                c->cmsg_len=CMSG_LEN(bytes);
                std::memcpy(CMSG_DATA(c),packet.descriptors.data(),bytes);
            }
            auto n=::sendmsg(fd,&m,0);
            if(n<0) {
                if(errno==EINTR) continue;
                if(errno==EAGAIN) return;
                if(errno==EPIPE||errno==ECONNRESET) { outgoing.clear(); eof=true; return; }
                error("sending worker message");
            }
            item.offset+=size_t(n);
            if(item.offset==packet.data.size()) outgoing.pop_front();
        }
    }
    void send(V obj,Command cmd,Message packet) {
        if(eof||terminated) return;
        if(packet->data.size()>UINT32_MAX||packet->descriptors.size()>maxHandles)
            throw GuestError(ErrorKind::Range,"message too large for worker port");
        Header header{uint32_t(packet->data.size()),uint32_t(packet->descriptors.size()),cmd};
        packet->data.insert(0,reinterpret_cast<char *>(&header),sizeof(header));
        outgoing.push_back({std::move(packet)});
        if(outgoing.size()==1) flush();
        if(obj!=undef) interest(obj);
    }
    void sendSync(Command cmd,Message packet) {
        send(undef,cmd,std::move(packet));
        while(!outgoing.empty()) {
            pollfd p{fd,POLLOUT,0};
            if(::poll(&p,1,-1)<0&&errno!=EINTR) error("agent write");
            flush();
        }
    }
    bool receive() {
        char data[16384];
        iovec iov{data,sizeof(data)};
        alignas(cmsghdr) char control[CMSG_SPACE(maxHandles*sizeof(int))];
        msghdr m{};
        m.msg_iov=&iov;
        m.msg_iovlen=1;
        m.msg_control=control;
        m.msg_controllen=sizeof(control);
        ssize_t n;
        do { n=::recvmsg(fd,&m,0); } while(n<0&&errno==EINTR);
        if(n<0&&errno==EAGAIN) return false;
        if(n<0&&errno!=ECONNRESET) error("receiving worker message");
        if(n<=0) { eof=true; return false; }
        for(auto c=CMSG_FIRSTHDR(&m);c;c=CMSG_NXTHDR(&m,c)) {
            if(c->cmsg_level!=SOL_SOCKET||c->cmsg_type!=SCM_RIGHTS) continue;
            auto fds=reinterpret_cast<int *>(CMSG_DATA(c));
            size_t count=(c->cmsg_len-CMSG_LEN(0))/sizeof(int);
            for(size_t i=0;i<count;i++) {
                fcntl(fds[i],F_SETFD,FD_CLOEXEC);
                received.push_back(fds[i]);
            }
        }
        if(m.msg_flags&MSG_CTRUNC) throw GuestError(ErrorKind::Error,"truncated worker handles");
        input.append(data,size_t(n));
        return true;
    }
    // A startup read, or the final read of a bounded batch, may also
    // contain the next message. Poll will only report bytes still in the
    // kernel. Arrange a turn for a complete frame already in user space.
    bool buffered() const override {
        Header header;
        if(input.size()-cursor<sizeof(header)) return false;
        std::memcpy(&header,input.data()+cursor,sizeof(header));
        return input.size()-cursor-sizeof(header)>=header.length;
    }
    Message next(Command &command) {
        Header header;
        while(input.size()-cursor<sizeof(Header)) if(!receive()) return {};
        std::memcpy(&header,input.data()+cursor,sizeof(header));
        while(input.size()-cursor-sizeof(Header)<header.length) if(!receive()) return {};
        if(header.descriptors>received.size()) throw GuestError(ErrorKind::Error,"missing worker handles");
        auto packet=std::make_unique<Packet>();
        command=header.command;
        cursor+=sizeof(Header);
        packet->data.assign(input.data()+cursor,header.length);
        cursor+=header.length;
        if(cursor==input.size()||cursor>65536) { input.erase(0,cursor); cursor=0; }
        for(size_t i=0;i<header.descriptors;i++) {
            packet->descriptors.push_back(received.front());
            received.pop_front();
        }
        return packet;
    }
    Message initial(Command expected=Command::Start) {
        while(!eof) {
            Command cmd;
            if(auto packet=next(cmd)) {
                if(cmd!=expected) break;
                return packet;
            }
            if(!eof) {
                pollfd p{fd,POLLIN,0};
                if(::poll(&p,1,-1)<0&&errno!=EINTR) error("worker startup");
            }
        }
        throw GuestError(ErrorKind::Error,"worker did not receive startup data");
    }
    void ready(VM &,V &obj,short events) override;
};
Pipe *connection(VM &vm,V obj) {
    V id=state(obj,Connection);
    return id==undef?nullptr:static_cast<Pipe *>(vm.loop->handles[integer(id)].get());
}
void schedule(VM &,V &);
V deliver(VM &vm,V &self,Slots,bool) {
    state(self,Scheduled)=no;
    if(state(self,Closed)==yes||state(self,Started)!=yes) return undef;
    Roots r(vm.ctx);
    V &item=r.keep(dequeue(vm,state(self,Inbox)));
    emit(vm,self,U"message",{&item,1});
    schedule(vm,self);
    return undef;
}
void schedule(VM &vm,V &obj) {
    if(state(obj,Closed)==yes||state(obj,Started)!=yes||state(obj,Scheduled)==yes||
       !queued(state(obj,Inbox))) return;
    state(obj,Scheduled)=yes;
    vm.loop->post(vm,vm.capture(deliver,obj,0));
}
void start(VM &vm,V &obj,bool enable) {
    state(obj,Started)=boolean(enable);
    if(auto *pipe=connection(vm,obj)) pipe->interest(obj);
    else schedule(vm,obj);
}
void changed(VM &vm,V &obj,Key event) {
    if(event==vm.key(U"message")) start(vm,obj,listeners(vm,obj,U"message")>0);
}
void disconnect(VM &vm,V &obj) {
    V channel=state(obj,Connection);
    state(obj,Connection)=undef;
    state(obj,Closed)=yes;
    if(channel!=undef) vm.loop->remove(vm,integer(channel));
}
void Pipe::ready(VM &vm,V &obj,short flags) {
    if(flags&POLLOUT) flush();
    if(flags&(POLLIN|POLLHUP|POLLERR)) {
        for(size_t i=0;i<256;i++) {
            Command cmd;
            auto packet=next(cmd);
            if(!packet) break;
            if(!terminated) {
                Roots r(vm.ctx);
                if(cmd==Command::Online) emit(vm,obj,U"online");
                else if(cmd==Command::Message||cmd==Command::Error) {
                    V &value=r.keep(deserialize(vm,*packet));
                    emit(vm,obj,cmd==Command::Message?U"message":U"error",{&value,1});
                } else throw GuestError(ErrorKind::Error,"unexpected worker message");
                vm.drainJobs();
            }
            if(!child&&state(obj,Started)!=yes) break;
        }
    }
    if(!eof) { interest(obj); return; }
    disconnect(vm,obj);
    if(child>0) {
        int status=0;
        while(waitpid(child,&status,0)<0) if(errno!=EINTR) error("waiting for worker");
        child=0;
        Roots r(vm.ctx);
        V &code=r.keep(fix(WIFEXITED(status)?WEXITSTATUS(status):1));
        vm.define(obj,U"threadId",fix(-1));
        emit(vm,obj,U"exit",{&code,1});
        if(state(obj,Termination)!=undef) vm.fulfill(state(obj,Termination),code);
    } else emit(vm,obj,U"close");
}
void check(V obj) {
    if(!emitterIs(obj,Kind::Port)&&!emitterIs(obj,Kind::Worker))
        throw GuestError(ErrorKind::Type,"expected a message port or worker");
}
V post(VM &vm,V &self,Slots args,bool) {
    check(self);
    if(args.empty()) throw GuestError(ErrorKind::Type,"postMessage requires a value");
    if(state(self,Closed)==yes) return undef;
    if(at(args,1)!=undef&&(!isArray(args[1])||length(args[1])))
        throw GuestError(ErrorKind::Type,"transfer lists are unsupported");
    auto packet=serialize(vm,args[0]);
    if(auto pipe=connection(vm,self)) pipe->send(self,Command::Message,std::move(packet));
    else if(state(self,Peer)!=undef) {
        Roots r(vm.ctx);
        V &peer=r.keep(state(self,Peer));
        V item=deserialize(vm,*packet);
        enqueue(vm,state(peer,Inbox),item);
        schedule(vm,peer);
    }
    return undef;
}
V closeEvent(VM &vm,V &self,Slots,bool) {
    emit(vm,self,U"close");
    return undef;
}
void closePort(VM &vm,V &port) {
    state(port,Closed)=yes;
    state(port,Peer)=undef;
    if(auto pipe=connection(vm,port)) pipe->interest(port);
    vm.loop->post(vm,vm.capture(closeEvent,port,0));
}
V close(VM &vm,V &self,Slots args,bool) {
    checkKind(self,Kind::Port);
    if(state(self,Closed)==yes) return undef;
    if(callable(at(args))) listen(vm,self,U"close",args[0],true);
    Roots r(vm.ctx);
    V &peer=r.keep(state(self,Peer));
    if(peer!=undef) closePort(vm,peer);
    closePort(vm,self);
    return undef;
}
template<bool ref> V reference(VM &vm,V &self,Slots,bool) {
    check(self);
    state(self,Unref)=boolean(!ref);
    if(auto *pipe=connection(vm,self)) pipe->interest(self);
    return self;
}
V port(VM &vm,V proto) {
    Roots r(vm.ctx);
    V &obj=r.keep(emitter(vm,Kind::Port,Fields,proto));
    V queue=vm.array(0);
    setState(vm,obj,Inbox,queue);
    return obj;
}
V channel(VM &vm,V &,Slots,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"MessageChannel requires new");
    Roots r(vm.ctx);
    V &proto=r.keep(emitterProto(vm,U"worker_threads",U"MessagePort"));
    V &a=r.keep(port(vm,proto)), &b=r.keep(port(vm,proto));
    setState(vm,a,Peer,b);
    setState(vm,b,Peer,a);
    V &pair=r.keep(vm.object(Type::Object,0,2));
    V parent=emitterProto(vm,U"worker_threads",U"MessageChannel");
    vm.setProto(pair,parent);
    vm.define(pair,U"port1",a);
    vm.define(pair,U"port2",b);
    return pair;
}
struct Actions {
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attr;
    static void check(int result) { if(result) error("configuring worker",result); }
    Actions() {
        check(posix_spawn_file_actions_init(&actions));
        check(posix_spawnattr_init(&attr));
    }
    void configure(int fd) {
        check(posix_spawnattr_setflags(&attr,POSIX_SPAWN_CLOEXEC_DEFAULT));
        for(int file=0;file<3;file++) if(fcntl(file,F_GETFD)>=0)
            check(posix_spawn_file_actions_addinherit_np(&actions,file));
        check(posix_spawn_file_actions_adddup2(&actions,fd,parentFd));
    }
    ~Actions() {
        posix_spawn_file_actions_destroy(&actions);
        posix_spawnattr_destroy(&attr);
    }
};
struct End {
    int fd;
    ~End() { if(fd>=0) ::close(fd); }
};
std::shared_ptr<Pipe> spawnWorker(int id,std::vector<std::string> &args,bool agent=false) {
    uint32_t n=0;
    _NSGetExecutablePath(nullptr,&n);
    std::vector<char> path(n);
    if(_NSGetExecutablePath(path.data(),&n)!=0)
        throw GuestError(ErrorKind::Error,"cannot locate executable image");
    std::vector<char *> argv{path.data()},env;
    for(auto &arg:args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    for(char **p=environ;*p;p++) env.push_back(*p);
    auto marker=std::string(workerEnv)+"="+std::to_string(id);
    char agentFlag[]="COIL_JS_TEST_AGENT=1";
    if(agent) env.push_back(agentFlag);
    env.push_back(marker.data());
    env.push_back(nullptr);
    int fds[2];
    if(socketpair(AF_UNIX,SOCK_STREAM,0,fds)<0) error("creating worker channel");
    End other{fds[1]};
    auto pipe=std::make_shared<Pipe>(fds[0]);
    Actions setup;
    setup.configure(other.fd);
    pid_t child=0;
    int result=posix_spawn(&child,path.data(),&setup.actions,&setup.attr,argv.data(),env.data());
    if(result) error("starting worker",result);
    pipe->child=child;
    return pipe;
}
void attach(VM &vm,V &obj,const std::shared_ptr<Pipe> &pipe) {
    auto id=vm.loop->add(vm,obj,pipe);
    state(obj,Connection)=fix(id);
    pipe->interest(obj);
}
V worker(VM &vm,V &,Slots args,bool construct) {
    if(!construct) throw GuestError(ErrorKind::Type,"Worker requires new");
    Roots r(vm.ctx);
    V &file=r.keep(at(args)), &options=r.keep(at(args,1)), &payload=r.keep(undef);
    if(!hasType(file,Type::URL)&&!isStr(file))
        throw GuestError(ErrorKind::Type,"expected a worker filename or file URL");
    std::string input=hasType(file,Type::URL)?fileName(vm,file):path(file);
    if(vm.loop->entryURL.empty()||input!=fileName(vm,vm.string(decode(vm.loop->entryURL))))
        throw GuestError(ErrorKind::Error,"worker entry must be compiled into this AOT image");
    std::vector<std::string> argv{input};
    if(jsObject(options)) {
        payload=vm.get(options,U"workerData");
        V &extra=r.keep(vm.get(options,U"argv"));
        if(extra!=undef) {
            if(!isArray(extra)) throw GuestError(ErrorKind::Type,"expected argv array");
            for(size_t i=0;i<length(extra);i++) argv.push_back(utf8(text(vm.stringOf(vm.indexGet(extra,i)))));
        }
        V transfer=vm.get(options,U"transferList");
        if(transfer!=undef&&(!isArray(transfer)||length(transfer)))
            throw GuestError(ErrorKind::Type,"transfer lists are unsupported");
    }
    auto packet=serialize(vm,payload);
    V proto=emitterProto(vm,U"worker_threads",U"Worker");
    V &obj=r.keep(emitter(vm,Kind::Worker,Fields,proto));
    int id=++vm.loop->nextWorker;
    vm.define(obj,U"threadId",fix(id));
    auto pipe=spawnWorker(id,argv);
    pipe->send(obj,Command::Start,std::move(packet));
    attach(vm,obj,pipe);
    return obj;
}
V terminate(VM &vm,V &self,Slots,bool) {
    checkKind(self,Kind::Worker);
    V current=state(self,Termination);
    if(current!=undef) return current;
    Roots r(vm.ctx);
    V &promise=r.keep(vm.object(Type::Promise));
    setState(vm,self,Termination,promise);
    if(auto pipe=connection(vm,self)) {
        pipe->terminated=true;
        pipe->referenced=true;
        state(self,Unref)=no;
        if(kill(pipe->child,SIGTERM)<0&&errno!=ESRCH) error("terminating worker");
    } else vm.fulfill(promise,undef);
    return promise;
}
void methods(VM &vm,V &proto) {
    vm.method(proto,U"postMessage",post,1);
    vm.method(proto,U"ref",reference<true>);
    vm.method(proto,U"unref",reference<false>);
}
}
void initWorker(VM &vm) {
    if(const char *marker=std::getenv(workerEnv)) {
        int id=0;
        auto end=marker+std::strlen(marker);
        int type=0;
        socklen_t n=sizeof(type);
        if(std::from_chars(marker,end,id).ptr!=end||id<=0||
           getsockopt(parentFd,SOL_SOCKET,SO_TYPE,&type,&n)<0||type!=SOCK_STREAM)
            throw GuestError(ErrorKind::Error,"invalid worker channel");
        unsetenv(workerEnv);
        vm.loop->workerId=id;
        if(std::getenv("SCHEME_JS_TEST262")&&std::getenv("COIL_JS_TEST_AGENT")) {
            unsetenv("COIL_JS_TEST_AGENT");
            vm.loop->testAgent=true;
        }
    }
}
// The Test262 agent host is available only when explicitly requested.
// Use the worker transport so each agent runs in its own Scheme image,
// with its own collector and the same shared backing stores as Workers.
struct AgentGroup {
    int64_t nextTimer=0;
    std::vector<std::shared_ptr<Pipe>> children;
    std::shared_ptr<Pipe> parent;
    std::multimap<int64_t,Message> reports;
    static int64_t timestamp() {
        using namespace std::chrono;
        return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
    }
    void collect() {
        for(auto &child:children) {
            Command cmd;
            while(auto packet=child->next(cmd)) {
                if(cmd==Command::Online) {
                    child->terminated=true;
                    continue;
                }
                int64_t when;
                if(cmd!=Command::Message||packet->data.size()<sizeof(when))
                    throw GuestError(ErrorKind::Error,"invalid agent report");
                std::memcpy(&when,packet->data.data(),sizeof(when));
                packet->data.erase(0,sizeof(when));
                reports.emplace(when,std::move(packet));
            }
            if(child->eof&&child->child>0) {
                int status;
                while(waitpid(child->child,&status,0)<0) if(errno!=EINTR) error("waiting for agent");
                child->child=0;
                if(!WIFEXITED(status)||WEXITSTATUS(status))
                    throw GuestError(ErrorKind::Error,"agent terminated abnormally");
            }
        }
    }
};
namespace {
// Timers for the standalone conformance host run on the normal task
// queue. A user-space chain of immediately resolved Promises would
// starve I/O events and async waits at the microtask checkpoint.
struct HostTimer final:Handle {
    VM *realm;
    int64_t number;
    HostTimer(VM &vm,int64_t id,int64_t delay):Handle(kqueue()),realm(&vm),number(id) {
        if(fd<0||fcntl(fd,F_SETFD,FD_CLOEXEC)<0) error("creating host timer");
        struct kevent change;
        EV_SET(&change,1,EVFILT_TIMER,EV_ADD|EV_ONESHOT,0,delay,nullptr);
        while(kevent(fd,&change,1,nullptr,0,nullptr)<0)
            if(errno!=EINTR) error("registering host timer");
        events=POLLIN;
    }
    void ready(VM &,V &job,short) override {
        events=0;
        realm->loop->remove(*realm,id);
        realm->call(field(job,0),*realm->global,{data(job)+1,size(job)-1});
    }
};
void hostTimers(VM &vm) {
    vm.method(*vm.global,U"setTimeout",[](VM &vm,V &,Slots args,bool) {
        if(!callable(at(args))) throw GuestError(ErrorKind::Type,"expected a timer callback");
        double ms=vm.numeric(at(args,1));
        int64_t delay=ms>=1&&ms<=INT32_MAX?int64_t(ms):1;
        auto &group=*vm.loop->agents;
        auto timer=std::make_shared<HostTimer>(vm,++group.nextTimer,delay);
        V job=vm.ctx->vector(args.size()>2?args.size()-1:1);
        field(job,0)=args[0];
        if(args.size()>2) std::copy(args.begin()+2,args.end(),data(job)+1);
        vm.loop->add(vm,job,timer);
        return fix(timer->number);
    },2);
    vm.method(*vm.global,U"clearTimeout",[](VM &vm,V &,Slots args,bool) {
        double number=vm.numeric(at(args));
        for(auto &h:vm.loop->handles) {
            auto *timer=dynamic_cast<HostTimer*>(h.get());
            if(timer&&timer->number==number) {
                timer->events=0;
                vm.loop->remove(vm,timer->id);
                break;
            }
        }
        return undef;
    },1);
}
}
void installAgents(VM &vm,V &host) {
    Roots roots(vm.ctx);
    V &agent=roots.keep(vm.object());
    vm.define(host,U"agent",agent);
    auto &loop=*vm.loop;
    if(!loop.agents) {
        loop.agents=std::make_shared<AgentGroup>();
        if(loop.testAgent) loop.agents->parent=std::make_shared<Pipe>(parentFd);
    }
    hostTimers(vm);
    vm.method(agent,U"sleep",[](VM &vm,V &,Slots args,bool) {
        double ms=vm.numeric(at(args));
        if(ms>0) std::this_thread::sleep_for(std::chrono::duration<double,std::milli>(ms));
        return undef;
    },1);
    vm.method(agent,U"monotonicNow",[](VM &vm,V &,Slots,bool) {
        return vm.ctx->number(AgentGroup::timestamp()/1e6);
    });
    if(loop.testAgent) {
        vm.method(agent,U"receiveBroadcast",[](VM &vm,V &,Slots args,bool) {
            if(!callable(at(args))) throw GuestError(ErrorKind::Type,"expected a callback");
            auto packet=vm.loop->agents->parent->initial(Command::Message);
            Roots roots(vm.ctx);
            V &array=roots.keep(deserialize(vm,*packet));
            auto inputs=roots.slots(2);
            inputs[0]=vm.indexGet(array,0);
            inputs[1]=vm.indexGet(array,1);
            vm.call(args[0],undef,inputs);
            return undef;
        },1);
        vm.method(agent,U"report",[](VM &vm,V &,Slots args,bool) {
            auto packet=serialize(vm,vm.stringOf(at(args)));
            auto when=AgentGroup::timestamp();
            packet->data.insert(0,reinterpret_cast<char *>(&when),sizeof(when));
            vm.loop->agents->parent->sendSync(Command::Message,std::move(packet));
            return undef;
        },1);
        vm.method(agent,U"leaving",[](VM &vm,V &,Slots,bool) {
            vm.loop->agents->parent->sendSync(Command::Online,std::make_unique<Packet>());
            return undef;
        });
    } else {
        vm.method(agent,U"start",[](VM &vm,V &,Slots args,bool) {
            auto payload=serialize(vm,vm.stringOf(at(args)));
            std::vector<std::string> argv;
            auto child=spawnWorker(++vm.loop->nextWorker,argv,true);
            child->sendSync(Command::Start,std::move(payload));
            vm.loop->agents->children.push_back(std::move(child));
            return undef;
        },1);
        vm.method(agent,U"broadcast",[](VM &vm,V &,Slots args,bool) {
            if(!hasType(at(args),Type::SharedArrayBuffer))
                throw GuestError(ErrorKind::Type,"expected a SharedArrayBuffer");
            Roots roots(vm.ctx);
            auto data=roots.slots(2);
            data[0]=args[0];
            data[1]=fix(int32(vm.numeric(at(args,1))));
            V &msg=roots.keep(vm.arrayOf(data));
            auto &group=*vm.loop->agents;
            group.collect();
            for(auto &child:group.children) if(!child->terminated&&!child->eof)
                child->sendSync(Command::Message,serialize(vm,msg));
            return undef;
        },2);
        vm.method(agent,U"getReport",[](VM &vm,V &,Slots,bool) {
            auto &group=*vm.loop->agents;
            group.collect();
            if(group.reports.empty()) return nil;
            auto entry=group.reports.extract(group.reports.begin());
            return deserialize(vm,*entry.mapped());
        });
    }
}
// Called after the Scheme source compiler is available, before entering
// the original script. Its JS body must run only on the initiating agent.
void startAgent(VM &vm) {
    Roots roots(vm.ctx);
    auto packet=vm.loop->agents->parent->initial();
    V &source=roots.keep(deserialize(vm,*packet));
    vm.runSource(U"script",U"",text(source));
    vm.drainJobs();
    vm.loop->run(vm);
    throw WorkerExit{0};
}

void installWorkers(VM &vm,V &exports) {
    Roots r(vm.ctx);
    V &proto=r.keep(emitterClass(vm,exports,U"Worker",worker,2));
    methods(vm,proto);
    vm.method(proto,U"terminate",terminate);
    V &portProto=r.keep(emitterClass(vm,exports,U"MessagePort",[](VM &,V &,Slots,bool)->V {
        throw GuestError(ErrorKind::Type,"MessagePort cannot be constructed directly");
    },0));
    vm.loop->change[int(Kind::Port)]=changed;
    methods(vm,portProto);
    vm.method(portProto,U"close",close);
    vm.method(portProto,U"start",[](VM &vm,V &self,Slots,bool) {
        checkKind(self,Kind::Port);
        start(vm,self,true);
        return undef;
    });
    V &ctor=r.keep(vm.builtin(U"MessageChannel",channel));
    field(ctor,Extra)=fix(NativeConstructor);
    V &channelProto=r.keep(vm.object());
    vm.define(ctor,U"prototype",channelProto,Hidden|Permanent);
    vm.define(channelProto,U"constructor",ctor,Hidden);
    vm.define(exports,U"MessageChannel",ctor);
    V &parent=r.keep(nil), &data=r.keep(nil);
    int id=vm.loop->workerId;
    if(id) {
        parent=port(vm,portProto);
        auto pipe=std::make_shared<Pipe>(parentFd);
        attach(vm,parent,pipe);
        auto packet=pipe->initial();
        data=deserialize(vm,*packet);
        pipe->send(parent,Command::Online,std::make_unique<Packet>());
    }
    vm.define(exports,U"isMainThread",boolean(!id));
    vm.define(exports,U"threadId",fix(id));
    vm.define(exports,U"parentPort",parent);
    vm.define(exports,U"workerData",data);
}
}
