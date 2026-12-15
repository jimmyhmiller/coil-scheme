"use strict";
const describe=a=>Array.from(a,v=>Object.is(v,-0)?"-0":String(v)).join();
for(const C of [Int16Array,Uint8Array,Float16Array,Float32Array,Float64Array]) {
    const data=new C([10,NaN,-4,-0,1,0,NaN,-20,Infinity]);
    const copy=data.toSorted();
    console.log(C.name,describe(copy),describe(data.toReversed()),describe(data.with(-3,88)));
    console.log(describe(data),data.sort()===data,describe(data));
    console.log(data.includes(NaN),data.indexOf(0),data.lastIndexOf(0));
}
for(const C of [BigInt64Array,BigUint64Array]) {
    const a=new C([-9223372036854775808n,-20n,0n,9223372036854775807n,3n,-1n]);
    console.log(describe(a.toSorted()),describe(a.toSorted((x,y)=>Number(y-x))));
    console.log(describe(a.with(3,17n)),describe(a.toReversed()));
    try {a.with(22,0);} catch(e) {console.log(e.name);}
    try {a.sort((x,y)=>x-y);} catch(e) {console.log(e.name);}
}
class Group extends Uint32Array {
    static get [Symbol.species](){throw Error("species");}
}
const group=new Group([21,32,12,22,31,11]);
console.log(group.toSorted((x,y)=>x%10-y%10).join(),group.toReversed() instanceof Group, group.with(2,7) instanceof Group);
const a=new Int32Array([5,3,4,1]);
try {a.sort(()=>{a[0]=8;throw Error("abort");});} catch(e) {console.log(e.message,a.join());}
const buffer=new ArrayBuffer(24,{maxByteLength:64});
const view=new Float64Array(buffer);
view.set([6,5,4]);
console.log(describe(view.with(0,{valueOf(){buffer.resize(16);return 9;}})));
console.log(describe(view.with(5,{valueOf(){buffer.resize(48);return 9;}})));
let moved;
console.log(view.toSorted((x,y)=>{if(!moved)moved=buffer.transfer();return x-y;}).join(),view.length);
