"use strict";
function match(rx,s) {return rx.exec(s);}
function test(rx,s) {return rx.test(s);}
function probe(rx,s) {
    rx.lastIndex=0;
    const m=match(rx,s);
    const end=rx.lastIndex;
    rx.lastIndex=0;
    console.log(JSON.stringify([m,m&&m.index,end,test(rx,s),rx.lastIndex]));
}
for (const rx of [/^(?:\*+(?:b|c)|\d+)|^_+/,/^(foo|bar)\./i,/^a|b/,/^[ab]?(z*)$/, /^a(?=b)/, /^(?:ab|bc)?$/,
                  /^([\w]+):\d+$/, /^\*\p{P}/u, new RegExp("^😀","u"),/^(?:x|😀)/u,/^[\s\S]+$/, /^\s+(?=\d)/, /^abc/g, /^abc/y]) {
    for (const s of ["","\x00","*b","**c","foo.","BAR.","__","abc","xyb","ab","a","z","0","😀","*!","λ","xx😀","x:1","\u2005"+"3"])
        probe(rx,s);
}
let count=0;
const method=["ex","ec"].join("");
const rx=/^(?:ab|cd)/;
rx.lastIndex={valueOf(){count++;return 3;}};
console.log(match(rx,"xxx"),test(rx,"xxx"),count);
rx.lastIndex=0;
const original=RegExp.prototype.exec;
rx[method]=function(s){count++;return ["override"];};
console.log(match(rx,"xxx")[0],test(rx,"xxx"),count);
delete rx[method];
RegExp.prototype[method]=function(s){count++;return ["prototype"];};
console.log(match(rx,"xxx")[0],test(rx,"xxx"),count);
RegExp.prototype[method]=original;
console.log(match(rx,"xxx"),test(rx,"xxx"),count);
console.log(match(rx,{toString(){count++;return "abcd";}})[0],count);
const own={};
own[method]=function(s,b,c,d){return [s,b,c,d,arguments.length];};
console.log(JSON.stringify(match(own,"xxx")));
// Resolve the method before loading a mutable argument or invoking
// its conversion. Replacing the callee mid-expression affects later calls.
function indirect(obj,s) {
    Object.defineProperty(obj,method,{configurable:true,get(){
        s='updated';
        return function(value) { return this === obj && value; };
    }});
    return obj.exec(s);
}
console.log(indirect({},'old'));
function fromGetter(obj,s) { return obj.exec(s); }
const getter={};
Object.defineProperty(getter,method,{get(){
    count++;
    return function(value) { return [this===getter,value,arguments.length]; };
}});
console.log(JSON.stringify(fromGetter(getter,'abc')),count);
for (const pattern of [/^[\x00\x01]{2,3}$/, /^(\d{4}):\d{3}$/, /^a{150}b$/, /[\x00-\x08\x80-\x9f]|[\ud800-\udbff](?![\udc00-\udfff])|x(?=y)/]) {
    for (const s of ["\0", "\x01", "\x01\0", "\0\0\0", "3", "1234:567", "a".repeat(150)+"b", "a".repeat(127), "y", "x", "xy", "😀", "\x80", "\ud800"]) {
        probe(pattern,s);
    }
}
