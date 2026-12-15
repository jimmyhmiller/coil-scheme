function sum(input) {
  let result = 0;
  for (let i = 0; i < input.length; i++) result += input[i] ?? 7;
  return result;
}
const inputs = [new Uint32Array([0xffffffff, 2]), new Int8Array([-1, 7]),
  new Float32Array([1.75, -0.5]), new Uint16Array([65535]), [1, , 5, null]];
for (const i in inputs) console.log(sum(inputs[i]));
function weighted(a) {
  let result = 0;
  for (let i = 0; i < a.length; i++) result += a[i];
  return result;
}
for (let i = 0; i < inputs.length; i++) console.log(weighted(inputs[i]));

function scan(data, n, pos) {
  let total = 0, state = false, hash = 0;
  while (pos < n) {
    while (pos < n) {
      let b = data[pos];
      if (b < 1 || b === 3) break;
      if (state !== (b > 5 && b < 11)) total++;
      state = !state;
      hash = Math.imul(hash ^ b, 65537) | 0;
      pos = pos + 1 | 0;
    }
    pos += 1;
  }
  console.log(pos, hash, total, state);
}
const digits = new Uint8Array([3, 8, 5, 1, 2, 0, 0, 9, 7, 8, 2]);
scan(digits, digits.length, 0);
scan(digits, 0, 0);
scan(digits, 7, 3);
scan(digits, digits.length + 1, -1);
scan(digits, digits.length, digits.length);
function extraStep(a) {
  let i = 0, out = 0;
  while (i < a.length) {
    if (a[i] === 3) i++;
    out += a[i] ?? 10;
    ++i;
  }
  return out;
}
console.log(extraStep(new Uint8Array([3, 5, 3])));
function calc(a) {
  let value = 0;
  for (let i = 0; i < a.length; i++) {
    value += Math.imul(a[i], 0x80000001);
    a[i] = Math.max(-1, Math.min(1, Math.sin(a[i])));
  }
  console.log(value, a.join());
}
calc(new Float64Array([0, -0, NaN, Infinity, 2 ** 60 + 256]));
const imul = Math.imul;
let lookups = 0;
Object.defineProperty(Math, 'imul', { configurable: true, get() {
  lookups++;
  return () => 4;
}});
calc(new Float64Array([0, 0, 0]));
console.log(lookups);
Object.defineProperty(Math, 'imul', {value: imul, configurable: true, writable: true});
