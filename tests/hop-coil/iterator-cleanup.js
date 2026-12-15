"use strict";
function* sequence(){try {yield 3;} finally {console.log("closed");}}
async function* delayed(){try {yield 4;} finally {await null;console.log("after await");}}
const s=sequence();
console.log(s.next().value,s[Symbol.dispose](),s.next().done);
async function run(){
    const d=delayed();
    console.log((await d.next()).value);
    const dispose=d[Symbol.asyncDispose];
    console.log(await dispose.call(d),(await d.next()).done);
    const events=[];
    const obj={return(){events.push(this===obj);return {then(ok){events.push("then");ok("ignore");}};}};
    const promise=dispose.call(obj);
    events.push("called");
    console.log(await promise,events.join(","));
    for(const v of [{get return(){throw "get";}},{return(){throw "call";}},{return(){return Promise.reject("later");}}]) {
        const p=dispose.call(v);
        try {await p;} catch(e){console.log(e);}
    }
}
run();
