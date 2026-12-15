// Exercise aligned, unaligned, disjoint and dependent contiguous spans.
function scale(from, to, weight) {
  for (let i = 0; i < to.length; i++) to[i] = (from[i] + to[i]) * weight;
}
function apply(from, to, weight, n) {
  for (let i = 0; i < n; i++) to[i] += Math.sqrt(from[i]) / weight;
}
function halves(x, y, out) {
  for (let i = 0; i < out.length; i++) out[i] = (x[i] + y[i]) / 2;
}
const d = new Float64Array(61);
for (let i = 0; i < d.length; i++) d[i] = i + 1;
scale(d.subarray(0, 21), d.subarray(1, 22), 1.25);
scale(d.subarray(4, 25), d.subarray(1, 22), -2);
scale(d.subarray(1, 22), d.subarray(1, 22), -0.5);
scale(d.subarray(1, 22), d.subarray(30, 51), 0.1);
const other = new Float64Array(d);
apply(d, other, 3, 55);
console.log(d.join());
console.log(other.join());
const a = new Float32Array([1/3, 1e-34, Infinity, NaN, -0, -1, 0, 9, 3.1, 2.7, -8.33]);
const b = new Float32Array(a);
const result = new Float32Array(b.length);
b[0] += 1;
b[1] *= -2;
b[2] = -Infinity;
halves(a, b, result);
console.log(result.join(), 1 / result[4]);
// A limit that changes after the first store must be re-read.
const limits = new Uint8Array([4]);
for (let i = 0; i < limits[0]; i++) limits[0] = i;
console.log(limits[0]);
