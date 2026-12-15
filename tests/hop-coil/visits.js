"use strict";

const log=[];
function scan(a,receiver) {
    const callbacks=[];
    const result=a.map(function(x,i,items) {
        callbacks.push(()=>[x,i]);
        if(i===0) {delete items[1]; items.push(13);}
        if(i===2) items.length=3;
        return x+this.n;
    },receiver);
    log.push(result,Object.keys(result),callbacks.map(f=>f()));
}
scan([1,2,3,4],{n:7});
const proto=Object.create(Array.prototype);
Object.defineProperty(proto,"1",{get(){log.push("inherited"); return 22;}});
const a=[1,2,3,4];
const picked=a.filter((x,i,arr)=>{
    if(!i) {delete arr[1]; Object.setPrototypeOf(arr,proto);}
    if(i===1) Object.defineProperty(arr,"2",{get(){log.push("own");return 31;}});
    return x>10;
});
log.push(picked);
const sparse=[2,,3,4];
log.push(sparse.some((n,i)=>{log.push(i);return n===3;}));
log.push(sparse.every((n,i)=>{log.push(i);return n<4;}));
log.push(sparse.find((n,i)=>{log.push(i);return i===1;}),sparse.findIndex(n=>n===undefined));
sparse.forEach((x,i,arr)=>log.push(x,i,arr===sparse));
log.push([1,2].map((n,i,arr,last)=>[n,i,arr.length,last]));
const method=Array.prototype.map;
const obj={get map(){ log.push("getter"); return function(fn,that) {
    log.push(this===obj,arguments.length);
    return fn.call(that,4,5,this);
};}};
function context() {log.push("context");return {n:19};}
function transform(x) {return x.map(function(n){return this.n+n;},context());}
log.push(transform(obj),transform([1,2]));
const original=Object.getOwnPropertyDescriptor(Array,Symbol.species);
function Custom(n) {log.push("ctor",n); this.size=n;}
Object.defineProperty(Array,Symbol.species,{configurable:true,get(){log.push("species");return Custom;}});
const alt=[5,6].filter(x=>x<6);
Object.defineProperty(Array,Symbol.species,original);
log.push(alt);
const ctor=Array.prototype.constructor;
Array.prototype.constructor={[Symbol.species]:Custom};
const replaced=[3,4].map(x=>x*2);
Array.prototype.constructor=ctor;
log.push(replaced);
let captured;
try {[1,2].map((x,i)=>{if(i) throw 9; captured=x;return x;});} catch(e) {log.push("caught",e,captured);}
console.log(JSON.stringify(log));
