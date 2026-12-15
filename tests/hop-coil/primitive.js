"use strict";
const log=[];
function template(a) {return `x${a}y`;}
function prefix(a) {return "p"+a;}
function suffix(a) {return a+"s";}
function sum(a,b) {return a+b;}
function convert(a) {return +a;}
function compare(a,b) {return a==b;}
const key=Symbol("key");
const owner={mark:7};
const proto={};
Object.setPrototypeOf(owner,proto);
function hook(hint) {log.push(this.mark,hint);return hint==="number"?9:hint==="string"?"S":4;}
Object.defineProperty(proto,Symbol.toPrimitive,{get(){log.push("lookup");return hook;},configurable:true});
log.push(template(owner),prefix(owner),suffix(owner),sum(owner,2),convert(owner),compare(owner,4),String(owner));
Object.defineProperty(proto,Symbol.toPrimitive,{value(hint) {log.push("symbol",hint);return key;},configurable:true});
const target={[key]:"yes"};
log.push(target[owner],compare(owner,key));
try {prefix(owner);} catch(e){log.push("symbol",e.name);}
const invalid=[true,()=>({}),()=>{throw new Error("stop");}];
for (const v of invalid) {
    Object.defineProperty(proto,Symbol.toPrimitive,{value:v,configurable:true});
    try {template(owner);} catch(e){log.push(e.name);}
}
Object.defineProperty(proto,Symbol.toPrimitive,{value:null});
owner.valueOf=()=>{log.push("value");return 9;};
owner.toString=()=>{log.push("text");return "name";};
log.push(prefix(owner),template(owner),convert(owner));
console.log(JSON.stringify(log));
