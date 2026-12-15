'use strict';
const check = v => console.log(Object.hasOwn(v, '__proto__'),
  Object.getPrototypeOf(v) === Object.prototype, Object.getPrototypeOf(v)?.name);
for (const value of [null, undefined, false, 33, 'proto', Symbol(), 2n, {name: 'object'}])
  check({ __proto__: value });
check({ __proto__: function() {} });
check({ '__proto__': class {} });
check({ ['__proto__']: function() {} });
const __proto__ = 55;
check({ __proto__ });
let count = 0;
check({ __proto__: ++count });
console.log(count);
function* obj() { return {__proto__: yield 3, x: yield 4}; }
const g = obj();
console.log(g.next().value, g.next(7).value);
check(g.next(9).value);
try { Object.setPrototypeOf({}, 55); } catch (err) { console.log(err.name); }
