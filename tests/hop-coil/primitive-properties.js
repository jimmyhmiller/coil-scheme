"use strict";
const sym=Symbol("prop");
for(const p of [sym,19n,12,false,"str"]) {
    for(const k of ["x",3]) {
        try { p[k]=11; } catch(e) { console.log(typeof p,e.name,p[k]); }
    }
    const proto=Object.getPrototypeOf(p);
    Object.defineProperty(proto,"test",{configurable:true,set(v){console.log(this===p,typeof this,v);}});
    p.test=55;
    p["te"+"st"]=31;
    delete proto.test;
}
const log=[];
const key={toString(){log.push("key");return "a";}};
try{Object.hasOwn(null,key);}catch(e){console.log(log.length,e.name);}
console.log(Object.hasOwn({a:1},key),Object.hasOwn("ok",1),log.length);
function props(){
    console.log(Object.getPrototypeOf(arguments)===Object.prototype,
        Object.hasOwn(arguments,Symbol.iterator),[...arguments].join());
}
props(1,2,3);
