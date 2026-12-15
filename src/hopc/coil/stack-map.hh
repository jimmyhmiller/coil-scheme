#pragma once
#include "scheme.hh"
#include <algorithm>
#include <array>
#include <cstring>
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <stdexcept>
#include <vector>

// Both the standalone error formatter and the Node adapter (including the
// sampling profiler) use this immutable index. It contains only addresses
// in the executable. No mutable guest state is needed to walk a stack.
namespace js::stackmap {
struct Frame {
    uintptr_t first, length;
    V location;
};
struct Group {
    uintptr_t procedure;
    V file, function;
    uint32_t line, column;
    uint32_t count, width;
    // Older images wrote a 64-bit count. No procedure can have 2^32
    // distinct PC intervals so their high word is always zero.
    uint32_t stride() const { return width ? width : 16; }
};
struct Row {
    uint32_t offset, length, line, column;
};
static_assert(sizeof(Frame)==24 && sizeof(Group)==40 && sizeof(Row)==16);

template<class T> inline T read(const uint8_t *address) {
    T result;
    std::memcpy(&result,address,sizeof(T));
    return result;
}
struct Range {
    uintptr_t first;
    const uint8_t *record;
    bool grouped;
    Row row(const Group &g,size_t i) const {
        const auto *at=record+sizeof(Group)+g.stride()*i;
        if(g.width==4) {
            const auto bits=read<uint32_t>(at);
            return {(bits&0x7ffu)*4, (((bits>>11)&0xffu)+1)*4,
                    g.line+((bits>>19)&0x3fu), bits>>25};
        }
        if(g.width==8) {
            const auto fields=read<std::array<uint16_t,4>>(at);
            return {fields[0]*4u, (fields[1]+1u)*4u, fields[2], fields[3]};
        }
        return read<Row>(at);
    }
};

inline const std::vector<Range>& lines() {
    static const auto table=[] {
        std::vector<Range> ranges;
        // Assembly images and inlined chains retain full location vectors.
        unsigned long bytes=0;
        auto data=getsectiondata(&_mh_execute_header,"__DATA","__sc_frames",&bytes);
        if(data) {
            if(bytes%sizeof(Frame)) throw std::logic_error("invalid stack frame table");
            ranges.reserve(bytes/sizeof(Frame));
            for(size_t at=0;at<bytes;at+=sizeof(Frame))
                ranges.push_back({read<Frame>(data+at).first,data+at,false});
        }
        bytes=0;
        data=getsectiondata(&_mh_execute_header,"__DATA","__sc_lines",&bytes);
        while(data && bytes) {
            if(bytes<sizeof(Group)) throw std::logic_error("incomplete stack map");
            auto group=read<Group>(data);
            const size_t stride=group.stride();
            if((stride!=4 && stride!=8 && stride!=16) || !group.count ||
               group.count>(bytes-sizeof(Group))/stride)
                throw std::logic_error("invalid stack map size");
            const size_t size=(sizeof(Group)+group.count*stride+7)&~size_t(7);
            if(size>bytes) throw std::logic_error("incomplete stack map padding");
            Range range{group.procedure,data,true};
            range.first+=range.row(group,0).offset;
            ranges.push_back(range);
            bytes-=size;
            data+=size;
        }
        std::sort(ranges.begin(),ranges.end(),[](auto& a,auto& b){return a.first<b.first;});
        return ranges;
    }();
    return table;
}

// The returned token is either an immutable Scheme location vector or a
// pair of indices encoded as a fixnum. Zero is reserved for unmapped PCs.
inline V lookup(uintptr_t pc) {
    const auto& ranges=lines();
    auto it=std::upper_bound(ranges.begin(),ranges.end(),pc,
        [](uintptr_t key,const Range& range){return key<range.first;});
    if(it==ranges.begin()) return 0;
    --it;
    if(!it->grouped) {
        auto frame=read<Frame>(it->record);
        return pc-frame.first<frame.length ? frame.location : 0;
    }
    auto group=read<Group>(it->record);
    auto offset=pc-group.procedure;
    size_t lo=0,hi=group.count;
    while(hi-lo>1) {
        auto mid=(lo+hi)/2;
        if(it->row(group,mid).offset<=offset) lo=mid;
        else hi=mid;
    }
    auto row=it->row(group,lo);
    if(offset-row.offset>=row.length) return 0;
    return fix((uint64_t(it-ranges.begin())<<32)|(lo+1));
}

using Site=std::array<V,6>;
inline Slots fields(V location,Site& storage) {
    if(!isFix(location)) {
        if(!is(location,SC_KIND_VECTOR)) return {};
        return {data(location),size(location)};
    }
    const uint64_t token=integer(location);
    const auto& range=lines().at(token>>32);
    const auto group=read<Group>(range.record);
    const auto row=range.row(group,uint32_t(token)-1);
    storage={group.file,fix(row.line),fix(row.column),group.function,fix(group.line),fix(group.column)};
    return storage;
}
} // namespace js::stackmap
