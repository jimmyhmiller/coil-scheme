'use strict';
function schedule(call) {
  const first = call(1, () => [first, second, last]);
  const second = call(2, () => 2);
  const last = call(3, () => 3);
  return first;
}
const calls = [];
const delayed = [];
schedule((name, run) => { calls.push(name); delayed.push(run); return 10 * name; });
console.log(calls.join(','), delayed.map(fn => String(fn())).join(';'));
const seen = [];
try {
  schedule((name, run) => { seen.push(name); return run(); });
} catch (error) {
  console.log(error.name, seen.join(','));
}
