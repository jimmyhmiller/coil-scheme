"use strict";
const x=[1,,3,4,,6];
console.log(x.lastIndexOf(undefined),x.includes(undefined),x.lastIndexOf(3,-3),x.lastIndexOf(3,undefined));
console.log(x.findLast(v=>v%2),x.findLastIndex(v=>v===undefined),x.reduceRight((a,b)=>a-b));
console.log(x.copyWithin(2,0,4)===x,x.join("-"),Object.keys(x).join());
console.log(x.copyWithin(0,2)===x,x.join("-"),Object.keys(x).join());
console.log(x.fill(9,1,-1)===x,x.join("-"));
const trace=[];
const p=new Proxy({0:"a",2:"b",length:4},{
    get(t,k) {trace.push("get "+k);return t[k];},
    has(t,k) {trace.push("has "+k);return k in t;},
    set(t,k,v) {trace.push("set "+k);t[k]=v;return true;},
    deleteProperty(t,k) {trace.push("del "+k);return delete t[k];}
});
Array.prototype.reverse.call(p);
Array.prototype.copyWithin.call(p,1,0);
console.log(trace.join());
const max=9007199254740991;
const y={length:max};
Array.prototype.fill.call(y,4,-3);
console.log(y[max-3],Array.prototype.pop.call(y),y.length);
console.log(Array.prototype.lastIndexOf.call(y,4),Array.prototype.indexOf.call(y,4,-2));
console.log(Array.prototype.reduceRight.call({length:4,0:42,2:8},(s,v,i)=>s+v*i,1));
console.log(Array.prototype.push.call(false,1,2),Array.prototype.pop.call(true));
const nested=[1,[2,,[3,[4]],null],,5,undefined];
for(const depth of [-1,0,1,2,Infinity]) {
    console.log(JSON.stringify(nested.flat(depth)));
}
let deep=[[9]];
for(let i=0;i<500;i++) deep=[deep];
console.log(deep.flat(Infinity).join());
const a=[1],b=[2,a];
a.push(b,3);
console.log(a.join("+"),a.toLocaleString());
console.log([{toLocaleString(){return 17;}},"hi",true,null,undefined].toLocaleString());
const orig=Object.prototype.toString;
Object.prototype.toString=()=>"replacement";
console.log(Array.prototype.toString.call({join:4}));
Object.prototype.toString=orig;
