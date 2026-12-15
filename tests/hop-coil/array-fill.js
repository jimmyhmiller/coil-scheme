"use strict";
let calls=0;
function size(n) {calls++;return n;}
function init(n) {
    let a,j;
    for(a=new Array(j=size(n));j--;) a[j]=7;
    return [a,j,calls];
}
for (const n of [0,1,2,3,4,5,11,17]) console.log(JSON.stringify(init(n)));
for (const n of [-1,1.5]) {
    try {init(n);} catch(e) {console.log(e.name,calls);}
}
function partial(n) {
    let a,j;
    for(a=new Array(j=n);j>1;) a[--j]=3;
    return [a,j];
}
function varying(n) {
    let a,j;
    for(a=new Array(j=n);j--;) a[j]=j;
    return [a,j];
}
console.log(JSON.stringify(partial(5)),JSON.stringify(varying(5)));
let seen="";
Object.defineProperty(Array.prototype,4,{
    configurable:true,
    set(v){seen+="set "+v+" "+this[5];},
    get(){return "inherited";}
});
const inherited=init(6);
delete Array.prototype[4];
console.log(JSON.stringify(inherited),seen);
function truncate(a,n) {
    const assigned=(a.length=n);
    return [assigned,a.length,a];
}
const a=[0,1,2,3,4,5,6,7];
for(const n of [8,3,6,1,0,1,12,"4"]) console.log(JSON.stringify(truncate(a,n)));
for(const n of [-1,0.5,Infinity,NaN]) {
    try {truncate(a,n);} catch(e) {console.log(e.name,a.length);}
}
let count=0;
const obj={get length(){return count;},set length(v){count+=v;}};
console.log(JSON.stringify(truncate(obj,3)),count);
Object.defineProperty(a,"length",{writable:false});
try {truncate(a,0);} catch(e) {console.log(e.name,a.length);}
