#pragma once
#include "regexp-sets.hh"
#include "regexp-filter.hh"
#include <unicode/ustring.h>
#include <span>

namespace js {
// ECMAScript matches a lookbehind from right to left, including choices
// within the assertion, backreferences, and the *last* capture of a loop.
// Keep one ordered program for the two directions. Only the sequencing of
// terms and capture boundaries reverses. Assertions choose their own
// direction, and alternatives stay in source order.
class ECMAPattern {
    using Set=icu::UnicodeSet;
    static constexpr size_t missing=SIZE_MAX;
    enum Kind {
        Accept, Join, Split, Atom, Save, Reference, Start, End, Boundary,
        Assert, Scan, Reset, Repeat, Enter, Step
    };
    enum Flag { Fold=1, Multiline=2, DotAll=4, Negative=8, Behind=16, Lazy=32 };
    struct Op {
        Kind kind;
        unsigned flags=0, next=0, arg=0, target=0;
        size_t low=0,high=0;
    };
    std::vector<Op> code{{Accept}};
    struct Alphabet {
        Set all;
        RegExpFilter::Mask ascii;
        bool contains(char32_t c) const {
            return c<128?ascii[c]:all.contains(c);
        }
    };
    std::vector<Alphabet> sets;
    unsigned entry=0, slots=0;
    bool unicode=false;

