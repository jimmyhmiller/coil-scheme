"use strict";
const registry=new FinalizationRegistry(()=>{throw new Error("live target collected");});
const retained=[{},Symbol("local"),function f(){}], token=Symbol("token");
const weak=retained.map(x=>new WeakRef(x));
for(const key of retained) registry.register(key,{x:1},token);
console.log(registry.unregister(token),registry.unregister(token));
for(const bad of [Symbol.for("shared"),null,42,undefined,"x"]) {
    for(const op of [()=>registry.register(bad,1),()=>registry.unregister(bad),
        ()=>new WeakRef(bad),()=>registry.register(retained[0],retained[0])]) {
        try { op(); } catch(e) { console.log(e.name); }
    }
}
registry.register(retained[1],1,retained[0]);
registry.register(retained[2],2,retained[0]);
Promise.resolve().then(()=>{
    console.log(weak.every((ref,i)=>ref.deref()===retained[i]));
    console.log(registry.unregister(retained[0]),registry.unregister(retained[0]));
});
