function check(value) { if (!value) throw new Error("immutable buffer assertion failed"); }
function rejects(f) {
  let reason;
  try { f(); } catch (e) { reason = e; }
  check(reason instanceof TypeError);
}
const arr = new Uint8Array([1, 2, 3, 4, 5]);
const b = arr.buffer.transferToImmutable();
const a = new Uint8Array(b);
check(b.immutable && !b.resizable && arr.length === 0 && a.length === 5);
check(a.subarray(1).join() === "2,3,4,5");
const cut = b.sliceToImmutable(0, -2);
check(cut.immutable && new Uint8Array(cut).join() === "1,2,3");
const d = Object.getOwnPropertyDescriptor(a, "1");
check(!d.writable && d.enumerable && !d.configurable && d.value === 2);
for (let i = 0; i < a.length; i++) a[i] = 5;
check(!Reflect.set(a, -1, 42) && !Reflect.set(a, 0, 42));
check(Reflect.defineProperty(a, "1", {value: 2}));
check(!Reflect.defineProperty(a, "1", {value: 0}));
rejects(function () {
  "use strict";
  for (let i = 0; i < a.length; i++) a[i] = 2;
});
rejects(() => new DataView(b).setUint8(0, 6));
rejects(() => a.reverse());
check(Object.isFrozen(Object.freeze(a)) && a.join() === "1,2,3,4,5");
console.log("pass");
