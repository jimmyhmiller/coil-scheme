"use strict";
const id=Symbol("id");
const log=[];
function copy(to,from) {
    try { console.log(Object.assign(to,from)===to); } catch(e) { log.push(e.name); }
    console.log(to.a,to.b,to[id],JSON.stringify(log));
}
const object=()=>({a:1,b:2,[id]:3});
const a=object();
copy(a,{b:4,a:5,[id]:6});
copy(a,a);
copy(Object.seal(object()),{[id]:8,b:7});
copy(Object.freeze(object()),{a:3});
copy(Object.defineProperty(object(),"b",{writable:false}),{a:7,b:8});
copy(Object.defineProperty(object(),"b",{set(value){log.push(value,this.a);}}),{a:6,b:9});
copy(object(),{a:8,get b(){log.push("get");delete this[id];return 9;},[id]:10});
copy(object(),Object.defineProperty({a:6},"b",{get(){throw Error("hidden");}}));
const proto={set b(v) {log.push("inherited",this.a,v);}};
copy(Object.assign(Object.create(proto),{a:0}),{a:8,b:4});
copy(new Proxy(object(),{set(t,k,v){log.push("write",String(k));t[k]=v;return true;}}),{a:3,b:7});
copy(object(),new Proxy({b:1,a:2},{get(t,k){log.push("read",String(k));return t[k];}}));
const words={};
for(let i=0;i<32;i++) words["x"+i]=i;
const target=Object.assign({a:1},words);
Object.assign(target,{x22:{v:42},x9:123});
Object.assign(target,words,{x30:{v:19}});
console.log(target.x22,target.x9,target.x30.v,Object.keys(target).length);
