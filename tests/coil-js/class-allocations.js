const log = [];
function val(x) { log.push(x); return x; }
class Pair {
  left;
  right = null;
  left = 1;
  constructor(a, b) { this.right = b; this.left = a; }
}
Object.defineProperty(Pair.prototype, "left", {
  set(v) { throw Error("must not invoke inherited setter"); },
});
const pair = new Pair(val("a"), val("b"), val("extra"));
console.log(log.join(), pair.left, pair.right, Object.keys(pair).join(), pair instanceof Pair);
class Derived extends Pair { field = this.left; }
const child = new Derived(1, 2);
console.log(child instanceof Derived, child instanceof Pair, child.left, child.right, child.field);
const refl = Reflect.construct(Pair, ["c", "d"], Array);
console.log(refl instanceof Array, refl instanceof Pair, refl.left, refl.right);

let Item = class { constructor(v) { this.v = v; this.code = 1; } };
function build(x) { return new Item(x); }
console.log(JSON.stringify(build(3)), JSON.stringify(build(4)));
Object.defineProperty(Item.prototype, "v", {
  configurable: true, set(x) { this.saved = x * 2; },
});
console.log(JSON.stringify(build(3)));
delete Item.prototype.v;
const parent = { set v(x) { this.saved = x * 3; } };
Object.setPrototypeOf(Item.prototype, parent);
console.log(JSON.stringify(build(3)));
Object.setPrototypeOf(Item.prototype, Object.prototype);
console.log(JSON.stringify(build(3)));
Object.defineProperty(Item.prototype, "code", { value: 2, writable: false });
try { build(4); } catch (e) { console.log(e.name); }
Item = class { constructor(v) { this.other = v; } };
console.log(JSON.stringify(build(12)));
const first = Item;
function change() { Item = Pair; return true; }
console.log(new Item(change()) instanceof first, new Item(9).left);
function make() {
  class One { v; constructor(v) { this.v = v; } }
  return [One, () => new One(1)];
}
const [a, m] = make();
const [b, n] = make();
console.log(m() instanceof a, n() instanceof b, m() instanceof b, n() instanceof a);
let hits = 0;
class SideEffect { x = void ++hits; constructor(v) { this.x = v; } }
console.log(new SideEffect(4).x, hits);
class HasPrivate { #m() { return 83; } x; f() { return this.#m(); } }
console.log(new HasPrivate().f());
