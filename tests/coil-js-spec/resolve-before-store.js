// Strict PutValue uses the Reference from before the RHS was evaluated.
// See Test262 language/identifier-resolution/assign-to-global-undefined.
'use strict';
function check(ok) { if (!ok) throw Error('wrong reference'); }
function expect(type, fn) {
  try { fn(); } catch (e) { check(e instanceof type); return; }
  throw Error('missing exception');
}
let effects = 0;
function assign() { implicitX = (globalThis.implicitX = ++effects); }
expect(ReferenceError, assign);
check(implicitX === 1);
assign();
check(implicitX === 2);
delete globalThis.implicitX;
expect(ReferenceError, assign);
check(effects === 3 && implicitX === 3);
expect(RangeError, () => { neverThere = (() => { throw new RangeError(); })(); });
function* suspended() { lateName = yield 9; }
const g = suspended();
check(g.next().value === 9);
globalThis.lateName = 13;
expect(ReferenceError, () => g.next(7));
check(lateName === 13);
console.log('pass');
