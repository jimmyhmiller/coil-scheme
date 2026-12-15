"use strict";
const events=[];
const sym=Symbol('s');
const target={base:5,get next(){return this.base+2;},set next(v){this.base=v-2;},[sym]:19};
const handler={
    get(t,k,r) {events.push("get "+String(k),this===handler);return Reflect.get(t,k,r);},
    set(t,k,v,r) {events.push("set "+String(k),v);return Reflect.set(t,k,v,r);},
    has(t,k) {events.push("has "+String(k));return Reflect.has(t,k);},
    getOwnPropertyDescriptor(t,k) {events.push("desc "+String(k));return Reflect.getOwnPropertyDescriptor(t,k);},
    defineProperty(t,k,d) {events.push("def "+String(k),Object.keys(d).join());return Reflect.defineProperty(t,k,d);},
    deleteProperty(t,k) {events.push("del "+String(k));return Reflect.deleteProperty(t,k);}
};
const p=new Proxy(target,handler);
console.log(p.next++,p.next,p[sym],sym in p);
p.flag=true;
console.log(Object.keys(p).join(),delete p.flag,events.join('|'));
events.length=0;
const child=Object.create(p);
child.next=20;
console.log(child.next,child.base,p.base,events.join('|'));
function train(o,v) {
    o.added=v;
    return String(o.added)+" "+String(o.missing);
}
for(let i=0;i<12;i++) train({},i);
const trap=new Proxy({},{
    set(t,k,v,r) {events.push(k,v);return true;},
    get(t,k,r) {events.push(k);return 'trapped';}
});
events.length=0;
console.log(train(Object.create(trap),10),train(trap,11),events.join());
const ordered=new Proxy({a:1,b:2,3:3,7:4,[sym]:8},{ownKeys(){return [sym,'7','a','3','b'];}});
console.log(Object.keys(ordered).join(),Object.getOwnPropertySymbols(ordered)[0]===sym,
            Reflect.ownKeys(ordered).map(String).join(),JSON.stringify(ordered));
function F(n){this.n=n;this.derived=new.target===F;}
const PF=new Proxy(F,{
    construct(t,args,ctor){return Reflect.construct(t,args,ctor);},
    apply(t,r,args){return r.n+args[0];}
});
const ins=new PF(9);
console.log(typeof PF,typeof p,PF.call({n:5},6),PF.bind({n:7},8)(),ins.n,ins.derived,ins instanceof PF,ins instanceof F);
const arr=new Proxy([1,,3],{});
arr[2]++;
console.log(Array.isArray(arr),[].concat(arr).join(),arr.map(x=>x+1).join(),JSON.stringify(arr),
            Object.prototype.toString.call(arr));
const r=Proxy.revocable(PF,{});
console.log(typeof r.proxy,r.proxy.call({n:4},11));
r.revoke();r.revoke();
console.log(typeof r.proxy);
function check(f) {
    try {console.log("value",f());} catch(e) {console.log(e.name);}
}
check(()=>r.proxy());
check(()=>new r.proxy());
check(()=>Array.isArray(r.proxy));
check(()=>Object.getPrototypeOf(r.proxy));
const locked=Object.freeze({n:-0});
check(()=>new Proxy(locked,{get(){return +0;}}).n);
check(()=>Reflect.set(new Proxy(locked,{set(){return true;}}),'n',1));
check(()=>Object.keys(new Proxy(locked,{ownKeys(){return [];}})));
check(()=>Reflect.defineProperty(new Proxy(locked,{defineProperty(){return true;}}),'m',{value:1}));
const layered=new Proxy(new Proxy({x:1},{}),{});
Object.freeze(layered);
console.log(Object.isFrozen(layered),Reflect.set(layered,'x',3),layered.x);
