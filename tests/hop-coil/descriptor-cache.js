"use strict";
const token = Symbol("x");
function inspect(x) {
  const keys = Reflect.ownKeys(x);
  const entries = [];
  for (const k of keys) {
    const a = Object.getOwnPropertyDescriptor(x, k);
    const b = Reflect.getOwnPropertyDescriptor(x, k);
    entries.push([String(k), Object.keys(a).join("."), a.value, a.writable, b.enumerable,
      b.configurable, typeof a.get, a !== b].join("/"));
    a.value = null;
  }
  keys.pop();
  return entries.join("|");
}
const o = {field:3, other:1, [token]:5, 11:6, 2:7, "":42};
for (let i=0; i<2; ++i) console.log(inspect(o));
Object.defineProperty(o, "field", {writable:false, enumerable:false});
for (let i=0; i<2; ++i) {
  console.log(inspect(o));
  try { o[Reflect.ownKeys(o)[2]] = 45; } catch(e) { console.log(e.name); }
}
Object.defineProperty(o, "other", {get(){throw new Error("do not invoke");}});
for (let i=0; i<2; ++i) console.log(inspect(o));
Object.freeze(o);
console.log(inspect(o));
const log = [];
const p = new Proxy(o,{
  ownKeys(obj){log.push("keys");return Reflect.ownKeys(obj);},
  getOwnPropertyDescriptor(obj,k){log.push(String(k));return Reflect.getOwnPropertyDescriptor(obj,k);}
});
console.log(inspect(p),log.join());
const descriptor = Object.getOwnPropertyDescriptor;
Object.getOwnPropertyDescriptor = (obj,k) => ({value:32});
console.log(inspect({field:1}));
Object.getOwnPropertyDescriptor = descriptor;
console.log(inspect({field:9}));
