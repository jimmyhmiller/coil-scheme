"use strict";
function combine(x,y,w,out) {
    for (let i=0;i<out.length;i++) out[i]=x[i]*w+y[i];
}
function weighted(a,base,n,scale) {
    let sum=0;
    for (let i=0;i<n;i++) sum+=a[base+i]*scale;
    return sum;
}
function rotate(x,y,n) {
    for(let k=0;k<n;k++) {
        for(let i=0;i<3;i++) {
            const before=x[i];
            x[i]=before*0.5+y[i];
            y[i]-=x[i]*0.25;
        }
    }
}
function root(input,out) {
    for(let i=0;i<out.length;i++) out[i]=Math.sqrt(input[i]);
}
function overwrite(a,n) {
    for(let i=0;i<n;i++) {
        a[i]=a[i]+0.00000004;
        a[i]=a[i]-1;
    }
}
for (const T of [Float64Array,Float32Array]) {
    const x=new T([77,-0,1,3.125,7.4,99]).subarray(1,5);
    const y=new T([78,-0,-1,2,1.25,98]).subarray(1,5);
    const z=new T(6);
    combine(x,y,2,z.subarray(1,5));
    console.log(z.join(),1/z[1],weighted(z,2,3,0.125));
    rotate(x,y,17);
    console.log(x.join(),y.join());
    combine(x,y,1,z);
    console.log(z.join(),weighted(z,2,6,0.25));
    const alias=new T([1,2,3,4,5,6]);
    combine(alias.subarray(0,4),y,2,alias.subarray(1,5));
    console.log(alias.join());
    const r=new T([1,3.1,0,-0,NaN,Infinity]);
    overwrite(r,r.length);
    console.log(r.join());
    root(new T([-0,0,4,-4,Infinity,NaN]),z);
    console.log(z.join(),1/z[0]);
}
const a=new Float64Array([3,4,9]);
const b=new Float64Array([8,7,1]);
const c=new Float64Array(3);
let calls=0;
combine(a,b,{valueOf(){return ++calls;}},c);
console.log(c.join(),calls);
Object.defineProperty(c,"length",{get(){calls++;return 2;},configurable:true});
combine(a,b,1,c);
console.log(c.join(),calls);
delete c.length;
const original=Math.sqrt;
try {
    Math.sqrt=x=>x+100;
    root(a,c);
    console.log(c.join());
    Object.defineProperty(Math,"sqrt",{configurable:true,get(){calls++;return x=>x+calls;}});
    root(a,c);
    console.log(c.join(),calls);
} finally {
    Object.defineProperty(Math,"sqrt",{configurable:true,writable:true,value:original});
}
root(a,c);
console.log(c.join());
const buffer=new ArrayBuffer(24,{maxByteLength:48});
const dynamic=new Float64Array(buffer);
combine(a,b,1,dynamic);
buffer.resize(8);
combine(b,b,2,dynamic);
console.log(dynamic.join());
const arr=[];
combine([1,2],[5,6],4,arr);
console.log(arr.length);
try { combine([1n,2n],[5n,6n],4,c); } catch(e) { console.log(e.name); }

function pairs(src,base,n) {
    let first=0, second=0;
    for(let i=0;i<n;i+=2) {
        first+=src[base+i]*2;
        second+=src[base+i+1]*3;
    }
    return first+second;
}
for (const kind of [Float64Array,Float32Array]) {
    const v=new kind([7,1,3,5,11,13,17,23,4]).subarray(1);
    for(const n of [6,7,0,3,6.5]) console.log(pairs(v,2,n),pairs(v,0,n));
}

// Shifted bounds, negative relative indices and a loop-carried store.
function neighbors(a) {
    for(let i=1;i<a.length-1;i++) a[i]=(a[i-1]-a[i]+a[i+1])/3;
}
function steps(a,b) {
    let total=0;
    for(let i=2;i<=a.length-2;i+=2) {
        b[i-1]=a[i-2]+a[i+1]*i;
        total+=b[i-1]+a.length;
    }
    return total;
}
function edges(a,n) {
    for(let i=1;i<=n;i++) a[i]=a[i-2]+i;
}
for(const T of [Float32Array,Float64Array]) {
    for(let len=0;len<11;len++) {
        const a=new T([77,22,18,5,1,4,11,52,2,17,8,0,99]).subarray(2,2+len);
        neighbors(a);
        const b=new T(len);
        console.log(a.join(),steps(a,b),b.join());
        console.log(steps(a,a.subarray(1)),a.join());
        edges(a,len+1);
        console.log(a.join());
    }
    let reads=0;
    const a=new T([8,13,2,4,100,8]);
    Object.defineProperty(a,"length",{get(){reads++;return 5;}});
    neighbors(a);
    console.log(a.join(),reads);
}
// Loop-carried writes to advancing views. Float32 input must round after
// each assignment, and a shifted alias must observe earlier stores.
function running(a, b) {
    for(let i=1; i<a.length; i++) a[i]=(a[i-1]+b[i])/2;
}
function pairs(a) {
    for(let i=2; i<a.length; i+=2) {
        a[i]=a[i-2]+a[i];
        a[i+1]=a[i-1]-a[i];
    }
}
for (const T of [Float32Array,Float64Array]) {
    for (let n=0;n<9;++n) {
        const a=new T([8,-0,0.1,0.3,2,-1,6,0.025,0.8,9]);
        const view=a.subarray(1,1+n);
        running(view,new T(n).fill(0.03));
        console.log(a.join(),1/view[0]);
        pairs(view);
        running(view,a.subarray(0,n));
        console.log(a.join());
    }
}
