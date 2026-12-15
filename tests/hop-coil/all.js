"use strict";
var late=Promise.reject("late");
Promise.resolve().then(()=>late.catch(e=>console.log("handled",e)));
Promise.all([]).then(xs=>console.log("empty",xs.length));
var finish;
var pending=new Promise(resolve=>{finish=resolve;});
var things=new Set([pending,3,{then(a,b){a(11);a(17);b(19);}}]);
Promise.all(things).then(xs=>console.log("ordered",xs.join()));
Promise.all([1,Promise.reject("bad"),2]).then(()=>console.log("lost"),e=>console.log(e));
Promise.all([Promise.resolve(12),{get then(){throw "getter";}}]).catch(e=>console.log(e));
Promise.all(null).catch(e=>console.log(e.name));
queueMicrotask(()=>{console.log("microtask");finish(2);});
async function sum(n) {
    var value=0;
    for(var i=0;i<n;i++) value+=await Promise.resolve(i);
    return value;
}
async function main() {
    var xs=await Promise.all([sum(7),sum(2),Promise.resolve(-1)]);
    console.log(xs.join());
}
main();
console.log("sync");
