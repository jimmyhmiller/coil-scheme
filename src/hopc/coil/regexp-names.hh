#pragma once
#include "js.hh"
#include <unicode/uchar.h>

namespace js {
// Keep the JavaScript names separate from the matcher. The ordinary
// capture numbers are shared by the ordered matcher and PCRE. This also
// preserves declaration order, which PCRE's sorted name table loses.
struct CaptureNames {
    using Names=std::unordered_set<String>;
    struct Alternatives {
        Names current, earlier;
        void finish() {
            earlier.merge(current);
            current.clear();
        }
        void add(const String &name) {
            if(!current.insert(name).second)
                throw GuestError(ErrorKind::Syntax,"duplicate capture name in one alternative");
        }
    };
    struct Edit { size_t start,end; bool reference; };
    [[noreturn]] static void invalid() {
        throw GuestError(ErrorKind::Syntax,"invalid regular expression group name");
    }
    static String decodeName(Text name) {
        String units;
        for(size_t i=0;i<name.size();) {
            char32_t c=name[i++];
            if(c=='\\') {
                if(i==name.size()||name[i++]!='u') invalid();
                bool braced=i<name.size()&&name[i]=='{';
                if(braced) ++i;
                size_t start=i;
                c=0;
                while(i<name.size()&&(braced?name[i]!='}':i-start<4)) {
                    char32_t x=name[i++];
                    if(x>='0'&&x<='9') x-='0';
                    else if(x>='A'&&x<='F') x=x-'A'+10;
                    else if(x>='a'&&x<='f') x=x-'a'+10;
                    else invalid();
                    c=c*16+x;
                    if(c>0x10ffff) invalid();
                }
                if(braced) {
                    if(start==i||i==name.size()) invalid();
                    ++i;
                } else if(i-start!=4) invalid();
            }
            if(c>0xffff) {
                units+=0xd800+((c-0x10000)>>10);
                units+=0xdc00+(c&1023);
            } else units+=c;
        }
        for(size_t i=0;i<units.size();i++) {
            size_t start=i;
            char32_t c=units[i];
            if(c>=0xd800&&c<=0xdbff&&i+1<units.size()&&units[i+1]>=0xdc00&&units[i+1]<=0xdfff)
                c=0x10000+((c-0xd800)<<10)+(units[++i]-0xdc00);
            if(c!='$'&&c!='_'&&!(start&&(c==0x200c||c==0x200d))&&
               !u_hasBinaryProperty(c,start?UCHAR_ID_CONTINUE:UCHAR_ID_START)) invalid();
        }
        if(units.empty()) invalid();
        return units;
    }
    static String rewrite(Text source,bool unicode,bool sets,std::vector<std::pair<String,size_t>> &groups) {
        std::vector<Alternatives> stack(1);
        std::unordered_map<String,std::vector<size_t>> numbers;
        std::vector<Edit> edits;
        unsigned capture=0,classes=0;
        for(size_t i=0;i<source.size();i++) {
            auto c=source[i];
            if(c=='\\'&&i+1<source.size()) {
                if(!classes&&source[i+1]=='k') edits.push_back({i,i+2,true});
                ++i;
                continue;
            }
            if(c=='['&&(sets||!classes)) { ++classes; continue; }
            if(classes) {
                if(c==']') --classes;
                continue;
            }
            if(c=='|') stack.back().finish();
            if(c==')'&&stack.size()>1) {
                stack.back().finish();
                for(const auto &key:stack.back().earlier) stack[stack.size()-2].add(key);
                stack.pop_back();
            }
            if(c!='(') continue;
            auto rest=source.substr(i);
            if(!rest.starts_with(U"(?")) ++capture;
            else if(rest.starts_with(U"(?<")&&!rest.starts_with(U"(?<=")&&!rest.starts_with(U"(?<!")) {
                size_t end=source.find('>',i+3);
                if(end==Text::npos) invalid();
                auto name=decodeName(source.substr(i+3,end-i-3));
                stack.back().add(name);
                numbers[name].push_back(++capture);
                groups.emplace_back(std::move(name),capture);
                edits.push_back({i,end+1,false});
                i=end;
            }
            stack.emplace_back();
        }
        // A reference can precede its declaration. In legacy patterns
        // without named groups, \k is simply an identity escape.
        String out;
        size_t start=0;
        for(auto [from,to,ref]:edits) {
            out+=source.substr(start,from-start);
            start=to;
            if(!ref) { out+='('; continue; }
            if(!unicode&&groups.empty()) { out+='k'; continue; }
            if(to==source.size()||source[to]!='<') invalid();
            auto end=source.find('>',to+1);
            if(end==Text::npos) invalid();
            auto found=numbers.find(decodeName(source.substr(to+1,end-to-1)));
            if(found==numbers.end()) invalid();
            start=end+1;
            // Only one disjoint alternative can participate. Unset
            // references match the empty string. Bracket the sequence
            // so that a following quantifier or digit is unambiguous.
            out+=U"(?:";
            for(size_t n:found->second) {
                out+='\\';
                for(char c:std::to_string(n)) out+=c;
            }
            out+=')';
        }
        out+=source.substr(start);
        return out;
    }
};
}
