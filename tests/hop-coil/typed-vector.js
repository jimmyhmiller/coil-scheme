"use strict";
// Single-lane tails, unaligned addresses and exactly one f32 conversion.
function mix(a,b,c,alpha,beta,out) {
    for(let i=0;i<out.length;i++) out[i]=((a[i]-b[i])*alpha+c[i])/beta;
}
function shift(a,base,b,n) {
    for(let j=0;j<n;j++) a[base+j]-=Math.sqrt(b[j])*0.25;
}
function invert(a,n) {
    for(let j=0;j<n;j++) a[j]=1/a[j];
}
function cancel(a,b,out,n) {
    for(let j=0;j<n;j++) out[j]=a[j]*b[j]-1;
}
function walk(a,n) {
    for(let j=0;j<n;j++) a[j+1]=a[j]+1;
}
for(const T of [Float64Array, Float32Array]) {
    const a=new T([9,-0,0,6,7,1,0.6,-1,2,0,1e-12,9,3.125,2,8,-2,4,18,Infinity]).subarray(1);
    const b=new T([0,2,3,4,5,0.5,6,7,8,9,0.1,11,12,13,14,15,16,17]);
    const c=new T([1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]);
    for(const n of [0,1,2,3,7,8,9,10,13,17,18]) {
        const out=new T(n+2).fill(91);
        mix(a,b,c,0.75,-1.25,out.subarray(1,n+1));
        shift(out,1,b,n);
        console.log(n,out.join());
    }
    invert(a,a.length);
    console.log(a.join());
    const alias=c.slice();
    mix(alias.subarray(0,16),b,c,1,0.5,alias.subarray(1,17));
    console.log(alias.join());
    walk(c,16);
    console.log(c.join());
}
const a=new Float64Array(11).fill(1+2**-27),b=new Float64Array(11).fill(1-2**-27);
const out=new Float64Array(11);
cancel(a,b,out,11);
console.log(out.join());
