"use strict";
const args = (function () { return arguments; })();
const callee = Object.getOwnPropertyDescriptor(args, "callee");
const caller = Object.getOwnPropertyDescriptor(Function.prototype, "caller");
const restricted = callee.get;
console.log(restricted === callee.set, caller.configurable, caller.enumerable);
for (const fn of [caller.get, caller.set]) {
  try { fn(); } catch (e) { console.log(e.constructor === TypeError); }
}
console.log(Object.isFrozen(restricted), Object.isExtensible(restricted));
for (const name of ["name", "length"]) {
  const desc = Object.getOwnPropertyDescriptor(restricted, name);
  console.log(name, desc.value, desc.configurable, desc.writable, desc.enumerable);
}
try { restricted(); } catch (e) { console.log(e.constructor === TypeError); }
