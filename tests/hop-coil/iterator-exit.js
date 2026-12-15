"use strict";
function first(arr, transform) {
    for (const x of arr) return transform(x);
}
const proto=Object.getPrototypeOf([][Symbol.iterator]());
const log=[];
const id=x=>x;
for(let i=0;i<200;i++) first([i,0],id);
function close() {
    log.push(this.next().value);
    return {};
}
console.log(first([1,2],x=>{
    Object.defineProperty(proto,"return",{configurable:true,value:close});
    return x;
}),log.join());
delete proto.return;
console.log(first([3,4],x=>{
    Object.defineProperty(Object.prototype,"return",{configurable:true,value:close});
    return x;
}),log.join());
delete Object.prototype.return;
const parent=Object.getPrototypeOf(proto);
console.log(first([5,6],x=>{
    Object.setPrototypeOf(proto,{return:close});
    return x;
}),log.join());
Object.setPrototypeOf(proto,parent);
console.log(first([7,8],id),log.join());
const texts=["","x","xy","x\u0000","xyzabc","\u00ff","\ud800","\ud83d\udc04","\udfff","\uffff"];
let hash=0;
for(const x of texts) for(const y of texts)
    hash=((hash*31)+(x<y)+2*(x>y)+4*(x<=y)+8*(x>=y))|0;
console.log(hash);
