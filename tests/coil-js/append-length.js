function populate(out, factor) {
  let x = 1;
  for (let i = 0; i < Math.floor(10 * factor); i++) {
    x = Math.imul(x, 1664525) + 1013904223 & 0x7fffffff;
    out.push(x % 31);
  }
  return x;
}
for (const n of [1, 2.25, 0, -1, NaN, -0, "1.3"]) {
  const out = [3, , 4];
  console.log(populate(out, n), out.length, 1 in out, out.join());
}
const floor = Math.floor;
let hits = 0;
Math.floor = n => { ++hits; return floor(n / 2); };
const small = [];
console.log(populate(small, 1), small.join(), hits);
Math.floor = floor;
console.log(populate([], { valueOf() { return ++hits / 20; } }), hits);
function shrinking(n) {
  const out = [];
  let k = 25;
  for (let i = 0; i < n + (k & 31); i++) {
    k = k - 1 & 31;
    out.push(k);
  }
  return out.join();
}
console.log(shrinking(1));
function flow(n, seed) {
  const data = [];
  let a = seed;
  for (let i = 0; i < n; i++) {
    if (i === 1) a = a & 31;
    else a = a | -128;
    if (i === 4) break;
    data.push(a % 17);
  }
  return data.join();
}
console.log(flow(100, 1));
const a = new Proxy([], {get(t, k, r) { hits++; return Reflect.get(t, k, r); }});
console.log(populate(a, 1), hits);
try { populate(Object.freeze([]), 2); } catch (e) { console.log(e.name); }
