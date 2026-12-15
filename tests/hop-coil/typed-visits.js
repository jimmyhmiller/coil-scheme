"use strict";

function apply(a,k) {
    const energy=a.reduce((s,v)=>s+v*v,0);
    const doubled=a.map(v=>v*2);
    const shifted=a.map(v=>v>>2);
    console.log(energy,doubled.join(),shifted.join(),a.some(x=>x>k),a.every(x=>x<k),
        a.find(x=>x>k),a.findIndex(x=>x<k));
}
for(const T of [Float32Array,Float64Array,Int32Array,Uint16Array,Uint8Array]) {
    const view=new T([7,0,234,-3,1,3.125,0]).subarray(1,6);
    apply(view,17);
    Object.defineProperty(view,"length",{get(){throw Error("observable length");}});
    apply(view,67);
    apply(new T(0),1);
}
const log=[];
const src=new Uint8Array([3,4,6,7]);
src.constructor={get [Symbol.species](){
    log.push("get");
    return function(size){log.push("create",size);return new Float64Array(size);};
}};
const filtered=src.filter((x,i,a)=>{log.push(i,x);a[i]=9;return x%2===0;});
console.log(filtered.join(),src.join(),log.join());
src.set([2,3,4,5]);
const mapped=src.map(function(x,i,a){log.push(i,x,this.n,a===src);return x*this.n;},{n:1.5});
console.log(mapped.join(),log.join());
console.log(src.reduceRight((s,x,i)=>s*10+x),src.findLast(x=>x<4),src.findLastIndex(x=>x%2===0));
const buf=new ArrayBuffer(8,{maxByteLength:16});
const live=new Uint16Array(buf);
live.set([4,5,6,7]);
const out=live.map((v,i)=>{if(i===0) buf.resize(4);return v===undefined?99:v;});
console.log(out.join(),live.join());
const alias=new Uint8Array([4,7,9,8]);
alias.constructor={[Symbol.species]:function(n){return alias;}};
console.log(alias.map((x,i,a)=>x+(i?a[i-1]:0)).join());
const custom=new Int32Array([1,2]);
custom.reduce=(fn,init)=>fn(init,10);
custom.map=fn=>[fn(8)];
apply(custom,2);
const empty=new Float32Array(0);
empty.buffer.transfer();
try {empty.reduce((s,x)=>s+x,0);} catch(e) {console.log(e instanceof TypeError);}
