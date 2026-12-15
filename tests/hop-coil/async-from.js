"use strict";
const log=[];
async function* items() {
    try {
        yield Promise.resolve(1);
        yield 2;
        yield 3;
    } finally {log.push("closed");}
}
async function run() {
    const a=await Array.fromAsync(items(),async function(x,i) {
        log.push("before "+i);
        await 0;
        log.push("after "+i);
        return this.delta+x;
    },{delta:10});
    console.log(a.join(),log.join());
    try {await Array.fromAsync(items(),x=>{if(x===2) throw "stop"; return x;});}
    catch(e) {console.log(e,log.join());}
    const b=await Array.fromAsync({0:Promise.resolve(4),1:5,length:2});
    console.log(b.join());
    class Bag {constructor(...args){this.args=args;}}
    const c=await Array.fromAsync.call(Bag,[Promise.resolve("item")]);
    console.log(c instanceof Bag,c.args.length,c[0],c.length);
    try {await Array.fromAsync({*[Symbol.iterator]() {
        try {yield Promise.reject("bad");} finally {log.push("sync close");}
    }});} catch(e){console.log(e,log.join());}
}
run();
