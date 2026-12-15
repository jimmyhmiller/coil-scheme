// ECMAScript 10.2.4, AddRestrictedFunctionProperties. Node 24 shares
// the intrinsic, while Node 26.5 installs separately named accessors.
"use strict";
const callee = Object.getOwnPropertyDescriptor((function () { return arguments; })(), "callee");
if (callee.get !== callee.set || !Object.isFrozen(callee.get)) throw Error("callee");
for (const key of ["caller", "arguments"]) {
  const desc = Object.getOwnPropertyDescriptor(Function.prototype, key);
  if (callee.get !== desc.get || callee.get !== desc.set) throw Error("wrong thrower for " + key);
  if (desc.enumerable || !desc.configurable) throw Error("bad flags");
}
console.log("pass");
