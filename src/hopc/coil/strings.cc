#include "string-ops.hh"

// Only APIs needing a contiguous char32_t view widen the external
// code units. The traced owner keeps both buffers alive until collection.
sc::Text sc::externalText(V x) {
    auto& cache=*reinterpret_cast<std::u32string*>(data(x)[1]);
    if(cache.empty()&&size(x)) {
        cache.resize(size(x));
        if(data(x)[3]==1)
            std::copy_n(reinterpret_cast<const uint8_t*>(data(x)[2]),size(x),cache.data());
        else
            std::copy_n(reinterpret_cast<const char16_t*>(data(x)[2]),size(x),cache.data());
    }
    return cache;
}

// Short slices need only the leaves they intersect. Always process the
// smaller part first, so even a million consecutive prepends or appends
// need at most one saved range per bit of the string length.
namespace sc {
static void copyRange(V root,size_t from,size_t count,char32_t* output) {
    struct Range { V node; size_t offset, length; char32_t* to; };
    Range pending[std::bit_width(size_t(js::VM::maxStringUnits))];
    size_t depth=0;
    Range r{root,from,count,output};
    for(;;) {
        while(is(r.node,SC_KIND_HOST_ROPE)&&!data(r.node)[3]) {
            V a=data(r.node)[0],b=data(r.node)[1];
            size_t n=size(a);
            if(r.offset>=n) {
                r.node=b;
                r.offset-=n;
            } else if(r.length<=n-r.offset) {
                r.node=a;
            } else {
                size_t left=n-r.offset;
                Range x{a,r.offset,left,r.to},y{b,0,r.length-left,r.to+left};
                if(x.length>y.length) std::swap(x,y);
                pending[depth++]=y;
                r=x;
            }
        }
        std::copy_n(text(r.node).data()+r.offset,r.length,r.to);
        if(!depth) break;
        r=pending[--depth];
    }
}

char32_t ropeUnit(V x,size_t at) {
    // Accessing a freshly appended suffix is constant time. Bound the
    // cost of repeated indexing down a long spine by caching deep nodes.
    for(unsigned depth=0;depth<64&&is(x,SC_KIND_HOST_ROPE)&&!data(x)[3];++depth) {
        V left=data(x)[0];
        size_t n=size(left);
        if(at<n) x=left;
        else { at-=n; x=data(x)[1]; }
    }
    return text(x)[at];
}

Text ropeText(V root) {
    static_assert(SC_ROPE_WORDS==5);
    auto n=size(root);
    if(data(root)[3]) return {reinterpret_cast<const char32_t*>(data(root)[3]),n};
    auto* context=reinterpret_cast<Context*>(data(root)[2]);
    auto* start=static_cast<char32_t*>(scheme_backing(context,root,n*sizeof(char32_t)));
    copyRange(root,0,n,start);
    data(root)[3]=reinterpret_cast<V>(start);
    data(root)[0]=data(root)[1]=undef;
    return {start,n};
}
}

