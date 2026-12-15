"use strict";
function attempt(f) {
  try { f(); return "ok"; }
  catch(e) { return e.name; }
}
function describe(x) {
  console.log(Object.isExtensible(x),Object.isSealed(x),Object.isFrozen(x),JSON.stringify(x));
}
function mutate(x,n) { x.a=n; }
function add(x,n) { x.b=n; }
function assign(x,name,n) { x[name]=n; }
function remove(x) { delete x.a; }
function check(x,action) {
  describe(x);
  action(x);
  describe(x);
  console.log(attempt(()=>mutate(x,8)),attempt(()=>add(x,9)),attempt(()=>assign(x,"a",21)),
              attempt(()=>assign(x,"z",51)),attempt(()=>remove(x)));
  describe(x);
}
for(let i=0;i<3;i++) {
  let x={a:1};
  mutate(x,0); add(x,1); assign(x,"z",8); remove(x);
}
check({a:1},Object.preventExtensions);
check({a:1},Object.seal);
check({a:1},Object.freeze);
const x=Object.seal({a:1});
Object.defineProperty(x,"a",{writable:false});
describe(x);
const p=Object.getPrototypeOf(x);
console.log(attempt(()=>Object.setPrototypeOf(x,p)),attempt(()=>Object.setPrototypeOf(x,{})));
const y=Object.preventExtensions({});
describe(y);
let log=[];
const z=Object.freeze({set a(n){log.push(n);},get a(){return log.length;}});
mutate(z,8);
describe(z);
console.log(JSON.stringify(log));
const old=Object.isFrozen;
Object.isFrozen=function(v){return v.a;};
const current=Object.isFrozen({a:52});
Object.isFrozen=old;
console.log(current);
