"use strict";
function attempt(f) {
    try { f(); return "ok"; }
    catch(e) { return e.name; }
}
const target={}, state=[];
function read(){ state.push("read"); return 1; }
function write(n){ state.push(n); }
Object.defineProperty(target,"n",{get:read,set:write,configurable:true,enumerable:true});
Object.defineProperty(target,"n",{enumerable:false});
target.n=10;
Object.defineProperty(target,"n",{get:function(){return 4;}});
target.n=11;
console.log(target.n,JSON.stringify(state));
Object.defineProperty(target,"n",{writable:true});
console.log(target.n,JSON.stringify(state),Object.keys(target).length);
target.n=7;
Object.defineProperty(target,"n",{get:read,set:write,configurable:false});
console.log(attempt(()=>Object.defineProperty(target,"n",{get:read})),
            attempt(()=>Object.defineProperty(target,"n",{set:undefined})),
            attempt(()=>Object.defineProperty(target,"n",{value:4})));
Object.defineProperty(target,"fixed",{value:-0});
Object.defineProperty(target,"nan",{value:NaN});
console.log(attempt(()=>Object.defineProperty(target,"fixed",{value:0})),
            attempt(()=>Object.defineProperty(target,"fixed",{writable:true})),
            attempt(()=>Object.defineProperty(target,"nan",{value:NaN})));
const before={};
console.log(attempt(()=>Object.defineProperties(before,{a:{value:2},b:{get:55}})),
            Object.getOwnPropertyNames(before).length);
const desc={
    get enumerable() { state.push("e"); return true; },
    get configurable() { state.push("c"); return true; },
    get value() { state.push("v"); Object.defineProperty(before,"a",{value:9}); return 4; },
    get writable() { state.push("w"); return true; }
};
console.log(attempt(()=>Object.defineProperty(before,"a",desc)),before.a,JSON.stringify(state));
let coerced=0;
const key={toString:function(){coerced++;return "fixed";}};
console.log(Object.getOwnPropertyDescriptor(target,key).configurable,coerced);
const sealed=Object.freeze({x:42});
console.log(attempt(()=>Object.defineProperty(sealed,"x",{value:42})),
            attempt(()=>Object.defineProperty(sealed,"x",{value:41})));
