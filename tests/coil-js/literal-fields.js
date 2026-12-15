class Fresh {
  empty = [];
  tree = { left: [1, , { flag: true }], right: { a: null, b: void 0 } };
  data;
  constructor(data) { this.data = data; }
}
class More extends Fresh { table = [{ key: "x", values: [] }]; }
const x = new More(42), y = new More("ok");
x.empty.push(x);
x.tree.left[2].flag = false;
x.tree.right.a = x;
x.table[0].values.push(9);
console.log(x.empty[0] === x, y.empty.length, 1 in y.tree.left, Object.keys(y.tree.right).join());
console.log(JSON.stringify(y), x.data, x instanceof Fresh, x instanceof More);
let count = 0;
class WithEffects {
  item = { [++count]: count, next: [++count] };
  values = [count, void (count++), ...this.item.next];
}
console.log(JSON.stringify(new WithEffects()), JSON.stringify(new WithEffects()), count);
class Two { constructor(shared) { this.a = shared; this.b = shared; } }
class Shared extends Two { constructor() { super([{}]); } }
const a = new Shared(), b = new Shared();
console.log(a.a === a.b, a.a !== b.a, b.a === b.b);
class Inherited {
  item = { __proto__: { tag: 10 } };
  copy = { ...this.item };
}
const z = new Inherited();
console.log(z.item.tag, z.copy.tag);
function run() {
  let sum = 0;
  for (let i = 0; i < 8; i++) {
    const current = new Fresh(i);
    current.empty.push(i);
    sum += current.empty[0] + current.data;
  }
  return sum;
}
console.log(run());
