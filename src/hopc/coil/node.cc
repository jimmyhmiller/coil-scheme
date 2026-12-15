#include "links.hh"
#include "node.hh"
#include "utf8.hh"
#include <unistd.h>
#include <filesystem>
#include <chrono>
#include <iostream>

extern char **environ;

// A statically linked embedder may provide its own host APIs. Keep the
// ECMAScript shared-memory and structured-clone primitives in the engine.
extern "C" __attribute__((weak)) bool scheme_js_embed(js::VM&, js::V&) { return false; }

namespace js {
namespace node {
std::span<uint8_t> bytes(V v) {
    V buffer=v;
    if(isView(v)||hasType(v,Type::DataView)) buffer=field(v,Storage);
    if(!isBuffer(buffer)&&!directBytes(buffer))
        throw GuestError(ErrorKind::Type,"expected an ArrayBuffer or view");
    auto p=storageBytes(buffer);
    if(v==buffer) return {p,length(buffer)};
    size_t count=checkedViewLength(v);
    size_t width=hasType(v,Type::DataView)?1:elementWidth(element(v));
    return {p+integer(field(v,Payload)),count*width};
}
String encoding(V encoding) {
    if(nullish(encoding)) return U"utf8";
    if(!isStr(encoding)) throw GuestError(ErrorKind::Type,"expected encoding name");
    String name;
    for(auto c:text(encoding)) {
        if(c=='-') continue;
        name+=c>='A'&&c<='Z'?c+32:c;
    }
    if(name==U"utf8"||name.empty()) return U"utf8";
    if(name==U"latin1"||name==U"binary") return U"latin1";
    if(name==U"utf16le"||name==U"ucs2") return U"utf16le";
    if(name==U"ascii"||name==U"hex") return name;
    throw GuestError(ErrorKind::Type,"unknown encoding "+utf8(name));
}
std::string encode(Text s,Text enc) {
    if(enc==U"utf8") return utf8(s);
    std::string out;
    out.reserve(s.size());
    if(enc==U"hex") {
        auto hex=[](char32_t c)->unsigned {
            if(c>='0'&&c<='9') return c-'0';
            c|=32;
            return c>='a'&&c<='f'?c-'a'+10:16;
        };
        for(size_t i=1;i<s.size();i+=2) {
            auto a=hex(s[i-1]),b=hex(s[i]);
            if(a>=16||b>=16) break;
            out+=char(16*a+b);
        }
    } else for(auto c:s) {
        out+=char(c);
        if(enc==U"utf16le") out+=char(c>>8);
    }
    return out;
}
static V bufferFrom(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    if(isStr(at(args))) return vm.makeBuffer(encode(text(args[0]),isStr(at(args,1))?encoding(args[1]):U"utf8"));
    if(!jsObject(at(args))) throw GuestError(ErrorKind::Type,"invalid Buffer input");
    V ctor=*vm.typedConstructors[size_t(Element::Uint8)];
    V &out=r.keep(vm.call(ctor,undef,args,ctor));
    V proto=vm.get(*vm.bufferConstructor,U"prototype");
    return vm.setProto(out,proto);
}
static V allocateBuffer(VM &vm,V &,Slots args,bool) {
    if(!isNum(at(args))||!(real(args[0])>=0)) throw GuestError(ErrorKind::Range,"invalid buffer length");
    Roots r(vm.ctx);
    V ctor=*vm.typedConstructors[size_t(Element::Uint8)];
    V &out=r.keep(vm.call(ctor,undef,args.first(1),ctor));
    V proto=vm.get(*vm.bufferConstructor,U"prototype");
    vm.setProto(out,proto);
    if(at(args,1)!=undef) {
        if(isStr(args[1])||isView(args[1])) {
            std::string pattern;
            if(isStr(args[1])) pattern=encode(text(args[1]),encoding(at(args,2)));
            else {
                auto data=bytes(args[1]);
                pattern.assign(reinterpret_cast<char *>(data.data()),data.size());
            }
            auto dest=bytes(out);
            if(pattern.empty()&&!isStr(args[1])) throw GuestError(ErrorKind::Type,"invalid Buffer fill");
            if(!pattern.empty()) for(size_t i=0;i<dest.size();i++) dest[i]=pattern[i%pattern.size()];
        } else {
            V fill=vm.get(vm.prototype(Type::TypedArray),U"fill");
            vm.call(fill,out,args.subspan(1,1));
        }
    }
    return out;
}
static void installBuffer(VM &vm) {
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.builtin(U"Buffer",[](VM &vm,V &self,Slots args,bool construct){
        return isNum(at(args))?allocateBuffer(vm,self,args,construct):bufferFrom(vm,self,args,construct);
    },3));
    field(ctor,Extra)=fix(NativeConstructor);
    V &u8=*vm.typedConstructors[size_t(Element::Uint8)];
    vm.setProto(ctor,u8);
    auto ptr=vm.bufferConstructor=scheme_root(vm.ctx);
    vm.ctx->write(V(ptr),*ptr,ctor);
    V &proto=r.keep(vm.object());
    V parent=vm.get(u8,U"prototype");
    vm.setProto(proto,parent);
    vm.define(ctor,U"prototype",proto,Hidden|Permanent|ReadOnly);
    vm.define(proto,U"constructor",ctor,Hidden);
    vm.define(*vm.global,U"Buffer",ctor,Hidden);
    vm.method(ctor,U"from",bufferFrom,3);
    vm.method(ctor,U"alloc",allocateBuffer,3);
    vm.method(ctor,U"isBuffer",[](VM &vm,V &,Slots args,bool) {
        V proto=vm.get(*vm.bufferConstructor,U"prototype");
        return boolean(isView(at(args))&&vm.inherits(args[0],proto));
    },1);
    vm.method(ctor,U"byteLength",[](VM &,V &,Slots args,bool){
        if(isStr(at(args))) return fix(encode(text(args[0]),encoding(at(args,1))).size());
        return fix(bytes(at(args)).size());
    },2);
    vm.method(proto,U"toString",[](VM &vm,V &self,Slots args,bool){
        auto enc=encoding(at(args));
        auto limit=[&](V x,size_t fallback) {
            return x==undef?fallback:size_t(std::clamp(integral(vm.numeric(x)),0.,double(length(self))));
        };
        if(!isView(self)) throw GuestError(ErrorKind::Type,"invalid Buffer receiver");
        size_t start=limit(at(args,1),0);
        size_t end=limit(at(args,2),length(self));
        auto view=bytes(self).subspan(start,std::max(end,start)-start);
        return vm.decodeBytes({reinterpret_cast<char *>(view.data()),view.size()},enc);
    },3);
    V slice=vm.get(vm.prototype(Type::TypedArray),U"subarray");
    vm.define(proto,U"slice",slice,Hidden);
}
template<bool error> V output(VM &vm,V &,Slots args,bool) {
    FILE *stream=error?stderr:stdout;
    std::string message;
    if(isStr(at(args))) message=encode(text(args[0]),isStr(at(args,1))?encoding(args[1]):U"utf8");
    else {
        auto data=bytes(at(args));
        message.assign(reinterpret_cast<const char *>(data.data()),data.size());
    }
    if(std::fwrite(message.data(),1,message.size(),stream)!=message.size()||std::fflush(stream))
        throw GuestError(ErrorKind::Error,"stream write failed");
    if(callable(at(args,1))||callable(at(args,2))) {
        V callback=callable(args[1])?args[1]:args[2];
        vm.queueTask(callback);
    }
    return yes;
}
}
V VM::decodeBytes(std::string_view s,Text enc) {
    if(enc==U"utf8") {
        if(std::none_of(s.begin(),s.end(),[](uint8_t c){return c>=128;})) return ascii(s);
        return string(decode(s));
    }
    String out;
    if(enc==U"utf16le") {
        for(size_t i=1;i<s.size();i+=2) out+=uint8_t(s[i-1])+(uint8_t(s[i])<<8);
    } else if(enc==U"hex") {
        constexpr Text digits=U"0123456789abcdef";
        for(uint8_t c:s) { out+=digits[c>>4]; out+=digits[c&15]; }
    } else {
        for(uint8_t c:s) out+=enc==U"ascii"?c&127:c;
    }
    return string(out);
}
V VM::makeBuffer(std::string_view s) {
    // The input can be a slice of an existing typed array.
    std::string source(s);
    Roots r(ctx);
    V &n=r.keep(fix(source.size()));
    V out=node::allocateBuffer(*this,n,{&n,1},false);
    if(!source.empty()) std::memcpy(node::bytes(out).data(),source.data(),source.size());
    return out;
}

