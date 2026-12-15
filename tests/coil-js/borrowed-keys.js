"use strict";
function inspect(a,b,k) {
  var names;
  names = Object.keys(a);
  const length = names.length;
  let trace = [];
  for (let i = 0; i < length; ++i) {
    let name = names[i];
    trace.push(name, Object.prototype.hasOwnProperty.call(b, name),
               Object.hasOwn(a, name), a[name], b[name]);
  }
  const first = names[k];
  return [trace.join('|'), first, names.length, names[0], Object.keys(b).length];
}
let a = {x:1,y:3}, b = {x:2,y:4};
console.log(inspect(a,b,0).join('/'));
Object.defineProperty(Array.prototype, "other", {configurable: true, get() {
  this[0] = "first";
  this.push("tail");
  return this[1];
}});
console.log(inspect(a,b,"other").join('/'));
delete Array.prototype.other;
console.log(inspect(a,b,"0").join('/'));
const side = [];
const obj = {get x() { delete this.y; this.z = 4; return 3; },y:1};
const proxy = new Proxy(b, {
  ownKeys(t) { side.push('keys'); return Reflect.ownKeys(t); },
  getOwnPropertyDescriptor(t,k) { side.push(k); return Object.getOwnPropertyDescriptor(t,k); }
});
console.log(inspect(obj,proxy,0).join('/'), side.join());
function override(o) {
  const names = o.keys('test');
  return [names[1], names.length, o.keys(2).length];
}
console.log(override({keys(t) { return {1:t,length:9}; }}).join());
function own(o,k) { return o.hasOwnProperty(k); }
function call(f,o,k) { return f.call(o,k); }
console.log(own(a, "x"), own({ hasOwnProperty(k) { return k; } }, "x"));
console.log(call(Object.prototype.hasOwnProperty,b,"z"), call((k) => k, b, "z"));
const key = {[Symbol.toPrimitive]() { side.push("convert"); return 0; }};
try { Object.hasOwn(null, key); } catch(e) { console.log(e.name, side.join()); }
try { Object.prototype.hasOwnProperty.call(null, key); } catch(e) { console.log(e.name, side.join()); }
function factory(x) {
  var list;
  list = Object.keys(x);
  return () => list;
}
const f = factory(b);
f().length = 0;
console.log(f() === f(), f().length, Object.keys(b).length);
function mutate(x) {
  const list = Object.keys(x);
  list[0] = 'oops';
  list.extra = 'changed';
  delete list[1];
  return [list, list.extra];
}
console.log(JSON.stringify(mutate(a)), Object.keys(a).join());
function escaped(x) {
  let keys;
  return keys = Object.keys(x);
}
console.log(Array.isArray(escaped(a)), JSON.stringify(escaped(a)));
