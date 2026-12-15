// Look up the original method once, before evaluating these arguments.
const a = [1];
function change() {
  a.push = function (x) { return x * -1; };
  return 9;
}
console.log(a.push(change()), a.push(8), a.join());
const log = [];
const obj = {
  get charAt() {
    log.push("get");
    return function (i) { log.push(this === obj); return i; };
  },
  set() { return arguments.length; },
  imul(n, m) { return n + m; },
  test() { return this === obj; },
};
console.log(obj.charAt(log.push("arg")), log.join(), obj.set(1, 2), obj.imul(4, 5), obj.test("text"));
console.log("str".charCodeAt(2), "xyz".substring(1), "xyz".slice(), [1, 2].slice(1).join());
const m = new Map([[4, 50]]);
console.log(m.get(4), m.set("hello", true) === m, m.has("hello"), m.get("hello"));
const set = new Set();
console.log(set.add(34) === set, set.has(34), set.has("34"));
console.log(Object.getOwnPropertyDescriptor({x: 3}, "x").value);
const oldSqrt = Math.sqrt;
Math.sqrt = (n) => n + 1;
console.log(Math.sqrt(8));
Math.sqrt = oldSqrt;

// Constructor arguments precede Get(target, "prototype").
function Record(x) { this.x = x; }
const p = { key: "new" };
function choose() { Record.prototype = p; return 7; }
const record = new Record(choose());
console.log(record.key, record.x, record instanceof Record);
function Redirected() { return record; }
console.log(new Redirected() === record);
function Primitive() { this.x = 3; return 8; }
console.log(new Primitive().x);
class Base {
  value = 12;
  constructor(x) { this.arg = x; }
  method() { return this.value * this.arg; }
}
class Derived extends Base {}
class Target {
  constructor() { this.check = () => new.target; }
}
class Other extends Target {}
console.log(new Base(3).method(), new Derived(4).method(), new Other().check() === Other);
console.log(Reflect.construct(Base, [9], Record).key);
const bound = Base.bind(null, 7);
console.log(new bound().method(), new Base(1) instanceof bound);
const proxy = new Proxy(Base, {
  construct(target, args) { return {x: args[0] + 1}; }
});
console.log(new proxy(7).x, new Base(9) instanceof proxy);
const custom = { [Symbol.hasInstance](v) { return v === 32; } };
console.log(32 instanceof custom, 1 instanceof custom);
Object.defineProperty(Base, Symbol.hasInstance, {value: () => false});
console.log(new Base(2) instanceof Base);
try { new (() => 1)(); } catch (e) { console.log(e.name); }
try { Base(); } catch (e) { console.log(e.name); }
for (const v of [null, undefined, {}, true, 0, 1n, "hello", () => 9, Symbol("sym"), proxy]) {
  console.log(typeof v, typeof v === "object", typeof v === "function", "number" === typeof v,
    typeof v !== "boolean", typeof v === "bigint", typeof v === "undefined", typeof v === "string",
    typeof v === "symbol");
}
console.log(typeof missing === "undefined");
