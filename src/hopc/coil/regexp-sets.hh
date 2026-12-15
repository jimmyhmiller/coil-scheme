#pragma once
#include "js.hh"
#include <unicode/uniset.h>
#include <unicode/usetiter.h>

namespace js {
// Parse ECMAScript Unicode sets at pattern compilation. Keep the set
// algebra in ICU and emit ordinary noncapturing atoms for the matcher.
// The source has already been converted to Unicode code points.
class RegExpSets {
    using Set=icu::UnicodeSet;
    struct Operand {
        Set set;
        // Static grammar property. Subtracting a string from itself
        // leaves an empty set that still cannot be complemented.
        bool strings=false;
    };
    Text source;
    size_t pos=0;
    bool fold;
    [[noreturn]] static void invalid() {
        throw GuestError(ErrorKind::Syntax,"invalid Unicode set expression");
    }
    static bool contains(Text s,char32_t c) { return s.find(c)!=Text::npos; }
    char32_t peek() const { return pos<source.size()?source[pos]:0x110000; }
    bool take(char32_t c) {
        if(peek()!=c) return false;
        ++pos;
        return true;
    }
    bool starts(Text text) const { return source.substr(pos).starts_with(text); }
    static bool digit(char32_t c) { return c>='0'&&c<='9'; }
    char32_t hex(size_t count) {
        char32_t result=0;
        for(size_t i=0;i<count;i++) {
            char32_t c=peek();
            if(digit(c)) c-='0';
            else if(c>='A'&&c<='F') c=c-'A'+10;
            else if(c>='a'&&c<='f') c=c-'a'+10;
            else invalid();
            result=result*16+c;
            if(result>0x10ffff) invalid();
            ++pos;
        }
        return result;
    }
    char32_t character() {
        if(pos==source.size()) invalid();
        char32_t c=source[pos++];
        if(c!='\\') {
            if(contains(U"()[]{}/-|",c)||(c==peek()&&contains(U"&!#$%*+,.:;<=>?@^\x60~",c))) invalid();
            return c;
        }
        if(pos==source.size()) invalid();
        c=source[pos++];
        switch(c) {
        case 'b': return '\b';
        case 'f': return '\f';
        case 'n': return '\n';
        case 'r': return '\r';
        case 't': return '\t';
        case 'v': return '\v';
        case '0':
            if(digit(peek())) invalid();
            return 0;
        case 'c':
            if((peek()|32)<'a'||(peek()|32)>'z') invalid();
            return source[pos++]&31;
        case 'x': return hex(2);
        case 'u': {
            if(take('{')) {
                size_t end=source.find('}',pos);
                if(end==Text::npos||end==pos) invalid();
                char32_t value=hex(end-pos);
                ++pos;
                return value;
            }
            char32_t value=hex(4);
            if(value>=0xd800&&value<=0xdbff&&starts(U"\\u")&&!starts(U"\\u{")) {
                pos+=2;
                char32_t second=hex(4);
                if(second>=0xdc00&&second<=0xdfff)
                    return 0x10000+((value-0xd800)<<10)+second-0xdc00;
                pos-=6;
            }
            return value;
        }
        default:
            if(!contains(U"^$\\.*+?()[]{}|/&-!#%,:;<=>@\x60~",c)) invalid();
            return c;
        }
    }
    void close(Set &s) const {
        if(fold) s.closeOver(USET_SIMPLE_CASE_INSENSITIVE);
    }
    static bool canonicalValue(UProperty prop,const std::string &value) {
        int32_t v=u_getPropertyValueEnum(prop,value.c_str());
        if(v==UCHAR_INVALID_CODE) return false;
        for(auto which:{U_SHORT_PROPERTY_NAME,U_LONG_PROPERTY_NAME}) {
            auto alias=u_getPropertyValueName(prop,v,which);
            if(alias&&value==alias) return true;
        }
        // Additional aliases in Unicode PropertyValueAliases.txt.
        if(prop==UCHAR_SCRIPT) return value=="Qaac"||value=="Qaai";
        return value=="Combining_Mark"||value=="cntrl"||value=="digit"||value=="punct";
    }
    // ECMA-262 UnicodeMatchProperty. ICU also knows POSIX classes,
    // normalization properties and implementation-specific predicates.
    static bool binaryProperty(UProperty p,bool sets) {
        switch(p) {
        case UCHAR_ALPHABETIC: case UCHAR_ASCII_HEX_DIGIT: case UCHAR_BIDI_CONTROL:
        case UCHAR_BIDI_MIRRORED: case UCHAR_CASED: case UCHAR_CASE_IGNORABLE:
        case UCHAR_CHANGES_WHEN_CASEFOLDED: case UCHAR_CHANGES_WHEN_CASEMAPPED:
        case UCHAR_CHANGES_WHEN_LOWERCASED: case UCHAR_CHANGES_WHEN_NFKC_CASEFOLDED:
        case UCHAR_CHANGES_WHEN_TITLECASED: case UCHAR_CHANGES_WHEN_UPPERCASED: case UCHAR_DASH:
        case UCHAR_DEFAULT_IGNORABLE_CODE_POINT: case UCHAR_DEPRECATED: case UCHAR_DIACRITIC:
        case UCHAR_EMOJI: case UCHAR_EMOJI_COMPONENT: case UCHAR_EMOJI_MODIFIER:
        case UCHAR_EMOJI_MODIFIER_BASE: case UCHAR_EMOJI_PRESENTATION:
        case UCHAR_EXTENDED_PICTOGRAPHIC: case UCHAR_EXTENDER: case UCHAR_GRAPHEME_BASE:
        case UCHAR_GRAPHEME_EXTEND: case UCHAR_HEX_DIGIT: case UCHAR_IDEOGRAPHIC:
        case UCHAR_IDS_BINARY_OPERATOR: case UCHAR_IDS_TRINARY_OPERATOR: case UCHAR_ID_CONTINUE:
        case UCHAR_ID_START: case UCHAR_JOIN_CONTROL: case UCHAR_LOGICAL_ORDER_EXCEPTION:
        case UCHAR_LOWERCASE: case UCHAR_MATH: case UCHAR_NONCHARACTER_CODE_POINT:
        case UCHAR_PATTERN_SYNTAX: case UCHAR_PATTERN_WHITE_SPACE: case UCHAR_QUOTATION_MARK:
        case UCHAR_RADICAL: case UCHAR_REGIONAL_INDICATOR: case UCHAR_SOFT_DOTTED: case UCHAR_S_TERM:
        case UCHAR_TERMINAL_PUNCTUATION: case UCHAR_UNIFIED_IDEOGRAPH: case UCHAR_UPPERCASE:
        case UCHAR_VARIATION_SELECTOR: case UCHAR_WHITE_SPACE: case UCHAR_XID_CONTINUE:
        case UCHAR_XID_START:
            return true;
        case UCHAR_BASIC_EMOJI: case UCHAR_EMOJI_KEYCAP_SEQUENCE: case UCHAR_RGI_EMOJI:
        case UCHAR_RGI_EMOJI_FLAG_SEQUENCE: case UCHAR_RGI_EMOJI_MODIFIER_SEQUENCE:
        case UCHAR_RGI_EMOJI_TAG_SEQUENCE: case UCHAR_RGI_EMOJI_ZWJ_SEQUENCE:
            return sets;
        default: return false;
        }
    }
    // ICU normally matches aliases loosely. JS requires the exact name
    // and admits only binary properties, General_Category and scripts.
    Operand property(bool sets=true) {
        if(!take('{')) invalid();
        size_t first=pos;
        while(pos<source.size()&&peek()!='}') {
            auto c=source[pos++];
            if(!digit(c)&&c!='_'&&c!='='&&((c|32)<'a'||(c|32)>'z')) invalid();
        }
        if(pos==first||!take('}')) invalid();
        std::string key(source.begin()+first,source.begin()+pos-1),value;
        auto equals=key.find('=');
        if(equals!=std::string::npos) {
            value=key.substr(equals+1);
            key.resize(equals);
            if(key=="gc"||key=="General_Category") {
                if(!canonicalValue(UCHAR_GENERAL_CATEGORY_MASK,value)) invalid();
            } else if(key=="sc"||key=="scx"||key=="Script"||key=="Script_Extensions") {
                if(!canonicalValue(UCHAR_SCRIPT,value)) invalid();
            } else invalid();
        } else if(key!="Any"&&key!="ASCII"&&key!="Assigned"&&!canonicalValue(UCHAR_GENERAL_CATEGORY_MASK,key)) {
            auto prop=u_getPropertyEnum(key.c_str());
            if(!binaryProperty(prop,sets)) invalid();
            bool valid=key=="space";
            for(auto which:{U_SHORT_PROPERTY_NAME,U_LONG_PROPERTY_NAME}) {
                auto alias=u_getPropertyName(prop,which);
                if(alias&&key==alias) valid=true;
            }
            if(!valid) invalid();
        }
        Operand result;
        UErrorCode error=U_ZERO_ERROR;
        result.set.applyPropertyAlias(icu::UnicodeString::fromUTF8(key),icu::UnicodeString::fromUTF8(value),error);
        // A script code used only by ISO 15924 (e.g. Hans) has
        // no characters with that Script or Script_Extensions value.
        if(U_FAILURE(error)||(!value.empty()&&result.set.isEmpty())) invalid();
        result.strings=result.set.hasStrings();
        return result;
    }
    Operand escape() {
        ++pos;
        auto kind=source[pos++];
        bool negate=kind>='A'&&kind<='Z';
        Operand result;
        auto &s=result.set;
        switch(kind|32) {
        case 'd': s.add('0','9'); break;
        case 'w': s.add('a','z').add('A','Z').add('0','9').add('_'); break;
        case 's':
            s.add(9,13).add(32).add(0xa0).add(0x1680).add(0x2000,0x200a);
            for(int c:{0x2028,0x2029,0x202f,0x205f,0x3000,0xfeff}) s.add(c);
            break;
        case 'p': result=property(); break;
        case 'q':
            if(!take('{')) invalid();
            do {
                icu::UnicodeString str;
                size_t length=0;
                while(peek()!='|'&&peek()!='}') {
                    str.append(UChar32(character()));
                    ++length;
                }
                s.add(str);
                result.strings|=length!=1;
            } while(take('|'));
            if(!take('}')) invalid();
            break;
        default: invalid();
        }
        close(s);
        if(negate) {
            if(result.strings) invalid();
            s.complement();
        }
        return result;
    }
    bool escapedSet() const {
        return pos+1<source.size()&&peek()=='\\'&&contains(U"dDsSwWpP",source[pos+1]);
    }
    Operand operand(unsigned depth,bool &range) {
        if(take('[')) return expression(depth+1);
        if(escapedSet()||starts(U"\\q")) return escape();
        auto lo=character(),hi=lo;
        if(!starts(U"--")&&take('-')) {
            range=true;
            hi=character();
            if(lo>hi) invalid();
        }
        Operand result;
        result.set.add(lo,hi);
        close(result.set);
        return result;
    }
    Operand expression(unsigned depth) {
        if(depth>256) throw GuestError(ErrorKind::Syntax,"regular expression nested too deeply");
        bool negate=take('^'),range=false;
        Operand result;
        if(peek()!=']') result=operand(depth,range);
        bool intersection=starts(U"&&"),difference=starts(U"--");
        while(!take(']')) {
            if(starts(U"&&")!=intersection||starts(U"--")!=difference) invalid();
            if(intersection||difference) {
                pos+=2;
                if(intersection&&peek()=='&') invalid();
            }
            Operand next=operand(depth,range);
            if((intersection||difference)&&range) invalid();
            if(intersection) {
                result.set.retainAll(next.set);
                result.strings&=next.strings;
            } else if(difference) result.set.removeAll(next.set);
            else {
                result.set.addAll(next.set);
                result.strings|=next.strings;
            }
        }
        if(negate) {
            if(result.strings) invalid();
            result.set.complement();
        }
        return result;
    }
    static void literal(String &out,char32_t c) {
        // Escape metacharacters even when they originally came from a
        // property or from a set operation. Use hex for ASCII punctuation.
        if((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||c>=128) {
            out+=c;
            return;
        }
        constexpr char32_t hex[]=U"0123456789abcdef";
        out+=U"\\x";
        out+=hex[c>>4];
        out+=hex[c&15];
    }
    static void write(String &out,const Set &s) {
        if(s.isBogus()) throw std::bad_alloc();
        bool empty=false;
        std::vector<String> strings;
        if(s.hasStrings()) {
            icu::UnicodeSetIterator it(s);
            while(it.nextRange()) if(it.isString()) {
                auto &value=it.getString();
                if(!value.length()) { empty=true; continue; }
                String str;
                for(int32_t i=0;i<value.length();) {
                    auto c=value.char32At(i);
                    str+=c;
                    i+=U16_LENGTH(c);
                }
                strings.push_back(std::move(str));
            }
            // ECMAScript tries longer strings first. Retain the shorter
            // alternatives in case later parts of the pattern fail.
            std::sort(strings.begin(),strings.end(),[](const String &a,const String &b){return a.size()>b.size();});
        }
        if(s.hasStrings()) out+=U"(?:";
        for(const auto &str:strings) {
            for(auto c:str) literal(out,c);
            out+='|';
        }
        if(s.getRangeCount()||!s.hasStrings()) {
            out+='[';
            for(int32_t i=0;i<s.getRangeCount();++i) {
                auto a=s.getRangeStart(i),b=s.getRangeEnd(i);
                literal(out,a);
                if(a!=b) { out+='-'; literal(out,b); }
            }
            out+=']';
            if(empty) out+='|';
        } else if(!empty) out.pop_back();
        if(s.hasStrings()) out+=')';
    }
public:
    RegExpSets(Text source,bool fold):source(source),fold(fold) {}
    static Set propertySet(Text source,size_t &pos) {
        RegExpSets parser(source,false);
        parser.pos=pos;
        auto result=parser.property(false);
        pos=parser.pos;
        return std::move(result.set);
    }
    String rewrite() {
        String out;
        std::vector<bool> stack;
        while(pos<source.size()) {
            if(take('[')) write(out,expression(1).set);
            else if(escapedSet()) write(out,escape().set);
            else {
                if(starts(U"\\q")) invalid();
                if(peek()=='(') {
                    stack.push_back(fold);
                    if(starts(U"(?")) {
                        bool enable=true,next=fold;
                        for(size_t i=pos+2;i<source.size();i++) {
                            auto c=source[i];
                            if(c=='-') enable=false;
                            else if(c=='i') next=enable;
                            else if(c!='s'&&c!='m') {
                                if(c==':') fold=next;
                                break;
                            }
                        }
                    }
                } else if(peek()==')'&&!stack.empty()) {
                    fold=stack.back();
                    stack.pop_back();
                }
                if(peek()=='\\'&&pos+1<source.size()) out+=source[pos++];
                out+=source[pos++];
            }
        }
        return out;
    }
};
}
