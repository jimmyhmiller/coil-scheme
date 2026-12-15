// The numeric version lives in a separate optimization unit. Guard all
// inputs first, respect aliases and keep mutations visible to closures.
function sweep(x, y, scale, n) {
  let total = 0;
  const read = () => total;
  for (let round = 0; round < n; round++) {
    for (let i = 0; i < 4; i++) {
      const v = x[i] + scale * y[i];
      x[i] = v;
      total += v;
    }
  }
  return [read(), ...x, ...y];
}
const backing = new Float64Array([1, 2, 3, 4, 5, 6]);
const x = backing.subarray(1, 5);
const y = backing.subarray(0, 4);
console.log(sweep(x, y, .25, 4).join());
console.log(sweep(y, x, -.5, 3).join());
const log = [];
console.log(sweep(x, y, { valueOf() { log.push(x[1]); return 2; } }, 2).join());
console.log(log.join());
console.log(sweep(x.subarray(0, 2), y, .5, 1).join());
function steps(a) {
  let count = 0;
  for (let i = 0; i < 5; i++) {
    for (let j = 0; j < 5; j++) {
      if (i === j) continue;
      if (j > 3) break;
      a[j] += a[i];
      count++;
    }
  }
  return count;
}
const state = new Int32Array([1, 2, 3, 4, 5]);
console.log(steps(state), state.join());
