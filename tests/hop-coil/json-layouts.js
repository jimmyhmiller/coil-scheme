"use strict";
const shared={"a\"x":-15,z:false,10:3,"01":"leading",2:4,4294967295:-0};
shared[Symbol("tag")]=99;
shared["\ud800\u0000😀"]="x\u0000\b\r\n\\\t\f\u001f\ud800y\udfff🌿";
Object.defineProperty(shared,"hidden",{get(){throw new Error("hidden");}});
Object.freeze(shared);
const bare=Object.create(null);
bare.__proto__=true;
bare.a=undefined;
bare.b=Symbol("sym");
bare.c=1e-12;
bare.d=1e30;
bare.e=0.000001;
const data=[shared,bare,shared,[undefined,null,true,NaN,-Infinity,Symbol(),3.25],JSON.rawJSON("9007199254740993")];
console.log(JSON.stringify(data));
const nested={};
let next=nested;
for(let i=0;i<36;i++) {
    const name="field-"+i;
    next[name]={};
    next.value=shared;
    next=next[name];
}
console.log(JSON.stringify(nested).length);
for(const n of [0,1,122,123,124,125,126,127,128,129,16507,16508,16509,50000]) {
    const s="x".repeat(n);
    const text=JSON.stringify([s,"\udfff",shared]);
    const parsed=JSON.parse(text);
    console.log(text.length,parsed[0]===s,parsed[1].charCodeAt(0),parsed[2]["a\"x"]);
}
const log=[];
const record={
    get y() {log.push("get"); this.z++; return "y";},
    z:1
};
console.log(JSON.stringify([shared,record]),log.join());
const proto={};
Object.defineProperty(proto,"toJSON",{get() {
    log.push("lookup");
    return function(k) {log.push(k);return this.n;};
}});
const child=Object.create(proto);
child.n=3;
console.log(JSON.stringify({shared,child}),log.join());
const p=new Proxy({value:12},{
    get(target,k) {log.push(k);return target[k];},
    ownKeys(target) {log.push("keys");return Reflect.ownKeys(target);}
});
console.log(JSON.stringify([shared,p]),log.join());
const hole=[0,,2];
const indexed=Object.create(Array.prototype);
Object.defineProperty(indexed,1,{get(){log.push("index");return 4;}});
Object.setPrototypeOf(hole,indexed);
console.log(JSON.stringify(hole),log.join());
const cycle={};
cycle.self=cycle;
for(const x of [cycle,1n,Object(2n)]) {
    try { console.log(JSON.stringify({shared,x})); } catch(e) { console.log(e.name); }
}
const fn=()=>42;
fn.toJSON=k=>k+"!";
console.log(JSON.stringify([fn,{fn}]));
try {
    Object.prototype.toJSON=function(k){ return k+"replaced"; };
    console.log(JSON.stringify(data));
} finally {delete Object.prototype.toJSON;}
console.log(JSON.stringify(data));
// A previously escaped spelling is never a licence to accept raw controls.
// Nested objects can take a different transition while reading a value.
for(const s of [
    '[{"a":1,"b":2},{"a":{"z":0,"a":2},"b":3},{"a":3,"b":4,"a":5}]',
    '[{"q":0},{"\\u0071" :1},{"q":2},{"q ":3},{"":5},{"":9}]',
    '[{"\\n":1},{"\n":2}]', '[{"\\\\n":1},{"\\n":2}]',
    '[{"x":0},{"x"}]', '[{"ok":3},{"ok" ]', '[{"x":1},{"x":2.]',
    '[0.00000000000001,0.000000000000001,1234567890123.4,12345678901234.5,9876543212345.67,3.141592653589793]',
    '[-0.00,1.234e56,1.2e+2,-15.5e-301,18446744073709551618,100000000000000000000000000000000.5]',
    '[-0.]','[-00.1]','[1e-]','[0.1e+]','[0.1.]','[1.٢]','[-.2]'
]) {
    try {
        const spans=[];
        const value=JSON.parse(s,(k,v,ctx)=>{ if(typeof v==="number") spans.push(ctx.source); return v; });
        console.log(JSON.stringify(value),spans.join(),JSON.stringify(JSON.parse(s)));
    } catch(e) {console.log(e.name);}
}
console.log(Object.is(JSON.parse("-0.000000"),-0));
