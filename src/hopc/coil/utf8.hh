#pragma once
#include "scheme.hh"

namespace js {
// The guest string representation stores one UTF-16 code unit in each
// word. Scheme strings instead store one Unicode scalar in each word.
template<class Put>
inline void putUtf16(uint32_t c,Put put) {
    if(c>0x10ffff || (c>=0xd800 && c<=0xdfff)) c=0xfffd;
    if(c>0xffff) {
        c-=0x10000;
        put(char32_t(0xd800+(c>>10)));
        c=0xdc00+(c&1023);
    }
    put(char32_t(c));
}

// Replace each maximal subpart of a malformed sequence. In particular,
// never consume the first byte of the next character on a failed read.
template<class Put>
inline void decodeUtf8(std::string_view bytes,Put put) {
    for(size_t i=0;i<bytes.size();) {
        unsigned lead=uint8_t(bytes[i++]);
        if(lead<128) { put(char32_t(lead)); continue; }
        if(lead<0xc2 || lead>0xf4) { put(char32_t(0xfffd)); continue; }
        unsigned n=lead<0xe0 ? 1 : lead<0xf0 ? 2 : 3;
        unsigned c=lead&((1u<<(6-n))-1);
        unsigned low=lead==0xe0 ? 0xa0 : lead==0xf0 ? 0x90 : 0x80;
        unsigned high=lead==0xed ? 0x9f : lead==0xf4 ? 0x8f : 0xbf;
        for(unsigned j=0;j<n;++j) {
            if(i==bytes.size()) { c=0xfffd; break; }
            unsigned next=uint8_t(bytes[i]);
            if(next<low || next>high) { c=0xfffd; break; }
            ++i;
            c=(c<<6)|(next&63);
            low=0x80;
            high=0xbf;
        }
        putUtf16(c,put);
    }
}

// Strings contain JS UTF-16 code units. Combine surrogate pairs only at
// a Unicode boundary. Preserve replacement behavior across output chunks.
template<class Put>
inline void encodeUtf8(sc::Text s,Put put) {
    for (size_t i=0; i<s.size(); ++i) {
        uint32_t c=s[i];
        if (c >= 0xd800 && c < 0xe000) {
            if (c < 0xdc00 && i+1 < s.size() && s[i+1] >= 0xdc00 && s[i+1] < 0xe000)
                c=0x10000+((c-0xd800)<<10)+(s[++i]-0xdc00);
            else c=0xfffd;
        }
        if (c < 128) put(char(c));
        else {
            if (c < 2048) put(char(192 | (c>>6)));
            else {
                if (c < 65536) put(char(224 | (c>>12)));
                else {
                    put(char(240 | (c>>18)));
                    put(char(128 | ((c>>12)&63)));
                }
                put(char(128 | ((c>>6)&63)));
            }
            put(char(128 | (c&63)));
        }
    }
}
}
