// Element lookups must observe changes from the preceding callback.
const input = [2, , 4, 8];
const closures = input.map((value, i, a, missing) => {
  if (i === 0) {
    a[1] = 3;
    delete a[2];
    a.push(16);
  }
  return () => [value, i, a.length, typeof missing].join(':');
});
console.log(closures.length, 2 in closures, closures.map(f => f()).join('/'));
console.log(input.reduce((sum, x, i, a) => sum + x * i + a.length, 0));
console.log(input.filter(function (x, i) { return x >= this.min && i < 4; }, {min:3}).join());
let seen = [];
input.forEach((x,i,a) => {
  if (!i) {
    a.length = 2;
    Object.setPrototypeOf(a, Object.assign(Object.create(Array.prototype), {3: 12}));
  }
  seen.push(i, x);
});
console.log(seen.join());
const holes = [,1,,];
console.log(holes.some(n => n === undefined), holes.every(n => n !== undefined));
console.log(holes.findIndex(x => x === undefined), holes.find((_, i) => seen.push(i) && i === 1), seen.join());
const object = [7,8];
console.log(object.map(function(a) { return arguments.length + a + arguments[1]; }).join());
console.log(object.map(function (v) { 'use strict'; return this + v; }, 'item').join());
console.log(object.map(function recur(v) { return v ? 1 + recur(v - 1) : 0; }).join());
console.log(object.map(x => x + 10).filter(x => x > 17).reduce((a, b) => a * b, 2));
try {
  object.forEach(n => { if (n > 7) throw n; });
} catch (e) { console.log('caught', e); }
const events = [];
const receiver = {
  get map() {
    events.push('read');
    return function(cb, t) { events.push(arguments.length, this === receiver); return cb.call(t, 2, 4, this); };
  }
};
function side() { events.push('arg'); return -1; }
console.log(receiver.map((x, i, a) => x + i + (a === receiver), side()), events.join());
class Sub extends Array {
  static get [Symbol.species]() { events.push('species'); return Array; }
}
const sub = new Sub(1, 2, 3);
console.log(sub.map(n => n * 2).join(), sub.filter(n => n > 1).join(), events.join());
Object.defineProperty(object, 'constructor', {get() {
  events.push('ctor');
  object[0] = 42;
  return undefined;
}});
console.log(object.map(v => v + 1).join(), events.join());
const more = [9,8,7];
console.log(more.map(x => { if (x === 9) Object.defineProperty(more, 1, {get: () => 42}); return x; }).join());
const list = [1,2,3];
const mapped = list.map((n, i) => {
  if (i === 0) Object.defineProperty(Array.prototype, 1, {set() { throw Error('inherited setter'); }, configurable:true});
  return n * 2;
});
delete Array.prototype[1];
console.log(mapped.join());
