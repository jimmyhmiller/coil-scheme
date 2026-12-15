#pragma once
#include "regexp-parse.hh"
#include <bit>

namespace js {
// One-pass regular expressions. Compile ordered alternatives,
// captures, and repetitions to a small table of character classes. An
// ambiguous transition must retry the original matcher from the start.
// This is pattern metadata only. No subject or previous match is retained.
class OnePassPattern {
    using Mask=PatternTree::Mask;
    using Node=PatternTree::Node;
    using Unsupported=PatternTree::Unsupported;
    static constexpr auto unlimited=PatternTree::unlimited;
    static void require(bool condition) { PatternTree::require(condition); }
    struct Edge {
        uint32_t next=0;
        uint32_t captures=0;
    };
    static constexpr unsigned reject=0, retry=1, accept=2, start=3;
    std::array<uint8_t,PatternTree::eof> classes{};
    std::vector<Edge> table;
    // For RegExp.test only acceptance and the end position are visible.
    // Store row offsets so consecutive transitions need no multiplication.
    // The table size bound in build() keeps these offsets below 32768.
    std::vector<uint16_t> tests;
    unsigned width=0, maximumInput=unlimited;
    bool whole=false, fromStart=false;

    struct Instruction {
        enum Kind { Take, Branch, Save, Finish, AtEnd } kind;
        unsigned next=0, operand=0;
    };
    struct Builder {
        const std::vector<Node> &tree;
        const std::vector<Mask> &sets;
        explicit Builder(const PatternTree &p):tree(p.tree),sets(p.sets) {}
        std::vector<Instruction> program;
        std::vector<bool> canStop;
        unsigned emit(Instruction op) {
            require(program.size()<2048);
            program.push_back(op);
            return unsigned(program.size()-1);
        }
        unsigned work=0, maximumInput=unlimited;
        unsigned generate(unsigned node,unsigned end) {
            require(++work<=8192);
            const Node &n=tree[node];
            switch(n.kind) {
            case Node::Start: return end;
            case Node::End: return emit({Instruction::AtEnd,end});
            case Node::Unit: return emit({Instruction::Take,end,n.index});
            case Node::Choice: {
                unsigned id=generate(n.children.front(),end);
                for(size_t i=1;i<n.children.size();i++)
                    id=emit({Instruction::Branch,id,generate(n.children[i],end)});
                return id;
            }
            case Node::Sequence:
                for(auto i=n.children.rbegin();i!=n.children.rend();++i) end=generate(*i,end);
                return end;
            case Node::Group:
                end=emit({Instruction::Save,end,2*n.index+1});
                return emit({Instruction::Save,generate(n.children[0],end),2*n.index});
            case Node::Repeat: {
                // Captures of prior iterations must be cleared before
                // each new iteration. The ordered engine handles this.
                require(n.max<=1||!n.last);
                unsigned body=n.children.front(), id=end;
                // An empty optional iteration must fail and retry the
                // next alternative, even when it writes no captures.
                require(n.min==n.max||!tree[body].nullable);
                // Expanding a large bounded run creates hundreds of
                // equivalent paths. For a one-unit body, the input
                // length itself bounds the iteration count. Use a loop
                // with an input-length guard and keep the original
                // matcher for longer strings, even on nested paths.
                bool loop=n.max>=16&&tree[body].kind==Node::Unit;
                if(loop) maximumInput=std::min(maximumInput,n.max);
                if(loop||n.max==unlimited) {
                    id=emit({Instruction::Branch,0,end});
                    unsigned next=generate(body,id);
                    program[id].next=next;
                    if(n.lazy) std::swap(program[id].next,program[id].operand);
                } else {
                    for(unsigned i=n.min;i<n.max;i++) {
                        unsigned take=generate(body,id);
                        id=emit({Instruction::Branch,n.lazy?end:take,n.lazy?take:end});
                    }
                }
                for(unsigned i=0;i<n.min;i++) id=generate(body,id);
                return id;
            }
            default: throw Unsupported{};
            }
        }

