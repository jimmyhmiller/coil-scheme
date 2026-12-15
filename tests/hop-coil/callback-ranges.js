"use strict";
function transform(delta) {
    return function(value) {return (value * 23 + delta) % 8191;};
}
function iterate(callback,seed,limit) {
    let state=seed;
    for(let i=0;i<limit;i++) state=callback(state);
    return state;
}
function rotate(callback,x,y,n) {
    for(let i=0;i<n;i++) {
        const old=x;
        x=callback(y);
        y=old;
    }
    console.log(x,y);
}
for(const d of [0,3,8190,8191,8192,0xffffff,0x1000000,-4,0.5,-0]) {
    const f=transform(d);
    for(const s of [0,1,8191,123456,0xffffff,0x1000000,-8191,-0,NaN]) {
        const r=iterate(f,s,17);
        console.log(r,1/r);
    }
    rotate(f,17,9,21);
    console.log(iterate(f,5,0),iterate(f,73,-1),iterate(f,7,2.5));
}
let count=0;
const sideEffect={valueOf(){ count++; return count; }};
console.log(iterate(transform(sideEffect),5,10),count);
console.log(iterate(x=>x+1,5,7));
const trapping=new Proxy(transform(5),{apply(target,self,args) {
    count++;
    return target(...args)+1;
}});
console.log(iterate(trapping,0,13),count);
try {iterate(transform(3n),2,1);} catch(e){console.log(e.name);}
