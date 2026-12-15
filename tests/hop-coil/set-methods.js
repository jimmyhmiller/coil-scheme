"use strict";
const left=new Set([3,2,1,-0,NaN]);
const right=new Set([1,4,0,NaN,5,6,7]);
const fmt=set=>[...set].map(x=>Object.is(x,-0)?"-0":String(x)).join(",");
for(const op of ["intersection","union","difference","symmetricDifference"]) {
    console.log(op,fmt(left[op](right)),fmt(right[op](left)));
}
for(const op of ["isSubsetOf","isSupersetOf","isDisjointFrom"]) {
    console.log(op,left[op](right),right[op](left),left[op](left));
}
const log=[];
const custom={
    get size(){log.push("size");return 1;},
    get has(){log.push("has");return ()=>false;},
    get keys() {
        log.push("keys");
        return function() {
            const keys=[0,1,-0,1,9,10,9][Symbol.iterator]();
            keys.return=function() {log.push("close");return {};};
            return keys;
        };
    }
};
console.log(left.isDisjointFrom(custom),log.join());
console.log(left.isSupersetOf(custom),log.join());
console.log(fmt(left.symmetricDifference(custom)),fmt(left.intersection(custom)));
function changing(op) {
    const values=new Set([1,2,3]);
    const other={size:4,has(x){
        if(x===1) {values.delete(2);values.add(4);}
        return x%2===0;
    },keys(){throw new Error("keys");}};
    return fmt(values[op](other));
}
console.log(changing("intersection"),changing("difference"));
const m=new Map([[1,undefined],[2,"x"]]);
console.log(m.getOrInsert(1,"hi"),m.getOrInsert(3,"a"));
const make=k=>{m.clear();m.set(k,9);return Object.is(k,0)?8:2;};
console.log(m.getOrInsertComputed(-0,make),m.size,m.get(0));
const key={},w=new WeakMap();
console.log(w.getOrInsert(key,4),w.getOrInsertComputed(key,()=>3));
let calls=0;
try{w.getOrInsertComputed(Symbol.for("r"),()=>{calls++;});}catch(e){console.log(e.name,calls);}
const words=["one","two","a","hi","b"];
const groups=Map.groupBy(words,(s,i)=>s.length);
for(const [k,values] of groups) console.log(k,values.join());
const obj=Object.groupBy(words,(s,i)=>i%2?"__proto__":"constructor");
console.log(Object.getPrototypeOf(obj)===null,obj.__proto__.join(),obj.constructor.join());
