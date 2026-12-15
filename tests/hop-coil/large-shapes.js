"use strict";
function build(n) {
    const o={};
    for(let i=0;i<n;i++) o["key"+i]=i;
    return o;
}
function read(o) { return o.key4+o.key64+o.key99; }
function update(o,value) { o.key64=value; }
const a=build(120),b=build(120),c=build(27);
for(let i=27;i<130;i++) c["extra"+i]=i;
console.log(read(a),read(b),Object.keys(c).length,c.key60,c.extra60);
delete a.key32;
delete a.key99;
a.key99=800;
update(a,500);
console.log(read(a),read(b),Object.keys(a).slice(-3).join(),b.key32);
let hits=0;
Object.defineProperty(a,"key64",{get(){hits++;return 11;},configurable:true});
console.log(read(a),hits,read(b),Object.keys(a).length);
Object.defineProperty(a,"key64",{value:19,writable:true,enumerable:false});
console.log(read(a),hits,Object.keys(a).length);
const s=Symbol("extra");
a[s]=123;
a[8]=42;
a[1]=2;
console.log(Object.keys(a).slice(0,4).join(),a[s],Reflect.ownKeys(a).length);
Object.freeze(b);
try { update(b,33); } catch(e) { console.log(e.name); }
const keys=Object.keys(a);
for(const key of keys) if(key!=="key4"&&key!=="key99") delete a[key];
console.log(read(a),a[s],Object.keys(a).join(),Object.isFrozen(b),read(b));
const d=build(120);
const e=build(27);
console.log(read(d),Object.keys(e).length,e.extra60,e.key60,read(c));
Object.preventExtensions(d);
delete d.key4;
try { d.key4=9; } catch(e) { console.log(e.name); }
console.log(Object.keys(d).length,d.key4,b.key4,Object.keys(b).length);
