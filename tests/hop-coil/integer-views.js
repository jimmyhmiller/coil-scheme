"use strict";

function rewrite(src,dst,offset) {
    for(let i=0;i<dst.length;++i) dst[i]=src[i]+offset;
}
function stats(a,limit) {
    let sum=0, count=0, high=false;
    for(let i=0;i<a.length;i++) {
        const value=a[i];
        sum+=value;
        if(value>=limit) {
            if(!high) count++;
            high=true;
        } else high=false;
    }
    return sum+" "+count;
}
function mix(a,table,seed) {
    for(let i=0;i<a.length;i++) seed=table[(a[i]^seed)&3]^(seed>>>5);
    return seed;
}
// A lookup with a signed view can use byte offsets internally. The
// unsigned result of the shift is also observable outside the loop.
function lookup(data,start) {
    let weights=new Int32Array(7);
    weights.set([1,2,3,-9,2147483647,-2147483648,2020]);
    weights=weights.subarray(3);
    let last=0;
    for(let i=0;i<data.length;i++) {
        last=start>>>3;
        start=weights[(data[i]^start)&3]^last;
    }
    return [start,last];
}
function lookupPair(data,start) {
    let weights=new Int32Array(5);
    weights.set([0,2147483647,-2147483648,0,-1]);
    weights=weights.subarray(1);
    let last=0;
    for(let i=0;i<data.length;i++) {
        last=start>>>0;
        start=weights[(data[i]^start)&3]^(start>>>4);
    }
    return [start,last];
}
const slice=new Uint8Array([1,2,3,0,255,128,11,23]).subarray(2);
for(const start of [-2147483648,-1,0,2147483647,4294967295,4294967296,1.5]) {
    for(const len of [0,1,6]) {
        const part=slice.subarray(0,len);
        console.log(lookup(part,start).join(),lookupPair(part,start).join());
    }
}
// Only some consumers can ignore the upper bits of a signed word.
function observed(input,seed) {
    let total=0;
    for(let i=0;i<input.length;i++) {
        total+=seed;
        seed=(seed>>>3)^input[i];
    }
    return [total,seed];
}
function signedSum(input) {
    let total=0;
    for(let i=0;i<input.length;i++) total+=input[i];
    return total;
}
function cascade(a,b,n) {
    for (let i=0;i<n;i++) {
        b[i]=a[i]+1;
        a[i+1]=b[i]^7;
    }
}
function reduceStride(src,out) {
    for(let i=0;i<out.length;i++) {
        const j=2*i;
        out[i]=(src[j]+src[j+1])>>1;
    }
}
function triangle(v,n) {
    let count=0;
    for(let i=1;i<=n;i++) {
        if(v[i]===0) {
            count++;
            for(let j=i*2;j<=n;j+=i) v[j]=i;
        }
    }
    return count;
}
function scale(a,k) {
    for(let i=0;i<a.length;i++) a[i]=a[i]*k+1;
}
const input=[-2147483648,4294967295,-1,-128,255,127,65535,65536,2147483647,0,4];
const table=new Int32Array([7,2147483647,-9,-201]);
for(const start of [0,-1,-2147483648,4294967295,4294967296]) {
    for(const source of [table,table.subarray(1),table.subarray(4)]) {
        console.log(mix(source,table,start),observed(source,start).join(),signedSum(source));
    }
}
for (const T of [Int8Array,Uint8Array,Uint8ClampedArray,Int16Array,Uint16Array,Int32Array,Uint32Array]) {
    const a=new T(input);
    const out=new T(a.length+2);
    rewrite(a,out.subarray(1,a.length+1),5);
    console.log(out.join(),stats(a,1),mix(a,table,-12));
    const shifted=new Int32Array([1,2,3,-9,2147483647,-2147483648,2020]).subarray(3);
    console.log(stats(a.subarray(2),-1),mix(a.subarray(3),shifted,-1));
    rewrite(a.subarray(0,8),a.subarray(1,9),1);
    console.log(a.join());
    scale(a,-2.25);
    console.log(a.join());
}
const d=new Uint8Array(input);
cascade(d.subarray(0,9),d.subarray(1,10),8);
console.log(d.join(),mix(d,table,2**40+3));
reduceStride(d.subarray(2),d.subarray(0,4));
console.log(d.join());
// Short view, non-view and dynamic accessors must retain all JS effects.
const short=new Uint8Array([8,7]);
rewrite(short,d,1);
console.log(d.join(),stats([2,3,-1,4],1));
const sieve=new Uint8Array(41);
console.log(triangle(sieve,40),sieve.join());
const seen=[];
rewrite(short,d.subarray(2,4),{valueOf(){seen.push(d[2]);return 3;}});
Object.defineProperty(short,"length",{get(){seen.push(99);return 1;}});
console.log(stats(short,0),seen.join());
const words=new Uint16Array([0x1234,0x80ff,0x109,0x1111]);
const bytes=new Uint8Array(words.buffer,2,4);
rewrite(words,bytes,3);
console.log(words.join(),bytes.join());
for(const k of [0.5,1.5,-0,NaN,Infinity,-Infinity,1e100]) {
    const clamped=new Uint8ClampedArray([0,1,2,3,5,7,254,255]);
    scale(clamped,k);
    const signed=new Int32Array([-13,1,3,7,-3,0,0x7fffffff]);
    scale(signed,k);
    console.log(clamped.join(),signed.join());
}
const buf=new ArrayBuffer(12,{maxByteLength:20});
const tracking=new Uint8Array(buf);
rewrite(new Uint8Array([4,5,6]),tracking,{valueOf(){buf.resize(2);return 3;}});
console.log(tracking.join());
const detached=new Uint8Array(4);
detached.buffer.transfer();
console.log(stats(detached,0));

