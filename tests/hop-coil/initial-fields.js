"use strict";
const events = [];
function observed(id) { events.push(id); return id; }
class Pair {
  a;
  b = false;
  a = 0;
  constructor(x, y) { this.b = y; this.a = x; }
}
Object.defineProperty(Pair.prototype, "a", {
  set(x) { events.push("inherited " + x); }
});
function show(p) {
  console.log(Object.keys(p).join(","), p.a, p.b, p instanceof Pair, events.join("/"));
}
show(new Pair(3, 4));
show(new Pair(5));
class Child extends Pair {}
console.log(new Child(1, 2) instanceof Child);
let C = Pair;
function build(a, b) { return new C(a, b); }
show(build(10, 20));
class Other { constructor(a, b) { this.a = b; this.b = a; } }
function replace() { C = Other; return observed(6); }
show(new C(replace(), observed(7), observed(8)));
show(build(10, 20));
C = new Proxy(Pair, {construct(target, args) { events.push("trap"); return new target(...args); }});
show(build(21, 22));
function factory(x) {
  class Item {
    a = true;
    constructor(v) { this.b = v; }
  }
  const item = new Item(x);
  return [item, Item];
}
const [x, A] = factory(11);
const [y, B] = factory(22);
console.log(x.b, y.b, x instanceof A, x instanceof B, y instanceof B);
class Mixed {
  a;
  constructor(a, b) { this.a = a; this.b = b; }
}
show(new Mixed(1, 2));
Object.defineProperty(Mixed.prototype, "b", {
  set(v) { events.push("setter " + v); this.a = 4; }
});
show(new Mixed(1, 3));
class Effects {
  a = observed(31);
  a = observed(32);
}
show(new Effects());
class Group {
  parent = void 0;
  members = [];
  constructor(name) { this.name = name; }
}
const g = new Group("first");
const h = new Group("second");
g.members.push(h);
console.log(g.members[0] === h, h.members.length, g.parent, h.name);
class Parent {
  value;
  constructor(x) { this.value = x; this.list = [x, x]; }
}
const p = new Parent(g);
console.log(p.value === p.list[0], p.list !== new Parent(h).list);
class Callback {
  owner = void 0;
  label;
  constructor(label, invoke) { this.label = label; invoke(this); }
}
const cb = new Callback(12, item => { events.push(item.label); item.label++; });
console.log(cb.label, events.join());
class Effectful {
  a = void observed(51);
  b = void observed(52);
}
console.log(new Effectful().b, events.join());
