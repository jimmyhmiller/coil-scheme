#include "js.hh"

namespace js {
namespace {
constexpr int ReadDoubles=-4, WriteDoubles=-5, ReadTruth=-6;
bool doubleColumn(int mode) { return mode==ReadDoubles||mode==WriteDoubles; }
bool writeColumn(int mode) { return mode==-2||mode==WriteDoubles; }
}
// A dispatch table is a vector of private function-metadata objects.
// Never dispatch on a name, a source location, or a component-local id.
static int methodIndex(VM &vm,V object,Key key,V targets) {
    while(hasType(object,Type::Object)) {
        int i=vm.locate(object,key);
        if(i>=0) {
            if(vm.shape(object).props[i].flags&Accessor) return -1;
            V fn=vm.slot(object,i);
            if(!hasType(fn,Type::Function)||field(fn,Extra)!=fix(NonConstructor)||
               !is(field(fn,Payload),SC_KIND_CLOSURE)) return -1;
            V info=field(fn,Storage);
            if(!is(info,SC_KIND_VECTOR)||size(info)<3||field(info,0)!=fix(0)) return -1;
            for(size_t t=0;t<size(targets);t++) {
                V expected=field(targets,t);
                if(field(info,1)==expected) return int(t);
                // A closure reading outer bindings also needs the same
                // lexical environment as the caller's inlined expression.
                if(size(info)==4&&is(expected,SC_KIND_VECTOR)&&size(expected)==2&&
                   field(info,1)==field(expected,0)&&field(info,3)==field(expected,1))
                    return int(t);
            }
            return -1;
        }
        object=field(object,Proto);
    }
    return -1;
}

// Records can alias through distinct array elements, nested paths, and
// other arrays. Only the names of writable slots can introduce a conflict.
// The low bit of a slot address records whether it is a destination.
class ColumnSlots {
    std::vector<uintptr_t> table;
public:
    explicit ColumnSlots(size_t n) {
        if(n) {
            size_t cap=8;
            while(cap<2*n) cap*=2;
            table.resize(cap);
        }
    }
    bool claim(V &slot,bool write) {
        const uintptr_t address=reinterpret_cast<uintptr_t>(&slot);
        const size_t mask=table.size()-1;
        size_t pos=((address>>3)*0x9e3779b97f4a7c15ULL>>24)&mask;
        while(table[pos]) {
            if((table[pos]&~uintptr_t(1))==address) return !write&&!(table[pos]&1);
            pos=(pos+1)&mask;
        }
        table[pos]=address|uintptr_t(write);
        return true;
    }
};

V VM::openColumns(V &spec) {
    Roots roots(ctx);
    const size_t count=size(spec);
    V &plan=roots.keep(ctx->vector(3*count,no));
    // Source, extent (zero for a single record), mode, integer bound,
    // method table, optional dispatch predicate (column and tag), lower bound, keys.
    // Mode 0 observes a read, -1/-2 gather or update bounded integers,
    // -3 gathers boxed Numbers, -4/-5 gather or update raw doubles,
    // and positive modes check method identity.
    std::vector<std::vector<Key>> keys(count);
    std::unordered_set<Key> writable;
    size_t budget=1u<<24;
    for(size_t k=0;k<count;k++) {
        V desc=field(spec,k);
        if(!is(desc,SC_KIND_VECTOR)||size(desc)<8) return no;
        V src=field(desc,0);
        if(!isFix(field(desc,1))||uint64_t(integer(field(desc,1)))>budget) return no;
        size_t n=integer(field(desc,1));
        if(n&&(!isArray(src)||field(src,ShapeId)!=0||length(src)<n||size(field(src,Storage))<n)) return no;
        int mode=integer(field(desc,2));
        for(size_t i=8;i<size(desc);i++) keys[k].push_back(intern(text(field(desc,i))));
        if(mode&&keys[k].empty()) return no;
        if(mode>0&&(!is(field(desc,4),SC_KIND_VECTOR)||size(field(desc,4))!=size_t(mode))) return no;
        if(field(desc,5)!=no&&(!isFix(field(desc,5))||size_t(integer(field(desc,5)))>=k)) return no;
        if(writeColumn(mode)) writable.insert(keys[k].back());
        // Bound the speculative allocation even on zero-trip outer loops.
        size_t words=(n?n:1)*(writeColumn(mode)?3:1);
        if(words>budget) return no;
        budget-=words;
    }
    // Finish all Scheme allocations before taking interior addresses.
    // Only column vectors, tagged ordinals and owners survive the call.
    std::vector<bool> track(count);
    size_t claims=0;
    for(size_t k=0;k<count;k++) {
        V desc=field(spec,k);
        size_t n=integer(field(desc,1));
        int mode=integer(field(desc,2));
        if(mode<0&&writable.count(keys[k].back())) {
            track[k]=true;
            claims+=n?n:1;
        }
        if(mode<0||mode>1) {
            for(size_t i=0;i<(writeColumn(mode)?3u:1u);i++) {
                const size_t rows=n?n:1;
                V items=!i&&doubleColumn(mode)
                    ?ctx->allocate(SC_KIND_BYTEVECTOR,rows*sizeof(double),1+rows)
                    :ctx->vector(rows,no);
                ctx->write(plan,field(plan,k+i*count),items);
            }
        }
    }
    ColumnSlots visited(claims);
    for(size_t k=0;k<count;k++) {
        V desc=field(spec,k),src=field(desc,0);
        size_t n=integer(field(desc,1));
        int mode=integer(field(desc,2));
        int64_t bound=integer(field(desc,3)),lower=integer(field(desc,7));
        V predicate=field(desc,5)==no?no:field(plan,integer(field(desc,5)));
        if(field(desc,5)!=no&&(predicate==no||size(predicate)<(n?n:1))) return no;
        V items=field(plan,k);
        const bool alias=track[k];
        for(size_t j=0;j<(n?n:1);j++) {
            if(predicate!=no&&field(predicate,j)!=field(desc,6)) continue;
            V owner=n?field(field(src,Storage),j):src;
            if(!hasType(owner,Type::Object)) return no;
            for(size_t depth=0;depth<keys[k].size();depth++) {
                bool last=depth+1==keys[k].size();
                Key key=keys[k][depth];
                if(last&&mode>0) {
                    int tag=methodIndex(*this,owner,key,field(desc,4));
                    if(tag<0) return no;
                    if(mode>1) field(items,j)=fix(tag);
                    break;
                }
                int slotId=locate(owner,key);
                if(slotId<0) return no;
                unsigned flags=shape(owner).props[slotId].flags;
                if(flags&Accessor) return no;
                V &value=slot(owner,slotId);
                if(!last) {
                    if(!hasType(value,Type::Object)) return no;
                    owner=value;
                    continue;
                }
                if(!mode) break;
                bool write=writeColumn(mode);
                if(alias&&!visited.claim(value,write)) return no;
                if(mode==ReadTruth) {
                    field(items,j)=boolean(truthy(value));
                    break;
                }
                if(mode==-3) {
                    if(!isNum(value)) return no;
                    ctx->write(items,field(items,j),value);
                    break;
                }
                if(doubleColumn(mode)) {
                    if(!isNum(value)) return no;
                    field(items,j)=std::bit_cast<V>(real(value));
                } else {
                    if(!isFix(value)||integer(value)<lower||integer(value)>bound) return no;
                    field(items,j)=value;
                }
                if(write) {
                    if((flags&ReadOnly)||(shape(owner).state&Frozen)||watchedShape(field(owner,ShapeId))) return no;
                    V owners=field(plan,k+count);
                    ctx->write(owners,field(owners,j),owner);
                    field(field(plan,k+2*count),j)=fix(slotId);
                }
            }
        }
    }
    return plan;
}

V VM::commitColumns(V arg) {
    Roots roots(ctx);
    V &plan=roots.keep(arg);
    size_t count=size(plan)/3;
    for(size_t k=0;k<count;k++) {
        V owners=field(plan,k+count);
        if(owners==no) continue;
        const bool doubles=is(field(plan,k),SC_KIND_BYTEVECTOR);
        const size_t rows=size(owners);
        for(size_t j=0;j<rows;j++) {
            // Inactive dispatch arms have no owner. Boxing a double can
            // move everything, including the table of owners. Retain only
            // indices and raw bits across that allocation.
            V owner=field(field(plan,k+count),j);
            if(owner==no) continue;
            auto index=integer(field(field(plan,k+2*count),j));
            V value=field(field(plan,k),j);
            if(doubles) {
                if(std::bit_cast<V>(real(slot(owner,index)))==value) continue;
                value=ctx->number(std::bit_cast<double>(value));
                owner=field(field(plan,k+count),j);
                putSlot(owner,index,value);
            } else slot(owner,index)=value;
        }
    }
    return yes;
}
}
