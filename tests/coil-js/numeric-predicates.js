function member(c) { return c === 1 || 64 === c || c === -7 || c === 0 || c === 64 || c === 54; }
function more(x) { return x === 0x2 || x === 0b11 || x === 60; }
function negative(a) { return a !== -20 && 1 !== a && a !== 4.0; }
function parsed(c) {
  if (member(c) || more(c) || c === 0x7f || c === 8e0) return "present";
  return "missing";
}
function extra(v) { return v === 1n || v === 2 || v === 17; }
function bound(x) {
  return Number(x === 0 || x === 61 || x === 62 || x === 123)
    + 2 * Number(x === 9007199254740991 || x === -9007199254740991);
}
for (const value of [+0, -0, -7, -20, 1, 1n, 2, 3, 4, 8, 54, 60, 61, 62, 64, 123, 127,
                     0.5, 1.375, 8.000000000000002, 9007199254740991, -9007199254740991, 1e300,
                     1/0, -1/0, 0/0, false, true, "1", "", {}, [], null, undefined, Symbol()]) {
  console.log(member(value), more(value), negative(value), parsed(value), extra(value), bound(value));
}
let calls = 0;
function value() { return ++calls; }
console.log(member(value()), member(value()), calls);
console.log(member(1, value()), member(...[1]), calls);
function update() { const n = i++; return n === 0 || n === 2; }
let i = 1;
console.log(update() || update(), i);
const probe = { get x() { return ++calls; } };
console.log(probe.x === 100 || probe.x === 101 || probe.x === 102, calls);
function captured(x) { return x === 1 || x === 2; }
const fn = captured;
captured = x => x === 3;
console.log(fn(1), captured(1), captured(3));
