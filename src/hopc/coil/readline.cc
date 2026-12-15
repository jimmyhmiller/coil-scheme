#include "node.hh"
#include <chrono>

namespace js::node {
namespace {
enum { Carry, PreviousCR, Delay, Input, Done, Fields };
int64_t now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
V finish(VM &vm,V &obj,Slots,bool) {
    checkKind(obj,Kind::Lines);
    if(state(obj,Done)!=yes) {
        state(obj,Done)=yes;
        state(obj,Input)=undef;
        emit(vm,obj,U"close");
    }
    return undef;
}
void line(VM &vm,V &obj,std::string_view s) {
    Roots r(vm.ctx);
    V &v=r.keep(vm.decodeBytes(s,U"utf8"));
    emit(vm,obj,U"line",{&v,1});
}
void append(std::string &out,V v) {
    if(isStr(v)) out+=utf8(text(v));
    else {
        auto b=bytes(v);
        out.append(reinterpret_cast<char *>(b.data()),b.size());
    }
}
V inputData(VM &vm,V &obj,Slots args,bool) {
    if(state(obj,Done)==yes) return undef;
    // CR and LF are single bytes in UTF-8. Keep the unfinished bytes
    // undecoded so even a chunk cut through a multi-byte unit is lossless.
    std::string data;
    if(state(obj,Carry)!=undef) append(data,state(obj,Carry));
    append(data,at(args));
    if(data.empty()) return undef;
    size_t start=0;
    if(isFix(state(obj,PreviousCR))&&data[0]=='\n'&&
       now()-integer(state(obj,PreviousCR))<=real(state(obj,Delay))) ++start;
    state(obj,PreviousCR)=undef;
    state(obj,Carry)=undef;
    std::string_view s(data);
    for(size_t i=start;i<s.size();i++) {
        if(s[i]!='\r'&&s[i]!='\n') continue;
        line(vm,obj,s.substr(start,i-start));
        if(state(obj,Done)==yes) return undef;
        if(s[i]=='\r') {
            if(i+1==s.size()) state(obj,PreviousCR)=fix(now());
            else if(s[i+1]=='\n') ++i;
        }
        start=i+1;
    }
    if(start<s.size()) {
        V tail=vm.makeBuffer(s.substr(start));
        setState(vm,obj,Carry,tail);
    }
    return undef;
}
V inputEnd(VM &vm,V &obj,Slots,bool) {
    if(state(obj,Done)!=yes&&state(obj,Carry)!=undef) {
        std::string data;
        append(data,state(obj,Carry));
        state(obj,Carry)=undef;
        line(vm,obj,data);
    }
    return finish(vm,obj,{},false);
}
V inputError(VM &vm,V &obj,Slots args,bool) {
    emit(vm,obj,U"error",args);
    return undef;
}
V create(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &opts=r.keep(at(args));
    bool direct=hasType(opts,Type::EventEmitter);
    V &input=r.keep(direct?opts:vm.get(opts,U"input"));
    if(!hasType(input,Type::EventEmitter)) throw GuestError(ErrorKind::Type,"expected an input stream");
    V proto=emitterProto(vm,U"readline",U"Interface");
    V &obj=r.keep(emitter(vm,Kind::Lines,Fields,proto));
    setState(vm,obj,Input,input);
    V delay=direct?undef:vm.get(opts,U"crlfDelay");
    if(!isNum(delay)||!(real(delay)>=100)) delay=fix(100);
    setState(vm,obj,Delay,delay);
    listen(vm,input,U"data",vm.capture(inputData,obj,1));
    listen(vm,input,U"end",vm.capture(inputEnd,obj,0),true);
    listen(vm,input,U"error",vm.capture(inputError,obj,1));
    return obj;
}
}
void installLines(VM &vm,V &exports) {
    Roots r(vm.ctx);
    V &proto=r.keep(emitterClass(vm,exports,U"Interface",create));
    vm.method(proto,U"close",finish);
    vm.method(exports,U"createInterface",create,1);
}
}
