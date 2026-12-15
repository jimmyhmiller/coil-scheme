"use strict";
class Fn extends Function {}
class Derived extends Fn {}
const Generator = Object.getPrototypeOf(function* () {}).constructor;
class G extends Generator {}
const Async = Object.getPrototypeOf(async () => {}).constructor;
class A extends Async {}
const AsyncGenerator = Object.getPrototypeOf(async function* () {}).constructor;
class AG extends AsyncGenerator {}
const f = new Derived("a", "b", "return a * b");
const g = new G("value", "yield value + 1");
const a = new A("input", "return input + 2");
const ag = new AG("input", "yield input + 3");
console.log(f.name, f.length, f(3, 4), f instanceof Function, f instanceof Fn, f instanceof Derived);
console.log(g.name, g.length, g(4).next().value, g instanceof G, g instanceof Generator);
console.log(a instanceof A, ag instanceof AG);
a(8).then(value => console.log(value));
ag(8).next().then(item => console.log(item.value));
class Empty extends Function { constructor() { super(); } }
console.log(new Empty()(), new Empty() === new Empty());
try { new Fn("x-", "return 3"); } catch(e) { console.log(e.name); }
