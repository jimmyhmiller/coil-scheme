class Sample {
  constructor(n) { this.n = n; }
  read(k) { return this.adjust(k) + this.n; }
  adjust(k) { return k; }
}
class Linear extends Sample {
  constructor(n, weight) { super(n); this.weight = weight; }
  adjust(k) { return this.weight * k; }
}
class Offset extends Sample {
  constructor(n, shift) { super(n); this.shift = shift; }
  adjust(k) { return this.shift + k; }
}
function tally(items, n) {
  let sum = 0;
  for (let i = 0; i < n; i++) {
    for (let j = 0; j < items.length; j++) {
      const item = items[j];
      item.n = (item.n + 2) % 7;
      sum += item.read(i);
    }
  }
  return sum;
}
const first = new Linear(3, 5), second = new Offset(4, 12);
function check(items) { console.log(tally(items, 5), items.map(item => item.n).join()); }
check([first, second, new Sample(0)]);
check([first, first, second]);
first.adjust = k => k * 13;
check([first, second]);
delete first.adjust;
let reads = 0;
Object.defineProperty(second, "adjust", {get() { reads++; return Offset.prototype.adjust; }});
check([second, first]);
console.log(reads);
class Point {
  constructor(n) { this.n = n; }
  norm() { return this.n * this.n * Math.PI; }
}
function metric(points) {
  let x = 0;
  for (let i = 0; i < points.length; i++) {
    const point = points[i];
    x += point.norm();
  }
  return x;
}
const points = [new Point(2), new Point(3.5)];
console.log(metric(points));
const original = Math;
globalThis.Math = { PI: 0.25 };
console.log(metric(points));
globalThis.Math = { get PI() { return ++reads; } };
console.log(metric(points), reads);
globalThis.Math = original;
Object.defineProperty(first, "n", {writable: false});
check([first]);
