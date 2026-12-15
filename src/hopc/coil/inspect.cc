#include "node.hh"
#include "console.hh"
namespace js::node {
namespace {
String quoted(Text s) {
    char32_t q=s.find('\'')==Text::npos?'\'':s.find('"')==Text::npos?'"':
        s.find('`')==Text::npos&&s.find(U"${")==Text::npos?'`':'\'';
    String out(1,q);
    for(char32_t c:s) {
        if(c==q||c=='\\') { out+='\\'; out+=c; }
        else if(c=='\n') out+=U"\\n";
        else if(c=='\r') out+=U"\\r";
        else if(c=='\t') out+=U"\\t";
        else if(c=='\b') out+=U"\\b";
        else if(c=='\f') out+=U"\\f";
        else if(c<32||(c>=127&&c<160)) {
            constexpr Text hex=U"0123456789ABCDEF";
            out+=U"\\x"; out+=hex[c>>4]; out+=hex[c&15];
        } else out+=c;
    }
    out+=q;
    return out;
}
bool identifier(Text key) {
    bool first=true;
    for(auto c:key) {
        if(c!='_'&&c!='$'&&(c<'a'||c>'z')&&(c<'A'||c>'Z')&&(first||c<'0'||c>'9')) return false;
        first=false;
    }
    return !first;
}
struct Inspector {
    VM &vm;
    int depth=2;
    size_t width=80, maximum=100;
    bool hidden=false, compact=true,sorted=false;
    enum { None, GetOnly, Both, SetOnly } getters=None;
    std::vector<V *> ancestors;
    explicit Inspector(VM &vm,V options):vm(vm) {
        if(!jsObject(options)) return;
        Roots r(vm.ctx);
        V &opts=r.keep(options);
        V value=vm.get(opts,U"getters");
        if(value==yes) getters=Both;
        else if(isStr(value)&&text(value)==U"get") getters=GetOnly;
        else if(isStr(value)&&text(value)==U"set") getters=SetOnly;
        value=vm.get(opts,U"depth");
        if(value==nil) depth=INT_MAX;
        else if(isNum(value)) depth=int32(real(value));
        value=vm.get(opts,U"breakLength");
        if(isNum(value)) width=size_t(std::clamp(integral(real(value)),0.,double(UINT32_MAX)));
        value=vm.get(opts,U"maxArrayLength");
        if(value==nil) maximum=UINT32_MAX;
        else if(isNum(value)) maximum=size_t(std::clamp(integral(real(value)),0.,double(UINT32_MAX)));
        hidden=truthy(vm.get(opts,U"showHidden"));
        compact=vm.get(opts,U"compact")!=no;
        sorted=vm.get(opts,U"sorted")==yes;
    }
    String keyName(Key k,unsigned flags) {
        if(vm.symbols.contains(k)) {
            V desc=field(*vm.symbols.at(k),Payload);
            return U"[Symbol("+(desc==undef?String():String(text(desc)))+U")]";
        }
        Text name=vm.names[k];
        if(flags&Hidden) return U"["+String(name)+U"]";
        return identifier(name)?String(name):quoted(name);
    }
    String property(V &x,Key k,unsigned flags,int level) {
        Roots r(vm.ctx);
        if(!(flags&Accessor)) return format(vm.ownData(x,k),level);
        V accessors=vm.slot(x,vm.locate(x,k));
        V getter=field(accessors,0);
        bool setter=callable(field(accessors,1));
        if(!callable(getter)) return U"[Setter]";
        String prefix=setter?U"[Getter/Setter":U"[Getter";
        if(getters==None||(setter&&getters==GetOnly)||(!setter&&getters==SetOnly)) return prefix+U"]";
        V &status=r.keep(vm.protectedCall(getter,x,{}));
        V result=field(status,1);
        if(field(status,0)==no)
            return prefix+U": <Inspection threw ("+String(text(vm.stringOf(result)))+U")>]";
        bool object=jsObject(result)&&!callable(result);
        auto repr=format(result,level);
        return object?prefix+U"] "+repr:prefix+U": "+repr+U"]";
    }
    String format(V input,int level=0) {
        if(isStr(input)) return quoted(text(input));
        if(hasType(input,Type::Symbol)) {
            V desc=field(input,Payload);
            return U"Symbol("+(desc==undef?String():String(text(desc)))+U")";
        }
        if(hasType(input,Type::BigInt)) return String(text(vm.stringOf(input)))+U"n";
        if(isNum(input)&&real(input)==0&&std::signbit(real(input))) return U"-0";
        if(!jsObject(input)||hasType(input,Type::Error)) return String(text(vm.stringOf(input)));
        Roots r(vm.ctx);
        V &x=r.keep(input);
        if(callable(x)) {
            V name=vm.get(x,U"name");
            return isStr(name)&&size(name)?U"[Function: "+String(text(name))+U"]":String(U"[Function (anonymous)]");
        }
        if(hasType(x,Type::Date)&&std::isfinite(real(field(x,Payload)))) {
            V fn=vm.get(x,U"toISOString");
            return String(text(vm.call(fn,x,{})));
        }
        bool array=arrayObject(x)||isView(x);
        if(level>depth) return array?U"[Array]":U"[Object]";
        for(auto *ancestor:ancestors) if(*ancestor==x) return U"[Circular]";
        ancestors.push_back(&x);
        String open=array?U"[":U"{",close=array?U"]":U"}";
        std::vector<String> parts;
        if(array) {
            size_t n=std::min(length(x),maximum);
            if(isView(x)) {
                V ctor=vm.get(x,U"constructor");
                V name=vm.get(ctor,U"name");
                if(isStr(name)) open=String(text(name))+U"("+decode(std::to_string(length(x)))+U") [";
            }
            size_t holes=0;
            auto flush=[&](){
                if(holes) parts.push_back(U"<"+decode(std::to_string(holes))+
                                          (holes==1?U" empty item>":U" empty items>"));
                holes=0;
            };
            for(size_t i=0;i<n;i++) {
                Key k=vm.keyOf(fix(i));
                unsigned flags;
                if(!vm.own(x,k,&flags)) { ++holes; continue; }
                flush();
                parts.push_back(property(x,k,flags,level+1));
            }
            flush();
            if(n<length(x)) parts.push_back(U"... "+decode(std::to_string(length(x)-n))+
                (length(x)-n==1?U" more item":U" more items"));
        }
        V &keys=r.keep(vm.keys(x,hidden,false,true));
        for(size_t i=0;i<length(keys);i++) {
            V key=vm.indexGet(keys,i);
            uint32_t index;
            if(array&&indexOf(key,index)) continue;
            Key k=vm.keyOf(key);
            unsigned flags;
            if(!vm.own(x,k,&flags)) continue;
            auto label=keyName(k,flags);
            parts.push_back(label+U": "+property(x,k,flags,level+1));
        }
        ancestors.pop_back();
        if(parts.empty()) return open+close;
        if(sorted) std::sort(parts.begin(),parts.end());
        // The compact layout reserves ten columns beyond the opening
        // delimiter and charges each property for a comma and a space.
        size_t count=2*level+open.size()+10;
        bool line=compact;
        for(auto &part:parts) {
            count+=part.size()+2;
            if(part.find('\n')!=String::npos) line=false;
        }
        line&=count<=width&&3*parts.size()+2*level+open.size()+10<=width;
        String indent=U"\n"+String(level*2,' ');
        String start=line?U" ":indent+U"  ";
        for(size_t i=0;i<parts.size();i++) {
            if(i) open+=',';
            open+=start;
            open+=parts[i];
        }
        return open+(line?U" ":indent)+close;
    }
};
}
// Console arguments retain their inspected type (including the BigInt
// suffix and the sign of -0). Only top-level strings lose their quotes.
void consoleLine(VM &vm,std::ostream &out,Slots args) {
    Inspector inspect(vm,undef);
    writeConsole(out,args,[&](V x) {
        return isStr(x)?utf8(text(x)):utf8(inspect.format(x));
    });
}
void installUtil(VM &vm,V &exports) {
    vm.method(exports,U"inspect",[](VM &vm,V &,Slots args,bool) {
        Inspector inspector(vm,at(args,1));
        return vm.string(inspector.format(at(args)));
    },2);
}
}
