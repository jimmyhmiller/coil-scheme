function checksum(values, n, scale) {
  let total = 0;
  for (let i = 0; i < n; i++) total += values[(i * 3) & 3] * scale;
  return total;
}

function accumulate(a, b, limit) {
  for (let i = 1; i < limit; i++) a[i] = a[i - 1] + b[i];
  console.log(a.join(","), 1 / a[0], 1 / a[1]);
}
function mark(flags) {
  let count = 0;
  for (let i = 2; i < flags.length; i++) {
    if (flags[i]) continue;
    count++;
    for (let j = i + i; j < flags.length; j += i) flags[j] = true;
  }
  console.log(count, flags.join(","));
}
console.log(checksum([0, 1, 2, 4294967295], 13, 7));
console.log(checksum([-3, 1.5, 2, 0], 10, -0.25));
console.log(checksum([1, 2], 2, 3));
console.log(checksum([1, 2, undefined, 3], 4, 1));
console.log(checksum([1, 2, {}, 3], 4, 1));
let reads = 0;
const holey = [1, 2, , 4];
Object.setPrototypeOf(holey, { get 2() { reads++; return 7; } });
console.log(checksum(holey, 12, 1), reads);
const proxy = new Proxy([1, 2, 3, 4], {
  get(target, name, receiver) {
    reads++;
    return Reflect.get(target, name, receiver);
  }
});
console.log(checksum(proxy, 3, 1), reads);
console.log(checksum(proxy, 0, 1), reads);
const swapped = [1, 2, 3, 4];
Object.defineProperty(swapped, 2, { get() { this[0]++; return this[0]; } });
console.log(checksum(swapped, 12, 1), swapped[0]);
const same = [1.5, 2.5, 3.5, 4.5];
accumulate(same, same, 4);
accumulate([-0, 0, 0], [0, -0, 0], 3);
accumulate(Object.freeze([1, 3, 7]), [2, 4, 6], 3);
accumulate([0, 0], [2, "4", 5], 3);
mark(new Array(17).fill(false));
mark([false, false, true, 0, 1, 2, false, false]);