function cursor(a,n) {
    let i=0, hash=1;
    while(i<n) {
        while(i<n) {
            const v=a[i];
            if(v===0) break;
            hash=Math.imul(hash^v,5);
            i=i+1|0;
        }
        i=i+1|0;
    }
    return hash+i;
}
const vals=new Int16Array([1,-2,0,0,3,4,5,0,-7]);
console.log(cursor(vals,vals.length),cursor(vals,vals.length+3),cursor(vals.subarray(2,6),4));
const original=Math.imul;
let hits=0;
Object.defineProperty(Math,'imul',{get(){hits++;return original;},configurable:true});
const actual=cursor(vals,vals.length);
Object.defineProperty(Math,'imul',{value:original,writable:true,configurable:true});
console.log(actual,hits);
function select(a,t) {
    let total=0, best=0;
    for(let i=0;i<a.length;i++) {
        const x=a[i];
        if(x>t) total+=x;
        if(x>best) best=x;
    }
    return total+" "+best;
}
console.log(select(new Float64Array([-0,2.25,3,NaN,1.5,Infinity]),1.125));
console.log(select(new Float32Array([-2.75,2.5,3.25,-0]),-1.5));
buf.resize(13);
tracking.set(vals,2);
console.log(cursor(tracking,tracking.length),select(tracking,1.5));

// A dense source and a view can share a loop. The output is externally
// visible when a later getter or coercion runs.
function sample(source,out) {
    let checksum=317;
    for(let i=0;i<source.length;i++) {
        const v=source[i];
        checksum=Math.imul(checksum^v,31)>>>0;
        out[i]=v/3;
    }
    return checksum;
}
function exercise(source) {
    const out=new Float64Array(6);
    console.log(sample(source,out),out.join());
}
exercise([0,1,2,0xffffffff,0x80000000,10]);
exercise([1,2,,3,4,5]);
exercise([3,-1,-0,2.5,0x100000000,NaN]);
const observe=new Float64Array(3);
const getters=[30,60,90];
Object.defineProperty(getters,1,{get(){console.log("read",observe[0],observe[1]);return 75;}});
console.log(sample(getters,observe),observe.join());
exercise(new Uint32Array([0,0xffffffff,4,13]));
// Hop can give an integer-valued exponent literal a double binding.
function span() {
    const limit=1e4;
    const values=new Uint8Array(limit+1);
    let total=0;
    for(let i=2;i<=limit;i++) {
        if(values[i]===0) {
            total++;
            for(let j=i*2;j<=limit;j+=i) values[j]=1;
        }
    }
    return total;
}
console.log(span());

// The signed and unsigned interpretations of an imul may both be
// observed, before and after a later write to the accumulator.
function accumulate(words, seed) {
    let sum = 0, previous = 0;
    for (let i = 0; i < words.length; i++) {
        seed ^= words[i];
        const signed = seed;
        previous = seed;
        seed = Math.imul(2654435769, seed) >>> 0;
        sum = sum + signed + seed;
    }
    console.log(sum, previous, seed);
}
function choose(words, seed) {
    let sum = 0;
    for (let i = 0; i < words.length; i++) {
        seed = Math.imul(seed, words[i]);
        if (words[i] === 0) seed = -4294967295;
        sum += seed >>> 32;
        seed |= words[i];
    }
    console.log(sum, seed);
}
const edgeWords = [4294967295, 0, 2147483648, 1, 65536, 2147483647];
for (const seed of [-4294967296, -1, 1, 4294967295, 2.5, NaN]) {
    accumulate(edgeWords, seed);
    accumulate([], seed);
    choose(edgeWords, seed);
    choose(new Uint32Array(edgeWords), seed);
}
// A linear inner start works across the full view range. A quadratic
// start needs a tighter entry guard before it can use exact arithmetic.
function diagonal(v,n) {
    for(let i=1;i<n;i++) {
        for(let j=i*i;j<n;j+=i) v[j]^=i;
    }
}
const diagonalView=new Uint8Array(37);
diagonal(diagonalView,diagonalView.length);
console.log(diagonalView.join());
