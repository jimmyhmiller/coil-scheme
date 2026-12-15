"use strict";
class Task extends Promise {}
const calls=[];
const P=Promise.withResolvers.call(Task);
console.log(P.promise instanceof Task,Object.keys(P).join());
P.resolve({then(resolve,reject){calls.push("assimilation");resolve(3);reject("ignored");}});
P.reject("late");
async function run() {
    console.log(await P.promise,calls.join());
    const list=await Task.allSettled([P.promise,Promise.reject("bad"),42]);
    console.log(JSON.stringify(list));
    const first=await Promise.race([Promise.resolve("first"),"second"]);
    console.log(first);
    try {await Promise.any([Promise.reject(1),Task.reject(2)]);}
    catch(e){console.log(e instanceof AggregateError,e instanceof Error,e.errors.join(),Object.keys(e).join());}
    console.log(await Promise.any([Task.reject(18),22]));
    const result=Promise.try.call(Task,(a,b)=>a+b,3,4);
    const cleaned=result.finally(()=>Promise.resolve(5));
    console.log(cleaned instanceof Task,await cleaned);
    try {await Promise.try(()=>{throw "fail";}).finally(()=>{calls.push("finally");});}
    catch(e){console.log(e,calls.join());}
    try {await result.finally(()=>Promise.reject(123));} catch(e){console.log(e);}
    const all=Promise.allSettled.call(class extends Task {
        static resolve(x){return {then(ok,bad){bad(x);ok(x+1);bad(x+2);}};}
    },[1,2,3]);
    console.log(JSON.stringify(await all));
}
run();
