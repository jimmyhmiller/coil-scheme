#include "node.hh"
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

namespace js::node {
namespace fs=std::filesystem;
std::string path(V value) {
    std::string s;
    if(isStr(value)) s=utf8(text(value));
    else if(isView(value)&&element(value)==Element::Uint8) {
        auto view=bytes(value);
        s.assign(reinterpret_cast<char *>(view.data()),view.size());
    } else throw GuestError(ErrorKind::Type,"path must be a string or Buffer");
    if(s.find('\0')!=std::string::npos) throw GuestError(ErrorKind::Type,"path contains a null byte");
    return s;
}
namespace {
[[noreturn]] void failure(VM &vm,std::string_view operation,const std::string &path,int err=errno) {
    const char *code;
    switch(err) {
#define ERROR_NAME(c) case c: code=#c; break
    ERROR_NAME(ENOENT); ERROR_NAME(EACCES); ERROR_NAME(EISDIR); ERROR_NAME(ENOTDIR);
    ERROR_NAME(EEXIST); ERROR_NAME(ENOSPC); ERROR_NAME(EBADF); ERROR_NAME(EPERM);
    ERROR_NAME(EROFS); ERROR_NAME(ENOTEMPTY); ERROR_NAME(EMFILE); ERROR_NAME(EINVAL);
    ERROR_NAME(ENFILE); ERROR_NAME(EIO); ERROR_NAME(ELOOP); ERROR_NAME(ENAMETOOLONG);
    default: code="UNKNOWN";
#undef ERROR_NAME
    }
    Roots r(vm.ctx);
    std::string msg=std::string(code)+": "+std::strerror(err)+", "+std::string(operation)+" '"+path+"'";
    V &error=r.keep(vm.error(ErrorKind::Error,vm.string(decode(msg))));
    V &item=r.keep(vm.ascii(code));
    vm.define(error,U"code",item);
    vm.define(error,U"errno",fix(-err));
    item=vm.ascii(operation);
    vm.define(error,U"syscall",item);
    item=vm.string(decode(path));
    vm.define(error,U"path",item);
    throw Signal{fix(0),error};
}
V option(VM &vm,V opts,Text name) {
    return jsObject(opts)?vm.get(opts,name):undef;
}
int openFlags(V v,int fallback) {
    if(nullish(v)) return fallback;
    if(isFix(v)) return int(integer(v));
    if(!isStr(v)) throw GuestError(ErrorKind::Type,"invalid file flags");
    Text f=text(v);
    if(f==U"r") return O_RDONLY;
    if(f==U"r+") return O_RDWR;
    if(f==U"rs"||f==U"sr") return O_RDONLY|O_SYNC;
    if(f==U"rs+"||f==U"sr+") return O_RDWR|O_SYNC;
    if(f==U"w") return O_WRONLY|O_CREAT|O_TRUNC;
    if(f==U"w+") return O_RDWR|O_CREAT|O_TRUNC;
    if(f==U"wx"||f==U"xw") return O_WRONLY|O_CREAT|O_TRUNC|O_EXCL;
    if(f==U"wx+"||f==U"xw+") return O_RDWR|O_CREAT|O_TRUNC|O_EXCL;
    if(f==U"a") return O_WRONLY|O_CREAT|O_APPEND;
    if(f==U"a+") return O_RDWR|O_CREAT|O_APPEND;
    if(f==U"ax"||f==U"xa") return O_WRONLY|O_CREAT|O_APPEND|O_EXCL;
    if(f==U"ax+"||f==U"xa+") return O_RDWR|O_CREAT|O_APPEND|O_EXCL;
    if(f==U"as"||f==U"sa") return O_WRONLY|O_CREAT|O_APPEND|O_SYNC;
    if(f==U"as+"||f==U"sa+") return O_RDWR|O_CREAT|O_APPEND|O_SYNC;
    throw GuestError(ErrorKind::Type,"unknown file flag");
}
struct File {
    std::string name;
    bool owned;
    int fd;
    File(VM &vm,V value,int flags,mode_t mode=0666):owned(!isFix(value)) {
        if(!owned) { fd=int(integer(value)); return; }
        name=path(value);
        do fd=::open(name.c_str(),flags|O_CLOEXEC,mode); while(fd<0&&errno==EINTR);
        if(fd<0) failure(vm,"open",name);
    }
    File(const File &)=delete;
    ~File(){ if(owned) ::close(fd); }
    void close(VM &vm) {
        if(!owned) return;
        owned=false;
        if(::close(fd)<0) failure(vm,"close",name);
    }
};
V readFile(VM &vm,V &,Slots args,bool) {
    V enc=isStr(at(args,1))?args[1]:option(vm,at(args,1),U"encoding");
    String format=nullish(enc)?U"":encoding(enc);
    int flags=openFlags(option(vm,at(args,1),U"flag"),O_RDONLY);
    File file(vm,at(args),flags);
    struct stat st;
    if(::fstat(file.fd,&st)<0) failure(vm,"fstat",file.name);
    if(S_ISDIR(st.st_mode)) failure(vm,"read",file.name,EISDIR);
    std::string data;
    size_t n=0;
    if(S_ISREG(st.st_mode)&&st.st_size>0) {
        if(uint64_t(st.st_size)>UINT32_MAX) throw GuestError(ErrorKind::Range,"file exceeds buffer limit");
        data.resize(size_t(st.st_size));
    }
    for(;;) {
        if(n==data.size()) data.resize(n+65536);
        ssize_t count=::read(file.fd,data.data()+n,data.size()-n);
        if(count==0) break;
        if(count<0) {
            if(errno==EINTR) continue;
            failure(vm,"read",file.name);
        }
        n+=size_t(count);
    }
    file.close(vm);
    data.resize(n);
    return format.empty()?vm.makeBuffer(data):vm.decodeBytes(data,format);
}
template<bool append>
V writeFile(VM &vm,V &,Slots args,bool) {
    V enc=isStr(at(args,2))?args[2]:option(vm,at(args,2),U"encoding");
    String format=encoding(enc);
    int flags=openFlags(option(vm,at(args,2),U"flag"),O_WRONLY|O_CREAT|(append?O_APPEND:O_TRUNC));
    V mode=option(vm,at(args,2),U"mode");
    mode_t permissions=0666;
    if(!nullish(mode)) {
        double bits=isStr(mode)?parseInteger(text(mode),8):vm.numeric(mode);
        if(!(bits>=0&&bits<=07777&&std::trunc(bits)==bits)) throw GuestError(ErrorKind::Range,"invalid mode");
        permissions=mode_t(bits);
    }
    bool flush=truthy(option(vm,at(args,2),U"flush"));
    std::string encoded;
    std::string_view content;
    if(isStr(at(args,1))) {
        encoded=encode(text(args[1]),format);
        content=encoded;
    } else if(isView(at(args,1))) {
        auto data=bytes(args[1]);
        content={reinterpret_cast<const char *>(data.data()),data.size()};
    } else throw GuestError(ErrorKind::Type,"data must be a string or typed array");
    File file(vm,at(args),flags,permissions);
    while(!content.empty()) {
        auto n=::write(file.fd,content.data(),content.size());
        if(n<0&&errno==EINTR) continue;
        if(n<=0) failure(vm,"write",file.name,n==0?EIO:errno);
        content.remove_prefix(size_t(n));
    }
    if(flush&&::fsync(file.fd)<0) failure(vm,"fsync",file.name);
    file.close(vm);
    return undef;
}
V statFile(VM &vm,V &,Slots args,bool) {
    auto p=path(at(args));
    struct stat info;
    if(::stat(p.c_str(),&info)<0) {
        int err=errno;
        if(err==ENOENT&&option(vm,at(args,1),U"throwIfNoEntry")==no) return undef;
        failure(vm,"stat",p,err);
    }
    bool exact=truthy(option(vm,at(args,1),U"bigint"));
    Roots r(vm.ctx);
    V &result=r.keep(vm.object());
    auto add=[&](Text key,int64_t n) {
        V value=exact?vm.bigint(fix(n)):vm.ctx->number(double(n));
        vm.define(result,key,value);
    };
    add(U"size",info.st_size);
    add(U"mode",info.st_mode);
    add(U"dev",info.st_dev);
    add(U"ino",info.st_ino);
    add(U"nlink",info.st_nlink);
    add(U"uid",info.st_uid);
    add(U"gid",info.st_gid);
    add(U"blksize",info.st_blksize);
    add(U"blocks",info.st_blocks);
    add(U"rdev",info.st_rdev);
    auto timestamp=[&](Text key,timespec t) {
        V ms=exact?vm.bigint(fix(t.tv_sec*1000+t.tv_nsec/1000000)):
            vm.ctx->number(t.tv_sec*1000.+t.tv_nsec/1.e6);
        vm.define(result,key,ms);
    };
    timestamp(U"mtimeMs",info.st_mtimespec);
    timestamp(U"atimeMs",info.st_atimespec);
    timestamp(U"ctimeMs",info.st_ctimespec);
    timestamp(U"birthtimeMs",info.st_birthtimespec);
    vm.method(result,U"isFile",[](VM &vm,V &self,Slots,bool){
        V mode=vm.get(self,U"mode");
        return boolean(S_ISREG(integer(hasType(mode,Type::BigInt)?field(mode,Payload):mode)));
    });
    vm.method(result,U"isDirectory",[](VM &vm,V &self,Slots,bool){
        V mode=vm.get(self,U"mode");
        return boolean(S_ISDIR(integer(hasType(mode,Type::BigInt)?field(mode,Payload):mode)));
    });
    return result;
}
V join(VM &vm,V &,Slots args,bool) {
    std::string value;
    for(V arg:args) {
        if(!isStr(arg)) throw GuestError(ErrorKind::Type,"path must be a string");
        if(!size(arg)) continue;
        if(!value.empty()) value+='/';
        value+=utf8(text(arg));
    }
    if(value.empty()) return vm.ascii(".");
    bool trailing=value.back()=='/';
    auto result=fs::path(value).lexically_normal().generic_string();
    while(result.size()>1&&result.back()=='/') result.pop_back();
    if(trailing&&result!="/") result+='/';
    return vm.string(decode(result));
}
}
void installFiles(VM &vm,V &exports) {
    vm.method(exports,U"createReadStream",createReadStream,2);
    vm.method(exports,U"readFileSync",readFile,2);
    vm.method(exports,U"writeFileSync",writeFile<false>,3);
    vm.method(exports,U"appendFileSync",writeFile<true>,3);
    vm.method(exports,U"statSync",statFile,1);
    vm.method(exports,U"existsSync",[](VM &,V &,Slots args,bool) {
        try { return boolean(::access(path(at(args)).c_str(),F_OK)==0); }
        catch(const GuestError &) { return no; }
    },1);
    vm.method(exports,U"unlinkSync",[](VM &vm,V &,Slots args,bool) {
        auto p=path(at(args));
        if(::unlink(p.c_str())<0) failure(vm,"unlink",p);
        return undef;
    },1);
    vm.method(exports,U"mkdtempSync",[](VM &vm,V &,Slots args,bool) {
        auto prefix=path(at(args));
        auto p=prefix+"XXXXXX";
        V enc=isStr(at(args,1))?args[1]:option(vm,at(args,1),U"encoding");
        bool buffer=isStr(enc)&&text(enc)==U"buffer";
        auto fmt=buffer?String():encoding(enc);
        if(!::mkdtemp(p.data())) failure(vm,"mkdtemp",prefix);
        return buffer?vm.makeBuffer(p):vm.decodeBytes(p,fmt);
    },2);
    vm.method(exports,U"rmSync",[](VM &vm,V &,Slots args,bool) {
        auto p=path(at(args));
        bool recursive=truthy(option(vm,at(args,1),U"recursive"));
        bool force=truthy(option(vm,at(args,1),U"force"));
        std::error_code ec;
        auto status=fs::symlink_status(p,ec);
        if(!fs::exists(status)) {
            if(force&&(!ec||ec==std::errc::no_such_file_or_directory)) return undef;
            failure(vm,"lstat",p,ec?ec.value():ENOENT);
        }
        if(recursive) fs::remove_all(p,ec);
        else {
            if(fs::is_directory(status)) failure(vm,"rm",p,EISDIR);
            fs::remove(p,ec);
        }
        if(ec&&!(force&&ec==std::errc::no_such_file_or_directory)) failure(vm,"rm",p,ec.value());
        return undef;
    },2);
}
void installPaths(VM &vm,V &exports) {
    vm.method(exports,U"join",join);
    V sep=vm.ascii("/");
    vm.define(exports,U"sep",sep);
    V delimiter=vm.ascii(":");
    vm.define(exports,U"delimiter",delimiter);
    vm.define(exports,U"posix",exports);
}
void installOs(VM &vm,V &exports) {
    vm.method(exports,U"tmpdir",[](VM &vm,V &,Slots,bool) {
        for(auto name:{"TMPDIR","TMP","TEMP"}) {
            const char *v=std::getenv(name);
            if(!v||!*v) continue;
            std::string_view s(v);
            if(s.size()>1&&s.back()=='/') s.remove_suffix(1);
            return vm.string(decode(s));
        }
        return vm.ascii("/tmp");
    });
    V nl=vm.ascii("\n");
    vm.define(exports,U"EOL",nl);
}
}
