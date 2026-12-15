#include "links.hh"
#include "node.hh"
#include <unistd.h>
#include <utility>

namespace js::node {
Packet::~Packet() { for(int fd:descriptors) if(fd>=0) ::close(fd); }
namespace {
// The worker is another instance of this exact image. Scalar wire values
// are host endian. Heap pointers, function addresses and JS object layouts
// never cross the channel. Strings preserve unpaired UTF-16 units.
enum class Tag:uint8_t {
    Undefined, Null, False, True, Number, String, BigInt, Reference,
    Object, Array, Map, Set, Date, RegExp, Buffer, Shared, View, TrackingView, Error
};
[[noreturn]] void failed(VM &vm) {
    Roots r(vm.ctx);
    V &err=r.keep(vm.error(ErrorKind::Error,vm.ascii("value could not be cloned")));
    V name=vm.ascii("DataCloneError");
    vm.define(err,U"name",name,Hidden);
    throw Signal{0,err};
}
struct Writer {
    VM &vm;
    Packet &out;
    std::unordered_map<uint32_t,uint32_t> ids;
    template<class T> void put(T v) {
        out.data.append(reinterpret_cast<const char *>(&v),sizeof(v));
    }
    void string(Text s) {
        put(uint32_t(s.size()));
        out.data.append(reinterpret_cast<const char *>(s.data()),s.size()*sizeof(char32_t));
    }
    void write(V value,size_t depth=0) {
        if(value==undef) return put(Tag::Undefined);
        if(value==nil) return put(Tag::Null);
        if(value==yes||value==no) return put(value==yes?Tag::True:Tag::False);
        if(isNum(value)) { put(Tag::Number); return put(real(value)); }
        if(isStr(value)) { put(Tag::String); return string(text(value)); }
        if(hasType(value,Type::BigInt)) { put(Tag::BigInt); return string(text(vm.stringOf(value))); }
        if(!jsObject(value)) failed(vm);
        auto [it,first]=ids.emplace(vm.identityHash(value),uint32_t(ids.size()));
        if(!first) { put(Tag::Reference); return put(it->second); }
        if(depth>=4096) throw GuestError(ErrorKind::Range,"object is too deeply nested to clone");
        Roots r(vm.ctx);
        V &v=r.keep(value);
        switch(type(v)) {
        case Type::Object: case Type::Array: case Type::SparseArray: {
            put(arrayObject(v)?Tag::Array:Tag::Object);
            if(arrayObject(v)) put(uint32_t(length(v)));
            V &keys=r.keep(vm.keys(v));
            size_t offset=out.data.size();
            put(uint32_t(0));
            uint32_t n=0;
            for(size_t i=0;i<length(keys);i++) {
                Key k=vm.keyOf(vm.indexGet(keys,i));
                if(!vm.own(v,k)) continue;
                ++n;
                string(vm.names[k]);
                write(vm.read(v,k),depth+1);
            }
            std::memcpy(out.data.data()+offset,&n,sizeof(n));
            return;
        }
        case Type::Map: case Type::Set: {
            put(type(v)==Type::Map?Tag::Map:Tag::Set);
            V &items=r.keep(vm.collectionSnapshot(v));
            put(uint32_t(length(items)));
            for(size_t i=0;i<length(items);i++) write(vm.indexGet(items,i),depth+1);
            return;
        }
        case Type::Date:
            put(Tag::Date);
            return put(real(field(v,Payload)));
        case Type::RegExp:
            put(Tag::RegExp);
            string(text(field(v,Storage)));
            return string(text(field(v,Payload)));
        case Type::Error:
            put(Tag::Error);
            string(text(vm.stringOf(vm.get(v,U"name"))));
            return string(text(vm.stringOf(vm.get(v,U"message"))));
        case Type::ArrayBuffer:
            put(Tag::Buffer);
            put(uint8_t(immutableBuffer(v)));
            put(uint32_t(length(v)));
            out.data.append(reinterpret_cast<char *>(storageBytes(v)),length(v));
            return;
        case Type::SharedArrayBuffer:
            put(Tag::Shared);
            // The mapping has a fixed capacity. Its live length is in
            // the shared block and can grow during transit.
            put(uint32_t(rawLength(v)));
            out.descriptors.push_back(shareDescriptor(vm,v));
            return;
        case Type::TypedArray:
            put(tracksLength(v)&&growable(field(v,Storage))?Tag::TrackingView:Tag::View);
            put(uint8_t(element(v)));
            put(uint32_t(integer(field(v,Payload))));
            put(uint32_t(length(v)));
            return write(vm.viewBuffer(v),depth+1);
        default: failed(vm);
        }
    }
};
[[noreturn]] void invalid() { throw GuestError(ErrorKind::Error,"invalid worker message"); }
struct Reader {
    VM &vm;
    Packet &in;
    V &objects;
    size_t pos=0,descriptor=0;
    const char *consume(size_t size) {
        if(size>in.data.size()-pos) invalid();
        const char *p=in.data.data()+pos;
        pos+=size;
        return p;
    }
    template<class T> T get() {
        T v;
        std::memcpy(&v,consume(sizeof(T)),sizeof(T));
        return v;
    }
    V string() {
        uint32_t n=get<uint32_t>();
        auto *p=consume(n*sizeof(char32_t));
        V s=vm.ctx->newString(n);
        std::memcpy(data(s),p,n*sizeof(char32_t));
        return s;
    }
    V read(size_t depth=0) {
        Tag tag=get<Tag>();
        switch(tag) {
        case Tag::Undefined: return undef;
        case Tag::Null: return nil;
        case Tag::False: return no;
        case Tag::True: return yes;
        case Tag::Number: return vm.ctx->number(get<double>());
        case Tag::String: return string();
        case Tag::BigInt: return vm.toBigInt(string(),false);
        case Tag::Reference: {
            size_t id=get<uint32_t>();
            if(objects==undef||id>=length(objects)) invalid();
            V v=vm.indexGet(objects,id);
            if(v==undef) invalid();
            return v;
        }
        default: break;
        }
        if(depth>=4096) invalid();
        if(objects==undef) objects=vm.array(0,4);
        uint32_t id=length(objects);
        vm.indexSet(objects,id,undef);
        Roots r(vm.ctx);
        V &v=r.keep(undef);
        switch(tag) {
        case Tag::Object: case Tag::Array: {
            v=tag==Tag::Array?vm.holeyArray(get<uint32_t>()):vm.object(Type::Object,0,4);
            vm.indexSet(objects,id,v);
            uint32_t count=get<uint32_t>();
            for(uint32_t i=0;i<count;i++) {
                Key key=vm.key(text(string()));
                V item=read(depth+1);
                vm.define(v,key,item);
            }
            return v;
        }
        case Tag::Map: case Tag::Set: {
            v=vm.emptyCollection(tag==Tag::Map?Type::Map:Type::Set);
            vm.indexSet(objects,id,v);
            uint32_t count=get<uint32_t>();
            Slots pair=r.slots(tag==Tag::Map?2:1);
            if(count%pair.size()) invalid();
            for(size_t i=0;i<count;i+=pair.size()) {
                for(V &item:pair) item=read(depth+1);
                vm.insertEntry(v,pair);
            }
            return v;
        }
        case Tag::Date: {
            v=vm.object(Type::Date);
            V d=vm.ctx->number(get<double>());
            vm.ctx->write(v,field(v,Payload),d);
            break;
        }
        case Tag::RegExp: {
            Slots args=r.slots(2);
            args[0]=string();
            args[1]=string();
            V ctor=*vm.regexpConstructor;
            v=vm.call(ctor,undef,args,ctor);
            break;
        }
        case Tag::Error: {
            V &name=r.keep(string());
            v=vm.error(ErrorKind::Error,string());
            vm.define(v,U"name",name,Hidden);
            break;
        }
        case Tag::Buffer: {
            bool immutable=get<uint8_t>();
            uint32_t n=get<uint32_t>();
            auto p=consume(n);
            v=vm.newBuffer(n,immutable?yes:nil);
            if(n) std::memcpy(storageBytes(v),p,n);
            break;
        }
        case Tag::Shared:
            if(descriptor>=in.descriptors.size()) invalid();
            v=mapShared(vm,std::exchange(in.descriptors[descriptor++],-1),get<uint32_t>());
            break;
        case Tag::View: case Tag::TrackingView: {
            uint8_t type=get<uint8_t>();
            if(type>=uint8_t(Element::Count)) invalid();
            Slots args=r.slots(3);
            args[1]=fix(get<uint32_t>());
            uint32_t count=get<uint32_t>();
            args[0]=read(depth+1);
            if(!isBuffer(args[0])) invalid();
            if(tag==Tag::TrackingView&&!growable(args[0])) invalid();
            args[2]=tag==Tag::TrackingView?undef:fix(count);
            V ctor=*vm.typedConstructors[type];
            v=vm.call(ctor,undef,args,ctor);
            break;
        }
        default: invalid();
        }
        vm.indexSet(objects,id,v);
        return v;
    }
};
}
Message serialize(VM &vm,V value) {
    auto packet=std::make_unique<Packet>();
    Writer{vm,*packet,{}}.write(value);
    return packet;
}
V deserialize(VM &vm,Packet &packet) {
    Roots r(vm.ctx);
    Reader reader{vm,packet,r.keep(undef)};
    V value=reader.read();
    if(reader.pos!=packet.data.size()||reader.descriptor!=packet.descriptors.size()) invalid();
    return value;
}
void installClone(VM &vm) {
    vm.method(*vm.global,U"structuredClone",[](VM &vm,V &,Slots args,bool) {
        if(args.empty()) throw GuestError(ErrorKind::Type,"structuredClone requires a value");
        if(jsObject(at(args,1))) {
            V transfer=vm.get(args[1],U"transfer");
            if(transfer!=undef&&(!isArray(transfer)||length(transfer))) failed(vm);
        }
        auto packet=serialize(vm,args[0]);
        return deserialize(vm,*packet);
    },1);
}
}

namespace js {
extern "C" void scheme_js_clone(VM &vm) { node::installClone(vm); }
}
