"use strict";
const types=[Int8Array,Uint8Array,Uint8ClampedArray,Int16Array,Uint16Array,Int32Array,Uint32Array,Float16Array,Float32Array,Float64Array];
const numbers=[0,-0,0.5,1.5,2.5,3.5,-2.7,126.5,127.5,128.5,254.5,255.5,256,0.00001,1.0004882812500002,65504,65520,65535,-2147483649,2147483648,4294967295,2**58,1e250,Infinity,-Infinity,NaN];
const same=(a,b)=>a.length===b.length&&a.every((v,i)=>Object.is(v,b[i]));
for(const S of types) {
    const input=new S(numbers);
    for(const D of types) {
        const copy=new D(input);
        const result=new D(input.length+1);
        result.set(input,1);
        const scalar=new D(input.length);
        for(let i=0;i<input.length;i++) scalar[i]=input[i];
        if(!same(copy,scalar)||!same(result.subarray(1),scalar)) throw new Error(S.name+" to "+D.name);
        console.log(S.name,D.name,copy.join());
    }
}
const events=[];
const values={
    *[Symbol.iterator](){events.push("read");yield 4;yield 5;events.push("end");}
};
class Derived extends Uint16Array {
    constructor(n){events.push("allocate "+n);super(n);}
}
const out=Derived.from(values,function(n,i){events.push("map "+i);return this.offset+n+i;},{offset:3});
console.log(out instanceof Derived,out.join(),events.join(),BigInt64Array.of(1n,-2n).join());
const source=new Uint16Array([10,20,30,40,50,60]);
source.constructor={[Symbol.species]:function(){return new Uint16Array(source.buffer,4);}};
console.log(source.slice(1,4).join());
const bytes=new Uint8Array([1,2,3,4,5,6,7,8]);
new Uint16Array(bytes.buffer).set(bytes.subarray(0,4));
console.log(bytes.join());
