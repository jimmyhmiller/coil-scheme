#include "links.hh"
#include "node.hh"
extern "C" {
#include <ada_c.h>
}

namespace js::node {
namespace {
std::string copy(ada_string s) { return {s.data,s.length}; }
struct Parsed {
    ada_url url;
    explicit Parsed(std::string_view input,const std::string *base=nullptr):
        url(base?ada_parse_with_base(input.data(),input.size(),base->data(),base->size()):
                 ada_parse(input.data(),input.size())) {
        if(!ada_is_valid(url)) {
            ada_free(url);
            throw GuestError(ErrorKind::Type,"invalid URL");
        }
    }
    Parsed(const Parsed &)=delete;
    ~Parsed() { ada_free(url); }
};
void check(V url) {
    if(!hasType(url,Type::URL)) throw GuestError(ErrorKind::Type,"invalid URL receiver");
}
V href(VM &,V &self,Slots,bool) {
    check(self);
    return field(self,Payload);
}
V store(VM &vm,V &self,ada_url url) {
    V value=vm.string(decode(copy(ada_get_href(url))));
    vm.ctx->write(self,field(self,Payload),value);
    return self;
}
V construct(VM &vm,V &,Slots args,bool create) {
    if(!create) throw GuestError(ErrorKind::Type,"URL requires new");
    auto input=utf8(text(vm.stringOf(at(args))));
    std::string base;
    if(at(args,1)!=undef) base=utf8(text(vm.stringOf(args[1])));
    Parsed parsed(input,at(args,1)==undef?nullptr:&base);
    Roots r(vm.ctx);
    V &out=r.keep(vm.object(Type::URL));
    return store(vm,out,parsed.url);
}
template<auto get> V component(VM &vm,V &self,Slots,bool) {
    check(self);
    Parsed p(utf8(text(field(self,Payload))));
    return vm.string(decode(copy(get(p.url))));
}
V origin(VM &vm,V &self,Slots,bool) {
    check(self);
    Parsed p(utf8(text(field(self,Payload))));
    auto s=ada_get_origin(p.url);
    auto value=decode({s.data,s.length});
    ada_free_owned_string(s);
    return vm.string(value);
}
template<auto set> V update(VM &vm,V &self,Slots args,bool) {
    check(self);
    std::string input=utf8(text(vm.stringOf(at(args))));
    Parsed p(utf8(text(field(self,Payload))));
    if constexpr(std::is_same_v<decltype(set(p.url,input.data(),input.size())),bool>) {
        bool ok=set(p.url,input.data(),input.size());
        if(!ok&&set==ada_set_href) throw GuestError(ErrorKind::Type,"invalid URL");
    } else set(p.url,input.data(),input.size());
    store(vm,self,p.url);
    return undef;
}
}
std::string requestURL(VM &vm,V url) {
    Parsed p(utf8(text(vm.stringOf(url))));
    if(ada_has_credentials(p.url)) throw GuestError(ErrorKind::Type,"request URL contains credentials");
    return copy(ada_get_href(p.url));
}
std::string fileName(VM &vm,V url) {
    Parsed p(utf8(text(vm.stringOf(url))));
    if(copy(ada_get_protocol(p.url))!="file:"||ada_get_hostname(p.url).length)
        throw GuestError(ErrorKind::Type,"expected a local file URL");
    auto path=copy(ada_get_pathname(p.url));
    std::string result;
    for(size_t i=0;i<path.size();i++) {
        if(path[i]!='%') { result.push_back(path[i]); continue; }
        unsigned n=0;
        if(i+2>=path.size()||
           std::from_chars(&path[i+1],path.data()+i+3,n,16).ptr!=path.data()+i+3||n=='/'||!n)
            throw GuestError(ErrorKind::Type,"invalid file URL");
        result.push_back(char(n));
        i+=2;
    }
    return result;
}
void installURL(VM &vm) {
    Roots r(vm.ctx);
    V &ctor=r.keep(vm.constructor(Type::URL,U"URL",construct));
    V &proto=*vm.protos[int(Type::URL)];
    V &tag=r.keep(vm.ascii("URL"));
    vm.define(proto,vm.tagKey,tag,ReadOnly|Hidden);
    vm.method(ctor,U"canParse",[](VM &vm,V &,Slots args,bool) {
        auto s=utf8(text(vm.stringOf(at(args))));
        if(at(args,1)==undef) return boolean(ada_can_parse(s.data(),s.size()));
        auto b=utf8(text(vm.stringOf(args[1])));
        return boolean(ada_can_parse_with_base(s.data(),s.size(),b.data(),b.size()));
    },1);
    vm.method(proto,U"toString",href);
    vm.method(proto,U"toJSON",href);
    auto part=[&](Text name,Native read,Native write) {
        Roots scope(vm.ctx);
        V &getter=scope.keep(vm.builtin(name,read));
        V setter=write?vm.builtin(name,write,1):undef;
        vm.accessor(proto,vm.key(name),getter,setter,0);
    };
    part(U"href",href,update<ada_set_href>);
    part(U"origin",origin,nullptr);
    part(U"protocol",component<ada_get_protocol>,update<ada_set_protocol>);
    part(U"username",component<ada_get_username>,update<ada_set_username>);
    part(U"password",component<ada_get_password>,update<ada_set_password>);
    part(U"host",component<ada_get_host>,update<ada_set_host>);
    part(U"hostname",component<ada_get_hostname>,update<ada_set_hostname>);
    part(U"port",component<ada_get_port>,update<ada_set_port>);
    part(U"pathname",component<ada_get_pathname>,update<ada_set_pathname>);
    part(U"search",component<ada_get_search>,update<ada_set_search>);
    part(U"hash",component<ada_get_hash>,update<ada_set_hash>);
}
}

namespace js {
extern "C" void scheme_js_url(VM &vm) { node::installURL(vm); }
}
