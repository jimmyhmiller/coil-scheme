#pragma once
#include "js.hh"
#include <bitset>

namespace js {
// Parsed subset shared by the deterministic and ordered matchers.
// Without the Unicode flag, a non-ASCII code unit cannot be an ASCII
// word character or case-fold to one. For these patterns the remaining
// distinctions are line terminators, other whitespace, and all others.
struct PatternTree {
    static constexpr unsigned whitespace=128, lineEnd=129, other=130, eof=131;
    static constexpr unsigned unlimited=UINT32_MAX;
    using Mask=std::bitset<eof+1>;
    static unsigned classify(char32_t c) {
        if(c<128) return c;
        if(c==0x2028||c==0x2029) return lineEnd;
        return space(c)?whitespace:other;
    }
    static Mask any() {
        Mask mask;
        mask.set();
        mask.reset(eof);
        return mask;
    }
    static Mask newlines() {
        Mask mask;
        mask[10]=mask[13]=mask[lineEnd]=true;
        return mask;
    }
    struct Unsupported {};
    struct Node {
        enum Kind { Unit, Reference, Choice, Sequence, Group, Repeat, Start, End, Boundary, Inside, Ahead, Negative } kind;
        std::vector<unsigned> children;
        unsigned index=0, min=1, max=1;
        unsigned first=UINT32_MAX, last=0;
        bool lazy=false, nullable=false;
        explicit Node(Kind kind):kind(kind) {}
    };
    Text source;
    bool fold=false, dotAll=false, multiline=false, unicode=false, hasProperty=false;
    size_t pos=0;
    unsigned groups=0;
    std::vector<Node> tree;
    std::vector<Mask> sets;
    bool take(char32_t c) {
        if(pos==source.size()||source[pos]!=c) return false;
        ++pos;
        return true;
    }
    static void require(bool valid) { if(!valid) throw Unsupported{}; }
    static bool digit(char32_t c) { return c>='0'&&c<='9'; }
    static bool letter(char32_t c) { return (c|32)>='a'&&(c|32)<='z'; }
    void add(Mask &set,char32_t c) const {
        require(c<128);
        set[c]=true;
        if(fold&&letter(c)) set[c^32]=true;
    }
    // Unicode programs use this alphabet only when the entire subject
    // is ASCII. A property escape then has an exact, finite mask.
    static Mask property(Text escape);
    // Return the unexpanded unit too, so ranges are folded only
    // after determining their endpoints.
    int unit(Mask &set) {
        require(pos<source.size());
        char32_t c=source[pos++];
        if(c=='\\') {
            require(pos<source.size());
            c=source[pos++];
            switch(c) {
            case 'p': case 'P': {
                require(unicode&&take('{'));
                size_t start=pos-3;
                while(pos<source.size()&&source[pos]!='}') ++pos;
                require(take('}'));
                hasProperty=true;
                set=property(source.substr(start,pos-start));
                return -1;
            }
            case 'w': case 'W': case 'd': case 'D': case 's': case 'S':
                for(unsigned i=0;i<128;i++)
                    set[i]=(c|32)=='s'?space(i):digit(i)||((c|32)=='w'&&(letter(i)||i=='_'));
                if((c|32)=='s') set[whitespace]=set[lineEnd]=true;
                if(c<'a') set^=any();
                return -1;
            case 't': c=9; break;
            case 'n': c=10; break;
            case 'v': c=11; break;
            case 'f': c=12; break;
            case 'r': c=13; break;
            case 'x': case 'u': {
                unsigned width=c=='x'?2:4;
                require(source.size()-pos>=width);
                c=0;
                for(unsigned i=0;i<width;i++) {
                    char32_t d=source[pos++];
                    require(digit(d)||((d|32)>='a'&&(d|32)<='f'));
                    c=c*16+(digit(d)?d-'0':(d|32)-'a'+10);
                }
                break;
            }
            default: require(!letter(c)&&!digit(c));
            }
        }
        add(set,c);
        return int(c);
    }
    Mask character() {
        Mask set;
        if(take('.')) {
            set=any();
            if(!dotAll) set^=newlines();
        } else if(take('[')) {
            bool invert=take('^');
            while(!take(']')) {
                Mask begin;
                int a=unit(begin);
                if(pos+1<source.size()&&source[pos+1]!=']'&&take('-')) {
                    Mask end;
                    int b=unit(end);
                    require(a>=0&&b>=a);
                    for(int i=a;i<=b;++i) add(set,i);
                } else set|=begin;
            }
            if(invert) set^=any();
        } else {
            require(Text(U"^$*+?{}]").find(source[pos])==Text::npos);
            unit(set);
        }
        return set;
    }
    unsigned number() {
        require(pos<source.size()&&digit(source[pos]));
        unsigned n=0;
        do {
            n=n*10+(source[pos++]-'0');
            require(n<=512);
        } while(pos<source.size()&&digit(source[pos]));
        return n;
    }
    unsigned push(Node node) {
        for(unsigned i:node.children) {
            auto &child=tree[i];
            node.first=std::min(node.first,child.first);
            node.last=std::max(node.last,child.last);
        }
        switch(node.kind) {
        case Node::Unit: break;
        case Node::Choice:
            node.nullable=std::any_of(node.children.begin(),node.children.end(),[&](unsigned i){return tree[i].nullable;});
            break;
        case Node::Sequence:
            node.nullable=std::all_of(node.children.begin(),node.children.end(),[&](unsigned i){return tree[i].nullable;});
            break;
        case Node::Group: case Node::Repeat:
            node.nullable=node.min==0||tree[node.children.front()].nullable;
            break;
        default: node.nullable=true;
        }
        tree.push_back(std::move(node));
        return unsigned(tree.size()-1);
    }
    unsigned expression(unsigned depth) {
        require(depth<48);
        Node choice(Node::Choice);
        do {
            Node seq(Node::Sequence);
            while(pos<source.size()&&source[pos]!=')'&&source[pos]!='|') {
                unsigned item;
                if(take('(')) {
                    auto kind=Node::Group;
                    bool capture=!take('?');
                    if(!capture&&!take(':')) {
                        if(take('=')) kind=Node::Ahead;
                        else if(take('!')) kind=Node::Negative;
                        else throw Unsupported{};
                    }
                    unsigned group=capture?++groups:0;
                    item=expression(depth+1);
                    require(take(')'));
                    if(capture||kind!=Node::Group) {
                        Node node(kind);
                        if(capture) node.index=node.first=node.last=group;
                        node.children.push_back(item);
                        item=push(std::move(node));
                    }
                } else if(take('^')) item=push(Node(Node::Start));
                else if(take('$')) item=push(Node(Node::End));
                else if(source.substr(pos).starts_with(U"\\b")||source.substr(pos).starts_with(U"\\B")) {
                    item=push(Node(source[pos+1]=='b'?Node::Boundary:Node::Inside));
                    pos+=2;
                } else if(pos+1<source.size()&&source[pos]=='\\'&&digit(source[pos+1])&&source[pos+1]!='0') {
                    // A reference to an open or unmatched group can match
                    // the empty string. Check forward references after parsing.
                    require(!fold);
                    ++pos;
                    Node node(Node::Reference);
                    node.index=number();
                    item=push(std::move(node));
                } else {
                    Node node(Node::Unit);
                    node.index=unsigned(sets.size());
                    sets.push_back(character());
                    item=push(std::move(node));
                }
                Node repeat(Node::Repeat);
                if(take('*')) { repeat.min=0; repeat.max=unlimited; }
                else if(take('+')) repeat.max=unlimited;
                else if(take('?')) repeat.min=0;
                else if(take('{')) {
                    repeat.min=repeat.max=number();
                    if(take(',')) repeat.max=pos<source.size()&&source[pos]=='}'?unlimited:number();
                    require(take('}')&&repeat.max>=repeat.min);
                } else { seq.children.push_back(item); continue; }
                repeat.lazy=take('?');
                repeat.children.push_back(item);
                seq.children.push_back(push(std::move(repeat)));
            }
            choice.children.push_back(push(std::move(seq)));
        } while(take('|'));
        return push(std::move(choice));
    }
    unsigned parse(Text pattern,Text flags,size_t captures) {
        require(pattern.size()<=2048&&flags.find('v')==Text::npos&&captures<=32);
        source=pattern;
        fold=flags.find('i')!=Text::npos;
        unicode=flags.find('u')!=Text::npos;
        require(!unicode||!fold);
        dotAll=flags.find('s')!=Text::npos;
        multiline=flags.find('m')!=Text::npos;
        unsigned root=expression(0);
        require(pos==source.size()&&groups+1==captures);
        for(const auto &node:tree)
            if(node.kind==Node::Reference) require(node.index<=groups);
        return root;
    }
};
}
