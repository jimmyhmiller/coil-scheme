class Entry {
  constructor(n) { this.value = n; this.prev = 0; }
  move(delta, old) {
    this.value += delta;
    this.prev = old;
    return this;
  }
}
function tick(record, by) { record.data.sum = (record.data.sum + by) % 13; }
function sample(entry, base) { return entry.value - entry.prev + base.k; }
function compute(records, entries, base, count) {
  let total = 0;
  for (let i = 0; i < count; i++) {
    const record = records[i & 1];
    const e = entries[i & 1];
    tick(record, i & 3);
    total += record.data.sum + record["data.sum"];
    total += sample(e.move(i & 1, e.value), base);
  }
  return total;
}
function run(rows, a, b) {
  console.log(compute(rows, [a, b], {k: -1}, 11), rows.map(r => r.data.sum).join(), a.value, b.prev);
}
const rows = [{data: {sum: 3}, "data.sum": 0.25}, {data: {sum: 9}, "data.sum": 0.5}];
run(rows, new Entry(10), new Entry(20));
rows[1].data = rows[0].data;
run(rows, new Entry(10), new Entry(20));
let hits = 0;
const a = new Entry(10);
a.move = function(delta) { hits++; this.value += 7; return this; };
rows[1].data = {sum: 11};
run(rows, a, new Entry(20));
const shared = new Entry(10);
run(rows, shared, shared);
const nested = rows[0].data;
Object.defineProperty(rows[0], "data", {get() { hits++; return nested; }});
run(rows, new Entry(10), new Entry(20));
console.log(hits);
