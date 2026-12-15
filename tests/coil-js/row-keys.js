function addField(target, key, value) {
  const alias = target;
  alias[key] = alias[key] + value;
}
function work(table, n) {
  let sum = 0;
  for (let i = 0; i < n; i++) {
    const r = table[i & 1];
    if (i & 1) addField(r, "x", i);
    else addField(r, "y", 1);
    addField(r, "y", r.x);
    addField(r, "z", r.x + r.y);
    sum += r.z;
  }
  return sum;
}
const x = {x: 2, y: 5, z: 11}, y = {z: 0, y: 4, x: 1};
console.log(work([x, y], 11), JSON.stringify([x, y]));
console.log(work([x, x], 7), JSON.stringify(x));
let reads = 0;
Object.defineProperty(y, "x", {get() { return ++reads; }, set(n) { reads += n; }});
console.log(work([y, x], 4), reads);
const obj = Object.freeze({x: 3, y: 3, z: 3});
console.log(work([obj, x], 6));
