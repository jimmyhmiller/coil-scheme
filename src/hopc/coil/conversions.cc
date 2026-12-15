#include "js.hh"
#include "utf8.hh"

// Primitive conversions have no dependencies on a VM or a realm. Keep
// them in their own archive member so a native scalar import cannot
// pull the object and builtin implementations into the link.
namespace js {
std::string utf8(Text s) {
    std::string out;
    if(s.size()>=48) {
        uint32_t high=0;
        for(char32_t c:s) high|=c;
        if(high<128) {
            out.resize(s.size());
            std::copy_n(s.data(),s.size(),out.data());
            return out;
        }
        out.reserve(s.size());
    }
    encodeUtf8(s,[&](char byte){ out+=byte; });
    return out;
}
String decode(std::string_view bytes) {
    String out;
    decodeUtf8(bytes,[&](char32_t c){ out+=c; });
    return out;
}

std::string decimal(double d) {
    if(d==0) return "0";
    if(std::isnan(d)) return "NaN";
    if(std::isinf(d)) return d<0 ? "-Infinity" : "Infinity";
    char buf[64];
    auto end=std::to_chars(buf,buf+sizeof(buf),d,std::chars_format::general).ptr;
    std::string out(buf,end);
    size_t e=out.find('e');
    if (e==std::string::npos) return out;
    int exp=std::atoi(out.c_str()+e+1);
    out.resize(e);
    if (exp >= 21 || exp < -6) return out + (exp >= 0 ? "e+" : "e") + std::to_string(exp);
    std::string sign;
    if (out[0]=='-') { sign="-"; out.erase(0,1); }
    if(auto dot=out.find('.'); dot!=std::string::npos) out.erase(dot,1);
    if(exp<0) return sign+"0."+std::string(-1-exp,'0')+out;
    if(size_t(exp+1)<out.size()) out.insert(exp+1,1,'.');
    else out.resize(exp+1,'0');
    return sign+out;
}

int32_t int32(double d) {
    if(!std::isfinite(d)||d==0) return 0;
    return int32_t(int64_t(std::fmod(std::trunc(d),4294967296.)));
}
namespace {
Text skipSpace(Text s) {
    while(!s.empty()&&space(s.front())) s.remove_prefix(1);
    return s;
}
unsigned digitValue(char32_t c) {
    if(c>='0'&&c<='9') return c-'0';
    c|=32;
    return c>='a'&&c<='z'?c-'a'+10:36;
}
// Powers of two can be rounded exactly in one pass, even when the
// integer does not fit a native word. Keep 53 bits and the rounding bits.
double integerDigits(Text s,unsigned base,bool whole) {
    if(s.empty()||digitValue(s.front())>=base) return NAN;
    if(base==10) {
        size_t end=0;
        while(end<s.size()&&digitValue(s[end])<10) ++end;
        if(whole&&end!=s.size()) return NAN;
        if(end<=15) {
            uint64_t n=0;
            for(size_t i=0;i<end;++i) n=n*10+s[i]-'0';
            return double(n);
        }
        return std::strtod(utf8(s.substr(0,end)).c_str(),nullptr);
    }
    if((base&(base-1))==0) {
        uint64_t value=0;
        unsigned n=0;
        bool round=false, sticky=false;
        for(char32_t c:s) {
            unsigned d=digitValue(c);
            if(d>=base) { if(whole) return NAN; break; }
            for(unsigned bit=base>>1;bit;bit>>=1) {
                bool one=d&bit;
                if(!n&&!one) continue;
                if(n<53) value=value*2+one;
                else if(n==53) round=one;
                else sticky|=one;
                if(n<=1024) ++n;
            }
        }
        if(n<=53) return double(value);
        if(n>1024) return INFINITY;
        return std::ldexp(double(value+(round&&(sticky||(value&1)))),int(n)-53);
    }
    double n=0;
    for(char32_t c:s) {
        unsigned d=digitValue(c);
        if(d>=base) { if(whole) return NAN; break; }
        n=n*base+d;
    }
    return n;
}
}
double parseInteger(Text input,int radix) {
    Text s=skipSpace(input);
    if(radix&&(radix<2||radix>36)) return NAN;
    bool negative=s.starts_with('-');
    if(negative||s.starts_with('+')) s.remove_prefix(1);
    if((!radix||radix==16)&&s.size()>=2&&s[0]=='0'&&(s[1]|32)=='x') {
        radix=16;
        s.remove_prefix(2);
    }
    double value=integerDigits(s,radix?unsigned(radix):10,false);
    return negative?-value:value;
}
// parseFloat accepts a decimal prefix. ToNumber accepts the whole
// string and also permits unsigned hexadecimal, binary and octal.
double parseNumeric(Text input,bool whole) {
    Text s=skipSpace(input);
    if(whole) {
        while(!s.empty()&&space(s.back())) s.remove_suffix(1);
        if(s.empty()) return 0;
        if(s.size()>=2&&s[0]=='0') {
            switch(s[1]|32) {
            case 'x': return integerDigits(s.substr(2),16,true);
            case 'o': return integerDigits(s.substr(2),8,true);
            case 'b': return integerDigits(s.substr(2),2,true);
            }
        }
    }
    size_t pos=s.starts_with('-')||s.starts_with('+');
    if(s.substr(pos).starts_with(U"Infinity")&&(!whole||pos+8==s.size()))
        return s[0]=='-'?-INFINITY:INFINITY;
    auto digits=[&]() {
        size_t start=pos;
        while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9') ++pos;
        return pos!=start;
    };
    bool number=digits();
    if(pos<s.size()&&s[pos]=='.') { ++pos; number=digits()||number; }
    if(!number) return NAN;
    if(pos<s.size()&&(s[pos]|32)=='e') {
        size_t exp=pos++;
        if(pos<s.size()&&(s[pos]=='+'||s[pos]=='-')) ++pos;
        if(!digits()) pos=exp;
    }
    if(whole&&pos!=s.size()) return NAN;
    return std::strtod(utf8(s.substr(0,pos)).c_str(),nullptr);
}
}
