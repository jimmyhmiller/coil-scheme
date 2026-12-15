#include "links.hh"
#include "js.hh"

namespace js {
namespace {
// Only a callable reviver needs the original values and token spans.
// Keep moving values in one rooted Scheme vector. Native metadata holds
// indices only, including the last occurrence of a duplicate key.
struct Snapshot {
    VM &vm;
    V &source, &values;
    struct Span { size_t start,end; };
    std::vector<Span> spans;
    std::unordered_map<uint64_t,uint32_t> entries;
    static constexpr uint32_t missing=UINT32_MAX;
    uint32_t begin(size_t start,uint32_t parent,Key key) {
        if(spans.size()>=missing) throw GuestError(ErrorKind::Range,"too many JSON tokens");
        uint32_t id=uint32_t(spans.size());
        if(id==size(values)) {
            V larger=vm.ctx->vector(2*size(values));
            std::copy_n(data(values),id,data(larger));
            values=larger;
        }
        spans.push_back({start,0});
        if(parent!=missing) entries[uint64_t(parent)<<32|key]=id;
        return id;
    }
    void finish(uint32_t id,size_t end,V value) {
        spans[id].end=end;
        vm.ctx->write(values,field(values,id),value);
    }
    uint32_t child(uint32_t parent,Key key) const {
        if(parent==missing) return missing;
        auto it=entries.find(uint64_t(parent)<<32|key);
        return it==entries.end()?missing:it->second;
    }
};

// The input can move at any allocation. Keep its Scheme root, and
// borrow a character view only between allocations.
struct Parser {
    VM &vm;
    V &source;
    String scratch;
    size_t pos=0;
    Snapshot *snapshot=nullptr;
    std::array<VM::DataEdge,16> recent{};
    Text input() const { return text(source); }
    // Compute locations only on failure. The stored elements already
    // count UTF-16 code units, including each half of a surrogate pair.
    [[noreturn]] void invalid(const char *reason) const {
        auto src=input();
        size_t line=1, start=0;
        for(size_t i=0;i<pos;i++) {
            if(src[i]=='\r'||src[i]=='\n') {
                if(!i||src[i]!='\n'||src[i-1]!='\r') ++line;
                start=i+1;
            }
        }
        throw GuestError(ErrorKind::Syntax,std::string(reason)+" at position "+std::to_string(pos)+
            " (line "+std::to_string(line)+" column "+std::to_string(pos-start+1)+")");
    }
    [[noreturn]] void unexpected() const {
        Text src=input();
        if(pos==src.size()) throw GuestError(ErrorKind::Syntax,"Unexpected end of JSON input");
        char32_t c=src[pos];
        if((c>='0'&&c<='9')||c=='-') invalid("Unexpected number in JSON");
        if(c=='"') invalid("Unexpected string in JSON");
        String message;
        // V8 omits the token prefix for these common string coercions.
        if(src!=U"undefined"&&src!=U"NaN"&&src!=U"Infinity"&&src!=U"[object Object]") {
            message=U"Unexpected token '";
            message+=c;
            message+=U"', ";
        }
        size_t from=0,to=src.size();
        if(to>20) {
            if(pos>=10) { from=pos-10; message+=U"..."; }
            to=std::min(to,pos+10);
        }
        message+='"';
        message+=src.substr(from,to-from);
        message+='"';
        if(to<src.size()) message+=U"...";
        message+=U" is not valid JSON";
        // The excerpt may contain NUL or an isolated surrogate. Preserve
        // both without a conversion through a C string.
        throw Signal{fix(0),vm.error(ErrorKind::Syntax,vm.string(message))};
    }
    char32_t peek() const { return pos<input().size()?input()[pos]:0; }
    bool eat(char32_t c) {
        if(peek()!=c) return false;
        ++pos;
        return true;
    }
    void ws() {
        Text src=input();
        while(pos<src.size()) {
            char32_t ch=src[pos];
            if(ch!=' '&&ch!='\t'&&ch!='\r'&&ch!='\n') break;
            ++pos;
        }
    }
    Text str() {
        if(!eat('"')) invalid("Expected double-quoted property name in JSON");
        Text src=input();
        size_t start=pos;
        while(pos<src.size()) {
            char32_t c=src[pos];
            if(c=='"') {
                Text part=src.substr(start,pos-start);
                ++pos;
                return part;
            }
            if(c=='\\') break;
            if(c<0x20) invalid("Bad control character in string literal in JSON");
            ++pos;
        }
        if(pos==src.size()) invalid("Unterminated string in JSON");
        String &s=scratch;
        s.assign(src.data()+start,pos-start);
        while(!eat('"')) {
            if(pos==src.size()) invalid("Unterminated string in JSON");
            if(peek()<0x20) invalid("Bad control character in string literal in JSON");
            if(!eat('\\')) { s+=input()[pos++]; continue; }
            switch(peek()) {
            case '"': case '/': case '\\': s+=peek(); break;
            case 'b': s+='\b'; break;
            case 'f': s+='\f'; break;
            case 'n': s+='\n'; break;
            case 'r': s+='\r'; break;
            case 't': s+='\t'; break;
            case 'u': {
                char32_t code=0;
                for(int i=0;i<4;i++) {
                    ++pos;
                    auto c=peek();
                    code*=16;
                    if(c>='0'&&c<='9') code+=c-'0';
                    else if(c>='a'&&c<='f') code+=c-'a'+10;
                    else if(c>='A'&&c<='F') code+=c-'A'+10;
                    else invalid("Bad Unicode escape in JSON");
                }
                s+=code;
                break;
            }
            default:
                if(pos==src.size()||peek()>255) unexpected();
                invalid("Bad escaped character in JSON");
            }
            ++pos;
        }
        return s;
    }
    // Learn the last unescaped name after each shape prefix. Verify the
    // entire quoted token and colon before reusing the canonical data edge.
    // A recursive value can update the same cache, so return a copy.
    VM::DataEdge member(int shape) {
        auto &edge=recent[shape&(recent.size()-1)];
        if(edge.from==shape) {
            Text src=input(), name=vm.names[edge.key];
            size_t n=name.size();
            if(src.size()-pos>=n+3&&src[pos]=='"'&&src[pos+1+n]=='"'&&src[pos+2+n]==':'&&
               !std::memcmp(src.data()+pos+1,name.data(),n*sizeof(char32_t))) {
                pos+=n+3;
                return edge;
            }
        }
        size_t start=pos;
        Text name=str();
        bool plain=pos-start==name.size()+2;
        Key key=vm.key(name);
        ws();
        if(!eat(':')) invalid("Expected ':' after property name in JSON");
        auto next=vm.dataEdge(shape,key);
        if(plain) edge=next;
        return next;
    }
    void digits() {
        if(peek()<'0'||peek()>'9') invalid("Exponent part is missing a number in JSON");
        do { ++pos; } while(peek()>='0'&&peek()<='9');
    }
    V literal(Text token,V value) {
        if(!input().substr(pos).starts_with(token)) {
            for(char32_t c:token) if(!eat(c)) unexpected();
        }
        pos+=token.size();
        return value;
    }
    template<bool record=false>
    V value(size_t depth=0,uint32_t parent=Snapshot::missing,Key key=0) {
        if(depth>4096) throw GuestError(ErrorKind::Range,"JSON nesting too deep");
        ws();
        uint32_t id=Snapshot::missing;
        if constexpr(record) id=snapshot->begin(pos,parent,key);
        V result=read<record>(depth,id);
        if constexpr(record) snapshot->finish(id,pos,result);
        return result;
    }
    template<bool record>
    V read(size_t depth,uint32_t id) {
        switch(peek()) {
        case 'n': return literal(U"null",nil);
        case 't': return literal(U"true",yes);
        case 'f': return literal(U"false",no);
        case '"': return vm.string(str());
        case '[': {
            ++pos;
            Roots r(vm.ctx);
            // Small literals fit in a contiguous run of rooted values.
            // Bound retained stack space for arbitrarily long sequences.
            V &result=r.keep(undef);
            V *items=vm.ctx->top();
            size_t n=0;
            ws();
            if(!eat(']')) {
                do {
                    if(n==32&&result==undef) result=vm.arrayOf({items,n});
                    V item=value<record>(depth+1,id,Key(n));
                    if(result==undef) r.keep(item);
                    else vm.indexSet(result,n,item);
                    ++n;
                    ws();
                } while(eat(','));
                if(!eat(']')) invalid("Expected ',' or ']' after array element in JSON");
            }
            return result==undef?vm.arrayOf({items,n}):result;
        }
        case '{': {
            ++pos;
            Roots r(vm.ctx);
            V &result=r.keep(undef);
            V *items=vm.ctx->top();
            int shape=0;
            size_t count=0;
            auto materialize=[&]() {
                V obj=vm.object(Type::Object,shape);
                std::copy_n(items,count,data(obj)+Fields);
                return obj;
            };
            ws();
            if(!eat('}')) {
                if(peek()!='"') invalid("Expected property name or '}' in JSON");
                do {
                    ws();
                    if(count==32&&result==undef) result=materialize();
                    if(result!=undef) {
                        Key k=vm.key(str());
                        ws();
                        if(!eat(':')) invalid("Expected ':' after property name in JSON");
                        V item=value<record>(depth+1,id,k);
                        vm.define(result,k,item);
                    } else {
                        auto edge=member(shape);
                        V item=value<record>(depth+1,id,edge.key);
                        shape=edge.to;
                        // For duplicate keys keep the first position
                        // and overwrite only the previous value.
                        if(edge.slot==count) { r.keep(item); ++count; }
                        else items[edge.slot]=item;
                    }
                    ws();
                } while(eat(','));
                if(!eat('}')) invalid("Expected ',' or '}' after property value in JSON");
            }
            return result==undef?materialize():result;
        }
        default:
            size_t start=pos;
            bool neg=eat('-');
            Text src=input();
            auto digit=[&] { return pos<src.size()&&src[pos]>='0'&&src[pos]<='9'; };
            if(!digit()) {
                if(neg) invalid("No number after minus sign in JSON");
                unexpected();
            }
            size_t begin=pos;
            uint64_t n=src[pos++]-'0';
            if(n) while(digit()) n=n*10+(src[pos++]-'0');
            else if(digit()) unexpected();
            size_t fraction=0;
            if(eat('.')) {
                if(!digit()) invalid("Unterminated fractional number in JSON");
                size_t dot=pos;
                do { n=n*10+(src[pos++]-'0'); } while(digit());
                fraction=pos-dot;
            }
            // For at most 15 digits both operands of the division are exact.
            // Longer significands (where n may have wrapped) and exponents
            // always use the full decimal converter below.
            if(pos-begin<=15+size_t(fraction!=0)&&peek()!='e'&&peek()!='E') {
                if(!fraction) {
                    if(neg&&!n) return vm.ctx->number(-0.);
                    return fix(neg?-int64_t(n):int64_t(n));
                }
                static constexpr double powers[]={1.,1e1,1e2,1e3,1e4,1e5,1e6,1e7,
                    1e8,1e9,1e10,1e11,1e12,1e13,1e14};
                return vm.ctx->number((neg?-double(n):double(n))/powers[fraction]);
            }
            if(eat('e')||eat('E')) {
                if(!eat('+')) eat('-');
                digits();
            }
            auto token=utf8(input().substr(start,pos-start));
            return vm.ctx->number(std::strtod(token.c_str(),nullptr));
        }
    }
};
V revive(Snapshot &snapshot,V &reviver,V container,V key,uint32_t id,size_t depth=0) {
    VM &vm=snapshot.vm;
    if(depth>4096) throw GuestError(ErrorKind::Range,"JSON reviver nesting too deep");
    Roots r(vm.ctx);
    V &obj=r.keep(container);
    Slots args=r.slots(3);
    args[0]=key;
    V &v=args[1], &context=args[2];
    v=vm.get(obj,args[0]);
    context=vm.object(Type::Object,0,1);
    // Earlier callbacks may replace a later primitive, or an entire
    // subtree. In either case the old source no longer applies.
    if(id!=Snapshot::missing&&!sameValue(vm,v,field(snapshot.values,id))) id=Snapshot::missing;
    if(jsObject(v)) {
        bool array=arrayBrand(v);
        V &ks=r.keep(array?undef:vm.keys(v)), &name=r.keep(undef);
        size_t count=array?vm.lengthOf(v):length(ks);
        Slots descriptor=r.slots(DescriptorSize,hole);
        for(size_t i=0;i<count;i++) {
            name=array?vm.stringOf(fix(i)):vm.indexGet(ks,i);
            Key k=vm.keyOf(name);
            uint32_t child=i>=UINT32_MAX?Snapshot::missing:snapshot.child(id,array?Key(i):k);
            V &changed=descriptor[Value];
            changed=revive(snapshot,reviver,v,name,child,depth+1);
            if(changed==undef) vm.remove(v,k,false);
            else {
                descriptor[Writable]=descriptor[Enumerable]=descriptor[Configurable]=yes;
                applyDescriptor(vm,v,k,descriptor,false);
            }
        }
    } else if(id!=Snapshot::missing) {
        auto [begin,end]=snapshot.spans[id];
        V original=vm.string(text(snapshot.source).substr(begin,end-begin));
        vm.define(context,U"source",original);
    }
    return vm.call(reviver,obj,args);
}
V parse(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &input=r.keep(vm.stringOf(at(args)));
    Parser parser{vm,input,{}};
    auto check=[&] {
        parser.ws();
        if(parser.pos!=parser.input().size()) parser.invalid("Unexpected non-whitespace character after JSON");
    };
    if(!callable(at(args,1))) {
        V value=parser.value();
        check();
        return value;
    }
    Snapshot snapshot{vm,input,r.keep(vm.ctx->vector(32)),{},{}};
    parser.snapshot=&snapshot;
    V &value=r.keep(parser.value<true>());
    check();
    V &obj=r.keep(vm.object(Type::Object,0,1));
    vm.define(obj,U"",value);
    V key=vm.ascii("");
    return revive(snapshot,args[1],obj,key,0);
}

V rawJSON(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &input=r.keep(vm.stringOf(at(args)));
    Parser parser{vm,input,{}};
    if(!size(input)) throw GuestError(ErrorKind::Syntax,"Invalid value for JSON.rawJSON");
    switch(parser.peek()) {
    case '{': case '[': case ' ': case '\t': case '\n': case '\r': parser.unexpected();
    }
    parser.value();
    if(parser.pos!=size(input)) throw GuestError(ErrorKind::Syntax,"Invalid value for JSON.rawJSON");
    V &raw=r.keep(vm.object(Type::RawJSON,0,1));
    field(raw,Proto)=nil;
    field(raw,Payload)=input;
    vm.define(raw,U"rawJSON",input,ReadOnly|Permanent);
    return vm.restrictObject(raw,NonExtensible|Sealed|Frozen);
}

template<class Buffer>
void quote(Buffer &out,Text s) {
    static const char32_t *hex=U"0123456789abcdef";
    out+='"';
    size_t start=0;
    for(size_t i=0;i<s.size();i++) {
        char32_t c=s[i];
        if(c>=0x20&&c!='"'&&c!='\\'&&(c<0xd800||c>=0xe000)) continue;
        if(c>=0xd800&&c<0xdc00&&i+1<s.size()&&s[i+1]>=0xdc00&&s[i+1]<0xe000) {
            ++i;
            continue;
        }
        if(i>start) out+=s.substr(start,i-start);
        start=i+1;
        switch(c) {
        case '"': case '\\': out+='\\'; out+=c; break;
        case '\b': out+=U"\\b"; break;
        case '\t': out+=U"\\t"; break;
        case '\n': out+=U"\\n"; break;
        case '\f': out+=U"\\f"; break;
        case '\r': out+=U"\\r"; break;
        default:
            out+=U"\\u";
            for(int shift=12;shift>=0;shift-=4) out+=hex[(c>>shift)&15];
        }
    }
    if(start<s.size()) out+=s.substr(start);
    out+='"';
}
// Keep small outputs local and grow long ones without moving the prefix.
// The final copy goes straight into a Scheme string, even on a GC slow path.
struct JsonBuffer {
    static constexpr size_t blockSize=16384;
    char32_t local[128];
    std::vector<std::unique_ptr<char32_t[]>> blocks;
    char32_t *cursor=local, *end=local+std::size(local);
    void extend() {
        blocks.emplace_back(std::make_unique_for_overwrite<char32_t[]>(blockSize));
        cursor=blocks.back().get();
        end=cursor+blockSize;
    }
    void operator+=(char32_t c) {
        if(cursor==end) extend();
        *cursor++=c;
    }
    void operator+=(Text s) {
        while(!s.empty()) {
            if(cursor==end) extend();
            size_t n=std::min(s.size(),size_t(end-cursor));
            std::memcpy(cursor,s.data(),n*sizeof(char32_t));
            cursor+=n;
            s.remove_prefix(n);
        }
    }
    void ascii(std::string_view s) {
        for(char c:s) *this+=char32_t(c);
    }
    V finish(Context *ctx) const {
        size_t size=std::size(local)+blocks.size()*blockSize-size_t(end-cursor);
        V result=ctx->newString(size);
        auto dest=reinterpret_cast<char32_t *>(data(result));
        auto copy=[&](const char32_t *src,size_t n) {
            n=std::min(n,size);
            std::memcpy(dest,src,n*sizeof(char32_t));
            dest+=n;
            size-=n;
        };
        copy(local,std::size(local));
        for(auto &block:blocks) copy(block.get(),blockSize);
        return result;
    }
};

// This traversal never runs guest code, mutates the input or allocates on
// the Scheme heap. Any unsupported value discards the partial output before
// the observable algorithm starts. Layouts and escaped keys live only for
// this operation. Every occurrence still reads and serializes its own values.
struct PlainWriter {
    struct Member {
        size_t slot;
        uint32_t index;
        String label;
    };
    using Layout=std::vector<Member>;
    VM &vm;
    Key toJSON;
    JsonBuffer out;
    std::vector<V> path;
    std::unordered_map<int,Layout> layouts;
    int recent=-1;
    const Layout *last=nullptr;

