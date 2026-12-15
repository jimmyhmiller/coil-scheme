function verify(ok){ if(!ok) throw new Error('typed storage') }
function add(a,b) {
  for(let i=0;i<a.length;++i) a[i]+=b[i];
}
for(const C of [Uint8Array,Uint16Array,Int32Array,Uint8ClampedArray,Float32Array,Float64Array,BigInt64Array]) {
  const big=C===BigInt64Array;
  const k=big ? 7n : 7, sum=big ? 14n : 14;
  const n=64/C.BYTES_PER_ELEMENT;
  const a=new C(n).fill(k);
  const b=a.slice();
  add(a,b);
  verify(a[0]===sum && b[n-1]===k);
  const part=a.subarray(1);
  const raw=part.buffer;
  verify(a.buffer===raw && part.byteOffset===C.BYTES_PER_ELEMENT);
  a[1]=k;
  verify(part[0]===k && (new C(raw))[1]===k);
  const moved=raw.transfer();
  verify(a.length===0 && part.length===0 && new C(moved)[0]===sum);
  const observed=b.buffer;
  verify(observed===b.buffer && observed.byteLength===64);
  const tiny=new C(0);
  verify(tiny.byteLength===0 && tiny.buffer!==new C(0).buffer);
  console.log(C.name,new C(moved)[n-1],b[0]);
}
const view=Uint8Array.of(2,3,4);
const alias=Reflect.getOwnPropertyDescriptor(Object.getPrototypeOf(Uint8Array.prototype),'buffer').get.call(view);
view.reverse();
console.log(Array.from(new Uint8Array(alias)).join(','));
