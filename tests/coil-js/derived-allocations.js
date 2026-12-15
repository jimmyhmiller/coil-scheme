class Pair {
  left; right; name = "pair";
  constructor(l, r) { this.left = l; this.right = r; }
}
class Swapped extends Pair {
  extra;
  constructor(x, y, k) { super(y, x); this.extra = k; }
}
class More extends Swapped { name = "more"; }
function show(v) {
  console.log(Object.keys(v).join(), String(v.left), String(v.right), v.extra, v.name,
              v instanceof Pair, v instanceof Swapped, v instanceof More);
}
show(new Swapped(1, 2, 3));
show(new More(1, 2, 3));
class Missing extends Pair {
  constructor(x) { super(x); }
}
show(new Missing(5));
const seen = [];
class Replacement {
  constructor(l, r) { seen.push(l, r); this.left = r; this.right = l; }
}
function mutate() { Object.setPrototypeOf(Swapped, Replacement); return 10; }
show(new More(mutate(), 11, 12));
show(new Swapped(13, 14, 15));
console.log(seen.join());
Object.setPrototypeOf(Swapped, Pair);
show(new More(16, 17, 18));
class SetterParent {
  constructor(value) { this.data = value; }
}
class SetterChild extends SetterParent {
  constructor(value) { super(value); }
  set data(v) { this.internal = 2 * v; }
}
console.log(new SetterChild(3).internal);
class Shadow extends Pair {
  left = 25; name = "own";
  constructor(x) { super(x, 0); }
}
show(new Shadow(1));
let called = 0;
class Effect extends Pair {
  constructor(x) { super(++called, x); }
}
show(new Effect(called++));
console.log(called);
class Different { constructor() { return { replacement: true }; } }
class ReturnObject extends Different { extra = 123; }
const result = new ReturnObject();
console.log(result.replacement, result.extra, result instanceof ReturnObject);