    explicit PlainWriter(VM &vm):vm(vm),toJSON(vm.key(U"toJSON")) {}
    const Layout *layout(int id) {
        if(recent==id) return last;
        auto [entry,inserted]=layouts.try_emplace(id);
        auto &members=entry->second;
        if(inserted) {
            auto &shape=vm.shapes[id];
            auto &props=shape.props;
            members.reserve(props.size());
            bool indexed=false;
            size_t slot=0;
            for(auto prop:props) {
                size_t i=slot++;
                if((prop.flags&Hidden)||(shape.hasSymbols&&vm.symbols.contains(prop.key))) continue;
                if(prop.flags&Accessor) return nullptr;
                auto &name=vm.names[prop.key];
                uint32_t index;
                if(indexText(name,index)) indexed=true;
                else index=UINT32_MAX;
                auto &member=members.emplace_back(Member{i,index,{}});
                quote(member.label,name);
                member.label+=':';
            }
            if(indexed) std::stable_sort(members.begin(),members.end(),
                [](auto &a,auto &b){return a.index<b.index;});
        }
        recent=id;
        return last=&members;
    }
    bool ordinary(V obj) const {
        // Include non-enumerable toJSON and check the actual prototype
        // chain. Looking through a proxy could execute an arbitrary trap.
        for(unsigned i=0;obj!=nil;++i) {
            if(i>8||!(hasType(obj,Type::Object)||isArray(obj))) return false;
            if((field(obj,ShapeId)&keyMask(toJSON))&&vm.shape(obj).find(toJSON)>=0) return false;
            obj=field(obj,Proto);
        }
        return true;
    }
    bool write(V v) {
        if(isFix(v)) {
            char digits[32];
            auto end=std::to_chars(digits,digits+sizeof(digits),integer(v)).ptr;
            out.ascii({digits,size_t(end-digits)});
        } else if(v==nil) out+=U"null";
        else if(v==yes) out+=U"true";
        else if(v==no) out+=U"false";
        else if(isStr(v)) quote(out,text(v));
        else if(isNum(v)) {
            if(std::isfinite(real(v))) out.ascii(decimal(real(v)));
            else out+=U"null";
        } else if(hasType(v,Type::RawJSON)) out+=text(field(v,Payload));
        else {
            if(!ordinary(v)||path.size()>=256||std::find(path.begin(),path.end(),v)!=path.end()) return false;
            path.push_back(v);
            if(isArray(v)) {
                V store=field(v,Storage);
                size_t n=length(v);
                if((field(v,ShapeId)&specialArrayBit)||!is(store,SC_KIND_VECTOR)||size(store)<n) return false;
                out+='[';
                for(size_t i=0;i<n;i++) {
                    V item=field(store,i);
                    if(item==hole) return false;
                    if(i) out+=',';
                    if(item==undef||hasType(item,Type::Symbol)) out+=U"null";
                    else if(!write(item)) return false;
                }
                out+=']';
            } else {
                if(hasType(field(v,Payload),Type::BigInt)) return false;
                auto *members=layout(shapeIndex(field(v,ShapeId)));
                if(!members) return false;
                out+='{';
                bool comma=false;
                for(auto &member:*members) {
                    V item=vm.slot(v,member.slot);
                    if(item==undef||hasType(item,Type::Symbol)) continue;
                    if(comma) out+=',';
                    out+=member.label;
                    if(!write(item)) return false;
                    comma=true;
                }
                out+='}';
            }
            path.pop_back();
        }
        return true;
    }
};
struct Writer {
    VM &vm;
    V &replacer;
    String gap,out;
    std::vector<V *> path;
    std::vector<String> names;
    bool filterKeys=false;
    void init(V spaceValue) {
        Roots r(vm.ctx);
        V &space=r.keep(spaceValue);
        filterKeys=!callable(replacer)&&arrayBrand(replacer);
        if(filterKeys) {
            size_t n=vm.count(replacer);
            for(size_t i=0;i<n;i++) {
                V elem=vm.indexGet(replacer,i);
                if(!isStr(elem)&&!isNum(elem)&&!hasType(elem,Type::String)&&!hasType(elem,Type::Number)) continue;
                String name(text(vm.stringOf(elem)));
                if(std::find(names.begin(),names.end(),name)==names.end()) names.push_back(name);
            }
        }
        if(hasType(space,Type::String)) space=vm.stringOf(space);
        else if(hasType(space,Type::Number)) space=vm.ctx->number(vm.numeric(space));
        if(isStr(space)) gap=text(space).substr(0,10);
        else if(isNum(space)) gap.assign(size_t(std::clamp(integral(real(space)),0.,10.)),U' ');
    }
    void newline() {
        if(gap.empty()) return;
        out+='\n';
        for(size_t i=0;i<path.size();i++) out+=gap;
    }
    bool write(V parent,V name,V value) {
        Roots r(vm.ctx);
        V &container=r.keep(parent);
        Slots args=r.slots(2);
        args[0]=name;
        V &v=args[1];
        v=value;
        if(jsObject(v)||hasType(v,Type::BigInt)) {
            V fn=vm.get(v,U"toJSON");
            if(callable(fn)) v=vm.call(fn,v,args.first(1));
        }
        if(callable(replacer)) v=vm.call(replacer,container,args);
        if(hasType(v,Type::String)) v=vm.stringOf(v);
        else if(hasType(v,Type::Number)) v=vm.ctx->number(vm.numeric(v));
        else if(hasType(v,Type::Boolean)||(hasType(v,Type::Object)&&hasType(field(v,Payload),Type::BigInt)))
            v=field(v,Payload);
        if(v==nil) out+=U"null";
        else if(v==yes) out+=U"true";
        else if(v==no) out+=U"false";
        else if(hasType(v,Type::RawJSON)) out+=text(field(v,Payload));
        else if(isStr(v)) quote(out,text(v));
        else if(isNum(v)) {
            if(!std::isfinite(real(v))) out+=U"null";
            else out+=text(vm.stringOf(v));
        } else if(hasType(v,Type::BigInt)) throw GuestError(ErrorKind::Type,"cannot serialize BigInt");
        else if(!jsObject(v)||callable(v)) return false;
        else {
            for(V *x:path) if(*x==v) throw GuestError(ErrorKind::Type,"circular JSON value");
            if(path.size()>4096) throw GuestError(ErrorKind::Range,"JSON nesting too deep");
            path.push_back(&v);
            bool array=arrayBrand(v), filter=!array&&filterKeys;
            V &ks=r.keep(array||filter?undef:vm.keys(v)), &k=r.keep(undef);
            size_t n=array?vm.count(v):filter?names.size():length(ks);
            out+=array?'[':'{';
            bool comma=false;
            for(size_t i=0;i<n;i++) {
                size_t start=out.size();
                if(comma) out+=',';
                newline();
                if(array) {
                    k=vm.stringOf(fix(i));
                    V item=vm.indexGet(v,i);
                    if(!write(v,k,item)) out+=U"null";
                } else {
                    k=filter?vm.string(names[i]):vm.indexGet(ks,i);
                    quote(out,text(k));
                    out+=':';
                    if(!gap.empty()) out+=' ';
                    V item=vm.get(v,k);
                    if(!write(v,k,item)) { out.resize(start); continue; }
                }
                comma=true;
            }
            path.pop_back();
            if(comma) newline();
            out+=array?']':'}';
        }
        return true;
    }
};
V stringify(VM &vm,V &,Slots args,bool) {
    // Primitives with omitted or undefined options have no replacer. Strings that
    // need no escapes can go directly into the final Scheme allocation.
    if(at(args,1)==undef&&at(args,2)==undef) {
        V value=at(args);
        if(isStr(value)) {
            auto input=text(value);
            if(std::none_of(input.begin(),input.end(),[](char32_t c){
                return c<32||c=='"'||c=='\\'||(c>=0xd800&&c<0xe000);
            })) {
                size_t n=input.size();
                V result=vm.ctx->newString(n+2);
                auto dst=reinterpret_cast<char32_t *>(data(result));
                dst[0]=dst[n+1]='"';
                if(n) std::memcpy(dst+1,text(args[0]).data(),n*sizeof(char32_t));
                return result;
            }
        }
        if(isNum(value)&&!std::isfinite(real(value))) return vm.ascii("null");
        if(isNum(value)||value==yes||value==no||value==nil) return vm.stringOf(value);
        if(value==undef||hasType(value,Type::Symbol)) return undef;
        if(hasType(value,Type::Object)||isArray(value)) {
            PlainWriter writer(vm);
            if(writer.write(value)) return writer.out.finish(vm.ctx);
        }
    }
    Roots r(vm.ctx);
    V &replacer=r.keep(at(args,1)), &space=r.keep(at(args,2));
    Writer writer{vm,replacer,{},{},{},{}};
    writer.init(space);
    V &parent=r.keep(undef);
    if(callable(replacer)) {
        parent=vm.object(Type::Object,0,1);
        vm.define(parent,U"",at(args));
    }
    V key=vm.ascii("");
    if(!writer.write(parent,key,at(args))) return undef;
    return vm.string(writer.out);
}
} // namespace

// A JSON module uses the intrinsic parser even if guest code has
// replaced JSON.parse. As with JSON.parse, the result is mutable.
V VM::parseJsonModule(V source) {
    V receiver=undef;
    return parse(*this,receiver,{&source,1},false);
}
void VM::installJson() {
    Roots r(ctx);
    V &json=r.keep(object(Type::Object,0,5));
    V tag=ascii("JSON");
    define(json,tagKey,tag,Hidden|ReadOnly);
    method(json,U"parse",parse,2);
    method(json,U"stringify",stringify,3);
    method(json,U"rawJSON",rawJSON,1);
    method(json,U"isRawJSON",[](VM &,V &,Slots args,bool) {
        return boolean(hasType(at(args),Type::RawJSON));
    },1);
    define(*global,U"JSON",json,Hidden);
}
}

namespace js {
extern "C" void scheme_js_json(VM &vm) { vm.installJson(); }
}
