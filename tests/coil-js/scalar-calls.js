function pair(xs, i) { return { x: xs[i], y: xs[i + 1] }; }
function difference(p) {
  const low = p.x;
  const d = p.y - low;
  return {d, square: d * d};
}
function item(p) { return p.square + p.d; }
function energy(xs) {
  let sum = 0;
  for (let i = 0; i + 1 < xs.length; i++) {
    const t = difference(pair(xs, i));
    sum += item(t);
  }
  return sum;
}
console.log(energy(new Float64Array([0, 3, 1, -2])), energy([0, 3, 1, -2]));
console.log(energy([0, 3, NaN, -2]), energy([]), energy([2]));
const seen = [];
const a = [1, 2, 3, 4];
Object.defineProperty(a, "1", {get() { seen.push(1); return 7; }});
console.log(energy(a), seen.join());
function guard(x) { return {same: x, other: x}; }
function snapshot(values) {
  let result = 0;
  for (let i = 0; i < values.length; i++) {
    const old = guard(values[i]);
    values[i] = 3;
    result += old.same + old.other;
  }
  return result;
}
const list = new Uint32Array([1, 2, 4, 8]);
console.log(snapshot(list), list.join());
function identity(q) { return q; }
function escape() {
  const out = [0, 0];
  for (let i = 0; i < out.length; i++) out[i] = identity({value: i});
  console.log(out[0] !== out[1], JSON.stringify(out));
}
escape();
function getMissing(v) { return v.cost; }
function inherited(values) {
  let total = 0;
  for (let i = 0; i < values.length; i++) total += getMissing({x: values[i]});
  return total;
}
Object.defineProperty(Object.prototype, "cost", {configurable: true, get() {
  seen.push(this.x);
  return this.x;
}});
console.log(inherited(list), seen.join());
delete Object.prototype.cost;
function field(i) { return {x: i}; }
function again(n) {
  let sum = 0;
  for (let i = 0; i < n; i++) sum += field(i).x;
  return sum;
}
console.log(again(12));
field = i => ({ x: -i });
console.log(again(12));
function advance(acc, index, limit, input) {
  if (index >= limit) return acc;
  const x = input[index];
  return advance({a: acc.b + x, b: acc.a - x}, index + 2, limit, input);
}
function processSlices(xs) {
  let score = 0;
  for (let i = 0; i + 7 <= xs.length; i += 7) {
    const result = advance({a: xs[i], b: xs[i + 1]}, i + 2, i + 7, xs);
    score += result.b * 3 + result.a;
  }
  return score;
}
const data = Array.from({length: 65}, (_, i) => i * 13 % 17);
console.log(processSlices(data), processSlices(new Float64Array(data)));
let gets = 0;
Object.defineProperty(data, "11", {get() { gets++; return 8; }});
console.log(processSlices(data), gets);
function serial(acc, a, b) {
  if (a > b) return acc;
  return serial({p: acc.q, q: acc.p + acc.q}, a + 1, b);
}
function series(n) {
  let v = 0;
  for (let i = 0; i < n; i++) {
    const r = serial({p: 0, q: 1}, 0, i);
    v += r.p;
  }
  return v;
}
console.log(series(27), series(0));
