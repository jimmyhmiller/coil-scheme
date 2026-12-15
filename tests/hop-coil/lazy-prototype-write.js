'use strict';
class Base {}
function wrap(fn) {
  function wrapper(...args) { return Reflect.construct(fn, args); }
  Object.setPrototypeOf(wrapper, fn);
  wrapper.prototype = fn.prototype;
  return wrapper;
}
const Wrapped = wrap(Base);
console.log(Wrapped.prototype === Base.prototype, new Wrapped() instanceof Base);
const d = Object.getOwnPropertyDescriptor(Wrapped, 'prototype');
console.log(d.enumerable, d.configurable, d.writable);
function own() {}
const child = Object.create(own);
const initial = child.prototype;
console.log(initial === own.prototype, initial.constructor === own);
function shadow() {}
let calls = 0;
Object.setPrototypeOf(shadow, { set prototype(value) { calls++; } });
shadow.prototype = {};
console.log(calls, Object.hasOwn(shadow, 'prototype'));
