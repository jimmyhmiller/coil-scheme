'use strict';
// Identical guarded loops should work across the heap/external boundary,
// with a view offset, after a transfer, and when separate views alias.
function bytes(a) {
  for (let i=1;i<96;i++) {
    if (a[i]===0) {
      for (let j=i*2;j<96;j+=i) a[j]=i;
    }
  }
  let total=0;
  for (let i=0;i<96;i++) total+=a[i];
  return total;
}
function words(a,b) {
  for (let i=0;i<34;i++) b[i]=a[i]+65539;
  let total=0;
  for (let i=0;i<34;i++) total+=b[i];
  return total;
}
function transform(a,b) {
  for (let i=0;i<32;i++) b[i]=a[i]*1.375+1.25;
  let total=0;
  for (let i=0;i<32;i++) total+=b[i];
  return total;
}
for (const n of [4096,32*1024*1024,2**32+4096]) {
  let store=new ArrayBuffer(n);
  const offset=n-4096;
  const short=new Uint8Array(store,offset+7,96);
  console.log(bytes(short),short[92]);
  const moved=store.transfer();
  if (typeof globalThis.gc==='function') globalThis.gc();
  console.log(short.length,bytes(new Uint8Array(moved,offset+7,96)));
  const aa=new Uint16Array(moved,offset+128,34);
  const bb=new Uint16Array(moved,offset+130,34);
  aa[0]=65533;
  console.log(words(aa,bb),aa[2],bb[33]);
  const c=new Int32Array(moved,offset+256,34);
  console.log(words(c,c),c[9]);
  const d=new Float32Array(moved,offset+512,32);
  const e=new Float32Array(moved,offset+516,32);
  console.log(transform(d,e),d[2],e[31]);
  const f=new Float64Array(moved,offset+768,32);
  const g=new Float64Array(moved,offset+776,32);
  console.log(transform(f,g),f[2],g[31]);
  console.log(transform(f,f),transform(c,bb));
}