namespace js {
bool VM::isRegExp(V value) {
    if(!jsObject(value)) return false;
    bool native=hasType(value,Type::RegExp);
    V matcher=read(value,matchHook.key);
    return matcher==undef?native:truthy(matcher);
}

V VM::concatenate(V left,V right) {
    if(!size(left)) return right;
    if(!size(right)) return left;
    size_t n=size(left)+size(right);
    if(n>maxStringUnits) throw GuestError(ErrorKind::Range,"Invalid string length");
    Roots roots(ctx);
    V& a=roots.keep(left);
    V& b=roots.keep(right);
    if(n>=ropeThreshold) {
        V result=ctx->allocate(SC_KIND_HOST_ROPE,n,SC_ROPE_WORDS);
        field(result,0)=a;
        field(result,1)=b;
        field(result,2)=reinterpret_cast<V>(ctx);
        field(result,3)=0;
        return result;
    }
    V result=ctx->newString(n);
    auto* out=reinterpret_cast<char32_t*>(data(result));
    Text x=text(a),y=text(b);
    std::copy(y.begin(),y.end(),std::copy(x.begin(),x.end(),out));
    return result;
}

namespace {
V rawTemplate(VM &vm,V &,Slots args,bool) {
    Roots r(vm.ctx);
    V &cooked=r.keep(vm.box(at(args)));
    V &raw=r.keep(vm.box(vm.get(cooked,U"raw")));
    size_t count=vm.lengthOf(raw);
    String result;
    // Snapshot length only. Each conversion can change later segments.
    for(size_t i=0;i<count;++i) {
        if(i&&i<args.size()) result+=text(vm.stringOf(args[i]));
        result+=text(vm.stringOf(vm.indexGet(raw,i)));
    }
    return vm.string(result);
}
V stringCtor(VM &vm,V &,Slots args,bool construct) {
    V value=at(args);
    if(args.empty()) value=vm.ascii("");
    else if(hasType(value,Type::Symbol)&&!construct) {
        V desc=field(value,Payload);
        value=vm.string(U"Symbol("+(desc==undef?String():String(text(desc)))+U")");
    } else value=vm.stringOf(value);
    return construct?vm.box(value):value;
}
V stringValue(VM &vm,V &self,Slots,bool) {
    if(isStr(self)) return self;
    if(hasType(self,Type::String)) return field(self,Payload);
    if(self==vm.prototype(Type::String)) return vm.ascii("");
    throw GuestError(ErrorKind::Type,"String receiver expected");
}
template<int mode,bool probe>
V trimmed(VM &vm,V str) {
    Text s=text(str);
    if(mode<=0) while(!s.empty()&&space(s.front())) s.remove_prefix(1);
    if(mode>=0) while(!s.empty()&&space(s.back())) s.remove_suffix(1);
    if(s.size()==size(str)) return str;
    return probe?vm.tryString(s):vm.string(s);
}
template<int mode>
V trim(VM &vm,V &self,Slots,bool) {
    return trimmed<mode,false>(vm,receiverString(vm,self));
}
template<int mode>
V tryTrim(VM &vm,V self,V,V) {
    return isStr(self)?trimmed<mode,true>(vm,self):retryCall;
}
template<bool repair>
V wellFormed(VM &vm,V &self,Slots,bool) {
    V str=receiverString(vm,self);
    Text input=text(str);
    String output;
    for(size_t i=0;i<input.size();++i) {
        char32_t c=input[i];
        if(c<0xd800||c>0xdfff) continue;
        if(c<0xdc00&&i+1<input.size()&&input[i+1]>=0xdc00&&input[i+1]<=0xdfff) {
            ++i;
            continue;
        }
        if constexpr(!repair) return no;
        if(output.empty()) output.assign(input);
        output[i]=0xfffd;
    }
    if constexpr(!repair) return yes;
    return output.empty()?str:vm.string(output);
}
enum class CharOp { Char, Code, Point, At };
template<CharOp op>
V character(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &str=r.keep(receiverString(vm,self));
    double pos=integral(vm.numeric(at(args)));
    if(op==CharOp::At&&pos<0) pos+=size(str);
    if(!(pos>=0&&pos<size(str))) {
        if(op==CharOp::Char) return vm.ascii("");
        if(op==CharOp::Code) return vm.ctx->number(NAN);
        return undef;
    }
    size_t i=pos;
    char32_t c=unitAt(str,i);
    if(op==CharOp::At||op==CharOp::Char) return vm.string({&c,1});
    if(op==CharOp::Point&&c>=0xd800&&c<0xdc00&&i+1<size(str)) {
        char32_t next=unitAt(str,i+1);
        if(next>=0xdc00&&next<0xe000) return fix(0x10000+((c-0xd800)<<10)+next-0xdc00);
    }
    return fix(c);
}
// Never form chains of views or retain a large backing store for a
// small substring. Repeatedly consuming a prefix copies geometrically
// shrinking buffers. The traced base survives any moving collection.
template<bool probe>
V substring(VM &vm,V &str,size_t from,size_t length) {
    static_assert(SC_SLICE_WORDS==3 && SC_SLICE_MIN>15);
    if(length==size(str)) return str;
    bool view=kind(str)==SC_KIND_HOST_SLICE;
    if((view || kind(str)==SC_KIND_STRING) && length>=SC_SLICE_MIN &&
       length*8>=size(view?data(str)[0]:str)) {
        if(probe&&vm.ctx->available()<SC_SLICE_WORDS) return retryCall;
        V result=vm.ctx->allocate(SC_KIND_HOST_SLICE,length,SC_SLICE_WORDS);
        data(result)[0]=view?data(str)[0]:str;
        data(result)[1]=fix(from)+(view?data(str)[1]:0);
        return result;
    }
    if(kind(str)==SC_KIND_HOST_ROPE&&!data(str)[3]) {
        if(probe&&vm.ctx->available()<std::max<size_t>(2,1+(length+1)/2)) return retryCall;
        V result=vm.ctx->newString(length);
        if(length) sc::copyRange(str,from,length,reinterpret_cast<char32_t*>(data(result)));
        return result;
    }
    Text value=text(str).substr(from,length);
    return probe?vm.tryString(value):vm.string(value);
}
enum class Extract { Slice, Substring, Substr };
template<Extract op>
V extract(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &str=r.keep(receiverString(vm,self));
    double n=size(str);
    double from=integral(vm.numeric(at(args)));
    double to=at(args,1)==undef?n:integral(vm.numeric(args[1]));
    if(op!=Extract::Substring&&from<0) from+=n;
    from=std::clamp(from,0.,n);
    if(op==Extract::Slice&&to<0) to+=n;
    if(op==Extract::Substr) to+=from;
    to=std::clamp(to,0.,n);
    if(op==Extract::Substring&&from>to) std::swap(from,to);
    return substring<false>(vm,str,size_t(from),size_t(std::max(0.,to-from)));
}
template<Extract op>
V tryExtract(VM &vm,V self,V a,V b) {
    if(!isStr(self)||(a!=undef&&!isFix(a))||(b!=undef&&!isFix(b))) return retryCall;
    int64_t n=size(self);
    int64_t from=a==undef?0:integer(a), to=b==undef?n:integer(b);
    if(op!=Extract::Substring&&from<0) from+=n;
    from=std::clamp<int64_t>(from,0,n);
    if(op==Extract::Slice&&to<0) to+=n;
    if(op==Extract::Substr) to+=from;
    to=std::clamp<int64_t>(to,0,n);
    if(op==Extract::Substring&&from>to) std::swap(from,to);
    return substring<true>(vm,self,from,std::max<int64_t>(0,to-from));
}
enum class Search { Index, Last, Includes, Starts, Ends };
template<Search op>
V searchText(Text str,Text sub,size_t start) {
    if(op==Search::Starts) return boolean(str.substr(start).starts_with(sub));
    if(op==Search::Ends) return boolean(str.substr(0,start).ends_with(sub));
    size_t i=op==Search::Last?str.rfind(sub,start):
        sub.size()==1?str.find(sub.front(),start):str.find(sub,start);
    if(op==Search::Includes) return boolean(i!=Text::npos);
    return i==Text::npos?fix(-1):fix(i);
}
template<Search op>
V trySearch(VM &,V self,V arg,V pos) {
    if(!isStr(self)||!isStr(arg)||(pos!=undef&&!isFix(pos))) return retryCall;
    int64_t n=size(self);
    int64_t from=pos!=undef?integer(pos):(op==Search::Last||op==Search::Ends?n:0);
    return searchText<op>(text(self),text(arg),std::clamp<int64_t>(from,0,n));
}
template<Search op>
V search(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &str=r.keep(receiverString(vm,self));
    if constexpr(op==Search::Includes||op==Search::Starts||op==Search::Ends)
        if(vm.isRegExp(at(args))) throw GuestError(ErrorKind::Type,"unexpected regular expression");
    V &sub=r.keep(vm.stringOf(at(args)));
    double n=size(str);
    double pos=at(args,1)!=undef?vm.numeric(args[1]):op==Search::Ends?n:NAN;
    if(op==Search::Last&&std::isnan(pos)) pos=n;
    return searchText<op>(text(str),text(sub),std::clamp(integral(pos),0.,n));
}
template<bool point>
V fromCodes(VM &vm,V &,Slots args,bool) {
    String out;
    for(V val:args) {
        double n=vm.numeric(val);
        if(!point) out+=uint16_t(int32(n));
        else if(!(n>=0&&n<=0x10ffff&&n==std::floor(n))) throw GuestError(ErrorKind::Range,"invalid code point");
        else if(n<65536) out+=char32_t(n);
        else {
            uint32_t c=uint32_t(n)-65536;
            out+=char32_t(0xd800+(c>>10));
            out+=char32_t(0xdc00+(c&1023));
        }
    }
    return vm.string(out);
}
// Annex B escape uses UTF-16 code units, including isolated surrogates.
// An invalid escape in unescape is copied literally, one unit at a time.
V legacyEscape(VM &vm,V &,Slots args,bool) {
    constexpr Text digits=U"0123456789ABCDEF";
    constexpr Text punctuation=U"@*_+-./";
    Text input=text(vm.stringOf(at(args)));
    String out;
    out.reserve(input.size());
    for(char32_t c:input) {
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
           punctuation.find(c)!=Text::npos) {
            out+=c;
        } else {
            out+='%';
            if(c>=256) {
                out+='u';
                out+=digits[(c>>12)&15];
                out+=digits[(c>>8)&15];
            }
            out+=digits[(c>>4)&15];
            out+=digits[c&15];
        }
    }
    return vm.string(out);
}
static int hexDigit(char32_t c) {
    if(c>='0'&&c<='9') return c-'0';
    if(c>='a'&&c<='f') return c-'a'+10;
    if(c>='A'&&c<='F') return c-'A'+10;
    return -1;
}
V legacyUnescape(VM &vm,V &,Slots args,bool) {
    Text input=text(vm.stringOf(at(args)));
    String out;
    out.reserve(input.size());
    for(size_t i=0;i<input.size();) {
        char32_t c=input[i++];
        if(c=='%'&&input.size()-i>=2) {
            const bool wide=input[i]=='u';
            size_t end=i+(wide?5:2);
            if(end<=input.size()) {
                char32_t value=0;
                size_t j=i+wide;
                for(;j<end;++j) {
                    int digit=hexDigit(input[j]);
                    if(digit<0) break;
                    value=(value<<4)|digit;
                }
                if(j==end) { c=value; i=end; }
            }
        }
        out+=c;
    }
    return vm.string(out);
}
template<bool component>
V encode(VM &vm,V &,Slots args,bool) {
    static constexpr auto allowed=[] {
        std::array<bool,256> map{};
        for(char c='0';c<='9';++c) map[c]=true;
        for(char c='A';c<='Z';++c) map[c]=true;
        for(char c='a';c<='z';++c) map[c]=true;
        for(char c:std::string_view("-_.!~*'()")) map[c]=true;
        if(!component) for(char c:std::string_view(";/?:@&=+$,#")) map[c]=true;
        return map;
    }();
    V input=vm.stringOf(at(args));
    Text s=text(input);
    size_t first=0;
    while(first<s.size()&&s[first]<128&&allowed[s[first]]) ++first;
    if(first==s.size()) return input;
    for(size_t i=first;i<s.size();i++) {
        if(s[i]>=0xd800&&s[i]<0xe000) {
            if(s[i]>=0xdc00||i+1==s.size()||s[i+1]<0xdc00||s[i+1]>=0xe000)
                throw GuestError(ErrorKind::URI,"invalid URI character");
            ++i;
        }
    }
    std::string out;
    static const char *hex="0123456789ABCDEF";
    out.reserve(s.size());
    for(unsigned char c:utf8(s)) {
        if(allowed[c]) out+=char(c);
        else { out+='%'; out+=hex[c>>4]; out+=hex[c&15]; }
    }
    return vm.ascii(out);
}
template<bool component>
V decodeUri(VM &vm,V &,Slots args,bool) {
    Text s=text(vm.stringOf(at(args)));
    String out;
    static constexpr std::string_view reserved=";/?:@&=+$,#";
    auto digit=[](char32_t c)->int {
        int value=hexDigit(c);
        if(value>=0) return value;
        throw GuestError(ErrorKind::URI,"malformed URI");
    };
    for(size_t i=0;i<s.size();) {
        if(s[i]!='%') { out+=s[i++]; continue; }
        auto byte=[&](){
            if(i+2>=s.size()||s[i]!='%') throw GuestError(ErrorKind::URI,"malformed URI");
            int b=(digit(s[i+1])<<4)|digit(s[i+2]);
            i+=3;
            return b;
        };
        auto c=byte();
        if(c<128) {
            if(!component&&reserved.find(c)!=reserved.npos) out+=s.substr(i-3,3);
            else out+=char32_t(c);
        } else {
            if(c<194||c>244) throw GuestError(ErrorKind::URI,"malformed URI");
            std::string bytes(1,char(c));
            for(int j=c<224?1:c<240?2:3;j>0;--j) bytes+=char(byte());
            String decoded=decode(bytes);
            if(utf8(decoded)!=bytes) throw GuestError(ErrorKind::URI,"malformed URI");
            out+=decoded;
        }
    }
    return vm.string(out);
}
}
// The caller either roots the inputs or preflights the whole
// reservation. Double the initialized span for a repeated prefix.
static void fillRepeated(char32_t *dst,size_t n,Text fill) {
    if(!n) return;
    if(fill.size()==1) {
        std::fill_n(dst,n,fill.front());
        return;
    }
    std::copy_n(fill.data(),std::min(n,fill.size()),dst);
    for(size_t i=fill.size();i<n;i*=2)
        std::copy_n(dst,std::min(i,n-i),dst+i);
}
static V repeatString(VM &vm,V &s,size_t n) {
    if(!size(s)||n==1) return s;
    size_t total=size(s)*n;
    V result=vm.ctx->newString(total);
    fillRepeated(reinterpret_cast<char32_t *>(data(result)),total,text(s));
    return result;
}
template<bool start>
static V padString(VM &vm,V &str,V &fill,size_t target) {
    V result=vm.ctx->newString(target);
    auto dst=reinterpret_cast<char32_t *>(data(result));
    size_t n=size(str),padding=target-n;
    fillRepeated(dst+(start?0:n),padding,text(fill));
    std::copy_n(text(str).data(),n,dst+(start?padding:0));
    return result;
}
template<bool start>
static V pad(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &str=r.keep(receiverString(vm,self));
    double target=integral(vm.numeric(at(args)));
    if(target<=double(size(str))) return str;
    V &fill=r.keep(at(args,1)==undef?field(*vm.codeUnits,32):vm.stringOf(args[1]));
    if(!size(fill)) return str;
    if(target>0x1fffffe8) throw GuestError(ErrorKind::Range,"invalid string length");
    return padString<start>(vm,str,fill,size_t(target));
}
template<bool start>
static V tryPad(VM &vm,V str,V count,V fill) {
    if(!isStr(str)||!isFix(count)) return retryCall;
    if(integer(count)<=int64_t(size(str))) return str;
    if(fill==undef) fill=field(*vm.codeUnits,32);
    if(!isStr(fill)) return retryCall;
    if(!size(fill)) return str;
    size_t n=integer(count);
    if(n>0x1fffffe8||!roomForString(vm,n)) return retryCall;
    return padString<start>(vm,str,fill,n);
}
static V tryRepeat(VM &vm,V str,V count,V) {
    if(!isStr(str)||!isFix(count)||integer(count)<0) return retryCall;
    size_t n=integer(count);
    if(!size(str)||n==1) return str;
    if(n>0x1fffffe8/size(str)||!roomForString(vm,size(str)*n))
        return retryCall;
    return repeatString(vm,str,n);
}
// A character map is a private two-level table of replacement
// strings. A false replacement copies one UTF-16 code unit unchanged.
// Allocate pages only for the high bytes used in the source program.
V VM::unitMap(Slots entries) {
    Roots r(ctx);
    if(!(entries.size()&1)||
       (entries[0]!=no&&!isStr(entries[0])))
        throw std::logic_error("invalid code unit map");
    V &table=r.keep(ctx->vector(257,no));
    ctx->write(table,field(table,256),entries[0]);
    for(size_t i=1;i<entries.size();i+=2) {
        V n=entries[i];
        if(!isFix(n)||n>fix(65535)||(entries[i+1]!=no&&!isStr(entries[i+1])))
            throw std::logic_error("invalid code unit entry");
        size_t hi=integer(n)>>8, lo=integer(n)&255;
        V page=field(table,hi);
        if(page==no) {
            page=ctx->vector(256,no);
            if(field(table,256)!=no)
                for(size_t j=0;j<256;j++) ctx->write(page,field(page,j),field(table,256));
            ctx->write(table,field(table,hi),page);
        }
        ctx->write(page,field(page,lo),entries[i+1]);
    }
    return table;
}

