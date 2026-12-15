"use strict";

function show(x) { console.log(JSON.stringify(x)); }
function check(f) {
    try { show(f()); } catch(e) { console.log(e.name); }
}
const trace=[];
const receiver={toString(){trace.push("coercion");return "abc";}};
for(const name of ["match","replace","search","split"]) {
    const pattern={};
    Object.defineProperty(pattern,Symbol[name],{get(){
        trace.push("lookup "+name);
        return function(s,value) {return [this===pattern,s===receiver,value,arguments.length];};
    }});
    show(String.prototype[name].call(receiver,pattern,"extra"));
}
show(trace);
check(()=>String.prototype.replace.call(null,"n","x"));
check(()=>"hi".includes(/hi/));
const lit=/a/;
lit[Symbol.match]=false;
show(["/a/".startsWith(lit),"/a/".endsWith(lit),"/a/".includes(lit)]);

function search(x) { return "xabxx".search(x); }
function replace(x,v) { return "xabxx".replace(x,v); }
function match(x) { return "xabxx".match(x); }
function split(x) { return "xabxx".split(x); }
const re=/x/g;
for(let i=0;i<2;i++) show([search(re),replace(re,""),match(re),split(re)]);
const oldSearch=RegExp.prototype[Symbol.search];
RegExp.prototype[Symbol.search]=function(s){return "custom "+s;};
show(search(re));
RegExp.prototype[Symbol.search]=oldSearch;
const oldReplace=RegExp.prototype[Symbol.replace];
RegExp.prototype[Symbol.replace]=function(s,v){return s+v;};
show(replace(re,"!"));
RegExp.prototype[Symbol.replace]=oldReplace;
show([search(re),replace(re,"!")]);
re.lastIndex=-0;
re.exec=function(s) { trace.push("zero "+(1/this.lastIndex)); this.lastIndex=6;return {index:"found"}; };
show([search(re),trace,1/re.lastIndex===-Infinity]);
delete re.exec;
re.lastIndex=3;
show([search(re),re.lastIndex,replace(re,"X"),re.lastIndex]);
const custom=/ab/;
custom.exec=function(s) {
    return {0:"abc",1:"B",2:undefined,index:1,length:3,groups:{get id(){trace.push("id");return "named";}}};
};
show(match(custom));
show(replace(custom,"$1/$2:$<id>,$$,$&,$`,$'"));
show(replace(custom,(a,b,c,i,s,groups)=>[a,b,c,i,s,groups.id].join("_")));
show(trace);
let calls=0;
const globalRx=/x/g;
globalRx.exec=function(s) {
    trace.push("exec "+this.lastIndex);
    if(++calls%3===0) return null;
    return {0:"",length:1,index:this.lastIndex};
};
show(match(globalRx));
show(replace(globalRx,(m,i)=>{trace.push("cb "+i);return ":";}));
show(trace);
show(replace(/(x)(z)?/g,(value,m,z,i,s)=>{ /x/.exec("new"); return [value,m,z,i,s].join(""); }));
const invalid=/./;
invalid.exec=()=>1;
for(const fn of [match,search,replace]) check(()=>fn(invalid));
const frozen=Object.freeze(/x/g);
for(const fn of [match,search,replace,split]) check(()=>fn(frozen));
const frozenPlain=Object.freeze(/x/);
for(const fn of [match,search,replace,split]) check(()=>fn(frozenPlain));
const sticky=/x/y;
sticky.lastIndex=3;
show([replace(sticky,"a"),sticky.lastIndex,replace(sticky,"x"),sticky.lastIndex,replace(sticky,""),sticky.lastIndex]);
show("a\ud83d\ude00b".replace(/(?:)/gu,"$&-"));
show("aba".replaceAll("","$&!"));
check(()=>"aba".replaceAll(/a/,"x"));
const sep=/a/;
sep.constructor={};
sep.constructor[Symbol.species]=function(p,flags) {
    trace.push("clone "+(p===sep)+" "+flags);
    const out=/x/y;
    const run=out.exec;
    out.exec=function(s){trace.push("split "+this.lastIndex);return run.call(this,s);};
    return out;
};
show(split(sep));
show(trace);
const saved=Object.getOwnPropertyDescriptor(RegExp.prototype,"global");
Object.defineProperty(RegExp.prototype,"global",{get(){trace.push("global");return false;}});
show([match(/x/g),replace(/x/g,"*"),trace]);
Object.defineProperty(RegExp.prototype,"global",saved);
show([match(/x/g),replace(/x/g,"*")]);
String.prototype[Symbol.replace]=function(s,v){return "overridden "+s+" "+this+" "+v;};
show(replace("x","?"));
show(replace(new String("x"),"?"));
delete String.prototype[Symbol.replace];
show(replace("x","?"));