        // Each pair of ASCII units in a class is accepted by exactly
        // the same consuming instructions. Reserve a class for EOF.
        std::vector<unsigned> alphabet(OnePassPattern &out) {
            std::vector<Mask> subsets(1);
            subsets[0]=PatternTree::any();
            for(const Mask &set:sets) {
                for(size_t i=0,count=subsets.size();i<count;i++) {
                    Mask part=subsets[i]&set;
                    if(part.any()&&part!=subsets[i]) {
                        subsets[i]^=part;
                        subsets.push_back(part);
                    }
                }
            }
            std::vector<unsigned> sample(subsets.size());
            for(unsigned i=0;i<subsets.size();i++)
                for(unsigned c=0;c<PatternTree::eof;c++) if(subsets[i][c]) {
                    out.classes[c]=i;
                    sample[i]=c;
                }
            out.width=unsigned(subsets.size()+1);
            return sample;
        }
        void record(Edge &e,unsigned next,uint32_t tags) {
            // Earlier alternatives have priority. Once the first path
            // can finish unconditionally, a later alternative is dead.
            if(e.next==accept||(e.next>=start&&canStop[e.next-start])) return;
            if(e.next==reject) e={next,tags};
            else if(e.next!=next||e.captures!=tags) e={retry,0};
        }
        void expand(unsigned id,Edge *row,const std::vector<unsigned> &sample,uint32_t tags,unsigned depth,bool atEnd=false) {
            // A nullable repetition may cycle on epsilon transitions.
            require(depth<96&&++work<65536);
            auto op=program[id];
            switch(op.kind) {
            case Instruction::Finish:
                for(size_t i=atEnd?sample.size():0;i<=sample.size();++i) record(row[i],accept,tags);
                break;
            case Instruction::AtEnd:
                expand(op.next,row,sample,tags,depth+1,true);
                break;
            case Instruction::Take:
                if(atEnd) break;
                for(unsigned i=0;i<sample.size();i++) if(sets[op.operand][sample[i]])
                    record(row[i],start+op.next,tags);
                break;
            case Instruction::Save:
                expand(op.next,row,sample,tags|(uint32_t(1)<<op.operand),depth+1,atEnd);
                break;
            case Instruction::Branch:
                expand(op.next,row,sample,tags,depth+1,atEnd);
                expand(op.operand,row,sample,tags,depth+1,atEnd);
                break;
            }
        }
        void build(OnePassPattern &out,unsigned root) {
            unsigned entry=generate(root,emit({Instruction::Finish}));
            out.maximumInput=maximumInput;
            const auto sample=alphabet(out);
            require((program.size()+start)*out.width<32768);
            out.table.resize((program.size()+start)*out.width);
            out.initial=entry+start;
            // All forward edges except loop bodies point to earlier
            // instructions. A single pass proves unconditional finishes
            // through captures and optional suffixes. Unknown stays false.
            canStop.resize(program.size());
            for(unsigned i=0;i<program.size();++i) {
                auto op=program[i];
                canStop[i]=op.kind==Instruction::Finish||
                    (op.kind==Instruction::Save&&canStop[op.next])||
                    (op.kind==Instruction::Branch&&(canStop[op.next]||canStop[op.operand]));
            }
            std::vector<bool> reached(program.size());
            reached[entry]=true;
            for(auto op:program) if(op.kind==Instruction::Take) reached[op.next]=true;
            for(unsigned i=0;i<program.size();i++) if(reached[i])
                expand(i,out.table.data()+(i+start)*out.width,sample,0,0);
            out.tests.reserve(out.table.size());
            for(Edge &e:out.table) {
                if(e.next>=start) e.next*=out.width;
                out.tests.push_back(e.next);
            }
        }
    };
    unsigned initial=0;
public:
    static std::unique_ptr<OnePassPattern> compile(const PatternTree &p,unsigned root) {
        if(p.groups>15||p.multiline) return {};
        auto &items=p.tree[p.tree[root].children[0]].children;
        bool anchored=p.tree[root].children.size()==1&&!items.empty()&&
                      p.tree[items.front()].kind==Node::Start;
        for(unsigned i=0;i<p.tree.size();++i)
            if(p.tree[i].kind==Node::Start&&(!anchored||i!=items.front())) return {};
        auto out=std::make_unique<OnePassPattern>();
        out->fromStart=anchored;
        out->whole=anchored&&p.tree[items.back()].kind==Node::End;
        try { Builder(p).build(*out,root); }
        catch(Unsupported) { return {}; }
        // Avoid restarting searches that are already known to require
        // backtracking. Full-string tests can still reject on a prefix.
        if(!out->whole&&std::any_of(out->table.begin(),out->table.end(),
                                  [](Edge e){return e.next==retry;})) return {};
        return out;
    }
    // Expand small automata for the Scheme inline test. A row is
    // selected by state * 128 and a column by the actual ASCII unit.
    // Row zero encodes the initial state and terminal actions. State
    // numbers are bytes, with the low three numbers reserved by Edge.
    V asciiTable(Context *ctx) const {
        size_t states=table.size()/width;
        if(!whole||states>64||maximumInput!=unlimited) return no;
        size_t bytes=states*128;
        V v=ctx->allocate(SC_KIND_BYTEVECTOR,bytes,1+bytes/sizeof(V));
        auto *p=reinterpret_cast<uint8_t *>(data(v));
        std::fill_n(p,bytes,0);
        p[0]=initial;
        auto state=[&](unsigned row){return row<start?row:row/width;};
        for(size_t i=start;i<states;i++) {
            p[i]=state(table[(i+1)*width-1].next);
            for(unsigned c=0;c<128;c++)
                p[i*128+c]=state(table[i*width+classes[c]].next);
        }
        // Row 1 is reserved. Give exec and speculative tests the
        // same one-byte prefix proof as a standalone rejection row.
        for(unsigned c=0;c<128;c++) p[128+c]=p[initial*128+c]==reject;
        return v;
    }
    // -1 asks the ordered engine to resolve an ambiguous decision.
    bool fullMatch() const { return whole; }
    int test(Text input,size_t offset) const {
        if(offset) return 0;
        if(input.size()>maximumInput) return -1;
        unsigned row=initial*width;
        for(char32_t c:input) {
            row=tests[row+classes[PatternTree::classify(c)]];
            if(row<start) return row==retry?-1:0;
        }
        unsigned end=tests[row+width-1];
        return end==retry?-1:end==accept;
    }
    template<bool capture>
    int run(Text input,size_t offset,bool sticky,std::span<size_t> offsets) const {
        if(offset&&fromStart) return 0;
        if(input.size()>maximumInput) return -1;
        size_t limit=fromStart||sticky?offset:input.size();
        size_t budget=4096+32*input.size();
        const auto *edges=table.data();
        const auto *plain=tests.data();
        const unsigned head=initial*width;
        for(size_t begin=offset;begin<=limit;++begin) {
            unsigned state=head;
            size_t pos=begin;
            if constexpr(capture) std::fill(offsets.begin()+2,offsets.end(),SIZE_MAX);
            for(;;++pos) {
                unsigned cls=pos==input.size()?width-1:classes[PatternTree::classify(input[pos])];
                if constexpr(capture) {
                    Edge e=edges[state+cls];
                    state=e.next;
                    for(uint32_t bits=e.captures;bits;bits&=bits-1)
                        offsets[std::countr_zero(bits)]=pos;
                } else state=plain[state+cls];
                if(state<start) break;
            }
            if(state==accept) {
                offsets[0]=begin;
                offsets[1]=pos;
                return 1;
            }
            if(state==retry||pos-begin>budget) return -1;
            budget-=pos-begin;
        }
        return 0;
    }
    int search(Text input,size_t offset,bool sticky,std::span<size_t> offsets,bool testing) const {
        return testing||offsets.size()==2?run<false>(input,offset,sticky,offsets)
                                        :run<true>(input,offset,sticky,offsets);
    }
};
}
