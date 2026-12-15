#pragma once
#include "js.hh"
#include <bitset>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace js {
// Compute necessary conditions for a match. A concatenation must see
// every mandatory part. For a disjunction take the union of the possible
// sets from each branch. Optional parts and lookarounds never require
// consuming an input character. Derive the masks while parsing the
// actual ECMAScript program, after character set and case expansion.
class RegExpFilter {
public:
    using Mask=std::bitset<128>;
    struct Summary {
        uint32_t minimum=0;
        bool anchored=false;
        Mask first, required;
        void append(const Summary &b) {
            if(!minimum) first|=b.first;
            if(b.minimum&&(!minimum||required.count()>b.required.count())) required=b.required;
            minimum+=std::min(UINT32_MAX-minimum,b.minimum);
            anchored|=b.anchored;
        }
        void alternate(const Summary &b) {
            first|=b.first;
            required|=b.required;
            minimum=std::min(minimum,b.minimum);
            anchored&=b.anchored;
        }
        void repeat(size_t low,size_t high) {
            if(!high) { *this={}; return; }
            if(!low) {
                anchored=false;
                minimum=0;
                required.reset();
            } else if(minimum) {
                minimum=low>UINT32_MAX/minimum?UINT32_MAX:uint32_t(low*minimum);
            }
        }
    };
private:
    Mask first,required;
    bool testFirst=false,scan=false;
#if defined(__ARM_NEON)
    unsigned literal=128;
#endif
public:
    void compile(const Summary &summary,bool anchored) {
        if(!summary.minimum) return;
        first=summary.first;
        required=summary.required;
        testFirst=anchored&&!first.all();
        scan=required.count()<48&&(!anchored||required.count()<first.count());
#if defined(__ARM_NEON)
        if(scan&&required.count()==1)
            for(unsigned c=0;c<128;++c) if(required[c]) literal=c;
#endif
    }
    // A necessary character class is a one-state rejecting automaton.
    // State 3 scans. State 1 hands the original string to the full
    // matcher, including when a non-ASCII code unit is encountered.
    V asciiTable(Context *ctx) const {
        if(!scan) return no;
        // A wide interval of definitely excluded units can be tested
        // two UTF-16 slots at a time. The remainder of the alphabet
        // (including non-ASCII) must still use the ordinary matcher.
        size_t lo=0,n=0;
        for(size_t i=0;i<128;) {
            if(required[i]) { ++i; continue; }
            size_t begin=i++;
            while(i<128&&!required[i]) ++i;
            if(i-begin>n) { lo=begin; n=i-begin; }
        }
        if(n>=90) {
            V bounds=ctx->allocate(SC_KIND_BYTEVECTOR,16,3);
            sc::data(bounds)[0]=lo*0x100000001ULL;
            sc::data(bounds)[1]=(lo+n-1)*0x100000001ULL;
            return bounds;
        }
        constexpr size_t bytes=4*128;
        V table=ctx->allocate(SC_KIND_BYTEVECTOR,bytes,1+bytes/sizeof(V));
        auto rows=reinterpret_cast<uint8_t *>(sc::data(table));
        std::fill_n(rows,bytes,0);
        rows[0]=3;
        for(unsigned c=0;c<128;++c) rows[3*128+c]=required[c]?1:3;
        return table;
    }
    bool mayStart(unsigned c) const { return !testFirst||first[c]; }
    bool possible(Text s,size_t start) const {
        if(testFirst&&(start==s.size()||(s[start]<128&&!first[s[start]]))) return false;
        // Avoid a second long scan when PCRE can use its own search.
        // Non-ASCII units are always possible, including surrogate halves.
        if(!scan||s.size()-start>96) return true;
#if defined(__ARM_NEON)
        if(literal<128&&s.size()-start>=8) {
            auto need=vdupq_n_u32(literal);
            auto seen=vdupq_n_u32(0);
            // The equality mask sets every bit in a matching lane.
            // OR the actual units in too, to keep non-ASCII uncertain.
            do {
                uint32x4_t block;
                std::memcpy(&block,s.data()+start,sizeof(block));
                seen=vorrq_u32(seen,vorrq_u32(block,vceqq_u32(need,block)));
                start+=4;
            } while(start+4<=s.size());
            if(vmaxvq_u32(seen)>127) return true;
        }
#endif
        for(size_t i=start;i<s.size();i++)
            if(s[i]>=128||required[s[i]]) return true;
        return false;
    }
};
}
