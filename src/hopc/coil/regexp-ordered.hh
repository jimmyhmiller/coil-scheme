#pragma once
#include "regexp-parse.hh"

namespace js {
// An ordered bytecode matcher for the same character classes as
// OnePassPattern. Preserve ECMAScript's left-to-right choice order,
// including alternatives that have identical prefixes. Backtracking
// undoes capture writes. Positive lookaheads commit captures on success.
class OrderedPattern {
    using Node=PatternTree::Node;
    using Mask=PatternTree::Mask;
    static constexpr unsigned eof=PatternTree::eof, unlimited=PatternTree::unlimited;
    static constexpr unsigned noPosition=UINT32_MAX;
    enum Kind {
        Accept, Unit, Reference, Run, Lazy, Branch, Capture, Clear, Progress,
        Start, End, Boundary, Inside, Ahead, Negative, Loop, Assert, Expect, Exclude
    };
    struct Op {
        Kind kind;
        unsigned next=0, arg=0, min=0, max=0;
        bool overlaps=false;
        unsigned follow=0;
        // Conservative set of units that can begin a match from this
        // instruction. Include EOF for paths which can match there.
        Mask first{};
    };
    using Pairs=std::array<Mask,eof+1>;
    std::vector<Pairs> pairs;
    std::vector<Mask> sets;
    std::vector<Op> code;
    bool multiline=false;
    unsigned entry=0, registers=0;

    // Fold the deterministic part of the entry path for every possible
    // first unit. No retry frame exists yet. Only fixed-position capture
    // writes before or immediately after this unit can be folded.
    struct Entry {
        uint16_t pc;
        uint8_t advance=0, atStart=0, count=0;
        uint8_t writes[3]{};
    };
    static constexpr uint16_t reject=UINT16_MAX;
    std::array<Entry,eof+1> entries{};
    Entry prefix(unsigned c) const {
        Entry plan{};
        plan.pc=entry;
        for(unsigned left=32;left;--left) {
            const Op &op=code[plan.pc];
            if(!plan.advance&&!op.first[c]) { plan.pc=reject; break; }
            if(op.kind==Capture) {
                if(plan.count==3||op.arg>=128) break;
                plan.writes[plan.count++]=op.arg+128*plan.advance;
            } else if(plan.advance) break;
            else if(op.kind==Unit) plan.advance=1;
            else if(op.kind==Start) plan.atStart=1;
            else if(op.kind==Branch) {
                bool a=code[op.next].first[c], b=code[op.arg].first[c];
                if(a==b) break;
                plan.pc=a?op.next:op.arg;
                continue;
            } else if(op.kind==Run||op.kind==Lazy) {
                if(op.min||sets[op.arg][c]) break;
            } else if(op.kind!=End&&op.kind!=Assert) break;
            plan.pc=op.next;
        }
        return plan;
    }

