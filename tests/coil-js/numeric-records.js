function move(records, n, amount) {
  for (let i = 0; i < n; ++i) {
    const row = records[i];
    row.position += row.speed * amount;
    row.speed -= amount;
  }
}
function run(records, times, amount) {
  for (let i = 0; i < times; i++) move(records, records.length, amount);
  console.log(records.map(r => [r.position, r.speed, 1 / r.speed].join(":")).join());
}
const one = { position: 42, speed: 2.5 };
const two = { speed: -0, position: 10 };
run([one, two], 7, 0.25);
run([one, one], 3, 2);
run([two], 0, 1);
run([Object.freeze({ position: 10, speed: 5 })], 2, 1.5);
run([{ position: "value", speed: 2 }], 3, 1);
const changed = { position: 10, speed: 0, setpoint: 8 };
let hits = 0;
Object.defineProperty(changed, 'speed', {
  get() { hits++; return this.setpoint; },
  set(v) { hits++; this.setpoint = v; },
});
run([changed], 2, 2);
console.log(hits);
const indirect = Object.create({ speed: 3 });
indirect.position = 0;
run([indirect], 5, 0.25);
const proxy = new Proxy([one], {
  get(target, name, self) { if (name === "length") hits++; return Reflect.get(target, name, self); }
});
run(proxy, 3, 1);
console.log(hits);

// A column may occupy an out-of-line property slot. Committing a double
// must still use the write barrier for the actual owner of that slot.
let list = [];
for (let i = 0; i < 400; i++) {
  let row = {};
  for (let j = 0; j < 18; j++) row["key" + j] = j;
  row.position = i;
  row.speed = i + 0.5;
  list.push(row);
}
move(list, list.length, 0.25);
console.log(list.reduce((sum, item) => sum + item.position + item.speed, 0));

function pair(a, b, count) {
  for (let i = 0; i < count; i++) {
    a.x += b.y;
    b.y += a.x;
  }
  console.log(a.x, b.y);
}
pair({ x: -0 }, { y: -0 }, 5);
pair({ x: 4 }, { y: 2 }, 5);
pair({ x: 5.5 }, { y: NaN }, 2);