V VM::importMeta(V url) {
    loop->entryURL=utf8(text(url));
    Roots r(ctx);
    V &source=r.keep(url);
    V &meta=r.keep(object());
    field(meta,Proto)=nil;
    define(meta,U"url",source);
    return meta;
}
extern "C" void scheme_js_commonjs(VM &vm) {
    Roots roots(vm.ctx);
    V &module=roots.keep(vm.object());
    V exports=vm.object();
    vm.define(module,U"exports",exports);
    vm.define(*vm.global,U"module",module);
}

extern "C" void scheme_js_clock(VM &vm) {
    static const auto origin=std::chrono::steady_clock::now();
    Roots roots(vm.ctx);
    V &performance=roots.keep(vm.object());
    vm.method(performance,U"now",[](VM &vm,V &,Slots,bool) {
        auto elapsed=std::chrono::steady_clock::now()-origin;
        return vm.ctx->number(std::chrono::duration<double,std::milli>(elapsed).count());
    });
    vm.define(*vm.global,U"performance",performance);
}

static void initProcess(VM &vm,V &process,V &args) {
    Roots roots(vm.ctx);
    Slots values=roots.copy(data(args),size(args));
    // The Scheme command line holds scalar values. The same storage
    // works for BMP text. Expand supplementary characters at the JS
    // boundary so length, indexing and iteration see UTF-16.
    for(V &arg:values) {
        const Text input=text(arg);
        if(std::any_of(input.begin(),input.end(),[](char32_t c){return c>0xffff;})) {
            String units;
            for(char32_t c:input) putUtf16(c,[&](char32_t u){units+=u;});
            arg=vm.string(units);
        }
    }
    args=vm.arrayOf(values);
    vm.define(process,U"argv",args);
    vm.define(*vm.global,U"process",process);
}
static void installProcess(VM &vm,V &process) {
    Roots r(vm.ctx);
    vm.define(process,U"pid",fix(getpid()));
    V &env=r.keep(vm.object());
    for(char **p=environ;*p;p++) {
        std::string_view line(*p);
        auto i=line.find('=');
        if(i==std::string_view::npos) continue;
        V value=vm.string(decode(line.substr(i+1)));
        vm.define(env,decode(line.substr(0,i)),value);
    }
    vm.define(process,U"env",env);
    vm.method(process,U"cwd",[](VM &vm,V &,Slots,bool){
        return vm.string(decode(std::filesystem::current_path().string()));
    });
    vm.method(process,U"exit",[](VM &vm,V &,Slots args,bool)->V{
        V code=at(args);
        if(code==undef) code=vm.get(*vm.processObject,U"exitCode");
        std::exit(int32(vm.numeric(code)));
    },1);
    V &out=r.keep(vm.object()), &err=r.keep(vm.object());
    vm.method(out,U"write",node::output<false>,3);
    vm.method(err,U"write",node::output<true>,3);
    vm.define(process,U"stdout",out);
    vm.define(process,U"stderr",err);
}
extern "C" const HostGlobal scheme_js_process{initProcess,installProcess};

