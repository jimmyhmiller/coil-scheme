const recur = function go(n, extra) {
  "use strict";
  if (n === 0) return [this, extra, go === recur].join('|');
  if (n === 1) return go(...[n-1]);
  if (n === 2) return go(n - 1, 42, calls++);
  return go(n - 1);
};
let calls = 0;
console.log(recur(5), calls);
const a = function fib(n) {
  if (n < 2) return n;
  return fib(n - 1) + fib(n - 2);
};
console.log(a(12));
let outer = function inner(x) {
  if (!x) return inner;
  return () => inner(x - 1);
};
let next = outer(1), saved = outer;
outer = 0;
console.log(next() === saved);
const f = function step(n) {
  if (n === 1) return new step(0);
  if (!n) { this.f = step; return; }
  return step(n - 1);
};
console.log(f(4).f === f);
