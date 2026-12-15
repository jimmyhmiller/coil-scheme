"use strict";

function collect(input,visit) {
    const entries=[];
    for(const key in input) {
        if(!Object.prototype.hasOwnProperty.call(input,key)) continue;
        const value=input[key];
        if(visit) visit(input,key);
        entries.push(()=>key+":"+value);
    }
    return entries.map(fn=>fn()).join();
}

const symbol=Symbol("symbol");
const initial=()=>({a:1,b:2,c:3,[symbol]:4});
for(let i=0;i<3;i++) {
    console.log(collect(initial()));
    console.log(collect(initial(),(o,k)=>{
        if(k==="a") {delete o.b; o.d=4; o.c=-1;}
    }));
    console.log(collect(initial(),(o,k)=>{
        if(k==="a") Object.defineProperty(o,"b",{get(){return 22;}});
    }));
}
const parent={a:91,b:92,z:93};
const child=Object.assign(Object.create(parent),{x:2,10:3,1:4,a:5,[symbol]:6});
Object.defineProperty(child,"b",{value:-2});
function keys(input) {
    let text="";
    for(const k in input) text+=k+";";
    return text;
}
for(const input of [child, Object.create(child), null, undefined, "😀b", [1,,3],
                      new Uint8Array([2,3]),Object.assign(Object.create(null),initial())]) {
    console.log(keys(input),collect(input));
}

const events=[];
const proxy=new Proxy(initial(),{
    ownKeys(){events.push("ownKeys");return ["a",symbol,"b","c"];},
    has(t,k){events.push("has "+k);return Reflect.has(t,k);},
    getOwnPropertyDescriptor(t,k){
        events.push("desc "+k);
        return Reflect.getOwnPropertyDescriptor(t,k);
    }
});
for(const name in proxy) {
    events.push("body "+name);
    if(name==="b") break;
}
console.log(events.join());

function first(obj) {
    for(const key in obj) return key;
}
events.length=0;
console.log(first(proxy),events.join());

function nested(objects) {
    let result="";
    outer: for(const o of objects) {
        for(const k in o) {
            if(k==="b") continue outer;
            for(const s in o[k]) {
                if(s==="stop") break outer;
                result+=k+s;
            }
        }
    }
    return result;
}
console.log(nested([{a:{x:1},b:{y:2}},{z:{x:1,stop:true}}]));

function* names(object) {
    for(const key in object) yield key;
}
const target=initial();
const it=names(target);
console.log(it.next().value);
delete target.b;
console.log(it.next().value,it.next().done);

Object.defineProperty(Object.prototype,"extra",{configurable:true,enumerable:true,value:1});
const extra=keys(initial());
delete Object.prototype.extra;
console.log(extra,keys(initial()));
console.log([...names(child)].join(),[...names(null)].length);
events.length=0;
const paused=names(proxy);
console.log(paused.next().value,events.join());
paused.return();
console.log(events.join());

async function gather(obj,mutate) {
    const keys=[];
    for(const key in obj) {
        await 0;
        if(mutate&&key==="a") delete obj.b;
        if(key==="x") continue;
        keys.push(()=>key);
    }
    return keys.map(f=>f()).join();
}
gather(initial(),true).then(console.log);
gather(child).then(console.log);
