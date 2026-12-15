"use strict";
// Captured inputs and offsets from enclosing scopes. The continuation
// uses the updated view, including when the guard rejects an alias.
function accum(a,b,n,stride) {
  let iter=0;
  const width=3;
  for(let r=0;r<n;r++){
    const dst=stride*r;
    const src=r;
    for(let j=0;j<width;j++) a[dst+j]+=0.25*b[src+j];
    iter+=a[dst];
  }
  return iter;
}
function withTdz(view,count) {
  for(let i=0;i<count;i++) {
    view[i]+=1;
    later;
  }
  const later=10;
  return view[0];
}
function continuation(view,limit) {
  let i;
  for(i=0;i<limit;i++) view[i]*=2;
  return i;
}
for(const T of [Float64Array,Float32Array]) {
  const left=new T([1,2,3,4,5,6]),right=new T([1,0,5,4,2]);
  console.log(accum(left,right,2,3),left.join());
  console.log(accum(left,left.subarray(1),2,3),left.join());
  console.log(continuation(left,4),left.join());
  for(const n of [0,1,2]) {
    try { console.log(withTdz(left,n)); }
    catch(e) { console.log(e.name,left.join()); }
  }
}