static V translateUnit(V table,char32_t ch) {
    V page=field(table,ch>>8);
    return page==no?field(table,256):field(page,ch&255);
}

// Return false before any visible effect on a failed guard. Guarding
// both strings excludes proxies, user coercions and indexed getters.
// The second pass reacquires all views after allocating the result.
V VM::translateUnits(V input,V start,V prefix,V table) {
    if(!isStr(input)||!isStr(prefix)||!isFix(start)||start>fix(size(input))||
       !is(table,SC_KIND_VECTOR)||size(table)!=257) return no;
    size_t begin=integer(start), total=size(prefix);
    if(begin==size(input)) return prefix;
    bool changed=false;
    for(char32_t ch:text(input).substr(begin)) {
        if(ch>0xffff) return no;
        V replacement=translateUnit(table,ch);
        changed|=replacement!=no;
        total+=replacement==no?1:size(replacement);
        if(total>0x1fffffe8) return no;
    }
    if(!changed&&!begin&&!size(prefix)) return input;
    Roots r(ctx);
    V &source=r.keep(input), &left=r.keep(prefix), &map=r.keep(table);
    V result=ctx->newString(total);
    auto dst=reinterpret_cast<char32_t *>(data(result));
    dst=std::copy(text(left).begin(),text(left).end(),dst);
    for(char32_t ch:text(source).substr(begin)) {
        V replacement=translateUnit(map,ch);
        if(replacement==no) *dst++=ch;
        else dst=std::copy(text(replacement).begin(),text(replacement).end(),dst);
    }
    return result;
}

