"use strict";
function lengths(re,text) {
    const m=re.exec(text);
    if(m===null) return -1;
    let n=m[0].length;
    if(m[1]!==undefined) n+=m[1].length;
    return n+m.length;
}
function first(re,text) {
    const m=re.exec(text);
    if(m===null) return -1;
    return m[1].length;
}
function escaped(re,text) {
    const m=re.exec(text);
    return m===null?"":m[0].length+":"+m[1];
}
const rx=/a(b+)?/g;
for(let i=0;i<4;i++) console.log(lengths(rx,"a abbb"),rx.lastIndex);
console.log(lengths(/(😀)/u,"x😀y"),lengths(/a/,"a"));
console.log(escaped(/(hi)/,"hi!"));
try {first(/a(b)?/,"a");} catch(e) { console.log(e.name); }
try {first(/a/,"a");} catch(e) { console.log(e.name); }
let hits=0;
Object.defineProperty(Array.prototype,1,{get(){
    hits++;
    return this.input+this[0];
},configurable:true});
const observed=lengths(/abc/,"_abc");
delete Array.prototype[1];
console.log(observed,hits);
const log=[];
const custom=Object.defineProperty({},"exec",{get() {
    log.push("exec");
    return function(s) {
        log.push(s);
        return {get 0(){log.push(0);return s;},get 1(){log.push(1);return s;},length:2};
    };
}});
console.log(lengths(custom,"custom"),log.join());
const ordinary=RegExp.prototype.exec;
Object.defineProperty(RegExp.prototype,"exec",{value:function(s) {return ["fixed",s];}});
const v=lengths(/(no)/,"hello");
Object.defineProperty(RegExp.prototype,"exec",{value:ordinary});
console.log(v);
const sticky=/z(x)/y;
Object.defineProperty(sticky,"lastIndex",{writable:false});
try { lengths(sticky,"zx"); } catch(e) { console.log(e.name); }

// A selected capture may outlive the local match. Mixing string, count,
// and undefined checks must still expose real JS values to the caller.
function select(re, source) {
    const m = re.exec(source);
    return m === null ? null : [m.length, m[2], m[0].length, m[1] === undefined, m[1]];
}
console.log(JSON.stringify(select(/(a)?(\ud83d\udc9a)/d, "x💚")));
console.log(JSON.stringify(select(/(?<word>a+)(b)?/g, "xaaab")));
console.log(JSON.stringify(select(/(z)(z)/, "no")));
const recorded = [];
function selectWithArgument(re, inputs) {
    const m = re.exec(inputs[0]);
    return m === null ? null : m[1];
}
const picked = /(x+)/g;
const inputs = {get 0() {
    recorded.push("input");
    Object.defineProperty(picked, "exec", {configurable: true,
        value(arg) { recorded.push("custom"); return [arg, "changed"]; } });
    return "xxx";
}};
console.log(selectWithArgument(picked, inputs), picked.lastIndex, selectWithArgument(picked, inputs), recorded.join());
Object.defineProperty(Array.prototype, 1, {
    configurable: true,
    get() { hits++; return this.input; }
});
const inherited = selectWithArgument(/a/, ["a!"]);
delete Array.prototype[1];
console.log(inherited, hits);