    struct Builder {
        const PatternTree &p;
        OrderedPattern &out;
        unsigned work=0;
        static Mask all() { Mask m; m.set(); return m; }
        // A backreference can be empty if the group is still open,
        // optional, or in a different alternative. Track groups known to
        // have captured at least one unit on every path to the reference.
        std::array<Mask,32> groups{};
        std::vector<bool> definite{};
        uint32_t analyze(unsigned id,uint32_t filled,Mask &first) {
            const Node &n=p.tree[id];
            switch(n.kind) {
            case Node::Unit: first|=p.sets[n.index]; break;
            case Node::Reference:
                definite[id]=(filled&(1u<<n.index))!=0;
                first|=definite[id]?groups[n.index]:PatternTree::any();
                break;
            case Node::Group: {
                Mask &body=groups[n.index];
                filled=analyze(n.children.front(),filled,body);
                first|=body;
                if(!n.nullable) filled|=1u<<n.index;
                break;
            }
            case Node::Repeat: {
                auto after=analyze(n.children.front(),filled,first);
                if(n.min) filled=after;
                break;
            }
            case Node::Ahead: case Node::Negative: {
                Mask body;
                auto after=analyze(n.children.front(),filled,body);
                if(n.kind==Node::Ahead) filled=after;
                break;
            }
            case Node::Choice: {
                uint32_t common=UINT32_MAX;
                for(auto child:n.children) common&=analyze(child,filled,first);
                return common;
            }
            case Node::Sequence: {
                bool prefix=true;
                for(auto child:n.children) {
                    Mask units;
                    filled=analyze(child,filled,units);
                    if(prefix) first|=units;
                    prefix=prefix&&p.tree[child].nullable;
                }
                break;
            }
            default: break;
            }
            return filled;
        }
        unsigned emit(Op op) {
            PatternTree::require(out.code.size()<4096);
            switch(op.kind) {
            case Accept: case Reference: op.first=all(); break;
            case Branch:
                op.first=out.code[op.next].first|out.code[op.arg].first;
                break;
            case Ahead:
                op.first=out.code[op.next].first&out.code[op.arg].first;
                break;
            case Unit: case Run: case Lazy:
                op.first=p.sets[op.arg];
                if(op.kind!=Unit&&!op.min) op.first|=out.code[op.next].first;
                break;
            case End:
                if(p.multiline) op.first=PatternTree::newlines();
                op.first.set(eof);
                break;
            default: op.first=out.code[op.next].first;
            }
            out.code.push_back(op);
            return unsigned(out.code.size()-1);
        }
        // Units with exactly one viable path back to the head can
        // skip the branch interpreter. Stop at the first ambiguous
        // transition, tag write, assertion or other observable action.
        Mask deterministic(unsigned head,unsigned pc,unsigned depth=0) const {
            const Op &op=out.code[pc];
            if(op.kind==Unit&&op.next==head) return op.first;
            if(op.kind!=Branch||depth>=6) return {};
            return (deterministic(head,op.next,depth+1)&~out.code[op.arg].first)|
                   (deterministic(head,op.arg,depth+1)&~out.code[op.next].first);
        }
        // A successful one-unit alternative of a lookahead can answer
        // the assertion without entering a nested matcher. Never bypass
        // an earlier alternative which might write a capture.
        Mask certain(unsigned pc,unsigned depth=0) const {
            const Op &op=out.code[pc];
            if(op.kind==Accept||((op.kind==Unit||op.kind==End)&&!op.next)) return op.first;
            if(op.kind!=Branch||depth>=6) return {};
            return certain(op.next,depth+1)|(certain(op.arg,depth+1)&~out.code[op.next].first);
        }
        // Possible second units after consuming c from this instruction.
        // Ignore captures and constraints on previous characters. Cycles,
        // complex loops and exhausted analysis budgets admit all pairs.
        Mask second(unsigned pc,unsigned c,unsigned &fuel,unsigned depth=0) const {
            const Op &op=out.code[pc];
            if(!op.first[c]) return {};
            if(depth>=16||!fuel) return all();
            --fuel;
            auto after=[&](unsigned next) { return second(next,c,fuel,depth+1); };
            switch(op.kind) {
            case Unit: return out.code[op.next].first;
            case Branch: {
                auto left=after(op.next);
                if(left.all()) return left;
                return left|after(op.arg);
            }
            case Expect: case Ahead: {
                auto ahead=after(op.arg);
                return ahead&after(op.next);
            }
            case Run: case Lazy: {
                Mask m;
                if(!op.min) m=after(op.next);
                const auto &set=out.sets[op.arg];
                if(op.max&&set[c]) {
                    if(op.max>1) m|=set;
                    if(op.min<=1) m|=out.code[op.next].first;
                }
                return m;
            }
            case Accept: case Loop: case Reference: return all();
            default: return after(op.next);
            }
        }
        void optimize() {
            for(unsigned i=0;i<out.code.size();++i) {
                auto &op=out.code[i];
                if(op.kind==Run) {
                    op.overlaps=(out.sets[op.arg]&out.code[op.next].first).any();
                } else if(op.kind==Ahead||op.kind==Negative) {
                    const auto &body=out.code[op.arg];
                    const auto &end=out.code[body.next];
                    // No captures. A lookahead only needs to know if any
                    // allowed length is followed by the requested unit.
                    if((body.kind==Run||body.kind==Lazy)&&end.kind==Unit&&!end.next) {
                        op.kind=op.kind==Ahead?Expect:Exclude;
                        continue;
                    }
                    auto known=certain(op.arg);
                    if(known==body.first) {
                        op.first&=op.kind==Ahead?known:~known;
                        op.kind=Assert;
                    } else if(known.any()) {
                        out.sets.push_back(known);
                        op.min=unsigned(out.sets.size());
                    }
                }
            }
            for(unsigned i=0;i<out.code.size();++i) {
                auto &op=out.code[i];
                if(op.kind!=Branch) continue;
                auto mask=deterministic(i,i);
                if(mask.any()) {
                    op.kind=Loop;
                    op.min=unsigned(out.sets.size());
                    out.sets.push_back(mask);
                }
            }
            // A lazy scan repeatedly tries its continuation. When many
            // first units are possible, use both units to skip positions
            // which provably cannot match before pushing a retry frame.
            unsigned fuel=65536;
            for(auto &op:out.code) {
                if(!fuel||out.pairs.size()>=16) break;
                if(op.kind!=Lazy||op.max<=1) continue;
                auto overlap=out.sets[op.arg]&out.code[op.next].first;
                if(overlap.count()<8) continue;
                Pairs table{};
                size_t excluded=0;
                for(unsigned c=0;c<=eof;c++) {
                    table[c]=second(op.next,c,fuel);
                    if(overlap[c]) excluded+=(~table[c]).count();
                }
                if(excluded>=overlap.count()*32) {
                    out.pairs.push_back(table);
                    op.follow=unsigned(out.pairs.size());
                }
            }
        }
        unsigned iteration(const Node &repeat,unsigned next,bool optional) {
            unsigned id=repeat.children[0];
            const Node &body=p.tree[id];
            // RepeatMatcher rejects a zero-length optional iteration.
            // Keep its start in a private register so a nested repetition
            // cannot overwrite it. Required iterations may be empty.
            bool guard=optional&&body.nullable;
            unsigned temp=0;
            if(guard) {
                temp=out.registers++;
                next=emit({Progress,next,temp});
            }
            next=generate(id,next);
            if(guard) next=emit({Capture,next,temp});
            if(repeat.max>1&&body.last)
                next=emit({Clear,next,2*body.first,2*body.last+2});
            return next;
        }
        unsigned generate(unsigned id,unsigned end) {
            PatternTree::require(++work<=16384);
            const Node &n=p.tree[id];
            switch(n.kind) {
            case Node::Unit: return emit({Unit,end,n.index});
            case Node::Reference: {
                unsigned pc=emit({Reference,end,2*n.index});
                if(definite[id]) out.code[pc].first=groups[n.index];
                return pc;
            }
            case Node::Start: return emit({Start,end});
            case Node::End: return emit({End,end});
            case Node::Boundary: return emit({Boundary,end});
            case Node::Inside: return emit({Inside,end});
            case Node::Ahead: case Node::Negative:
                return emit({n.kind==Node::Ahead?Ahead:Negative,end,generate(n.children.front(),0)});
            case Node::Choice: {
                unsigned next=generate(n.children.back(),end);
                for(size_t i=n.children.size()-1;i>0;i--)
                    next=emit({Branch,generate(n.children[i-1],end),next});
                return next;
            }
            case Node::Sequence:
                for(auto i=n.children.rbegin();i!=n.children.rend();++i) end=generate(*i,end);
                return end;
            case Node::Group:
                end=emit({Capture,end,2*n.index+1});
                return emit({Capture,generate(n.children.front(),end),2*n.index});
            case Node::Repeat: {
                const Node &body=p.tree[n.children.front()];
                if(body.kind==Node::Unit)
                    return emit({n.lazy?Lazy:Run,end,body.index,n.min,n.max});
                unsigned next=end;
                if(n.max==unlimited) {
                    // Until the back edge is resolved, all units are
                    // possible here. Earlier first sets are supersets.
                    next=emit({Branch,0,0});
                    unsigned step=iteration(n,next,true);
                    auto &op=out.code[next];
                    op.next=n.lazy?end:step;
                    op.arg=n.lazy?step:end;
                    op.first=out.code[end].first|out.code[step].first;
                } else for(unsigned i=n.min;i<n.max;i++) {
                    unsigned step=iteration(n,next,true);
                    next=emit(n.lazy?Op{Branch,end,step}:Op{Branch,step,end});
                }
                for(unsigned i=0;i<n.min;i++) next=iteration(n,next,false);
                return next;
            }
            }
            throw PatternTree::Unsupported{};
        }
    };

