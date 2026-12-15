#pragma once
#include <algorithm>
#include <vector>

namespace js {
// User comparators need not be strict weak orderings. Never pass them to
// a C++ sorting algorithm which requires one. Discover runs with bounded
// comparisons, and merge indices so a JS call may trigger a moving GC.
template<class Less> static void sortIndices(std::vector<size_t> &order,Less less) {
    size_t n=order.size();
    if(n<2) return;
    std::vector<size_t> ends;
    for(size_t start=0;start<n;) {
        size_t i=start+1;
        if(i<n) {
            bool down=less(order[i],order[start]);
            ++i;
            while(i<n&&less(order[i],order[i-1])==down) ++i;
            if(down) std::reverse(order.begin()+start,order.begin()+i);
        }
        // Insert after existing equals, extending short runs so the
        // merge phase needs few passes even on unsorted data.
        size_t end=std::min(n,start+24);
        for(;i<end;i++) {
            size_t lo=start,hi=i,value=order[i];
            while(lo<hi) {
                size_t mid=lo+(hi-lo)/2;
                if(less(value,order[mid])) hi=mid;
                else lo=mid+1;
            }
            std::move_backward(order.begin()+lo,order.begin()+i,order.begin()+i+1);
            order[lo]=value;
        }
        ends.push_back(i);
        start=i;
    }
    if(ends.size()==1) return;
    std::vector<size_t> scratch(n);
    while(ends.size()>1) {
        size_t begin=0,out=0;
        for(size_t i=0;i<ends.size();i+=2) {
            size_t mid=ends[i],end=i+1<ends.size()?ends[i+1]:mid;
            size_t a=begin,b=mid,dst=begin;
            while(a<mid&&b<end) {
                if(less(order[b],order[a])) scratch[dst++]=order[b++];
                else scratch[dst++]=order[a++];
            }
            std::copy(order.begin()+a,order.begin()+mid,scratch.begin()+dst);
            std::copy(order.begin()+b,order.begin()+end,scratch.begin()+dst+mid-a);
            ends[out++]=end;
            begin=end;
        }
        ends.resize(out);
        order.swap(scratch);
    }
}
}