JS_NATIVE(String,raw,rawTemplate,1);
JS_NATIVE(String,fromCharCode,fromCodes<false>,1);
JS_NATIVE(String,fromCodePoint,fromCodes<true>,1);
JS_NATIVE(StringPrototype,charAt,character<CharOp::Char>,1);
JS_NATIVE(StringPrototype,charCodeAt,character<CharOp::Code>,1);
JS_NATIVE(StringPrototype,codePointAt,character<CharOp::Point>,1);
JS_NATIVE(StringPrototype,at,character<CharOp::At>,1);
JS_NATIVE(StringPrototype,slice,extract<Extract::Slice>,2,tryExtract<Extract::Slice>);
JS_NATIVE(StringPrototype,substring,extract<Extract::Substring>,2,tryExtract<Extract::Substring>);
JS_NATIVE(StringPrototype,substr,extract<Extract::Substr>,2,tryExtract<Extract::Substr>);
JS_NATIVE(StringPrototype,indexOf,search<Search::Index>,1,trySearch<Search::Index>);
JS_NATIVE(StringPrototype,lastIndexOf,search<Search::Last>,1,trySearch<Search::Last>);
JS_NATIVE(StringPrototype,includes,search<Search::Includes>,1,trySearch<Search::Includes>);
JS_NATIVE(StringPrototype,startsWith,search<Search::Starts>,1,trySearch<Search::Starts>);
JS_NATIVE(StringPrototype,endsWith,search<Search::Ends>,1,trySearch<Search::Ends>);
JS_NATIVE(StringPrototype,isWellFormed,wellFormed<false>);
JS_NATIVE(StringPrototype,toWellFormed,wellFormed<true>);
JS_NATIVE(StringPrototype,trim,trim<0>,0,tryTrim<0>);
JS_NATIVE(StringPrototype,trimStart,trim<-1>,0,tryTrim<-1>);
JS_NATIVE(StringPrototype,trimEnd,trim<1>,0,tryTrim<1>);
JS_NATIVE(StringPadding,concat,[](VM &vm,V &self,Slots args,bool) {
    String result(text(receiverString(vm,self)));
    for(V x:args) result+=text(vm.stringOf(x));
    return vm.string(result);
},1);
JS_NATIVE(StringPadding,padStart,pad<true>,1,tryPad<true>);
JS_NATIVE(StringPadding,padEnd,pad<false>,1,tryPad<false>);
JS_NATIVE(StringPadding,repeat,[](VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &s=r.keep(receiverString(vm,self));
    double count=integral(vm.numeric(at(args)));
    if(count<0||!std::isfinite(count)) throw GuestError(ErrorKind::Range,"invalid string repetition");
    if(count*size(s)>0x1fffffe8) throw GuestError(ErrorKind::Range,"Invalid string length");
    return !size(s)?s:repeatString(vm,s,size_t(count));
},1,tryRepeat);
JS_NATIVE(URI,escape,legacyEscape,1);
JS_NATIVE(URI,unescape,legacyUnescape,1);
JS_NATIVE(URI,encodeURI,encode<false>,1);
JS_NATIVE(URI,encodeURIComponent,encode<true>,1);
JS_NATIVE(URI,decodeURI,decodeUri<false>,1);
JS_NATIVE(URI,decodeURIComponent,decodeUri<true>,1);

void VM::installStrings() {
    Roots r(ctx);
    V &ctor=r.keep(constructor(Type::String,U"String",stringCtor));
    installMethods(*this,ctor,MethodGroup::String);
    V &proto=*protos[int(Type::String)];
    method(proto,U"toString",stringValue);
    method(proto,U"valueOf",stringValue);
    installMethods(*this,proto,MethodGroup::StringPrototype);
    if(own(proto,key(U"trimStart"))) define(proto,U"trimLeft",ownData(proto,key(U"trimStart")),Hidden);
    if(own(proto,key(U"trimEnd"))) define(proto,U"trimRight",ownData(proto,key(U"trimEnd")),Hidden);
    installMethods(*this,proto,MethodGroup::StringPadding);
    installMethods(*this,*global,MethodGroup::URI);

}
}
