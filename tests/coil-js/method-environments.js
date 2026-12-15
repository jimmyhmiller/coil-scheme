function factory(active) {
  const flags = { active };
  class Measurement {
    constructor(value) { this.value = value; }
    scale(n) { return flags.active ? this.value * n : n; }
    read() { return this.value; }
    add(n) { this.value += n; }
  }
  function run(rows, out, limit) {
    let total = 0;
    for (let i = 0; i < limit; i++) {
      const item = rows[i & 1];
      const change = item.scale(i);
      item.add(change);
      total += change;
      if ((i & 3) === 0) out["last"] = item.read();
    }
    return total;
  }
  return { Measurement, flags, run };
}
const a = factory(true), b = factory(false);
function check(first, second, out, limit) {
  const rows = [new first.Measurement(2), new second.Measurement(4)];
  console.log(a.run(rows, out, limit), rows[0].value, rows[1].value,
              Object.keys(out).join(), out.last);
}
check(a, a, {}, 10);
check(a, b, {}, 10);
check(a, a, {}, 0);
check(a, a, Object.preventExtensions({}), 7);
let calls = 0;
check(a, a, Object.create({ set last(v) { ++calls; this.foo = v; } }), 6);
Object.defineProperty(a.flags, "active", { get() { return ++calls & 1; } });
check(a, a, {}, 6);
console.log(calls);
function scoped(n, k) {
  let sum = 0;
  const targets = [];
  for (let i = 0; i < n; ++i) {
    const config = { on: i % 2 === 0 };
    class Local {
      constructor(n) { this.n = n; }
      get() { return config.on ? this.n : 0; }
    }
    targets.push(new Local(i));
  }
  for (let i = 0; i < k; i++) {
    const t = targets[i & 3];
    sum += t.get();
  }
  return sum;
}
console.log(scoped(4, 12));
