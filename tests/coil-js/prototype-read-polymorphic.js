// Distinct receiver layouts can share a prototype data slot. The slot
// and the receiver's prototype both remain mutable after warmup.
function read(x) { return x.rate; }
function invoke(x) { return x.compute(); }
const proto = { rate: 3, compute() { return this.rate + 1; } };
const other = { rate: 8, compute() { return this.rate - 1; } };
const rows = [];
for (let i = 0; i < 96; ++i) {
  const row = Object.create(i & 1 ? proto : other);
  row['p' + i] = i;
  if (i % 5 === 0) row.rate = 40 + i;
  rows.push(row);
}
function total() {
  let sum = 0;
  for (const r of rows) sum += read(r) * 10 + invoke(r);
  return sum;
}
console.log(total(), total());
proto.rate = 13;
other.compute = function() { return 19; };
console.log(total());
Object.setPrototypeOf(rows[1], other);
Object.defineProperty(rows[2], 'rate', {get() { return this.p2; }});
let calls = 0;
Object.defineProperty(proto, 'rate', { configurable: true, get() { calls++; return this === rows[3] ? 27 : 4; } });
console.log(total(), calls);
Object.defineProperty(proto, 'rate', {value: 5});
delete rows[0].rate;
const proxy = new Proxy(other, {get(target, name, receiver) {
  if (name === 'rate') return receiver.p4 + 30;
  return Reflect.get(target,name,receiver);
}});
Object.setPrototypeOf(rows[4], proxy);
console.log(total(), read(rows[4]), read(proxy), calls);
Object.setPrototypeOf(rows[9], null);
console.log(read(rows[9]), read(Object.create(null)), read({rate: undefined}));
String.prototype.rate = 23;
console.log(read('s'), read(new String('a')), read(rows[7]), read('b'));
delete String.prototype.rate;
console.log(read('s'), read(rows[9]));
