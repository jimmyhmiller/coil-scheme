// A method's home object supplies the base, and its this supplies the
// receiver. Cached data reads may only skip the descriptor lookup.
class Base { read() { return "base " + this.id; } }
class Child extends Base {
  invoke() { return super.read(); }
  value() { return super.x; }
  increase() { return ++super.x; }
  static value() { return super.x; }
}
const obj = new Child();
obj.id = "c";
const base = Base.prototype, home = Child.prototype;
base.x = 1;
for (let i = 0; i < 8; ++i) console.log(obj.invoke(), obj.value());
base.x = 7;
base.read = function () { return this.id + " changed"; };
console.log(obj.invoke(), obj.value(), obj.increase(), obj.x, base.x);
Object.defineProperty(base, "x", {
  get() { return this.id; },
  configurable: true,
});
console.log(obj.value(), obj.value.call({id:"other"}));
Object.defineProperty(base, "x", { value: 13, configurable: true });
console.log(obj.value());
for (let i = 0; i < 9; i++) {
  const p = {};
  p["k" + i] = i * 3;
  p.x = i;
  Object.setPrototypeOf(home, p);
  console.log(obj.value(), obj.value());
}
const proxy = new Proxy({x: 73}, {
  get(t, k, r) { return [r.id, k, t[k]].join("."); }
});
Object.setPrototypeOf(home, proxy);
console.log(obj.value());
Object.setPrototypeOf(home, null);
try { obj.value(); } catch (e) { console.log(e.name); }
Object.setPrototypeOf(home, base);
delete base.x;
console.log(obj.value());
Object.defineProperty(Base, "x", { get() { return this.name; } });
console.log(Child.value());
const literal = { __proto__: { x:21 }, value(){ return super.x; } };
console.log(literal.value(), literal.value.call(null));