    static bool digit(char32_t c) { return c>='0'&&c<='9'; }
    static bool letter(char32_t c) { return (c|32)>='a'&&(c|32)<='z'; }
    static bool newline(char32_t c) { return c==10||c==13||c==0x2028||c==0x2029; }
    static Set whitespace() {
        Set s;
        s.add(9,13).add(32).add(0xa0).add(0x1680).add(0x2000,0x200a);
        for(int c:{0x2028,0x2029,0x202f,0x205f,0x3000,0xfeff}) s.add(c);
        return s;
    }
    // Without /u, canonicalization is single-code-unit uppercasing.
    // Exclude multi-unit expansions and non-ASCII to ASCII mappings.
    struct LegacyCase {
        std::array<char16_t,65536> upper;
        std::vector<std::pair<char16_t,char16_t>> changes;
        LegacyCase() {
            for(unsigned i=0;i<upper.size();++i) {
                upper[i]=i;
                if(!u_hasBinaryProperty(i,UCHAR_CHANGES_WHEN_UPPERCASED)) continue;
                icu::UnicodeString s{UChar32(i)};
                UErrorCode status=U_ZERO_ERROR;
                UChar buf[4];
                int n=u_strToUpper(buf,4,s.getBuffer(),1,"",&status);
                if(n!=1||U_FAILURE(status)||(i>=128&&buf[0]<128)) continue;
                upper[i]=buf[0];
                changes.emplace_back(i,upper[i]);
            }
        }
    };
    static const LegacyCase &legacy() {
        static const LegacyCase table;
        return table;
    }
    char32_t canonical(char32_t c) const {
        return unicode?u_foldCase(c,U_FOLD_CASE_DEFAULT):legacy().upper[c];
    }
    void close(Set &s) const {
        if(unicode) s.closeOver(USET_SIMPLE_CASE_INSENSITIVE);
        else {
            for(auto [a,b]:legacy().changes) if(s.contains(a)) s.add(b);
            for(auto [a,b]:legacy().changes) if(s.contains(b)) s.add(a);
        }
    }
    struct Compiler {
        ECMAPattern &p;
        Text source;
        bool named;
        size_t pos=0;
        unsigned mode=0, groups=0, total=0;
        // A fragment has one patchable exit. Zero is the accept opcode.
        struct Part { unsigned first=0,last=0; RegExpFilter::Summary summary{}; };
        [[noreturn]] void invalid() const {
            throw GuestError(ErrorKind::Syntax,"invalid regular expression at "+std::to_string(pos));
        }
        char32_t peek(size_t offset=0) const {
            return pos+offset<source.size()?source[pos+offset]:0x110000;
        }
        bool take(char32_t c) {
            if(peek()!=c) return false;
            ++pos;
            return true;
        }
        unsigned emit(Op op) {
            p.code.push_back(op);
            return unsigned(p.code.size()-1);
        }
        Part single(Op op) {
            unsigned pc=emit(op);
            Part item{pc,pc};
            if(op.kind==Start&&!(op.flags&Multiline)) item.summary.anchored=true;
            // A backreference may match nothing or begin with any unit.
            if(op.kind==Reference) item.summary.first.set();
            return item;
        }
        Part link(Part a,Part b) {
            if(!a.first) return b;
            if(!b.first) return a;
            p.code[a.last].next=b.first;
            a.summary.append(b.summary);
            return {a.first,b.last,a.summary};
        }
        Part atom(Set s) {
            if(s.isBogus()) throw std::bad_alloc();
            RegExpFilter::Mask mask;
            int count=s.getRangeCount();
            for(int i=0;i<count;i++) {
                int start=s.getRangeStart(i);
                if(start>=128) break;
                int stop=std::min<int>(s.getRangeEnd(i),127);
                for(int j=start;j<=stop;j++) mask.set(j);
            }
            if(count>8) s.freeze();
            auto item=single({Atom,0,0,unsigned(p.sets.size())});
            item.summary.minimum=1;
            item.summary.first=item.summary.required=mask;
            p.sets.push_back({std::move(s),mask});
            return item;
        }
        // Decimal escapes depend on the number of captures in the
        // *whole* pattern, including captures after the reference.
        void countGroups() {
            bool inClass=false;
            for(size_t i=0;i<source.size();i++) {
                char32_t c=source[i];
                if(c=='\\') { ++i; continue; }
                if(c=='[') inClass=true;
                else if(c==']') inClass=false;
                else if(!inClass&&c=='('&&!source.substr(i).starts_with(U"(?")) ++total;
            }
            if(total>UINT32_MAX/2-1) invalid();
            p.slots=2*(total+1);
        }
        size_t number() {
            size_t value=0;
            while(digit(peek())) {
                unsigned d=source[pos++]-'0';
                value=value>(SIZE_MAX-d)/10?SIZE_MAX:value*10+d;
            }
            return value;
        }
        static int hexDigit(char32_t c) {
            if(digit(c)) return c-'0';
            return (c|32)>='a'&&(c|32)<='f'?int((c|32)-'a'+10):-1;
        }
        char32_t hex(unsigned n,char32_t identity) {
            char32_t value=0;
            for(unsigned i=0;i<n;++i) {
                int d=hexDigit(peek(i));
                if(d<0) {
                    if(p.unicode) invalid();
                    p.required=true;
                    return identity;
                }
                value=value*16+d;
            }
            pos+=n;
            return value;
        }
        char32_t character(bool inClass) {
            if(!take('\\')) return source[pos++];
            if(pos==source.size()) invalid();
            char32_t c=source[pos++];
            switch(c) {
            case 'b': return '\b';
            case 'n': return '\n';
            case 't': return '\t';
            case 'f': return '\f';
            case 'r': return '\r';
            case 'v': p.required=true; return '\v';
            case 'c':
                if(letter(peek())) return source[pos++]&31;
                if(p.unicode) invalid();
                p.required=true;
                if(inClass&&(digit(peek())||peek()=='_')) return source[pos++]&31;
                --pos;
                return '\\';
            case 'x': return hex(2,'x');
            case 'u': {
                if(p.unicode&&take('{')) {
                    char32_t value=0;
                    size_t start=pos;
                    while(hexDigit(peek())>=0) {
                        value=value*16+hexDigit(source[pos++]);
                        if(value>0x10ffff) invalid();
                    }
                    if(pos==start||!take('}')) invalid();
                    return value;
                }
                char32_t first=hex(4,'u');
                if(p.unicode&&first>=0xd800&&first<0xdc00&&peek()=='\\'&&peek(1)=='u'&&peek(2)!='{') {
                    pos+=2;
                    char32_t second=hex(4,'u');
                    if(second>=0xdc00&&second<0xe000) {
                        p.required=true;
                        return 0x10000+((first-0xd800)<<10)+second-0xdc00;
                    }
                    pos-=6;
                }
                return first;
            }
            default:
                if(c=='0'&&!digit(peek())) return 0;
                if(Text(U"^$\\.*+?()[]{}|/").find(c)!=Text::npos||(inClass&&c=='-')) return c;
                if(p.unicode||(c=='k'&&named)) invalid();
                p.required=true;
                if(c>='0'&&c<='7') {
                    unsigned n=c-'0',left=n<4?2:1;
                    while(left--&&peek()>='0'&&peek()<='7') n=n*8+(source[pos++]-'0');
                    return n;
                }
                return c;
            }
        }
        bool classEscape() const {
            if(peek()!='\\') return false;
            auto c=peek(1)|32;
            return c=='w'||c=='d'||c=='s'||(p.unicode&&c=='p');
        }
        Set predefined() {
            ++pos;
            char32_t c=source[pos++];
            bool negate=c<'a';
            Set s;
            switch(c|32) {
            case 'd': s.add('0','9'); break;
            case 'w':
                s.add('0','9').add('A','Z').add('_').add('a','z');
                if(p.unicode&&(mode&Fold)) p.close(s);
                break;
            case 's': p.required=true; s=whitespace(); break;
            case 'p':
                p.required=true;
                s=RegExpSets::propertySet(source,pos);
                break;
            default: invalid();
            }
            if(negate) s.complement();
            // In /u the property complement precedes case closure.
            // In /v the set parser has already performed both operations.
            if((c|32)=='p'&&(mode&Fold)) p.close(s);
            return s;
        }
        Part bracket() {
            bool invert=take('^');
            Set s;
            while(!take(']')) {
                if(pos==source.size()) invalid();
                bool leftSet=classEscape();
                char32_t a=0;
                if(leftSet) s.addAll(predefined());
                else a=character(true);
                if(peek(1)!=']'&&take('-')) {
                    if(pos==source.size()) invalid();
                    if(leftSet||classEscape()) {
                        if(p.unicode) invalid();
                        p.required=true;
                        if(!leftSet) s.add(a);
                        s.add('-');
                        if(classEscape()) s.addAll(predefined());
                        else s.add(character(true));
                    } else {
                        auto b=character(true);
                        if(a>b) invalid();
                        s.add(a,b);
                    }
                } else if(!leftSet) s.add(a);
            }
            if(mode&Fold) p.close(s);
            if(invert) s.complement();
            return atom(std::move(s));
        }
        static unsigned modifier(char32_t c) {
            return c=='i'?Fold:c=='m'?Multiline:c=='s'?DotAll:0;
        }
        void modifiers() {
            unsigned mask=0;
            bool remove=false;
            for(;;) {
                if(!remove&&take('-')) {
                    if(!mask&&peek()==':') invalid();
                    remove=true;
                    continue;
                }
                if(take(':')) return;
                unsigned flag=modifier(peek());
                if(!flag||(mask&flag)) invalid();
                ++pos;
                mask|=flag;
                if(remove) mode&=~flag;
                else mode|=flag;
            }
        }
        Part group(bool reverse,unsigned depth,bool &quantifiable) {
            if(depth>512) throw GuestError(ErrorKind::Range,"regular expression nested too deeply");
            unsigned outer=mode, capture=0, assertion=0;
            bool look=false;
            if(!take('?')) capture=++groups;
            else if(!take(':')) {
                p.required=true;
                if(take('<')) assertion|=Behind;
                if(peek()=='!'||peek()=='=') {
                    look=true;
                    if(source[pos++]=='!') assertion|=Negative;
                    quantifiable=!p.unicode&&!(assertion&Behind);
                } else {
                    if(assertion) invalid();
                    modifiers();
                }
            }
            auto body=expression(look?bool(assertion&Behind):reverse,depth+1);
            if(!take(')')) invalid();
            mode=outer;
            if(look) return single({Assert,assertion,0,body.first});
            if(!capture) return body;
            auto start=single({Save,0,0,2*capture+unsigned(reverse)});
            auto end=single({Save,0,0,2*capture+unsigned(!reverse)});
            return link(link(start,body),end);
        }
        bool bounds(size_t &lo,size_t &hi) {
            lo=0;
            hi=missing;
            if(take('*')) return true;
            if(take('+')) { lo=1; return true; }
            if(take('?')) { hi=1; return true; }
            if(peek()!='{'||!digit(peek(1))) return false;
            size_t saved=pos++;
            lo=hi=number();
            auto lower=source.substr(saved+1,pos-saved-1);
            Text upper=lower;
            if(take(',')) {
                if(digit(peek())) {
                    auto start=pos;
                    hi=number();
                    upper=source.substr(start,pos-start);
                } else { hi=missing; upper={}; }
            }
            if(!take('}')) { pos=saved; return false; }
            if(lo>hi) invalid();
            if(lo==missing&&!upper.empty()) {
                while(lower.starts_with('0')) lower.remove_prefix(1);
                while(upper.starts_with('0')) upper.remove_prefix(1);
                if(lower.size()>upper.size()||(lower.size()==upper.size()&&lower>upper)) invalid();
            }
            if(lo>65535||(hi>65535&&!upper.empty())) p.required=true;
            return true;
        }
        Part term(bool reverse,unsigned depth) {
            unsigned before=groups;
            bool quantifiable=true;
            Part a;
            if(take('(')) a=group(reverse,depth,quantifiable);
            else if(take('[')) a=bracket();
            else if(take('.')) {
                Set s(0,0x10ffff);
                if(!(mode&DotAll)) s.remove(10).remove(13).remove(0x2028).remove(0x2029);
                a=atom(std::move(s));
            } else if(take('^')) { quantifiable=false; a=single({Start,mode}); }
            else if(take('$')) { quantifiable=false; a=single({End,mode}); }
            else if(peek()=='\\'&&(peek(1)|32)=='b') {
                quantifiable=false;
                a=single({Boundary,mode|(peek(1)=='B'?unsigned(Negative):0u)});
                pos+=2;
            } else if(classEscape()) a=atom(predefined());
            else {
                if(peek()=='\\'&&digit(peek(1))&&peek(1)!='0') {
                    size_t saved=pos++;
                    auto n=number();
                    if(n<=total) a=single({Reference,mode,0,unsigned(n*2)});
                    else pos=saved;
                }
                if(!a.first) {
                    size_t lo,hi;
                    if(bounds(lo,hi)) invalid();
                    if(peek()==']'||peek()=='}'||peek()=='{') {
                        if(p.unicode) invalid();
                        p.required=true;
                    }
                    auto c=character(false);
                    Set s(c,c);
                    if(mode&Fold) p.close(s);
                    a=atom(std::move(s));
                }
            }
            size_t lo,hi;
            if(!bounds(lo,hi)) return a;
            if(!quantifiable) invalid();
            unsigned flags=take('?')?unsigned(Lazy):0;
            a.summary.repeat(lo,hi);
            if(a.first&&a.first==a.last&&p.code[a.first].kind==Atom) {
                auto &op=p.code[a.first];
                op.kind=Scan;
                op.low=lo;
                op.high=hi;
                op.flags=flags;
                return a;
            }
            // ECMAScript retries a different branch before accepting
            // a zero-length optional iteration. PCRE can commit to
            // that empty iteration instead, even without captures.
            p.required=true;
            if(!a.first) return {};
            // Reset the capture interval belonging to this term on
            // every iteration. The next retry restores the old values.
            unsigned reg=p.slots;
            p.slots+=2;
            unsigned head=emit({Repeat,flags,0,reg,0,lo,hi});
            unsigned step=emit({Step,0,head,reg,0,lo});
            p.code[a.last].next=step;
            p.code[head].target=emit({Enter,0,a.first,reg,0,2*(before+1),2*(groups+1)});
            return {emit({Reset,0,head,reg}),head,a.summary};
        }
        Part expression(bool reverse,unsigned depth) {
            std::vector<Part> options;
            do {
                Part seq;
                while(pos<source.size()&&peek()!='|'&&peek()!=')') {
                    Part item=term(reverse,depth);
                    seq=reverse?link(item,seq):link(seq,item);
                }
                options.push_back(seq);
            } while(take('|'));
            if(options.size()==1) return options.front();
            auto end=single({Join});
            auto first=link(options.back(),end).first;
            auto summary=options.back().summary;
            for(size_t i=options.size()-1;i--;) {
                summary.alternate(options[i].summary);
                first=emit({Split,0,link(options[i],end).first,first});
            }
            return {first,end.last,summary};
        }
        void build(Text flags) {
            for(auto c:flags) mode|=modifier(c);
            if(mode&Fold) p.required=true;
            countGroups();
            Part result=expression(false,0);
            p.entry=result.first;
            p.summary=result.summary;
            if(pos!=source.size()||total!=groups) invalid();
        }
    };

