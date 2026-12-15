"use strict";
const row={value:123};
const shared=new SharedArrayBuffer(32);
const x={a:row,b:row,sparse:[,,3],n:BigInt("123456789123456789123456789"),v:new Uint8Array([1,2,3]),s:new Int32Array(shared,4),t:new Uint8Array(shared),d:new Date(500),r:/a+/gi};
x.self=x;
x.map=new Map([[row,new Set([x,row])]]);
const copy=structuredClone(x);
row.value++;
copy.v[1]=9;
copy.s[1]=22;
console.log(copy.self===copy,copy!==x,copy.a===copy.b,copy.a.value,copy.map.get(copy.a).has(copy));
console.log(String(copy.n),copy.sparse.length,0 in copy.sparse,copy.d.getTime(),copy.r.toString());
console.log(copy.v.join(":"),x.v.join(":"),copy.s.buffer===copy.t.buffer,copy.s.buffer!==shared,x.t[8]);
console.log(Number.isNaN(structuredClone(NaN)),Object.is(structuredClone(-0),-0));
try { structuredClone({fn:()=>1}); } catch(e) { console.log(e.name); }
