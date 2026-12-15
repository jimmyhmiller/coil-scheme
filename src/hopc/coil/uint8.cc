#include "js.hh"
#include <algorithm>

namespace js {
namespace {
enum class Last { Loose, Strict, Stop };
struct Options {
    bool url=false, omit=false;
    Last last=Last::Loose;
};
Options options(VM &vm,V &arg,bool encode) {
    Options mode;
    if(arg==undef) return mode;
    if(!jsObject(arg)) throw GuestError(ErrorKind::Type,"expected an options object");
    V alphabet=vm.get(arg,U"alphabet");
    if(alphabet!=undef) {
        if(!isStr(alphabet)||(text(alphabet)!=U"base64"&&text(alphabet)!=U"base64url"))
            throw GuestError(ErrorKind::Type,"invalid base64 alphabet");
        mode.url=text(alphabet)==U"base64url";
    }
    if(encode) mode.omit=truthy(vm.get(arg,U"omitPadding"));
    else {
        V last=vm.get(arg,U"lastChunkHandling");
        if(last!=undef) {
            if(isStr(last)&&text(last)==U"strict") mode.last=Last::Strict;
            else if(isStr(last)&&text(last)==U"stop-before-partial") mode.last=Last::Stop;
            else if(!isStr(last)||text(last)!=U"loose")
                throw GuestError(ErrorKind::Type,"invalid base64 chunk handling");
        }
    }
    return mode;
}
void requireBytes(V self) {
    if(!isView(self)||element(self)!=Element::Uint8)
        throw GuestError(ErrorKind::Type,"Uint8Array receiver expected");
}
uint8_t *start(V view) {
    return storageBytes(field(view,Storage))+integer(field(view,Payload));
}
template<bool hex>
V encode(VM &vm,V &self,Slots args,bool) {
    requireBytes(self);
    Options mode;
    if constexpr(!hex) if(!args.empty()) mode=options(vm,args[0],true);
    size_t n=checkedViewLength(self);
    auto data=start(self);
    String result;
    if constexpr(hex) {
        constexpr char32_t digits[]=U"0123456789abcdef";
        result.resize(n*2);
        for(size_t i=0;i<n;i++) {
            result[2*i]=digits[data[i]>>4];
            result[2*i+1]=digits[data[i]&15];
        }
    } else {
        auto alphabet=mode.url?U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_":
                               U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        result.reserve(4*((n+2)/3));
        size_t i=0;
        for(;i+3<=n;i+=3) {
            unsigned x=(data[i]<<16)|(data[i+1]<<8)|data[i+2];
            result.push_back(alphabet[x>>18]);
            result.push_back(alphabet[(x>>12)&63]);
            result.push_back(alphabet[(x>>6)&63]);
            result.push_back(alphabet[x&63]);
        }
        if(i<n) {
            unsigned x=(data[i]<<8)|(i+1<n?data[i+1]:0);
            result.push_back(alphabet[x>>10]);
            result.push_back(alphabet[(x>>4)&63]);
            if(i+1<n) result.push_back(alphabet[(x<<2)&63]);
            if(!mode.omit) while(result.size()%4) result.push_back('=');
        }
    }
    return vm.string(result);
}

int digit(char32_t c) {
    if(c>='0'&&c<='9') return c-'0';
    c|=32;
    return c>='a'&&c<='f'?int(c-'a'+10):-1;
}
int sextet(char32_t c,bool url) {
    if(c>='A'&&c<='Z') return c-'A';
    if(c>='a'&&c<='z') return c-'a'+26;
    if(c>='0'&&c<='9') return c-'0'+52;
    if(c==(url?U'-':U'+')) return 62;
    if(c==(url?U'_':U'/')) return 63;
    return -1;
}
void skipSpace(Text s,size_t &i) {
    while(i<s.size()) {
        auto c=s[i];
        if(c!=9&&c!=10&&c!=12&&c!=13&&c!=32) break;
        ++i;
    }
}
struct Counts { size_t read=0,written=0; };
Counts decodeHex(Text s,uint8_t *dst,size_t capacity) {
    if(s.size()&1) throw GuestError(ErrorKind::Syntax,"odd hexadecimal string length");
    size_t n=std::min(s.size()/2,capacity);
    for(size_t i=0;i<n;++i) {
        int hi=digit(s[2*i]),lo=digit(s[2*i+1]);
        if((hi|lo)<0) throw GuestError(ErrorKind::Syntax,"invalid hexadecimal digit");
        dst[i]=(hi<<4)|lo;
    }
    return {2*n,n};
}
// Commit one complete block at a time. A syntax error preserves the
// valid prefix of the destination. A short destination returns the
// exact string position at which decoding can safely resume.
Counts decode64(Text s,uint8_t *dst,size_t capacity,Options mode) {
    Counts done;
    size_t i=0;
    while(done.written<capacity) {
        unsigned x=0,n=0;
        for(;;) {
            skipSpace(s,i);
            bool end=i==s.size();
            if(end||s[i]=='=') {
                if(end) {
                    if(!n) return {i,done.written};
                    if(mode.last==Last::Stop) return done;
                    if(mode.last==Last::Strict||n==1)
                        throw GuestError(ErrorKind::Syntax,"incomplete base64 block");
                } else {
                    if(n<2) throw GuestError(ErrorKind::Syntax,"invalid base64 padding");
                    skipSpace(s,++i);
                    if(n==2) {
                        if(i==s.size()&&mode.last==Last::Stop) return done;
                        if(i<s.size()&&s[i]=='=') skipSpace(s,++i);
                        else throw GuestError(ErrorKind::Syntax,"invalid base64 padding");
                    }
                    if(i!=s.size()) throw GuestError(ErrorKind::Syntax,"unexpected data after base64 padding");
                    if(mode.last==Last::Strict&&(x&(n==2?15:3)))
                        throw GuestError(ErrorKind::Syntax,"nonzero trailing base64 bits");
                }
                dst[done.written++]=x>>(n*6-8);
                if(n==3) dst[done.written++]=x>>2;
                return {i,done.written};
            }
            int v=sextet(s[i++],mode.url);
            if(v<0) throw GuestError(ErrorKind::Syntax,"invalid base64 character");
            if(n>capacity-done.written) return done;
            x=(x<<6)|unsigned(v);
            if(++n==4) break;
        }
        dst[done.written++]=x>>16;
        dst[done.written++]=x>>8;
        dst[done.written++]=x;
        done.read=i;
    }
    return done;
}
template<bool hex,bool into>
V decodeInput(VM &vm,V &self,Slots args,bool) {
    if constexpr(into) {
        requireBytes(self);
        requireWritableView(self);
    }
    if(!isStr(at(args))) throw GuestError(ErrorKind::Type,"expected a string");
    Options mode;
    if constexpr(!hex) if(args.size()>1) mode=options(vm,args[1],false);
    Text s=text(args[0]);
    size_t capacity=into?checkedViewLength(self):SIZE_MAX;
    std::vector<uint8_t> scratch;
    if constexpr(!into) scratch.resize(hex?s.size()/2:3*((s.size()+3)/4));
    uint8_t *dst=into?start(self):scratch.data();
    auto [read,written]=hex?decodeHex(s,dst,capacity):decode64(s,dst,capacity,mode);
    if constexpr(into) {
        Roots r(vm.ctx);
        V &result=r.keep(vm.object(Type::Object,0,2));
        vm.define(result,U"read",fix(read));
        vm.define(result,U"written",fix(written));
        return result;
    } else {
        V result=vm.newUint8Array(written);
        if(written) std::memcpy(start(result),dst,written);
        return result;
    }
}
}
void VM::installByteConversions() {
    V &ctor=*typedConstructors[size_t(Element::Uint8)];
    V &proto=*typedPrototypes[size_t(Element::Uint8)];
    method(ctor,U"fromBase64",decodeInput<false,false>,1);
    method(ctor,U"fromHex",decodeInput<true,false>,1);
    method(proto,U"setFromBase64",decodeInput<false,true>,1);
    method(proto,U"setFromHex",decodeInput<true,true>,1);
    method(proto,U"toBase64",encode<false>);
    method(proto,U"toHex",encode<true>);
}
}