    struct Matcher {
        const ECMAPattern &program;
        Text input;
        std::vector<size_t> regs;
        struct Saved { unsigned index; size_t value; };
        struct Retry { unsigned pc; size_t pos,mark,count; };
        std::vector<Saved> undo;
        std::vector<Retry> stack;
        size_t assertions=0;

        void save(unsigned i,size_t value) {
            if(regs[i]==value) return;
            if(assertions||!stack.empty()) undo.push_back({i,regs[i]});
            regs[i]=value;
        }
        void restore(size_t mark) {
            while(undo.size()>mark) {
                auto last=undo.back();
                regs[last.index]=last.value;
                undo.pop_back();
            }
        }
        void retry(unsigned pc,size_t pos,size_t count=missing) {
            stack.push_back({pc,pos,undo.size(),count});
        }
        bool word(size_t i,unsigned mode) const {
            if(i>=input.size()) return false;
            char32_t c=input[i];
            if(c>=128&&program.unicode&&(mode&Fold)) c=program.canonical(c);
            return letter(c)||digit(c)||c=='_';
        }
        bool equal(size_t a,size_t b,size_t n,unsigned mode) const {
            if(!(mode&Fold)) return input.substr(a,n)==input.substr(b,n);
            for(size_t i=0;i<n;i++) if(program.canonical(input[a+i])!=program.canonical(input[b+i])) return false;
            return true;
        }
        // Backtracking stays in this explicit stack. Only a nested
        // assertion gets a fresh return boundary. A successful positive
        // assertion commits its writes but none of its alternatives.
        bool run(unsigned pc,size_t pos,bool reverse,size_t &end) {
            auto base=stack.size();
            size_t resume=missing;
            for(;;) {
                const auto &op=program.code[pc];
                auto next=op.next;
                switch(op.kind) {
                case Accept:
                    stack.resize(base);
                    end=pos;
                    return true;
                case Join: break;
                case Split: retry(op.arg,pos); break;
                case Save: save(op.arg,pos); break;
                case Start:
                    if(pos&&(!(op.flags&Multiline)||!newline(input[pos-1]))) goto fail;
                    break;
                case End:
                    if(pos!=input.size()&&(!(op.flags&Multiline)||!newline(input[pos]))) goto fail;
                    break;
                case Boundary:
                    if((word(pos-1,op.flags)!=word(pos,op.flags))==bool(op.flags&Negative)) goto fail;
                    break;
                case Reference: {
                    auto a=regs[op.arg],b=regs[op.arg+1];
                    if(a==missing||b==missing) break;
                    size_t n=b-a;
                    if(n>(reverse?pos:input.size()-pos)||!equal(a,reverse?pos-n:pos,n,op.flags)) goto fail;
                    pos=reverse?pos-n:pos+n;
                    break;
                }
                case Atom: {
                    if(reverse?!pos:pos==input.size()) goto fail;
                    if(!program.sets[op.arg].contains(input[reverse?pos-1:pos])) goto fail;
                    pos=reverse?pos-1:pos+1;
                    break;
                }
                case Scan: {
                    const auto &s=program.sets[op.arg];
                    size_t count=resume;
                    resume=missing;
                    auto matches=[&] {
                        return (reverse?pos>0:pos<input.size())&&s.contains(input[reverse?pos-1:pos]);
                    };
                    if(count==missing) {
                        if(op.low>(reverse?pos:input.size()-pos)) goto fail;
                        count=0;
                        auto limit=op.flags&Lazy?op.low:op.high;
                        while(count<limit&&matches()) {
                            pos=reverse?pos-1:pos+1;
                            ++count;
                        }
                        if(count<op.low) goto fail;
                    }
                    if(next) {
                        if(op.flags&Lazy) {
                            if(count<op.high&&matches()) retry(pc,reverse?pos-1:pos+1,count+1);
                        } else if(count>op.low) retry(pc,reverse?pos+1:pos-1,count-1);
                    }
                    break;
                }
                case Assert: {
                    size_t mark=undo.size(),unused;
                    ++assertions;
                    bool found=run(op.arg,pos,op.flags&Behind,unused);
                    --assertions;
                    if(!found||(op.flags&Negative)) restore(mark);
                    if(found==bool(op.flags&Negative)) goto fail;
                    break;
                }
                case Reset: save(op.arg,0); break;
                case Repeat: {
                    size_t count=regs[op.arg];
                    if(count>=op.high) break;
                    if(count>=op.low) {
                        if(op.flags&Lazy) { retry(op.target,pos); break; }
                        retry(next,pos);
                    }
                    next=op.target;
                    break;
                }
                case Enter:
                    save(op.arg+1,pos);
                    for(size_t i=op.low;i<op.high;i++) save(i,missing);
                    break;
                case Step: {
                    auto count=regs[op.arg];
                    if(regs[op.arg+1]==pos) {
                        if(count>=op.low) goto fail;
                        // Enter clears every capture local to the term. This
                        // empty iteration can therefore be repeated at the
                        // same position with exactly the same choices. Keep
                        // enough mandatory iterations for each remaining
                        // input character to match separately, and preserve
                        // the last iteration's captures and all retries.
                        size_t room=reverse?pos:input.size()-pos;
                        if(op.low-count>room+1) {
                            save(op.arg,op.low-room);
                            break;
                        }
                    }
                    save(op.arg,count+1);
                    break;
                }
                }
                pc=next;
                continue;
            fail:
                if(stack.size()==base) return false;
                auto frame=stack.back();
                stack.pop_back();
                restore(frame.mark);
                pc=frame.pc;
                pos=frame.pos;
                resume=frame.count;
            }
        }
    };
    // Like the capture offsets, these buffers are private to a compiled
    // pattern. The matcher never reenters JS while they are in use.
    Matcher matcher{*this,{}, {},{},{}};
public:
    RegExpFilter::Summary summary;
    bool required=false;
    size_t outputs;
    ECMAPattern(Text source,Text flags,bool named) {
        unicode=flags.find_first_of(U"uv")!=Text::npos;
        Compiler c{*this,source,named};
        c.build(flags);
        outputs=2*(c.total+1);
    }
    ECMAPattern(const ECMAPattern &)=delete;
    ECMAPattern &operator=(const ECMAPattern &)=delete;
    bool search(Text input,size_t start,bool sticky,std::span<size_t> offsets) {
        if(start>input.size()||input.size()-start<summary.minimum||(summary.anchored&&start)) return false;
        auto &m=matcher;
        m.input=input;
        m.regs.resize(slots);
        size_t last=sticky||summary.anchored?start:input.size()-summary.minimum;
        for(size_t i=start;i<=last;++i) {
            if(summary.minimum&&input[i]<128&&!summary.first[input[i]]) continue;
            std::fill(m.regs.begin(),m.regs.end(),missing);
            m.undo.clear();
            size_t end;
            if(m.run(entry,i,false,end)) {
                std::copy_n(m.regs.begin(),outputs,offsets.begin());
                offsets[0]=i;
                offsets[1]=end;
                return true;
            }
        }
        return false;
    }
};
}