    struct Frame {
        unsigned pc, pos, undo, limit;
    };
    struct Write { unsigned index, value; };
    // Scratch space is reused by non-reentrant searches just like
    // PCRE's match_data. It contains only indices, never JS references.
    struct State {
        std::vector<Frame> stack;
        std::vector<Write> changes;
        std::vector<unsigned> slots;
        unsigned assertions=0;
        unsigned retries=0, writes=0;
        void retry(Frame next) {
            if(retries>=stack.size()) stack.resize(std::max<size_t>(8,retries*2));
            stack[retries++]=next;
        }
        void store(unsigned index,unsigned value) {
            if(slots[index]==value) return;
            if(assertions||retries) {
                if(writes>=changes.size()) changes.resize(std::max<size_t>(8,writes*2));
                changes[writes++]={index,slots[index]};
            }
            slots[index]=value;
        }
        void restore(size_t mark) {
            while(writes>mark) {
                Write w=changes[--writes];
                slots[w.index]=w.value;
            }
        }
    };
    mutable State state;
    struct Runner {
        const OrderedPattern &pattern;
        State &s;
        Text input;
        size_t budget;
        unsigned unit(unsigned pos) const {
            return pos<input.size()?PatternTree::classify(input[pos]):eof;
        }
        static bool word(unsigned c) {
            return c=='_'||PatternTree::digit(c)||PatternTree::letter(c);
        }
        static bool newline(unsigned c) {
            return c==10||c==13||c==PatternTree::lineEnd;
        }
        void retry(unsigned pc,unsigned pos,unsigned limit=unlimited) {
            s.retry({pc,pos,s.writes,limit});
            if(s.retries>65536) budget=0;
        }
        // On a successful assertion, leave the outer position untouched.
        // Negative assertions and failed branches restore register state.
        int run(unsigned pc,unsigned pos,unsigned &matched) {
            const Op *code=pattern.code.data();
            const unsigned base=s.retries;
            unsigned resume=unlimited;
            for(;;) {
                if(!budget--) return -1;
                const Op &op=code[pc];
                switch(op.kind) {
                case Accept:
                    s.retries=base;
                    matched=pos;
                    return 1;
                case Capture:
                    s.store(op.arg,pos);
                    if(s.writes>262144) return -1;
                    pc=op.next;
                    continue;
                case Reference: {
                    unsigned begin=s.slots[op.arg], end=s.slots[op.arg+1];
                    if(begin!=noPosition&&end!=noPosition) {
                        unsigned length=end-begin;
                        if(length>input.size()-pos) break;
                        if(length>budget) return -1;
                        budget-=length;
                        if(length&&std::memcmp(input.data()+begin,input.data()+pos,length*sizeof(char32_t))) break;
                        pos+=length;
                    }
                    pc=op.next;
                    continue;
                }
                case Clear:
                    for(unsigned i=op.arg;i<op.min;++i) s.store(i,noPosition);
                    if(s.writes>262144) return -1;
                    pc=op.next;
                    continue;
                case Progress:
                    if(s.slots[op.arg]==pos) break;
                    pc=op.next;
                    continue;
                case Unit:
                    if(!op.first[unit(pos)]) break;
                    ++pos;
                    pc=op.next;
                    continue;
                case Start:
                    if(pos&&!(pattern.multiline&&newline(unit(pos-1)))) break;
                    pc=op.next;
                    continue;
                case End: case Assert:
                    if(!op.first[unit(pos)]) break;
                    pc=op.next;
                    continue;
                case Inside: case Boundary:
                    if(((pos&&word(unit(pos-1)))!=word(unit(pos)))!=(op.kind==Boundary)) break;
                    pc=op.next;
                    continue;
                case Loop: {
                    auto &mask=pattern.sets[op.min];
                    unsigned start=pos;
                    while(pos<input.size()&&mask[unit(pos)]) ++pos;
                    if(pos-start>=budget) return -1;
                    budget-=pos-start;
                    [[fallthrough]];
                }
                case Branch: {
                    unsigned c=unit(pos);
                    bool second=code[op.arg].first[c];
                    if(code[op.next].first[c]) {
                        if(second) retry(op.arg,pos);
                        pc=op.next;
                    } else if(second) pc=op.arg;
                    else break;
                    continue;
                }
                case Run: case Lazy: {
                    const auto &set=pattern.sets[op.arg];
                    const auto &next=code[op.next];
                    unsigned bound=resume;
                    resume=unlimited;
                    if(bound==unlimited) {
                        unsigned available=unsigned(input.size())-pos;
                        if(available<op.min) break;
                        unsigned high=pos+std::min(available,op.max);
                        unsigned low=pos+op.min;
                        if(op.kind==Run) {
                            while(pos<high&&set[unit(pos)]) ++pos;
                            if(pos<low) break;
                            bound=low;
                        } else {
                            while(pos<low&&set[unit(pos)]) ++pos;
                            if(pos<low) break;
                            bound=high;
                        }
                    }
                    if(op.kind==Run) {
                        while(pos>bound&&!next.first[unit(pos)]) --pos;
                        if(!next.first[unit(pos)]) break;
                        if(pos>bound&&op.next&&op.overlaps) retry(pc,pos-1,bound);
                    } else {
                        if(op.follow) {
                            const auto &pairs=pattern.pairs[op.follow-1];
                            while(pos<bound) {
                                unsigned c=unit(pos);
                                if(pairs[c][unit(pos+1)]) break;
                                if(!set[c]) break;
                                ++pos;
                            }
                        } else {
                            while(pos<bound&&!next.first[unit(pos)]&&set[unit(pos)]) ++pos;
                        }
                        if(!next.first[unit(pos)]) break;
                        if(pos<bound&&op.next&&set[unit(pos)]) retry(pc,pos+1,bound);
                    }
                    pc=op.next;
                    continue;
                }
                case Expect: case Exclude: {
                    const auto &run=code[op.arg];
                    const auto &set=pattern.sets[run.arg];
                    const auto &end=code[run.next].first;
                    unsigned p=pos, count=std::min(unsigned(input.size())-pos,run.max);
                    while(p-pos<count&&p-pos<run.min&&set[unit(p)]) ++p;
                    bool found=false;
                    if(p-pos>=run.min) {
                        while(p-pos<count&&!end[unit(p)]&&set[unit(p)]) ++p;
                        found=end[unit(p)];
                    }
                    if(p-pos>=budget) return -1;
                    budget-=p-pos;
                    if(found!=(op.kind==Expect)) break;
                    pc=op.next;
                    continue;
                }
                case Ahead: case Negative: {
                    if(op.min&&pattern.sets[op.min-1][unit(pos)]) {
                        if(op.kind==Negative) break;
                        pc=op.next;
                        continue;
                    }
                    unsigned ignored;
                    size_t mark=s.writes;
                    ++s.assertions;
                    int result=code[op.arg].first[unit(pos)]?run(op.arg,pos,ignored):0;
                    --s.assertions;
                    if(result<0) return result;
                    if(!result||op.kind==Negative) s.restore(mark);
                    if(bool(result)!=(op.kind==Ahead)) break;
                    pc=op.next;
                    continue;
                }
                }
                if(s.retries==base) return 0;
                Frame f=s.stack[--s.retries];
                s.restore(f.undo);
                pc=f.pc;
                pos=f.pos;
                resume=f.limit;
            }
        }
    };
public:
    static std::unique_ptr<OrderedPattern> compile(const PatternTree &p,unsigned root) {
        auto out=std::make_unique<OrderedPattern>();
        out->multiline=p.multiline;
        out->sets=p.sets;
        out->registers=2*(p.groups+1);
        Builder b{p,*out};
        if(std::any_of(p.tree.begin(),p.tree.end(),[](const Node &n){return n.kind==Node::Reference;})) {
            b.definite.resize(p.tree.size());
            Mask first;
            b.analyze(root,0,first);
        }
        b.emit({Accept});
        out->entry=b.generate(root,0);
        b.optimize();
        for(unsigned c=0;c<=eof;++c) out->entries[c]=out->prefix(c);
        out->state.slots.resize(out->registers,noPosition);
        return out;
    }
    bool mayStart(unsigned c) const { return code[entry].first[c]; }
    int search(Text input,size_t from,bool anchored,std::span<size_t> offsets) const {
        if(input.size()>=unlimited) return -1;
        Runner r{*this,state,input,1048576+128*input.size()};
        unsigned last=anchored?unsigned(from):unsigned(input.size());
        for(unsigned start=unsigned(from);start<=last;++start) {
            const auto &plan=entries[r.unit(start)];
            if(plan.pc==reject) continue;
            if(plan.atStart&&start&&!(multiline&&Runner::newline(r.unit(start-1)))) continue;
            state.writes=state.retries=0;
            std::fill(state.slots.begin(),state.slots.end(),noPosition);
            for(unsigned i=0;i<plan.count;++i) {
                unsigned w=plan.writes[i];
                state.slots[w&127]=start+(w>>7);
            }
            unsigned end=start+plan.advance;
            int ok=plan.pc?r.run(plan.pc,end,end):1;
            if(ok<0) return -1;
            if(ok) {
                offsets[0]=start;
                offsets[1]=end;
                for(size_t i=2;i<offsets.size();i++)
                    offsets[i]=state.slots[i]==noPosition?SIZE_MAX:state.slots[i];
                return 1;
            }
        }
        return 0;
    }
};
}
