// Whole-record assignment reads every component from the previous value.
class Pair {
  x;
  y;
  constructor(x, y) { this.x = x; this.y = y; }
  rotate(k) { return new Pair(this.y + k, this.x - k); }
  length2() { return this.x * this.x + this.y * this.y; }
}
function iterate(n) {
  let sum = 0;
  for (let i = 0; i < n; i++) {
    let p = new Pair(i, i + 5);
    const saved = p;
    let count = 0;
    while (count < 6 && p.length2() < 400) {
      p = p.rotate(count);
      count++;
    }
    sum += p.y - saved.x;
  }
  return sum;
}
console.log(iterate(20));
let calls = 0;
const original = Pair.prototype.rotate;
Object.defineProperty(Pair.prototype, "rotate", {
  configurable: true,
  get() { calls++; return original; }
});
console.log(iterate(17), calls);
Object.defineProperty(Pair.prototype, "rotate", {
  value(k) { return new Pair(0, k); }
});
console.log(iterate(20));
class Pixel {
  constructor(x) { this.x = x; }
  shifted(n) { return new Pixel(this.x + n); }
}
function read(n) {
  let count = 0;
  for (let i = 0; i < n; i++) {
    const a = new Pixel(i);
    count += a.shifted(i).x;
  }
  return count;
}
console.log(read(11));
Object.defineProperty(Pixel.prototype, 'x', {
  get() { return this.raw * 2; },
  set(x) { this.raw = x; }
});
console.log(read(11));
function make(swap) {
  class Box {
    x;
    constructor(x) { this.x = x; }
    move() { return new Box(this.x + 1); }
    result() { return this.x; }
  }
  function step(n) {
    let count = 0;
    for (let i = 0; i < n; i++) {
      count += new Box(i).move().result();
    }
    return count;
  }
  if (swap) Box.prototype.move = swap;
  return { Box, step };
}
const a = make(null);
const b = make(a.Box.prototype.move);
console.log(a.step(5), b.step(5));
a.Box.prototype.result = function() { return -1; };
console.log(a.step(5), b.step(5));
function permutations(n) {
  let count = 0;
  for (let i = 0; i < n; i++) {
    let state = {a: i, b: i + 2};
    const first = state;
    for (let j = 0; j < 3; j++) state = {a: state.b, b: state.a + 1};
    count += state.a * first.b - state.b;
  }
  return count;
}
console.log(permutations(5));
