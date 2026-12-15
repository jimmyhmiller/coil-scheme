"use strict";
function attempt(fn) {
  try { fn(); return "ok"; }
  catch(e) { return e.name; }
}
function store(a,i,n) { return a[i]=n; }
function probe(a,i) { return [a[i],a.length,Object.keys(a).join(",")]; }
const a=[1,2,3];
var hits=0;
console.log(store(a,1,8),JSON.stringify(probe(a,1)));
Object.defineProperty(a,1,{get:function(){return hits+5;},set:function(v){hits+=v;}});
console.log(store(a,1,9),JSON.stringify(probe(a,1)),hits);
Object.defineProperty(a,"1",{value:7,writable:false,enumerable:false});
console.log(attempt(()=>store(a,1,4)),JSON.stringify(probe(a,1)));
delete a[1];
console.log(store(a,1,3),JSON.stringify(probe(a,1)));
Object.defineProperty(a,6,{value:42,enumerable:true});
console.log(JSON.stringify(probe(a,6)),attempt(()=>delete a[6]));
a[8]=51;
console.log(attempt(()=>{a.length=3;}),JSON.stringify(probe(a,6)),8 in a);
console.log(attempt(()=>Object.defineProperty(a,"length",{value:2,writable:false})),a.length,
            Object.getOwnPropertyDescriptor(a,"length").writable);
console.log(attempt(()=>a.push(34)),attempt(()=>store(a,4,31)),JSON.stringify(probe(a,4)));
let b=[1,2,3];
Object.seal(b);
console.log(attempt(()=>store(b,1,42)),attempt(()=>delete b[1]),attempt(()=>b.pop()),
            attempt(()=>b.push(5)),JSON.stringify(probe(b,1)));
let c=[1,2,3];
delete c[1];
Object.preventExtensions(c);
console.log(attempt(()=>store(c,1,42)),attempt(()=>store(c,2,42)),attempt(()=>delete c[2]),JSON.stringify(c));
let d=[2,4,6];
Object.defineProperty(d,"length",{writable:false});
console.log(attempt(()=>{d.length=3;}),attempt(()=>d.push(2)),attempt(()=>d.pop()),JSON.stringify(d));