static void initConsole(VM &vm,V &console,V &) {
    console=vm.object();
    V log=vm.builtin(U"log",[](VM &vm,V &,Slots xs,bool) {
        node::consoleLine(vm,std::cout,xs);
        return undef;
    });
    vm.define(console,U"log",log);
    vm.define(*vm.global,U"console",console);
}
static void installConsole(VM &vm,V &console) {
    vm.method(console,U"error",[](VM &vm,V &,Slots args,bool){
        node::consoleLine(vm,std::cerr,args);
        return undef;
    });
}
extern "C" const HostGlobal scheme_js_console{initConsole,installConsole};

void VM::installNode(V &process,V &console) {
    loop=std::make_shared<node::Loop>(*this);
    if(links().modules) links().modules->initWorker(*this);
    if(const char *canBlock=std::getenv("SCHEME_JS_CAN_BLOCK"))
        loop->canBlock=loop->workerId!=0||std::strcmp(canBlock,"0")!=0;
    processObject=scheme_root(ctx);
    ctx->write(V(processObject),*processObject,process);
    if(scheme_js_embed(*this,process)) {
        if(links().binary) links().binary->shared(*this);
        if(links().clone) links().clone(*this);
        return;
    }
    if(links().modules) method(*global,U"require",[](VM &vm,V &,Slots args,bool){
        if(!isStr(at(args))) throw GuestError(ErrorKind::Type,"expected module id");
        return moduleLinks().require(vm,text(args[0]),false);
    },1);
    if(links().process) links().process->standalone(*this,process);
    if(links().console) links().console->standalone(*this,console);
    if(links().binary) {
        links().binary->buffer(*this);
        links().binary->shared(*this);
    }
    if(links().clone) links().clone(*this);
    if(links().url) links().url(*this);
}
extern "C" const Jobs scheme_js_jobs{
    [](VM &vm) { vm.installPromises(); },
    [](VM &vm) { vm.drainJobs(); vm.finishNode(); },
};
void VM::finishNode() {
    loop->run(*this);
    V code=get(*processObject,U"exitCode");
    if(!nullish(code)) {
        int status=int32(numeric(code));
        if(status) std::exit(status);
    }
}
}

namespace js {
extern "C" const BinaryData scheme_js_binary{
    [](VM &vm){ vm.installTypedArrays(); },node::installShared,node::installBuffer
};
}
