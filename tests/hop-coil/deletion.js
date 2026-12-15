"use strict";
function drop(x,k) {
    try { return delete x[k]; }
    catch(e) {return e.name;}
}
const proto = { inherited: true };
const x = Object.create(proto);
const events = [];
for (const k of ["fresh","inherited","", "0"]) events.push(drop(x,k));
x.left = 1;
for (let i = 0; i < 6; ++i) {
    const key = "mi" + "ddle";
    events.push(drop(x,key), drop(x,"inherited"));
    Object.defineProperty(x,key,{get(){events.push("read");},configurable:true});
    events.push(drop(x,key),drop(x,key));
    x.middle = "ok";
    x.right = i;
    events.push(drop(x,key), Object.keys(x).join(","), x.right, drop(x,"right"));
}
const key = {toString() { events.push("key"); x.side = true; return "side"; }};
events.push(drop(x,key),Object.keys(x).join(","));
Object.defineProperty(x,"fixed",{value:3, configurable:false});
events.push(drop(x,"fixed"),drop(x,"missing"),x.fixed);
const arr = [2,3];
events.push(drop(arr,"length"), drop(arr,"0"), 0 in arr);
console.log(JSON.stringify(events));
