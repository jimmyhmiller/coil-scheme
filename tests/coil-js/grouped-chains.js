'use strict';
let effects = [];
const a = {
  value: 43,
  get child() { effects.push('getter'); return this; },
  f(...args) { return [this.value, args.length].join('/'); },
};
function key() { effects.push('key'); return 'f'; }
console.log((a?.[key()])(), ((a?.child.f))?.(1), (a?.child?.[key()])?.(2));
console.log(((a?.f))`x${0}`, (a?.f)(), (a.f)?.(), (a?.f)?.());
console.log((null?.[key()])?.(effects.push('skipped')));
try { (null?.f)(effects.push('argument')); } catch (e) { effects.push(e.name); }
console.log(effects.join(' '));
function* calls() {
  yield (a?.[yield 'property'])(yield 'argument');
  yield ((a?.child.f))?.(yield 'last');
  yield (null?.[yield 'skip'])?.(yield 'skip too');
}
const iterator = calls();
for (const x of [undefined, 'f', 7, undefined, 1, undefined, undefined]) {
  const item = iterator.next(x);
  console.log(item.value, item.done);
}
async function run() {
  console.log((a?.[await 'f'])?.(await 44), (a?.f)`x${await 3}`);
}
run().catch(e => console.log(e.name));
