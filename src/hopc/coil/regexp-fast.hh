#pragma once
#include "js.hh"
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace js {
// A deterministic subset of JS regular expressions. Compile an instruction
// sequence once for the pattern. No generated machine code or stored input.
// Everything outside this subset goes to the general regular expression engine.
class LinearPattern {
    static constexpr uint32_t unbounded=UINT32_MAX;
    struct Set {
        uint64_t low=0, high=0;
        bool other=false, white=false;
        bool has(char32_t c) const {
            if(c>127) return other==white?other:(space(c)?white:other);
            return ((c<64?low:high)>>(c&63))&1;
        }
        void add(char32_t c) { (c<64?low:high)|=uint64_t(1)<<(c&63); }
        bool intersects(const Set &s) const {
            return (low&s.low)||(high&s.high)||(other&&s.other)||(white&&s.white);
        }
        void complement() { low=~low; high=~high; other=!other; white=!white; }
    };
    enum Kind { Class, Capture, Literal };
    struct Op {
        Set set{};
        uint32_t min=1, max=1;
        Kind kind=Class;
        bool lazy=false;
        String literal;
        // Each bit is set only for the ASCII letters in a literal.
        String foldMask;
    };
    std::vector<Op> code;
    std::vector<String> alternatives;
    std::array<uint16_t,128> starts{};
    bool first=false, last=false, fold=false, captureAll=false;
    unsigned firstCount=0;
    std::array<char32_t,4> initials{};
    uint32_t groups=0;
    static char32_t lower(char32_t c) { return c>='A'&&c<='Z'?c+32:c; }
    static bool escape(Text s,size_t &i,char32_t &c) {
        if(i==s.size()) return false;
        c=s[i++];
        switch(c) {
        case 'n': c=10; break;
        case 'r': c=13; break;
        case 't': c=9; break;
        case 'f': c=12; break;
        case 'v': c=11; break;
        default:
            if((lower(c)>='a'&&lower(c)<='z')||(c>='0'&&c<='9')) return false;
        }
        return true;
    }
    // Literal alternatives, optionally surrounded by one group. Test in
    // source order at each possible start to retain leftmost-first behavior.
    bool literals(Text s) {
        if(s.size()>2&&s.front()=='('&&s.back()==')') {
            captureAll=!s.starts_with(U"(?:");
            s.remove_prefix(captureAll?1:3);
            s.remove_suffix(1);
        }
        if(s.empty()) return false;
        String value;
        for(size_t i=0;i<s.size();) {
            char32_t c=s[i++];
            if(c=='|') {
                if(value.empty()) return false;
                alternatives.push_back(std::move(value));
                value.clear();
                continue;
            }
            if(c=='\\') {
                if(!escape(s,i,c)) return false;
            } else if(Text(U"[]{}().+*?^$").find(c)!=Text::npos) return false;
            value+=fold?lower(c):c;
        }
        if(value.empty()||alternatives.size()>15) return false;
        alternatives.push_back(std::move(value));
        // Dispatch to only those alternatives that start with this unit.
        // Low bits correspond to earlier alternatives in source order.
        for(size_t i=0;i<alternatives.size();i++) {
            char32_t c=alternatives[i].front();
            starts[c]|=uint16_t(1)<<i;
            if(fold&&c>='a'&&c<='z') starts[c-32]|=uint16_t(1)<<i;
        }
        for(char32_t c=0;c<starts.size();c++) if(starts[c]) {
            if(firstCount<initials.size()) initials[firstCount]=c;
            ++firstCount;
        }
        groups=captureAll;
        return true;
    }
    void add(Set &set,char32_t c) const {
        set.add(c);
        if(fold&&lower(c)>='a'&&lower(c)<='z') {
            set.add(lower(c)); set.add(lower(c)-32);
        }
    }
    // ECMAScript non-Unicode character class escapes, both as atoms
    // and as members of a bracketed union. Complement the escape before
    // taking the union, then apply any negation of the entire class.
    static bool classEscape(Set &dest,char32_t cls) {
        Set part;
        switch(lower(cls)) {
        case 's':
            for(char32_t c=0;c<128;c++) if(space(c)) part.add(c);
            part.white=true;
            break;
        case 'w':
            for(char32_t c='A';c<='Z';c++) { part.add(c); part.add(lower(c)); }
            part.add('_');
            [[fallthrough]];
        case 'd':
            for(char32_t c='0';c<='9';c++) part.add(c);
            break;
        default: return false;
        }
        if(cls!=lower(cls)) part.complement();
        dest.low|=part.low;
        dest.high|=part.high;
        dest.other|=part.other;
        dest.white|=part.white;
        return true;
    }
    bool characterClass(Text s,size_t &i,Set &set) const {
        bool negative=i<s.size()&&s[i]=='^';
        if(negative) i++;
        while(i<s.size()&&s[i]!=']') {
            char32_t from=s[i++];
            if(from=='\\'&&i<s.size()&&classEscape(set,s[i])) {
                ++i;
                // Legacy class escapes used as range endpoints have
                // special grammar. Leave those to the full parser.
                if(i+1<s.size()&&s[i]=='-'&&s[i+1]!=']') return false;
                continue;
            }
            if(from=='\\'&&!escape(s,i,from)) return false;
            char32_t to=from;
            if(i+1<s.size()&&s[i]=='-'&&s[i+1]!=']') {
                i++;
                to=s[i++];
                if(to=='\\'&&!escape(s,i,to)) return false;
                if(to<from) return false;
            }
            for(char32_t c=from;c<=to;c++) add(set,c);
        }
        if(i==s.size()) return false;
        ++i;
        if(negative) set.complement();
        return true;
    }
    static bool repeat(Text s,size_t &i,Op &item) {
        if(i==s.size()) return true;
        switch(s[i]) {
        case '*': item.min=0; item.max=unbounded; break;
        case '+': item.max=unbounded; break;
        case '?': item.min=0; break;
        case '{': {
            ++i;
            auto count=[&](uint32_t &n) {
                size_t start=i;
                n=0;
                while(i<s.size()&&s[i]>='0'&&s[i]<='9') {
                    n=n*10+s[i++]-'0';
                    if(n>65535) return false;
                }
                return i!=start;
            };
            if(!count(item.min)) return false;
            item.max=item.min;
            if(i<s.size()&&s[i]==',') {
                ++i;
                if(i<s.size()&&s[i]=='}') item.max=unbounded;
                else if(!count(item.max)) return false;
            }
            if(i==s.size()||s[i]!='}'||item.max<item.min) return false;
            break;
        }
        default: return true;
        }
        ++i;
        if(i<s.size()&&s[i]=='?') { ++i; item.lazy=true; }
        return true;
    }
    bool sequence(Text s) {
        std::vector<uint32_t> opened;
        if(s.starts_with('^')) { first=true; s.remove_prefix(1); }
        for(size_t i=0;i<s.size();) {
            char32_t c=s[i++];
            if(c=='$'&&i==s.size()) { last=true; break; }
            if(c=='('||c==')') {
                uint32_t index;
                if(c=='(') {
                    if(s.substr(i).starts_with(U"?:")) { opened.push_back(0); i+=2; continue; }
                    index=2*++groups;
                    opened.push_back(index);
                } else {
                    if(opened.empty()) return false;
                    index=opened.back()+1; opened.pop_back();
                    if(index==1) continue;
                }
                Op &op=code.emplace_back();
                op.kind=Capture;
                op.min=index;
                continue;
            }
            Op item;
            if(c=='[') {
                if(!characterClass(s,i,item.set)) return false;
            } else if(c=='\\'&&i<s.size()&&classEscape(item.set,s[i])) {
                ++i;
            } else {
                if(c=='\\') {
                    if(!escape(s,i,c)) return false;
                } else if(Text(U".^$*+?{}|]").find(c)!=Text::npos) return false;
                add(item.set,c);
                item.literal+=fold?lower(c):c;
            }
            if(!repeat(s,i,item)) return false;
            if(!item.literal.empty()&&item.min==1&&item.max==1) {
                if(!code.empty()&&code.back().kind==Literal) {
                    code.back().literal+=item.literal;
                    continue;
                }
                item.kind=Literal;
            }
            code.push_back(std::move(item));
        }
        if(!opened.empty()||code.empty()) return false;
        if(fold) for(auto &op:code) if(op.kind==Literal)
            for(char32_t c:op.literal) op.foldMask+=c>='a'&&c<='z'?32:0;
        // A variable repetition may consume its maximal run only if no
        // following token can start with a character from that run. A
        // lazy final repetition additionally requires an end anchor.
        for(size_t i=0;i<code.size();i++) {
            const Op &item=code[i];
            if(item.kind!=Class||item.min==item.max) continue;
            if(!first&&(code.size()!=1||last)) return false;
            bool required=last;
            for(size_t j=i+1;j<code.size();j++) {
                if(code[j].kind==Capture) continue;
                if(item.set.intersects(code[j].set)) return false;
                if(code[j].min>0) { required=true; break; }
            }
            if(item.lazy&&!required) return false;
        }
        return true;
    }
    bool prefix(Text s,size_t pos,Text literal) const {
        if(literal.size()>s.size()-pos) return false;
        if(!fold) return s.substr(pos,literal.size())==literal;
        for(char32_t c:literal) if(lower(s[pos++])!=c) return false;
        return true;
    }
    bool literalAt(Text s,size_t pos,const Op &op) const {
        size_t n=op.literal.size();
        if(n>s.size()-pos) return false;
        const char32_t *p=s.data()+pos;
        size_t i=0;
#if defined(__ARM_NEON)
        if(n>=4) {
            uint32x4_t diff=vdupq_n_u32(0);
            for(;i+4<=n;i+=4) {
                uint32x4_t input,expected;
                std::memcpy(&input,p+i,16);
                std::memcpy(&expected,op.literal.data()+i,16);
                if(fold) {
                    uint32x4_t mask;
                    std::memcpy(&mask,op.foldMask.data()+i,16);
                    input=vorrq_u32(input,mask);
                }
                diff=vorrq_u32(diff,veorq_u32(input,expected));
            }
            if(vmaxvq_u32(diff)) return false;
        }
#endif
        for(;i<n;i++) if((fold?p[i]|op.foldMask[i]:p[i])!=op.literal[i]) return false;
        return true;
    }
    size_t skip(Text input,size_t pos) const {
#if defined(__ARM_NEON)
        if(firstCount>4) return pos;
        while(pos+4<=input.size()) {
            uint32x4_t block;
            std::memcpy(&block,input.data()+pos,16);
            auto found=vceqq_u32(block,vdupq_n_u32(initials[0]));
            if(firstCount>=2) found=vorrq_u32(found,vceqq_u32(block,vdupq_n_u32(initials[1])));
            if(firstCount>=3) found=vorrq_u32(found,vceqq_u32(block,vdupq_n_u32(initials[2])));
            if(firstCount==4) found=vorrq_u32(found,vceqq_u32(block,vdupq_n_u32(initials[3])));
            if(vmaxvq_u32(found)) break;
            pos+=4;
        }
#else
        (void)input;
#endif
        return pos;
    }
public:
    static std::unique_ptr<LinearPattern> compile(Text source,Text flags,size_t captures) {
        if(flags.find_first_of(U"mu")!=Text::npos||source.size()>1024||
           std::any_of(source.begin(),source.end(),[](char32_t c){return c>=128;})) return {};
        auto pat=std::make_unique<LinearPattern>();
        pat->fold=flags.find('i')!=Text::npos;
        if(!pat->literals(source)) {
            pat->alternatives.clear();
            pat->captureAll=false;
            if(!pat->sequence(source)) return {};
        }
        if(pat->groups+1!=captures) return {};
        return pat;
    }
    // If every transition treats all decimal digits alike, a decimal
    // word is characterized by just its sign and length. Prove that
    // length cannot affect the answer over the entire JS safe-integer
    // domain. Only then can a boolean test bypass ToString.
    int integerPlan() const {
        if(!alternatives.empty()) return -1;
        for(const Op &op:code) {
            if(op.kind==Literal&&op.literal.find_first_of(U"0123456789")!=String::npos) return -1;
            if(op.kind==Class) for(char32_t d='1';d<='9';d++)
                if(op.set.has(d)!=op.set.has('0')) return -1;
        }
        std::vector<size_t> scratch(2*(groups+1));
        int mask=0;
        for(int sign=0;sign<=1;sign++) {
            Text decimal=sign?U"-1111111111111111":U"1111111111111111";
            bool answer=search(decimal,0,false,scratch);
            for(unsigned digits=1;digits<16;digits++)
                if(search(decimal.substr(0,sign+digits),0,false,scratch)!=answer) return -1;
            mask|=int(answer)<<sign;
        }
        return mask;
    }
    // Unanchored, single-unit alternatives. The two bytes encode
    // exactly which units can start a successful match.
    V singleUnitPlan() const {
        if(first||last) return no;
        if(!alternatives.empty()) {
            if(firstCount>2||!firstCount) return no;
            for(auto &word:alternatives) if(word.size()!=1) return no;
            return fix(initials[0]|(initials[firstCount-1]<<8));
        }
        if(code.size()!=1||code[0].kind!=Class||code[0].min!=1||
           code[0].max!=1||code[0].set.other||code[0].set.white) return no;
        unsigned units[2],count=0;
        for(unsigned c=0;c<128;c++) if(code[0].set.has(c)) {
            if(count==2) return no;
            units[count++]=c;
        }
        return count?fix(units[0]|(units[count-1]<<8)):no;
    }
    bool search(Text s,size_t from,bool anchored,std::span<size_t> match) const {
        if(first&&from>0) return false;
        const size_t end=first||anchored?from:s.size();
        if(!alternatives.empty()) {
            for(size_t pos=from;pos<=end&&pos<s.size();pos++) {
                if(!anchored&&s.size()-pos>=8) {
                    pos=skip(s,pos);
                    if(pos==s.size()) return false;
                }
                unsigned mask=s[pos]<128?starts[s[pos]]:0;
                for(;mask;mask&=mask-1) {
                    const String &literal=alternatives[std::countr_zero(mask)];
                    if(literal.size()>1&&!prefix(s,pos+1,Text(literal).substr(1))) continue;
                    match[0]=pos; match[1]=pos+literal.size();
                    if(captureAll) { match[2]=match[0]; match[3]=match[1]; }
                    return true;
                }
            }
            return false;
        }
        // Unanchored greedy runs need no retry at an interior position.
        // If a whole run is too short, all its suffixes are too short.
        if(!first&&!last&&!anchored&&code.size()==1&&code[0].kind==Class&&code[0].min>0) {
            const Op &op=code[0];
            for(size_t pos=from;pos<s.size();) {
                if(!op.set.has(s[pos])) { ++pos; continue; }
                size_t begin=pos++, limit=std::min(s.size(),begin+op.max);
                while(pos<limit&&op.set.has(s[pos])) ++pos;
                if(pos-begin<op.min) continue;
                match[0]=begin; match[1]=pos;
                return true;
            }
            return false;
        }
        for(size_t start=from;start<=end;start++) {
            size_t pos=start;
            bool ok=true;
            for(const Op &op:code) {
                if(op.kind==Capture) match[op.min]=pos;
                else if(op.kind==Literal) {
                    if(!literalAt(s,pos,op)) { ok=false; break; }
                    pos+=op.literal.size();
                } else {
                    size_t before=pos;
                    const size_t limit=std::min(s.size(),pos+op.max);
                    while(pos<limit&&op.set.has(s[pos])) ++pos;
                    if(pos-before<op.min) { ok=false; break; }
                }
            }
            if(ok&&(!last||pos==s.size())) {
                match[0]=start; match[1]=pos;
                return true;
            }
        }
        return false;
    }
};
}
