// Compare the entire guarded loop with JS, including the uncommon paths.
// Overlapping subarrays require each store to precede the next load.
function mix(input, output, scale, n) {
  for (let i = 0; i < n; i++) output[i] = input[i] * scale + output[i];
}
const storage = new Float64Array([9, 1, 2, 3, 4, 5, 6, 7, 8]);
const src = storage.subarray(1, 7), dst = storage.subarray(2, 8);
mix(src, dst, 2.5, 6);
console.log([...storage].join(','));
mix(src, dst, -1, 7); // last input is undefined, write outside the view
mix(src, dst, 2, 2.5);
console.log([...storage].join(','));
const single = new Float32Array(8);
mix(dst, single, 1 / 7, 6);
console.log([...single].join(','));
const calls = [];
mix(src, dst, {valueOf() { calls.push(dst[0]); return 0.1; }}, 3);
console.log(calls.join(','), dst[0]);
const arr = [2, 4, 8, 16, 32];
mix([3, 2, 1], arr, 4, 3);
console.log(arr.join(','));
function reduce(a) {
  let total = 0;
  for (let i = 0; i < a.length; i++) total += a[i];
  return total;
}
console.log(reduce(src));
let reads = 0;
Object.defineProperty(src, 'length', {get() { reads++; return 3; }});
console.log(reduce(src), reads);
console.log(reduce({get length() {return reads++ < 5 ? 2 : 0}, 0:21}), reads);

function distance(values) {
  let total = 0;
  for (let i = 0; i < values.length; i++) total += Math.sqrt(values[i]);
  return total;
}
const squares = new Float64Array([1,4,9,16]);
console.log(distance(squares));
const sqrt = Math.sqrt;
try {
  Object.defineProperty(Math, 'sqrt', {configurable: true, get() {
    reads++; return x => sqrt(x) * 2;
  }});
  console.log(distance(squares), reads);
} finally {
  Object.defineProperty(Math, 'sqrt', {value: sqrt, configurable: true, writable: true});
}
let checksum = 3;
for (let i = 0; i < 1536; i++) checksum += i % 13;
console.log(checksum);
function inc(x) {
  for (let i = 0; i < 33; i++) x += i % 17;
  return x;
}
console.log(inc(5), inc(2.5), inc(-19), inc(Number.MAX_SAFE_INTEGER), inc('X'));
function reverse(x) {
  for (let i = 3; i < 22; i++) x -= i;
  return x;
}
console.log(reverse(10), reverse(5.75));
const negative = new Float64Array(2);
for (let i = 0; i < 2; i++) negative[i] = (i - 1) * 0;
console.log(1 / negative[0], 1 / negative[1]);
function varied(limit) {
  let sum = 0;
  for (let j = 0; j < limit; j++) {
    if (j === 4) continue;
    if (j > 6) break;
    sum += j * j;
  }
  return sum;
}
console.log(varied(3), varied(20), varied(-3), varied('6'));
