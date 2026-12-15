#include "links.hh"
#include "js.hh"
#include <charconv>
#include "regexp-fast.hh"
#include "regexp-dfa.hh"
#include "regexp-ordered.hh"
#include "regexp-filter.hh"
#define PCRE2_CODE_UNIT_WIDTH 32
#include <pcre2.h>
#include "regexp-names.hh"
#include "regexp-ecma.hh"

namespace js {
PatternTree::Mask PatternTree::property(Text escape) {
    size_t pos=2;
    auto chars=RegExpSets::propertySet(escape,pos);
    Mask result;
    for(unsigned c=0;c<128;c++) result[c]=chars.contains(c)!=(escape[1]=='P');
    return result;
}
namespace {
bool asciiSubject(Text s) {
    size_t i=0;
#if defined(__ARM_NEON)
    uint32x4_t bits=vdupq_n_u32(0);
    for(;i+4<=s.size();i+=4) {
        uint32x4_t block;
        std::memcpy(&block,s.data()+i,sizeof(block));
        bits=vorrq_u32(bits,block);
    }
    if(vmaxvq_u32(bits)>127) return false;
#endif
    for(;i<s.size();i++) if(s[i]>127) return false;
    return true;
}
// A single match can borrow PCRE's output until the next search. Only
// operations retaining multiple results across JS callbacks copy it.
using Match=std::span<size_t>;
constexpr size_t none=PCRE2_UNSET;
PCRE2_SPTR units(Text x) { return reinterpret_cast<PCRE2_SPTR>(x.data()); }
bool surrogatePair(Text s,size_t i) {
    return i+1<s.size()&&s[i]>=0xd800&&s[i]<0xdc00&&s[i+1]>=0xdc00&&s[i+1]<0xe000;
}
String codepoints(Text s,std::vector<size_t> *map=nullptr) {
    String result;
    if(map) map->push_back(0);
    for(size_t i=0;i<s.size();i++) {
        char32_t c=s[i];
        if(surrogatePair(s,i)) c=0x10000+((c-0xd800)<<10)+s[++i]-0xdc00;
        result+=c;
        if(map) map->push_back(i+1);
    }
    return result;
}
// PCRE's newline conventions all differ from ECMAScript's four
// individual line terminators. Translate just the affected constructs,
// keeping escaped punctuation and character classes intact.
String lineSyntax(Text source,bool multiline,bool dotAll) {
    String result;
    bool inClass=false;
    for(size_t i=0;i<source.size();++i) {
        char32_t c=source[i];
        if(c=='\\'&&i+1<source.size()) {
            result+=c;
            result+=source[++i];
            continue;
        }
        if(inClass) {
            // POSIX classes and collating elements have no special
            // meaning in ECMAScript. Preserve the literal range endpoints.
            if(c=='['||c=='.'||c==':'||c=='=') result+='\\';
            result+=c;
            inClass=c!=']';
            continue;
        }
        if(c=='[') inClass=true;
        if(c=='.'&&!dotAll) result+=U"[^\r\n\u2028\u2029]";
        else if(c=='^'&&multiline) result+=U"(?:\\A|(?<=[\r\n\u2028\u2029]))";
        else if(c=='$'&&multiline) result+=U"(?=[\r\n\u2028\u2029]|\\z)";
        else result+=c;
    }
    return result;
}
struct Pattern {
    pcre2_code *code=nullptr;
    pcre2_match_data *data=nullptr;
    std::unique_ptr<ECMAPattern> ecma;
    std::vector<size_t> saved;
    Match offsets;
    bool global,sticky,unicode,indices,anchored=false,asciiOnly=false;
    uint32_t minimum=0, initial=UINT32_MAX;
    const uint8_t *firstSet=nullptr;
    std::unique_ptr<LinearPattern> linear;
    std::unique_ptr<OnePassPattern> onePass;
    std::unique_ptr<OrderedPattern> ordered;
    RegExpFilter filter;
    std::vector<std::pair<String,size_t>> groups;
    Pattern(Text source,Text flags) {
        auto has=[&](char32_t c){return flags.find(c)!=Text::npos;};
        global=has('g'); sticky=has('y'); unicode=has('u')||has('v'); indices=has('d');
        String unnamed;
        if(source.find(U"(?<")!=Text::npos||source.find(U"\\k")!=Text::npos) {
            unnamed=CaptureNames::rewrite(source,unicode,has('v'),groups);
            source=unnamed;
        }
        uint32_t options=PCRE2_ALT_BSUX|PCRE2_MATCH_UNSET_BACKREF|PCRE2_ALLOW_EMPTY_CLASS;
        if(has('m')) options|=PCRE2_MULTILINE;
        else options|=PCRE2_DOLLAR_ENDONLY;
        if(has('s')) options|=PCRE2_DOTALL;
        String expanded;
        if(unicode) {
            expanded=codepoints(source);
            if(has('v')) expanded=RegExpSets(expanded,has('i')).rewrite();
            source=expanded;
        }
        // Parse the ECMAScript grammar before selecting an accelerator.
        // PCRE accepts extensions such as atomic groups and possessive
        // repeats that a JS constructor must reject.
        auto program=std::make_unique<ECMAPattern>(source,flags,!groups.empty());
        if(!has('v')) linear=LinearPattern::compile(source,flags,program->outputs/2);
        if(!linear) {
            try {
                PatternTree tree;
                unsigned root=tree.parse(source,flags,program->outputs/2);
                asciiOnly=tree.hasProperty;
                if(!unicode) onePass=OnePassPattern::compile(tree,root);
                ordered=OrderedPattern::compile(tree,root);
            } catch(PatternTree::Unsupported) {
                // Counts, syntax or program size outside the bounded subset.
            }
        }
        auto useProgram=[&] {
            anchored=program->summary.anchored;
            minimum=program->summary.minimum;
            if(!linear) filter.compile(program->summary,anchored);
            saved.resize(program->outputs);
            offsets=saved;
            ecma=std::move(program);
        };
        // These fast matchers implement JS semantics themselves. On a
        // miss outside their alphabet or budget, fall back to the full
        // ECMAScript program for constructs with different PCRE semantics.
        if(program->required) { useProgram(); return; }
        auto context=pcre2_compile_context_create(nullptr);
        pcre2_set_compile_extra_options(context,unicode?PCRE2_EXTRA_ALT_BSUX:PCRE2_EXTRA_BAD_ESCAPE_IS_LITERAL);
        int error;
        size_t offset;
        String syntax=lineSyntax(source,has('m'),has('s'));
        code=pcre2_compile(units(syntax),syntax.size(),options,&error,&offset,context);
        pcre2_compile_context_free(context);
        if(!code) { useProgram(); return; }
        data=pcre2_match_data_create_from_pattern(code,nullptr);
        offsets={pcre2_get_ovector_pointer(data),2*pcre2_get_ovector_count(data)};
        uint32_t allOptions=0,firstType=0;
        pcre2_pattern_info(code,PCRE2_INFO_ALLOPTIONS,&allOptions);
        pcre2_pattern_info(code,PCRE2_INFO_MINLENGTH,&minimum);
        anchored=(allOptions&PCRE2_ANCHORED)!=0;
        if(!linear) filter.compile(program->summary,anchored);
        if(anchored) pcre2_pattern_info(code,PCRE2_INFO_FIRSTBITMAP,&firstSet);
        if(anchored||(unicode&&ordered)) {
            pcre2_pattern_info(code,PCRE2_INFO_FIRSTCODETYPE,&firstType);
            if(firstType==1&&!has('i')) pcre2_pattern_info(code,PCRE2_INFO_FIRSTCODEUNIT,&initial);
        }
    }
    // A one-row table can only reject. In Unicode mode an ASCII
    // initial code unit is also a whole code point. Surrogate pairs
    // always go through the ordinary code-point conversion instead.
    V prefixTable(Context *ctx,int integerMask=-1) const {
        if((!anchored&&integerMask<0)||global||sticky) return no;
        std::array<uint8_t,128> row{};
        bool useful=false;
        for(unsigned c=0;c<row.size();++c) {
            bool allowed=(initial==UINT32_MAX||initial==c)&&
                (!firstSet||(firstSet[c>>3]&(1u<<(c&7))))&&filter.mayStart(c)&&
                (!ordered||unicode||ordered->mayStart(c));
            if(!allowed) { row[c]=1; useful=true; }
        }
        // Bit 0 of every entry is reserved for string rejection.
        // Entry zero also has a validity bit and both answers for
        // the optional test on the sign of a safe decimal integer.
        if(integerMask>=0) row[0]|=8|(integerMask<<1);
        // A non-Unicode minimum is in UTF-16 units. Saturating only
        // weakens this rejection test. Preserve the low bit at U+0001.
        if(!unicode&&minimum>1) {
            row[1]|=std::min(minimum,127u)<<1;
            useful=true;
        }
        if(!useful&&integerMask<0) return no;
        V v=ctx->allocate(SC_KIND_BYTEVECTOR,row.size(),1+row.size()/sizeof(V));
        std::memcpy(sc::data(v),row.data(),row.size());
        return v;
    }
    ~Pattern() {
        pcre2_match_data_free(data);
        pcre2_code_free(code);
    }
    template<bool test=false>
    bool search(Text s,size_t offset,Match &match,bool anchor=false) const {
        if(offset>s.size()) return false;
        if(!unicode&&s.size()-offset<minimum) return false;
        if(linear) {
            match=offsets;
            return linear->search(s,offset,sticky||anchor,match);
        }
        if(onePass) {
            int result;
            if(test&&onePass->fullMatch()) {
                result=onePass->test(s,offset);
                // Only a full-string expression fixes the end in advance.
                if(result==1) offsets[1]=s.size();
            } else result=onePass->search(s,offset,sticky||anchor,offsets,test);
            if(result>=0) { match=offsets; return result!=0; }
        }
        if(anchored&&offset<s.size()&&(!unicode||s[offset]<128)) {
            char32_t c=s[offset];
            if(initial!=UINT32_MAX&&c!=initial) return false;
            if(firstSet&&c<128&&!(firstSet[c>>3]&(1u<<(c&7)))) return false;
        }
        if(!filter.possible(s,offset)) return false;
        // A required ASCII initial is also a UTF-16 code unit. Skip
        // impossible starts before converting a non-ASCII subject.
        if(unicode&&!anchored&&initial<128) {
            size_t found=s.find(initial,offset);
            if(found==Text::npos||((sticky||anchor)&&found!=offset)) return false;
            offset=found;
        }
        bool wide=unicode&&!asciiSubject(s);
        if(ordered&&!wide) {
            int result=ordered->search(s,offset,anchored||sticky||anchor,offsets);
            if(result>=0) { match=offsets; return result!=0; }
        }
        String converted;
        std::vector<size_t> map;
        if(wide&&std::any_of(s.begin(),s.end(),[](char32_t c){return c>=0xd800&&c<0xdc00;})) {
            converted=codepoints(s,&map);
            s=converted;
            offset=std::upper_bound(map.begin(),map.end(),offset)-map.begin()-1;
        }
        // Without a property escape the ordered alphabet distinguishes
        // every non-ASCII class the parser admits. Match code points and
        // convert all saved capture boundaries back to UTF-16 indices.
        if(ordered&&wide&&!asciiOnly) {
            int result=ordered->search(s,offset,anchored||sticky||anchor,offsets);
            if(!result) return false;
            if(result>0) {
                match=offsets;
                if(!map.empty()) for(size_t &i:match) if(i!=none) i=map[i];
                return true;
            }
        }
        if(ecma) {
            if(!ecma->search(s,offset,sticky||anchor,offsets)) return false;
        } else {
            int n=pcre2_match(code,units(s),s.size(),offset,sticky||anchor?PCRE2_ANCHORED:0,data,nullptr);
            if(n==PCRE2_ERROR_NOMATCH) return false;
            if(n<0) throw std::runtime_error("RegExp match error "+std::to_string(n));
        }
        match=offsets;
        if(!map.empty()) for(size_t &i:match) if(i!=none) i=map[i];
        return true;
    }
    size_t advance(Text s,size_t i) const { return i+(unicode&&surrogatePair(s,i)?2:1); }
};
// Only compiled patterns are cached. RegExp objects, lastIndex, input and
// match results belong to the program and have independent lifetimes.
struct PatternCache {
    static constexpr size_t capacity=512;
    std::unordered_map<String,size_t> lookup;
    std::array<std::shared_ptr<Pattern>,capacity> slots;
    std::array<String,capacity> keys;
    size_t next=1;
    std::array<size_t,capacity> plans{};
    // Reuse only the compiled transition table, with its own generation
    // check. A live RegExp retains its own reference across cache eviction.
    void attach(VM &vm,V &rx) {
        const auto &pat=get(rx);
        size_t id=integer(field(rx,Extra)), i=id%capacity;
        if(plans[i]!=id) {
            V code=no;
            int mask=-1;
            if(!pat->sticky&&!pat->global) {
                if(pat->onePass) code=pat->onePass->asciiTable(vm.ctx);
                else if(pat->linear) {
                    code=pat->linear->singleUnitPlan();
                    if(code==no) mask=pat->linear->integerPlan();
                }
            }
            if(code==no) code=pat->prefixTable(vm.ctx,mask);
            if(code==no&&!pat->global&&!pat->sticky&&!pat->anchored)
                code=pat->filter.asciiTable(vm.ctx);
            V table=*vm.regexpPrograms;
            vm.ctx->write(table,field(table,i),code);
            plans[i]=id;
        }
        // Count is class-specific. For RegExp it holds an immutable
        // multi-row DFA, a single rejection row with optional integer
        // answers, packed search units or false.
        vm.ctx->write(rx,field(rx,Length),field(*vm.regexpPrograms,i));
    }
    const std::shared_ptr<Pattern> &get(V rx) {
        size_t id=integer(field(rx,Extra));
        if(id&&id+capacity>=next) return slots[id%capacity];
        return refresh(rx);
    }
    [[gnu::noinline]] const std::shared_ptr<Pattern> &refresh(V rx) {
        size_t id;
        Text pattern=text(field(rx,Storage)), flags=text(field(rx,Payload));
        String key(flags);
        key+=':';
        key+=pattern;
        if(auto it=lookup.find(key);it!=lookup.end()) id=it->second;
        else {
            auto compiled=std::make_shared<Pattern>(pattern,flags);
            id=next++;
            size_t i=id%capacity;
            lookup.erase(keys[i]);
            slots[i]=compiled;
            keys[i]=key;
            lookup.emplace(std::move(key),id);
        }
        field(rx,Extra)=fix(id);
        return slots[id%capacity];
    }
};
// There is one VM per executable and it enters all JS on its owner thread.
// Entries own PCRE match workspaces and an index into the current
// agent's traced tables. They cannot be shared between VM threads.
thread_local PatternCache cache;
// RegExpCreate takes the original pattern verbatim. The public
// constructor first checks IsRegExp and extracts source and flags.
V createRegExp(VM &vm,V &source,V &flags,V &parent) {
    Roots r(vm.ctx);
    source=source==undef?vm.ascii(""):vm.stringOf(source);
    flags=flags==undef?vm.ascii(""):vm.stringOf(flags);
    String sorted;
    for(auto c:Text(U"dgimsuvy")) if(text(flags).find(c)!=Text::npos) sorted+=c;
    if(sorted.size()!=size(flags)||sorted.find(U"uv")!=Text::npos)
        throw GuestError(ErrorKind::Syntax,"invalid regular expression flags");
    if(sorted!=text(flags)) flags=vm.string(sorted);
    V &rx=r.keep(vm.object(Type::RegExp,0,1));
    field(rx,Proto)=parent;
    field(rx,Storage)=source;
    field(rx,Payload)=flags;
    field(rx,Extra)=fix(0);
    cache.attach(vm,rx);
    vm.define(rx,U"lastIndex",fix(0),Hidden|Permanent);
    return rx;
}
V makeRegExp(VM &vm,V &target,Slots args,bool construct) {
    Roots r(vm.ctx);
    V &source=r.keep(at(args)), &flags=r.keep(at(args,1));
    bool regexp=vm.isRegExp(source);
    if(!construct&&regexp&&flags==undef) {
        V ctor=vm.get(source,U"constructor");
        if(ctor==*vm.regexpConstructor) return source;
    }
    if(hasType(source,Type::RegExp)) {
        if(flags==undef) flags=field(source,Payload);
        source=field(source,Storage);
    } else if(regexp) {
        V &pattern=r.keep(source);
        source=vm.get(pattern,U"source");
        if(flags==undef) flags=vm.get(pattern,U"flags");
    }
    V &proto=r.keep(construct&&target!=*vm.regexpConstructor?vm.constructorPrototype(target,Type::RegExp):undef);
    if(!jsObject(proto)) proto=vm.prototype(Type::RegExp);
    return createRegExp(vm,source,flags,proto);
}
// EncodeForRegExpEscape operates on code points but retains unmatched
// surrogates. The first ASCII alphanumeric must not extend a preceding
// decimal escape, control escape or incomplete hexadecimal escape.
V escapePattern(VM &vm,V &,Slots args,bool) {
    V input=at(args);
    if(!isStr(input)) throw GuestError(ErrorKind::Type,"RegExp.escape expects a string");
    Text s=text(input);
    constexpr Text syntax=U"^$\\.*+?()[]{}|/";
    constexpr Text punct=U",-=<>#&!%:;@~'`\"";
    constexpr char32_t hex[]=U"0123456789abcdef";
    String out;
    out.reserve(s.size());
    for(size_t i=0;i<s.size();++i) {
        char32_t c=s[i];
        if(surrogatePair(s,i)) { out+=c; out+=s[++i]; continue; }
        if(syntax.find(c)!=Text::npos) { out+='\\'; out+=c; continue; }
        if(c>=9&&c<=13) { out+='\\'; out+=U"tnvfr"[c-9]; continue; }
        if((!i&&((c>='0'&&c<='9')||((c|32)>='a'&&(c|32)<='z')))||
           punct.find(c)!=Text::npos||space(c)||(c>=0xd800&&c<0xe000)) {
            if(c>255) {
                out+=U"\\u";
                out+=hex[c>>12];
                out+=hex[(c>>8)&15];
            } else out+=U"\\x";
            out+=hex[(c>>4)&15];
            out+=hex[c&15];
        } else out+=c;
    }
    return vm.string(out);
}
String sourceOf(V rx) {
    Text s=text(field(rx,Storage));
    if(s.empty()) return U"(?:)";
    String result;
    bool inClass=false;
    for(size_t i=0;i<s.size();i++) {
        char32_t c=s[i];
        if(c=='\\'&&i+1<s.size()) {
            c=s[++i];
            if(c!=10&&c!=13&&c!=0x2028&&c!=0x2029) { result+='\\'; result+=c; continue; }
        }
        if(c=='[') inClass=true;
        if(c==']') inClass=false;
        if(c=='/'&&!inClass) result+='\\';
        if(c==10) result+=U"\\n";
        else if(c==13) result+=U"\\r";
        else if(c==0x2028) result+=U"\\u2028";
        else if(c==0x2029) result+=U"\\u2029";
        else result+=c;
    }
    return result;
}
void checkRx(V rx) {
    if(!hasType(rx,Type::RegExp)) throw GuestError(ErrorKind::Type,"expected RegExp receiver");
}
V piece(VM &vm,V s,const Match &m,size_t i) {
    auto start=m[i*2];
    if(start==none) return undef;
    size_t n=m[i*2+1]-start;
    return n==size(s)?s:vm.string(text(s).substr(start,n));
}
// Legacy RegExp statics are per realm. Retain only the subject, expression
// and starting index of the last success, including test()'s capture-free
// fast path. Reconstruct the captures only if they are actually observed.
// RegExp source and flags are immutable internal slots.
enum RegExpHistory : size_t { SavedRegex=11, SavedSubject, SavedStart, SavedInput };
inline void rememberMatch(VM& vm,V rx,V subject,size_t start) {
    V guard=*vm.regexpGuard;
    if(field(guard,SavedRegex)!=rx) vm.ctx->write(guard,field(guard,SavedRegex),rx);
    if(field(guard,SavedSubject)!=subject) vm.ctx->write(guard,field(guard,SavedSubject),subject);
    field(guard,SavedStart)=fix(start);
    field(guard,SavedInput)=undef;
}
V setRegExpInput(VM& vm,V&,Slots args,bool) {
    V value=vm.stringOf(at(args));
    V guard=*vm.regexpGuard;
    vm.ctx->write(guard,field(guard,SavedInput),value);
    return undef;
}
V ignoreRegExpWrite(VM&,V&,Slots,bool) { return undef; }
template<int part>
V readRegExpHistory(VM& vm,V&,Slots,bool) {
    V& guard=*vm.regexpGuard;
    if(part==-1 && field(guard,SavedInput)!=undef) return field(guard,SavedInput);
    if(field(guard,SavedRegex)==undef) return vm.ascii("");
    V s=vm.stringOf(field(guard,SavedSubject));
    if(part==-1) return s;
    V rx=field(guard,SavedRegex);
    Match m;
    if(!cache.get(rx)->search(text(s),integer(field(guard,SavedStart)),m))
        throw std::logic_error("inconsistent saved regular expression match");
    if(part==-2) return vm.string(text(s).substr(0,m[0]));
    if(part==-3) return vm.string(text(s).substr(m[1]));
    size_t i=part==-4?m.size()/2-1:size_t(part);
    if((part==-4&&!i)||i>=m.size()/2||m[i*2]==none) return vm.ascii("");
    return piece(vm,s,m,i);
}
void installHistory(VM& vm) {
    auto expose=[&](Text name,Native read) {
        Roots r(vm.ctx);
        V& get=r.keep(vm.builtin(U"get "+String(name),read));
        V& set=r.keep(vm.builtin(U"set "+String(name),
            read==readRegExpHistory<-1>?setRegExpInput:ignoreRegExpWrite,1));
        Key id=vm.key(name);
        vm.accessor(*vm.regexpConstructor,id,get,set,Hidden);
    };
    for(auto key:{U"input",U"$_"}) expose(key,readRegExpHistory<-1>);
    for(auto key:{U"lastMatch",U"$&"}) expose(key,readRegExpHistory<0>);
    for(auto key:{U"lastParen",U"$+"}) expose(key,readRegExpHistory<-4>);
    for(auto key:{U"leftContext",U"$`"}) expose(key,readRegExpHistory<-2>);
    for(auto key:{U"rightContext",U"$'"}) expose(key,readRegExpHistory<-3>);
    Native readers[]={readRegExpHistory<1>,readRegExpHistory<2>,readRegExpHistory<3>,
        readRegExpHistory<4>,readRegExpHistory<5>,readRegExpHistory<6>,
        readRegExpHistory<7>,readRegExpHistory<8>,readRegExpHistory<9>};
    for(size_t i=0;i<std::size(readers);++i) expose(String{U'$',char32_t(U'1'+i)},readers[i]);
}
template<class Value>
V namedProperties(VM &vm,const Pattern &pat,Value value) {
    if(pat.groups.empty()) return undef;
    Roots r(vm.ctx);
    V &obj=r.keep(vm.object(Type::Object,0,pat.groups.size()));
    field(obj,Proto)=nil;
    for(auto &[name,index]:pat.groups) {
        V item=value(index);
        // In disjoint alternatives a name can occur more than once.
        // Its first declaration fixes the position in property order.
        if(item==undef&&vm.own(obj,vm.key(name))) continue;
        vm.define(obj,name,item);
    }
    return obj;
}
V named(VM &vm,V &s,const Pattern &pat,const Match &m) {
    return namedProperties(vm,pat,[&](size_t i){ return piece(vm,s,m,i); });
}
V matchIndices(VM &vm,const Pattern &pat,const Match &m) {
    Roots r(vm.ctx);
    Slots ends=r.slots(2);
    V &out=r.keep(vm.array(m.size()/2));
    for(size_t i=0;i<m.size();i+=2) {
        V pair=undef;
        if(m[i]!=none) {
            ends[0]=fix(m[i]);
            ends[1]=fix(m[i+1]);
            pair=vm.arrayOf(ends);
        }
        V storage=field(out,Storage);
        vm.ctx->write(storage,field(storage,i/2),pair);
    }
    // Each named entry is the very same pair as the ordinal entry.
    V groups=namedProperties(vm,pat,[&](size_t i){return field(field(out,Storage),i);});
    vm.define(out,U"groups",groups);
    return out;
}
template<bool test,bool probe=false>
V builtinExec(VM &vm,V self,V s,double last,size_t needed=0,uint64_t strings=0) {
    // No JavaScript can run between this lookup and consuming the
    // match. Coercions above may execute arbitrary application code.
    const Pattern *pat=cache.get(self).get();
    bool update=pat->global||pat->sticky;
    size_t pos=update&&last>0?size_t(std::min(last,double(size(s)+1))):0;
    Match m;
    bool ok=pat->search<test>(text(s),pos,m);
    if(update) {
        if(vm.shape(self).props[0].flags&ReadOnly) {
            if(probe) return retryCall;
            throw GuestError(ErrorKind::Type,"read-only lastIndex");
        }
        // A failed reservation must retry with the original lastIndex.
        if(!probe||test||!ok) vm.putSlot(self,0,fix(ok?m[1]:0));
    }
    if(ok) rememberMatch(vm,self,s,pos);
    if(test) return boolean(ok);
    if(!ok) return nil;
    size_t count=m.size()/2;
    // A compact result is private to a nonescaping local. Keep a full
    // array if an out-of-range access might invoke an inherited getter.
    const bool compact=probe&&needed&&needed<=count;
    if(compact&&!strings&&vm.ctx->available()>=count+1) {
        V lengths=vm.ctx->allocate(SC_KIND_HOST_CAPTURES,count,count+1);
        for(size_t i=0;i<count;i++)
            field(lengths,i)=m[2*i]==none?undef:fix(m[2*i+1]-m[2*i]);
        if(update) vm.putSlot(self,0,fix(m[1]));
        return lengths;
    }
    // Reserve every selected capture before committing lastIndex. No
    // allocation below can cause a collection until all slots are valid.
    if(compact||(!pat->indices&&pat->groups.empty())) {
        auto selected=[&](size_t i) {
            return m[i*2]!=none&&(!compact||(i<64&&((strings>>i)&1)));
        };
        size_t words=compact?1+count:1+Fields+3+1+count;
        size_t units=size(s);
        for(size_t i=0;i<count;i++) {
            if(!selected(i)) continue;
            size_t len=m[i*2+1]-m[i*2];
            if(len!=units) words+=std::max<size_t>(2,1+(len+1)/2);
        }
        if(vm.ctx->available()>=words) {
            if(probe&&update) vm.putSlot(self,0,fix(m[1]));
            V arr=compact?vm.ctx->allocate(SC_KIND_HOST_CAPTURES,count,count+1):
                          vm.freshArray(count,count,vm.matchShape,3);
            if(!compact) {
                field(arr,Fields)=fix(m[0]);
                field(arr,Fields+1)=s;
                field(arr,Fields+2)=undef;
            }
            V *entries=data(compact?arr:field(arr,Storage));
            for(size_t i=0;i<count;i++) {
                if(!selected(i)) { entries[i]=undef; continue; }
                size_t start=m[2*i],len=m[2*i+1]-start;
                if(len==units) { entries[i]=s; continue; }
                auto src=text(s).data()+start;
                if(len==1&&*src<256) { entries[i]=field(*vm.codeUnits,*src); continue; }
                V str=vm.ctx->newString(len);
                // The overwhelmingly common short captures fit in one
                // or two registers. Never load beyond the final unit.
                if(len>=4) {
                    std::memcpy(data(str),src,16);
                    if(len>4) std::memcpy(data(str)+2,src+4,(len-4)*4);
                } else {
                    if(len>=2) std::memcpy(data(str),src,8);
                    if(len&1) std::memcpy(data(str)+(len>>1),src+len-1,4);
                }
                entries[i]=str;
            }
            return arr;
        }
    }
    if(probe) return retryCall;
    // Only this path needs GC roots. Reads above have no safepoints.
    Roots r(vm.ctx);
    V &subject=r.keep(s);
    V &arr=r.keep(vm.array(count,0,vm.matchShape));
    for(size_t i=0;i<count;i++) {
        V entry=piece(vm,subject,m,i);
        V storage=field(arr,Storage);
        vm.ctx->write(storage,field(storage,i),entry);
    }
    vm.putSlot(arr,0,fix(m[0]));
    vm.putSlot(arr,1,subject);
    V groups=named(vm,subject,*pat,m);
    vm.putSlot(arr,2,groups);
    if(pat->indices) {
        V indices=matchIndices(vm,*pat,m);
        vm.define(arr,U"indices",indices);
    }
    return arr;
}
// Test the current function in the guarded slot. Replacing a data
// property need not create a new shape.
bool ordinaryExec(VM &vm,V rx) {
    V proto=vm.prototype(Type::RegExp);
    if(!hasType(rx,Type::RegExp)||field(rx,Proto)!=proto||
       field(proto,ShapeId)!=vm.regexpProtoShape||vm.locate(rx,vm.execKey)>=0) return false;
    V fn=vm.slot(proto,vm.execSlot);
    return callable(fn)&&field(fn,Payload)==vm.execId;
}
template<bool test>
V tryExec(VM &vm,V rx,V s,V) {
    if(!hasType(rx,Type::RegExp)||(test&&!ordinaryExec(vm,rx))) return retryCall;
    if(!isStr(s)) {
        if(!isFix(s)) return retryCall;
        int64_t i=integer(s);
        if(uint64_t(i)<10) s=field(*vm.codeUnits,48+i);
        else {
            char digits[32];
            auto end=std::to_chars(digits,digits+sizeof(digits),i).ptr;
            char32_t units[32];
            std::copy(digits,end,units);
            s=vm.tryString({units,size_t(end-digits)});
            if(s==retryCall) return retryCall;
        }
    }
    V last=vm.slot(rx,0);
    if(!isFix(last)) return retryCall;
    return builtinExec<test,true>(vm,rx,s,integer(last));
}
// The child guard excludes shadowing and guarantees a writable lastIndex.
// The prototype shape checks data vs. accessor descriptors. Re-read the
// value of each method because an overwrite need not change the shape.
bool originalMethod(VM &vm,V proto,int slot,V expected) {
    V fn=vm.slot(proto,slot);
    return callable(fn)&&field(fn,Payload)==expected;
}
bool ordinaryPattern(VM &vm,V rx) {
    if(!hasType(rx,Type::RegExp)||(field(rx,ShapeId)&~watchBit)!=vm.regexpShape) return false;
    V proto=vm.prototype(Type::RegExp);
    return field(rx,Proto)==proto&&field(proto,ShapeId)==vm.regexpProtoShape;
}
bool ordinaryFlags(VM &vm,V rx) {
    if(!vm.regexpAccessorsIntact||!ordinaryPattern(vm,rx)) return false;
    V obj=vm.prototype(Type::Object);
    return field(vm.prototype(Type::RegExp),Proto)==obj&&
           field(obj,ShapeId)==vm.objectProtoShape&&field(obj,Proto)==nil;
}
bool originalHook(VM &vm,const VM::RegExpHook &hook) {
    V proto=vm.prototype(Type::RegExp);
    return originalMethod(vm,proto,hook.slot,hook.id)&&originalMethod(vm,proto,vm.execSlot,vm.execId);
}
V trySearch(VM &vm,V s,V rx,V) {
    if(!isStr(s)||!ordinaryPattern(vm,rx)||!originalHook(vm,vm.searchHook)||vm.slot(rx,0)!=fix(0))
        return retryCall;
    Match m;
    if(!cache.get(rx)->search(text(s),0,m)) return fix(-1);
    rememberMatch(vm,rx,s,0);
    return fix(m[0]);
}
template<bool test>
V execute(VM &vm,V &self,V &s) {
    checkRx(self);
    V initial=vm.slot(self,0);
    double last=isFix(initial)?double(integer(initial)):integral(vm.numeric(initial));
    return builtinExec<test>(vm,self,s,last);
}
// RegExpExec is also defined for ordinary objects with an exec method.
// Retrieve it afresh on every iteration, even after an empty match.
template<bool test=false>
V regexpExec(VM &vm,V &self,V &s) {
    if(!ordinaryExec(vm,self)) {
        V fn=vm.read(self,vm.execKey);
        if(callable(fn)) {
            V result=vm.call(fn,self,{&s,1});
            if(result!=nil&&!jsObject(result))
                throw GuestError(ErrorKind::Type,"RegExp.exec returned a non-object");
            return test?boolean(result!=nil):result;
        }
    }
    return execute<test>(vm,self,s);
}

template<bool test>
V exec(VM &vm,V &self,Slots args,bool) {
    if(!test) checkRx(self);
    else if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid RegExp.test receiver");
    Roots r(vm.ctx);
    V &s=r.keep(isStr(at(args))?at(args):vm.stringOf(at(args)));
    if constexpr(test) return regexpExec<true>(vm,self,s);
    else return execute<false>(vm,self,s);
}
struct Flags {
    bool global, unicode;
};
Flags readFlags(VM &vm,V &rx) {
    V flags=ordinaryFlags(vm,rx)?field(rx,Payload):vm.stringOf(vm.get(rx,U"flags"));
    Text f=text(flags);
    return {f.find('g')!=Text::npos,f.find_first_of(U"uv")!=Text::npos};
}
void writeIndex(VM &vm,V &rx,V value) {
    vm.set(rx,vm.key(U"lastIndex"),value,true);
}
void advanceEmpty(VM &vm,V &rx,V &s,bool unicode) {
    double last=integral(vm.numeric(vm.get(rx,U"lastIndex")));
    size_t i=size_t(std::clamp(last,0.,9007199254740991.));
    size_t step=unicode&&surrogatePair(text(s),i)?2:1;
    V next=i+step<=9007199254740991?fix(i+step):vm.ctx->number(double(i+step));
    writeIndex(vm,rx,next);
}
V regexpSearch(VM &vm,V &rx,Slots args,bool) {
    if(!jsObject(rx)) throw GuestError(ErrorKind::Type,"invalid RegExp search receiver");
    Roots r(vm.ctx);
    V &s=r.keep(vm.stringOf(at(args)));
    V &previous=r.keep(vm.get(rx,U"lastIndex"));
    if(!sameValue(vm,previous,fix(0))) writeIndex(vm,rx,fix(0));
    V &result=r.keep(regexpExec(vm,rx,s));
    V now=vm.get(rx,U"lastIndex");
    if(!sameValue(vm,now,previous)) writeIndex(vm,rx,previous);
    return result==nil?fix(-1):vm.get(result,U"index");
}
V regexpMatch(VM &vm,V &rx,Slots args,bool) {
    if(!jsObject(rx)) throw GuestError(ErrorKind::Type,"invalid RegExp match receiver");
    Roots r(vm.ctx);
    V &s=r.keep(vm.stringOf(at(args)));
    bool fast=ordinaryFlags(vm,rx)&&ordinaryExec(vm,rx);
    auto flags=readFlags(vm,rx);
    if(!flags.global) return regexpExec(vm,rx,s);
    writeIndex(vm,rx,fix(0));
    V &out=r.keep(vm.array(0));
    if(fast) {
        const Pattern &pat=*cache.get(rx);
        Match m;
        size_t pos=0;
        while(pat.search(text(s),pos,m)) {
            rememberMatch(vm,rx,s,pos);
            V entry=piece(vm,s,m,0);
            vm.indexSet(out,length(out),entry);
            pos=m[1]==m[0]?pat.advance(text(s),m[1]):m[1];
        }
    } else {
        for(;;) {
            Roots iteration(vm.ctx);
            V &result=iteration.keep(regexpExec(vm,rx,s));
            if(result==nil) break;
            V entry=vm.stringOf(vm.indexGet(result,0));
            bool empty=!size(entry);
            vm.indexSet(out,length(out),entry);
            if(empty) advanceEmpty(vm,rx,s,flags.unicode);
        }
    }
    return length(out)?out:nil;
}

// Keep positions until all matches are known. Only offsets survive a
// search or collection. Small splits need neither a native allocation
// nor resizing and copying a succession of Scheme vectors.
struct Pieces {
    struct Range { size_t start, length; };
    std::array<Range,64> local;
    std::vector<Range> more;
    size_t count=0;
    void add(size_t start,size_t end) {
        Range part{start,end-start};
        if(count<local.size()) local[count]=part;
        else more.push_back(part);
        ++count;
    }
    Range operator[](size_t i) const { return i<local.size()?local[i]:more[i-local.size()]; }
    template<bool probe>
    V array(VM &vm,V &input) const {
        // Reserve the complete result before taking a pointer to its
        // storage. The probe runs without a Scheme root frame.
        size_t needed=1+Fields+std::max<size_t>(2,1+count);
        for(size_t i=0;i<count;i++) {
            auto [start,n]=(*this)[i];
            if(start!=none&&n!=size(input)) needed+=std::max<size_t>(2,1+(n+1)/2);
        }
        if(vm.ctx->available()>=needed) {
            V out=vm.freshArray(count,count,0,0);
            V *slots=data(field(out,Storage));
            for(size_t i=0;i<count;i++) {
                auto [start,n]=(*this)[i];
                slots[i]=start==none?undef:n==size(input)?input:vm.tryString(text(input).substr(start,n));
            }
            return out;
        }
        if(probe) return retryCall;
        Roots r(vm.ctx);
        V &out=r.keep(vm.array(count));
        for(size_t i=0;i<count;i++) {
            auto [start,n]=(*this)[i];
            V item=start==none?undef:n==size(input)?input:vm.string(text(input).substr(start,n));
            V store=field(out,Storage);
            vm.ctx->write(store,field(store,i),item);
        }
        return out;
    }
};
template<bool probe=false>
V splitParts(VM &vm,V &s,V &sep,const Pattern *pat,size_t limit) {
    Pieces pieces;
    if(!limit) return pieces.array<probe>(vm,s);
    if(sep==undef) {
        pieces.add(0,size(s));
        return pieces.array<probe>(vm,s);
    }

    size_t start=0,pos=0;
    size_t literal[2];
    Match m;
    if(size(s)==0&&((pat&&pat->search(text(s),0,m))||(!pat&&size(sep)==0))) {
        if(pat) rememberMatch(vm,sep,s,0);
        return pieces.array<probe>(vm,s);
    }
    while(pos<size(s)) {
        if(pat) {
            if(!pat->search(text(s),pos,m)) {
                if(!pat->sticky) break;
                pos=pat->advance(text(s),pos);
                continue;
            }
        } else {
            size_t i=text(s).find(text(sep),pos);
            if(i==Text::npos) break;
            literal[0]=i; literal[1]=i+size(sep);
            m=literal;
        }
        if(m[0]==size(s)) break;
        if(pat) rememberMatch(vm,sep,s,pos);
        if(m[1]==start) {
            pos=pat?pat->advance(text(s),pos):pos+1;
            continue;
        }
        pieces.add(start,m[0]);
        if(pieces.count==limit) return pieces.array<probe>(vm,s);
        for(size_t i=2;i<m.size();i+=2) {
            pieces.add(m[i],m[i+1]);
            if(pieces.count==limit) return pieces.array<probe>(vm,s);
        }
        pos=start=m[1];
    }
    pieces.add(start,size(s));
    return pieces.array<probe>(vm,s);
}
size_t splitLimit(VM &vm,V limit) {
    return limit==undef?UINT32_MAX:uint32_t(int32(vm.numeric(limit)));
}
V tryMatch(VM &vm,V s,V rx,V) {
    if(!isStr(s)||!ordinaryFlags(vm,rx)||!originalHook(vm,vm.matchHook)) return retryCall;
    const Pattern &pat=*cache.get(rx);
    if(!pat.global) {
        V last=vm.slot(rx,0);
        return isFix(last)?builtinExec<false,true>(vm,rx,s,integer(last)):retryCall;
    }
    // No observable calls or lastIndex writes until allocation succeeds.
    Pieces pieces;
    Match m;
    size_t pos=0;
    while(pat.search(text(s),pos,m)) {
        rememberMatch(vm,rx,s,pos);
        pieces.add(m[0],m[1]);
        pos=m[1]==m[0]?pat.advance(text(s),m[1]):m[1];
    }
    V result=pieces.count?pieces.array<true>(vm,s):nil;
    if(result!=retryCall) vm.putSlot(rx,0,fix(0));
    return result;
}
V trySplit(VM &vm,V s,V sep,V limitArg) {
    if(!isStr(s)||(limitArg!=undef&&!isFix(limitArg))) return retryCall;
    size_t limit=limitArg==undef?UINT32_MAX:uint32_t(integer(limitArg));
    if(sep==undef||isStr(sep)) return splitParts<true>(vm,s,sep,nullptr,limit);
    if(!ordinaryFlags(vm,sep)||!originalHook(vm,vm.splitHook)) return retryCall;
    V ctor=*vm.regexpConstructor;
    if(vm.slot(vm.prototype(Type::RegExp),vm.regexpConstructorSlot)!=ctor||
       field(ctor,ShapeId)!=vm.regexpCtorShape) return retryCall;
    V getter=field(vm.slot(ctor,vm.regexpSpeciesSlot),0);
    if(!callable(getter)||field(getter,Payload)!=vm.regexpSpeciesId) return retryCall;
    return splitParts<true>(vm,s,sep,cache.get(sep).get(),limit);
}
V regexpSpecies(VM &vm,V &rx) {
    V ctor=vm.get(rx,U"constructor");
    if(ctor==undef) return *vm.regexpConstructor;
    if(!jsObject(ctor)) throw GuestError(ErrorKind::Type,"invalid RegExp constructor");
    V species=vm.read(ctor,vm.speciesKey);
    if(nullish(species)) return *vm.regexpConstructor;
    if(!constructible(species)) throw GuestError(ErrorKind::Type,"invalid RegExp species");
    return species;
}
V regexpMatchAll(VM &vm,V &rx,Slots args,bool) {
    if(!jsObject(rx)) throw GuestError(ErrorKind::Type,"invalid RegExp matchAll receiver");
    Roots r(vm.ctx);
    V &s=r.keep(vm.stringOf(at(args)));
    V &ctor=r.keep(regexpSpecies(vm,rx));
    Slots argv=r.slots(2);
    argv[1]=vm.stringOf(vm.get(rx,U"flags"));
    argv[0]=rx;
    V &matcher=r.keep(vm.call(ctor,undef,argv,ctor));
    double last=integral(vm.numeric(vm.get(rx,U"lastIndex")));
    writeIndex(vm,matcher,fix(int64_t(std::clamp(last,0.,9007199254740991.))));
    V it=vm.object(Type::RegExpStringIterator);
    field(it,Storage)=matcher;
    field(it,Payload)=s;
    Text flags=text(argv[1]);
    field(it,Extra)=fix((flags.find('g')!=Text::npos?1:0)|(flags.find_first_of(U"uv")!=Text::npos?2:0));
    return it;
}
V matchAllNext(VM &vm,V &self,Slots,bool) {
    if(!hasType(self,Type::RegExpStringIterator)) throw GuestError(ErrorKind::Type,"invalid RegExp string iterator");
    Roots r(vm.ctx);
    V &match=r.keep(nil);
    if(field(self,Extra)!=no) {
        int flags=integer(field(self,Extra));
        V &rx=r.keep(field(self,Storage)), &s=r.keep(field(self,Payload));
        match=regexpExec(vm,rx,s);
        if(match==nil||!(flags&1)) {
            field(self,Extra)=no;
            field(self,Storage)=field(self,Payload)=undef;
        } else if(!size(vm.stringOf(vm.indexGet(match,0)))) {
            advanceEmpty(vm,rx,s,flags&2);
        }
    }
    V out=vm.object(Type::Object,vm.iteratorShape);
    field(out,Fields)=match==nil?undef:match;
    field(out,Fields+1)=boolean(match==nil);
    return out;
}
V regexpSplit(VM &vm,V &rx,Slots args,bool) {
    if(!jsObject(rx)) throw GuestError(ErrorKind::Type,"invalid RegExp split receiver");
    Roots r(vm.ctx);
    V &s=r.keep(vm.stringOf(at(args)));
    V &ctor=r.keep(regexpSpecies(vm,rx));
    V limitArg=at(args,1);
    if(ctor==*vm.regexpConstructor&&ordinaryFlags(vm,rx)&&ordinaryExec(vm,rx)&&
       (limitArg==undef||isFix(limitArg))) {
        // The fresh sticky clone has identical pattern semantics. No user
        // code observes that clone, its lastIndex, or the skipped failures.
        return splitParts(vm,s,rx,cache.get(rx).get(),splitLimit(vm,limitArg));
    }
    V &flags=r.keep(vm.stringOf(vm.get(rx,U"flags")));
    bool unicode=text(flags).find_first_of(U"uv")!=Text::npos;
    if(text(flags).find('y')==Text::npos) flags=vm.string(String(text(flags))+U"y");
    Slots argv=r.slots(2);
    argv[0]=rx;
    argv[1]=flags;
    V &splitter=r.keep(vm.call(ctor,undef,argv,ctor));
    size_t limit=splitLimit(vm,at(args,1));
    V &out=r.keep(vm.array(0));
    if(!limit) return out;
    if(!size(s)) {
        if(regexpExec(vm,splitter,s)==nil) vm.indexSet(out,0,s);
        return out;
    }
    size_t start=0,pos=0;
    while(pos<size(s)) {
        Roots iteration(vm.ctx);
        writeIndex(vm,splitter,fix(pos));
        V &match=iteration.keep(regexpExec(vm,splitter,s));
        size_t end=start;
        if(match!=nil) {
            double last=integral(vm.numeric(vm.get(splitter,U"lastIndex")));
            end=size_t(std::clamp(last,0.,double(size(s))));
        }
        if(end==start) {
            pos+=unicode&&surrogatePair(text(s),pos)?2:1;
            continue;
        }
        V part=vm.string(text(s).substr(start,pos-start));
        vm.indexSet(out,length(out),part);
        if(length(out)>=limit) return out;
        pos=start=end;
        size_t count=vm.count(match);
        for(size_t i=1;i<count;++i) {
            V value=vm.indexGet(match,i);
            vm.indexSet(out,length(out),value);
            if(length(out)>=limit) return out;
        }
    }
    V part=vm.string(text(s).substr(start));
    vm.indexSet(out,length(out),part);
    return out;
}

// Both native offsets and arbitrary user-supplied match objects implement
// the same substitution grammar. Only the latter can run getters.
template<class Group,class Named>
void substitution(String &out,Text s,Text repl,size_t start,Text match,size_t count,
                  Group group,bool hasNames,Named namedGroup) {
    for(size_t i=0;i<repl.size();i++) {
        if(repl[i]!='$'||i+1==repl.size()) { out+=repl[i]; continue; }
        char32_t c=repl[i+1];
        if(c=='$') out+='$';
        else if(c=='&') out+=match;
        else if(c==96) out+=s.substr(0,start);
        else if(c==39) out+=s.substr(std::min(start+match.size(),s.size()));
        else if(c>='0'&&c<='9') {
            size_t num=c-'0';
            if(i+2<repl.size()&&repl[i+2]>='0'&&repl[i+2]<='9') {
                size_t pair=num*10+repl[i+2]-'0';
                if(pair&&pair<count) { num=pair; ++i; }
            }
            if(num&&num<count) group(num);
            else { out+='$'; continue; }
        } else if(c=='<'&&hasNames) {
            size_t end=repl.find('>',i+2);
            if(end==Text::npos) { out+='$'; continue; }
            namedGroup(repl.substr(i+2,end-i-2));
            i=end;
            continue;
        } else { out+='$'; continue; }
        ++i;
    }
}

// Only native matches and immutable strings enter this loop. With no
// callback there is no need to save the offset vector of every match.
template<bool probe>
V replaceText(VM &vm,V &s,V &key,V &value,const Pattern *pat,bool many,size_t pos=0) {
    String out;
    size_t start=0,last=0;
    bool simple=text(value).find('$')==Text::npos, changed=false;
    size_t literal[2];
    while(pos<=size(s)) {
        Match m;
        if(pat) {
            if(!pat->search(text(s),pos,m)) break;
            rememberMatch(vm,key,s,pos);
        } else {
            size_t i=size(key)==1?text(s).find(text(key).front(),pos):text(s).find(text(key),pos);
            if(i==Text::npos) break;
            literal[0]=i; literal[1]=i+size(key);
            m=literal;
        }
        Text input=text(s), repl=text(value);
        Text matched=input.substr(m[0],m[1]-m[0]);
        last=m[1];
        if(!simple||matched!=repl) {
            if(simple&&!many) {
                size_t n=input.size()-matched.size()+repl.size();
                if(probe&&vm.ctx->available()<std::max<size_t>(2,1+(n+1)/2)) return retryCall;
                // No more searches. Only the two offsets are needed across
                // the allocation, which can move every input string.
                V result=vm.ctx->newString(n);
                auto p=reinterpret_cast<char32_t *>(data(result));
                p=std::copy_n(text(s).data(),m[0],p);
                p=std::copy_n(text(value).data(),size(value),p);
                std::copy_n(text(s).data()+last,size(s)-last,p);
                if(pat&&pat->sticky) vm.putSlot(key,0,fix(last));
                return result;
            }
            if(!changed) out.reserve(input.size());
            changed=true;
            out+=input.substr(start,m[0]-start);
            if(simple) out+=repl;
            else {
                auto group=[&](size_t i) {
                    if(m[2*i]!=none) out+=input.substr(m[2*i],m[2*i+1]-m[2*i]);
                };
                auto byName=[&](Text name) {
                    for(auto &[key,index]:pat->groups) if(key==name) group(index);
                };
                substitution(out,input,repl,m[0],matched,m.size()/2,group,pat&&!pat->groups.empty(),byName);
            }
            start=m[1];
        }
        if(!many) break;
        pos=last==m[0]?(pat?pat->advance(input,last):last+1):last;
    }
    V result=s;
    if(changed) {
        out+=text(s).substr(start);
        result=probe?vm.tryString(out):vm.string(out);
        if(probe&&result==retryCall) return result;
    }
    // Commit only once the probe can no longer fail.
    if(pat&&(many||pat->sticky)) vm.putSlot(key,0,fix(many?0:last));
    return result;
}
V tryReplace(VM &vm,V s,V key,V value) {
    if(!isStr(s)||(!isStr(value)&&!callable(value))) return retryCall;
    if(isStr(key)) {
        if(callable(value)) return text(s).find(text(key))==Text::npos?s:retryCall;
        return replaceText<true>(vm,s,key,value,nullptr,false);
    }
    if(!ordinaryFlags(vm,key)||!originalHook(vm,vm.replaceHook)) return retryCall;
    const auto *pat=cache.get(key).get();
    V initial=vm.slot(key,0);
    if(!pat->global&&!isFix(initial)) return retryCall;
    size_t start=pat->sticky&&!pat->global&&integer(initial)>0?size_t(integer(initial)):0;
    if(callable(value)) {
        // A failed first search cannot invoke the replacement. A
        // possible callback must run in a rooted frame. Leave lastIndex
        // untouched until the probe knows it can finish on its own.
        Match m;
        if(pat->search(text(s),start,m)) return retryCall;
        if(pat->global||pat->sticky) vm.putSlot(key,0,fix(0));
        return s;
    }
    return replaceText<true>(vm,s,key,value,pat,pat->global,start);
}
// A replacement function can re-enter the same pattern and evict other
// patterns. Collect offsets before calling it, retaining the compiled
// metadata and keeping all JS references on the Scheme stack.
V replaceFunction(VM &vm,V &s,V &key,V &fn,std::shared_ptr<Pattern> pat,bool many,size_t pos=0) {
    size_t width=pat?pat->offsets.size():2;
    std::vector<size_t> matches;
    size_t literal[2];
    while(pos<=size(s)) {
        Match m;
        if(pat) {
            if(!pat->search(text(s),pos,m)) break;
            rememberMatch(vm,key,s,pos);
        } else {
            size_t i=text(s).find(text(key),pos);
            if(i==Text::npos) break;
            literal[0]=i; literal[1]=i+size(key);
            m=literal;
        }
        matches.insert(matches.end(),m.begin(),m.end());
        if(!many) break;
        pos=m[1];
        if(pos==m[0]) pos=pat?pat->advance(text(s),pos):pos+1;
    }
    if(pat&&(many||pat->sticky))
        vm.putSlot(key,0,fix(!many&&!matches.empty()?matches[1]:0));
    if(matches.empty()) return s;
    String out;
    size_t start=0;
    for(size_t offset=0;offset<matches.size();offset+=width) {
        Match m(matches.data()+offset,width);
        out+=text(s).substr(start,m[0]-start);
        Roots inner(vm.ctx);
        size_t n=width/2;
        bool hasGroups=pat&&!pat->groups.empty();
        Slots argv=inner.slots(n+2+hasGroups);
        for(size_t i=0;i<n;i++) argv[i]=piece(vm,s,m,i);
        argv[n]=fix(m[0]);
        argv[n+1]=s;
        if(hasGroups) argv[n+2]=named(vm,s,*pat,m);
        V returned=vm.call(fn,undef,argv);
        out+=text(vm.stringOf(returned));
        start=m[1];
    }
    out+=text(s).substr(start);
    return vm.string(out);
}
V replaceResults(VM &vm,V &s,V &rx,V &repl) {
    Roots roots(vm.ctx);
    auto flags=readFlags(vm,rx);
    if(flags.global) writeIndex(vm,rx,fix(0));
    V &results=roots.keep(vm.array(0));
    for(;;) {
        Roots step(vm.ctx);
        V &result=step.keep(regexpExec(vm,rx,s));
        if(result==nil) break;
        vm.indexSet(results,length(results),result);
        if(!flags.global) break;
        V match=vm.stringOf(vm.indexGet(result,0));
        if(!size(match)) advanceEmpty(vm,rx,s,flags.unicode);
    }
    if(!length(results)) return s;
    const String input(text(s));
    String out;
    size_t start=0;
    for(size_t j=0;j<length(results);j++) {
        Roots step(vm.ctx);
        V &result=step.keep(vm.indexGet(results,j));
        size_t count=std::max<size_t>(vm.count(result),1);
        Slots argv=step.slots(count+3);
        argv[0]=vm.stringOf(vm.indexGet(result,0));
        size_t pos=size_t(std::clamp(integral(vm.numeric(vm.get(result,U"index"))),0.,double(input.size())));
        for(size_t i=1;i<count;i++) {
            V v=vm.indexGet(result,i);
            if(v!=undef) argv[i]=vm.stringOf(v);
        }
        argv[count]=fix(pos);
        argv[count+1]=s;
        V &groups=argv[count+2];
        groups=vm.get(result,U"groups");
        String replacement;
        if(callable(repl)) {
            V value=vm.call(repl,undef,argv.first(count+2+(groups!=undef)));
            replacement=text(vm.stringOf(value));
        } else {
            if(groups!=undef) groups=vm.box(groups);
            auto group=[&](size_t i) {
                if(argv[i]!=undef) replacement+=text(argv[i]);
            };
            auto byName=[&](Text name) {
                V item=vm.get(groups,name);
                if(item!=undef) replacement+=text(vm.stringOf(item));
            };
            // A named group getter can move both strings.
            const String format(text(repl)), matched(text(argv[0]));
            substitution(replacement,input,format,pos,matched,count,group,groups!=undef,byName);
        }
        if(pos>=start) {
            out+=Text(input).substr(start,pos-start);
            out+=replacement;
            start=std::min(input.size(),pos+size(argv[0]));
        }
    }
    out+=Text(input).substr(start);
    return vm.string(out);
}
V regexpReplace(VM &vm,V &rx,Slots args,bool) {
    if(!jsObject(rx)) throw GuestError(ErrorKind::Type,"invalid RegExp replace receiver");
    Roots r(vm.ctx);
    V &s=r.keep(vm.stringOf(at(args))), &repl=r.keep(at(args,1));
    if(!callable(repl)) repl=vm.stringOf(repl);
    if(ordinaryFlags(vm,rx)&&ordinaryExec(vm,rx)) {
        const auto &pat=cache.get(rx);
        V initial=vm.slot(rx,0);
        if(pat->global||isFix(initial)) {
            size_t start=pat->sticky&&!pat->global&&integer(initial)>0?size_t(integer(initial)):0;
            if(callable(repl)) return replaceFunction(vm,s,rx,repl,pat,pat->global,start);
            return replaceText<false>(vm,s,rx,repl,pat.get(),pat->global,start);
        }
    }
    return replaceResults(vm,s,rx,repl);
}

template<char flag>
V flagGetter(VM &vm,V &self,Slots,bool) {
    if(self==vm.prototype(Type::RegExp)) return undef;
    checkRx(self);
    return boolean(text(field(self,Payload)).find(flag)!=Text::npos);
}
V flagsGetter(VM &vm,V &self,Slots,bool) {
    if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid flags receiver");
    if(ordinaryFlags(vm,self)) return field(self,Payload);
    constexpr Text names[]={U"hasIndices",U"global",U"ignoreCase",U"multiline",U"dotAll",U"unicode",U"unicodeSets",U"sticky"};
    String out;
    for(size_t i=0;i<std::size(names);i++)
        if(truthy(vm.get(self,names[i]))) out+=U"dgimsuvy"[i];
    return vm.string(out);
}

enum class Action { Match, MatchAll, Search, Split, Replace, ReplaceAll };
template<Action action>
V stringPattern(VM &vm,V &self,Slots args,bool) {
    if(nullish(self)) throw GuestError(ErrorKind::Type,"invalid String receiver");
    constexpr bool split=action==Action::Split, matchAll=action==Action::MatchAll;
    constexpr bool replaceAll=action==Action::ReplaceAll;
    constexpr bool replace=action==Action::Replace||replaceAll;
    const auto &hook=action==Action::Match?vm.matchHook:matchAll?vm.matchAllHook:action==Action::Search?vm.searchHook:
                     split?vm.splitHook:vm.replaceHook;
    Roots r(vm.ctx);
    V &key=r.keep(at(args));
    if(jsObject(key)) {
        if constexpr(replaceAll||matchAll) {
            if(vm.isRegExp(key)) {
                V flags=vm.get(key,U"flags");
                if(nullish(flags)||text(vm.stringOf(flags)).find('g')==Text::npos)
                    throw GuestError(ErrorKind::Type,matchAll?"matchAll requires a global regexp":"replaceAll requires a global regexp");
            }
        }
        V fn=vm.read(key,hook.key);
        if(!nullish(fn)) {
            if(!callable(fn)) throw GuestError(ErrorKind::Type,"method is not callable");
            Slots argv=r.slots(split||replace?2:1);
            argv[0]=self;
            if constexpr(split||replace) argv[1]=at(args,1);
            return vm.call(fn,key,argv);
        }
    }
    V &s=r.keep(vm.stringOf(self));
    if constexpr(replace) {
        key=vm.stringOf(key);
        V &repl=r.keep(at(args,1));
        if(callable(repl)) return replaceFunction(vm,s,key,repl,nullptr,replaceAll);
        repl=vm.stringOf(repl);
        return replaceText<false>(vm,s,key,repl,nullptr,replaceAll);
    } else if constexpr(split) {
        size_t limit=splitLimit(vm,at(args,1));
        if(key!=undef) key=vm.stringOf(key);
        return splitParts(vm,s,key,nullptr,limit);
    } else {
        V &flags=r.keep(matchAll?vm.ascii("g"):undef);
        V &rx=r.keep(createRegExp(vm,key,flags,*vm.protos[int(Type::RegExp)]));
        V fn=vm.read(rx,hook.key);
        return vm.call(fn,rx,{&s,1});
    }
}
} // namespace

// A literal is created from the intrinsic, irrespective of user changes
// to the global RegExp binding or its prototype's constructor property.
V VM::literalRegExp(V &source,V &flags) {
    return createRegExp(*this,source,flags,*protos[int(Type::RegExp)]);
}

// The native call adapter has checked the callee's builtin identity,
// argument count and subject type. No conversion, getter or user code
// can intervene on this path. A miss is handled by the normal adapter.
V VM::regexpCall(V id,V receiver,V subject) {
    if(!hasType(receiver,Type::RegExp)) return hole;
    V initial=slot(receiver,0);
    if(!isFix(initial)) return hole;
    if(id==execId) return builtinExec<false>(*this,receiver,subject,integer(initial));
    if(!ordinaryExec(*this,receiver)) return hole;
    return builtinExec<true>(*this,receiver,subject,integer(initial));
}
V VM::probeExec(V receiver,V subject,size_t needed,uint64_t strings) {
    if(!ordinaryPattern(*this,receiver)||slot(prototype(Type::RegExp),execSlot)!=field(*regexpGuard,4))
        return retryCall;
    if(isStr(subject)) {
        V last=slot(receiver,0);
        return isFix(last)?builtinExec<false,true>(*this,receiver,subject,integer(last),needed,strings):retryCall;
    }
    return tryExec<false>(*this,receiver,subject,undef);
}
// Merge the initial-unit rejections of consecutive method prefixes.
// Nothing here calls JS or allocates. Only inherited data methods with
// the requested descriptor, own data paths and the original native exec
// qualify. Successful validation publishes two versions and a row. The
// row is a count of leading misses, never a match or a JS result.
V VM::rejectPrefixes(V owner,V subject,V plan,unsigned depth,unsigned receiver) {
    if(!isStr(subject)||!size(subject)||text(subject)[0]>=128) return fix(0);
    V path=field(plan,0), calls=field(plan,1);
    V proto=prototype(Type::RegExp);
    if(field(proto,ShapeId)!=regexpProtoShape||slot(proto,execSlot)!=field(*regexpGuard,4))
        return fix(0);
    V parent=no;
    field(plan,3)=no;
    auto dataIndex=[&](V obj,V site) {
        int i=locate(obj,integer(field(site,0)));
        return i>=0&&!(shape(obj).props[i].flags&Accessor)?i:-1;
    };
    for(unsigned i=0;i<depth;++i) {
        if(!hasType(owner,Type::Object)) return fix(0);
        if(i==receiver) {
            parent=field(owner,Proto);
            if(!hasType(parent,Type::Object)||parent==prototype(Type::Object)) return fix(0);
            for(size_t j=0;j<size(calls);j+=3) {
                V method=field(calls,j);
                if(locate(owner,integer(field(method,0)))>=0) return fix(0);
                int index=dataIndex(parent,method);
                if(index<0) return fix(0);
                V fn=slot(parent,index);
                if(!callable(fn)||field(fn,Extra)!=fix(NonConstructor)) return fix(0);
                V info=field(fn,Storage);
                if(!is(info,SC_KIND_VECTOR)||size(info)!=2||field(info,0)!=field(calls,j+1))
                    return fix(0);
            }
        }
        int index=dataIndex(owner,field(path,i));
        if(index<0) return fix(0);
        field(plan,5+i*2)=field(owner,ShapeId);
        field(plan,6+i*2)=fix(index);
        owner=slot(owner,index);
    }
    if(!hasType(owner,Type::Object)||owner==prototype(Type::Object)) return fix(0);
    V generation=field(*regexpGuard,10);
    if(integer(generation)<=0) return fix(0);
    auto row=reinterpret_cast<uint8_t *>(sc::data(field(plan,2)));
    std::fill_n(row,128,0);
    for(size_t j=0;j<size(calls);j+=3) {
        int index=dataIndex(owner,field(calls,j+2));
        if(index<0) return fix(0);
        V rx=slot(owner,index);
        if(!ordinaryPattern(*this,rx)||!isFix(slot(rx,0))) return fix(0);
        V table=field(rx,Length);
        if(!is(table,SC_KIND_BYTEVECTOR)||size(table)<128) return fix(0);
        // Only non-global, non-sticky expressions have prefix tables.
        // Record a dependency before publishing the combined row. Every
        // slot, layout or prototype mutation must now revoke the epoch.
        field(rx,ShapeId)|=watchBit;
        auto reject=reinterpret_cast<const uint8_t *>(sc::data(table))+(size(table)==128?0:128);
        for(unsigned c=0;c<128;++c)
            if(row[c]==j/3&&(reject[c]&1)) ++row[c];
    }
    V methods=watch(parent), fields=watch(owner);
    if(methods==no||fields==no) return fix(0);
    field(plan,5+2*depth)=generation;
    field(plan,3)=methods;
    field(plan,4)=fields;
    return fix(row[text(subject)[0]]);
}
void VM::installRegexps() {
    for(auto name:{U"index",U"input",U"groups"}) matchShape=transition(matchShape,key(name),0);
    regexpConstructor=scheme_root(ctx);
    V ctor=constructor(Type::RegExp,U"RegExp",makeRegExp,2);
    field(ctor,Extra)=fix(NativeConstructor|UsesTarget);
    ctx->write(V(regexpConstructor),*regexpConstructor,ctor);
    V species=builtin(U"get [Symbol.species]",[](VM &,V &self,Slots,bool){return self;});
    regexpSpeciesId=field(species,Payload);
    accessor(*regexpConstructor,speciesKey,species,undef,Hidden);
    installHistory(*this);
    method(*regexpConstructor,U"escape",escapePattern,1);
    regexpCtorShape=field(*regexpConstructor,ShapeId);
    regexpSpeciesSlot=locate(*regexpConstructor,speciesKey);
    V &rx=*protos[int(Type::RegExp)], &str=*protos[int(Type::String)];
    method(rx,U"exec",exec<false>,1,tryExec<false>);
    method(rx,U"test",exec<true>,1,tryExec<true>);
    execKey=key(U"exec");
    execSlot=locate(rx,execKey);
    execId=field(slot(rx,execSlot),Payload);
    testId=field(get(rx,U"test"),Payload);
    method(rx,U"toString",[](VM &vm,V &self,Slots,bool){
        if(!jsObject(self)) throw GuestError(ErrorKind::Type,"invalid RegExp receiver");
        if(ordinaryFlags(vm,self))
            return vm.string(U"/"+sourceOf(self)+U"/"+String(text(field(self,Payload))));
        String source(text(vm.stringOf(vm.get(self,U"source"))));
        String flags(text(vm.stringOf(vm.get(self,U"flags"))));
        return vm.string(U"/"+source+U"/"+flags);
    });
    auto getter=[&](Text name,Native fn){
        V get=builtin(U"get "+String(name),fn);
        accessor(rx,key(name),get,undef,Hidden);
    };
    getter(U"source",[](VM &vm,V &self,Slots,bool){
        if(self==vm.prototype(Type::RegExp)) return vm.ascii("(?:)");
        checkRx(self);
        return vm.string(sourceOf(self));
    });
    getter(U"flags",flagsGetter);
    getter(U"hasIndices",flagGetter<'d'>);
    getter(U"global",flagGetter<'g'>);
    getter(U"ignoreCase",flagGetter<'i'>);
    getter(U"multiline",flagGetter<'m'>);
    getter(U"dotAll",flagGetter<'s'>);
    getter(U"sticky",flagGetter<'y'>);
    getter(U"unicode",flagGetter<'u'>);
    getter(U"unicodeSets",flagGetter<'v'>);
    auto hook=[&](RegExpHook &h,Text name,Native fn,int arity) {
        V method=builtin(name,fn,arity);
        h.id=field(method,Payload);
        define(rx,h.key,method,Hidden);
        h.slot=locate(rx,h.key);
    };
    hook(matchHook,U"[Symbol.match]",regexpMatch,1);
    hook(matchAllHook,U"[Symbol.matchAll]",regexpMatchAll,1);
    hook(searchHook,U"[Symbol.search]",regexpSearch,1);
    hook(replaceHook,U"[Symbol.replace]",regexpReplace,2);
    hook(splitHook,U"[Symbol.split]",regexpSplit,2);
    regexpConstructorSlot=locate(rx,key(U"constructor"));
    regexpProtoShape=field(rx,ShapeId);
    int id=transition(0,key(U"lastIndex"),Hidden|Permanent);
    regexpShape=shapes[id].tag;
    regexpAccessorsIntact=true;
    V &it=*protos[int(Type::RegExpStringIterator)];
    setProto(it,prototype(Type::Iterator));
    method(it,U"next",matchAllNext);
    V tag=string(U"RegExp String Iterator");
    define(it,tagKey,tag,ReadOnly|Hidden);
    method(str,U"matchAll",stringPattern<Action::MatchAll>,1);
    method(str,U"match",stringPattern<Action::Match>,1,tryMatch);
    method(str,U"split",stringPattern<Action::Split>,2,trySplit);
    method(str,U"replace",stringPattern<Action::Replace>,2,tryReplace);
    method(str,U"replaceAll",stringPattern<Action::ReplaceAll>,2);
    method(str,U"search",stringPattern<Action::Search>,1,trySearch);
    regexpPrograms=scheme_root(ctx);
    ctx->write(V(regexpPrograms),*regexpPrograms,ctx->vector(PatternCache::capacity,no));
    regexpGuard=scheme_root(ctx);
    static_assert(SC_REGEXP_GUARD_WORDS==16);
    V guard=ctx->allocate(SC_KIND_REGEXP_GUARD,0,SC_REGEXP_GUARD_WORDS);
    field(guard,0)=rx;
    field(guard,1)=regexpProtoShape;
    field(guard,2)=regexpShape;
    field(guard,3)=fix(execSlot);
    field(guard,4)=slot(rx,execSlot);
    field(guard,5)=fix(searchHook.slot);
    field(guard,6)=slot(rx,searchHook.slot);
    int testIndex=locate(rx,key(U"test"));
    field(guard,7)=slot(rx,testIndex);
    field(guard,9)=fix(testIndex);
    field(guard,10)=fix(1);
    for(size_t i=SavedRegex;i<=SavedInput;++i) field(guard,i)=undef;
    field(guard,8)=slot(str,locate(str,key(U"search")));
    ctx->write(V(regexpGuard),*regexpGuard,guard);
}
}

namespace js {
extern "C" const Patterns scheme_js_patterns{
    [](VM &vm){ vm.installRegexps(); },
    [](VM &vm,V &source,V &flags){ return vm.literalRegExp(source,flags); },
    [](VM &vm,V id,V self,V text){ return vm.regexpCall(id,self,text); },
    [](VM &vm,V self,V text,size_t n,uint64_t mask){ return vm.probeExec(self,text,n,mask); },
    [](VM &vm,V obj,V text,V plan,unsigned d,unsigned r){ return vm.rejectPrefixes(obj,text,plan,d,r); }
};
}
