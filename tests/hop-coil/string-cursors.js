"use strict";
// Snapshot reads, nested scans, and two different forms of increment.
function measure(text,counts) {
    let i=0;
    const n=text.length;
    while(i<n) {
        const c=text.charCodeAt(i);
        if(c===32||c===10) {
            const start=i;
            while(i<n&&text.charCodeAt(i)<=32) i++;
            counts.width+=i-start;
            counts.runs++;
        } else {
            if(c>127) counts.wide++;
            i+=1;
        }
    }
    return [i,counts.runs,counts.width,counts.wide].join();
}
function select(text,out) {
    for(let i=0;i<text.length;i++) {
        if(text.charCodeAt(i)===65) out.push(i+1);
    }
}
function runs(text) {
    let i=0,count=0;
    const n=text.length;
    while(i<n) {
        const c=text.charCodeAt(i);
        while(i<n&&text.charCodeAt(i)===c) i++;
        count++;
    }
    return count;
}
function lookahead(text,out,state) {
    let i=0;
    while(i<text.length) {
        if(text.charCodeAt(i+1)!==65) out.push(i);
        state.n++;
        i++;
    }
}
function aliased(text,a,b) {
    let i=0;
    while(i<text.length) {
        if(text.charCodeAt(i)===66) a.n++;
        b.n+=a.n;
        i++;
    }
}
const state=()=>({runs:0,width:0,wide:0});
for(const s of ["","A  A"," \né 🌌\n","\ud800\u0000\udc00","hello\n  world".slice(1,10)]) {
    console.log(runs(s));
    console.log(measure(s,state()));
    const out=[-1];
    select(s,out);
    console.log(out.join());
}
// The last lookahead is NaN. Replaying a partially committed loop would
// duplicate both the numeric updates and the appended elements.
const out=[-1],count={n:0};
lookahead("ABBA".repeat(130),out,count);
console.log(count.n,out.length,out[1],out[140],out.at(-1));
select("AA".repeat(2500),out);
console.log(out.length,out.at(-2));
const same={n:2};
aliased("BABA",same,same);
console.log(same.n);
const large={n:2**48-1};
lookahead("AAAA",[],large);
console.log(large.n);
const logs=[];
let a=0;
const record={get runs(){logs.push("r");return a;},set runs(value){logs.push("w");a=value;},width:1,wide:2};
console.log(measure("a b c",record),logs.join());
try {measure(" ",Object.freeze(state()));} catch(e){console.log(e.name);}
const original=String.prototype.charCodeAt;
try {
    Object.defineProperty(String.prototype,"charCodeAt",{configurable:true,get(){
        logs.push("get");
        return function(i){logs.push(i);return 65;};
    }});
    const target={push(i){logs.push("push"+i);}};
    select("xx",target);
    console.log(measure("not spaces",state()),logs.join());
} finally {
    Object.defineProperty(String.prototype,"charCodeAt",{configurable:true,writable:true,value:original});
}
const replacement=[];
replacement.push=v=>logs.push(2*v);
select("ABA",replacement);
console.log(replacement.length,logs.slice(-2).join());
