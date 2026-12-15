'use strict';
function first(input) {
  const it = input?.[Symbol.iterator]?.();
  return it?.next?.()?.value;
}
console.log(first([42]), first(null), first({}));
let seen = '';
const target = {
  x: 17,
  get f() {
    seen += 'g';
    return function (a, b) { return this.x + a + b; };
  }
};
function call(base) {
  const receiver = () => { seen += 'r'; return base; };
  const key = () => { seen += 'k'; return 'f'; };
  const arg = () => { seen += 'a'; return [2,3]; };
  return receiver()?.value?.[key()]?.(...arg());
}
for (const obj of [null, {}, {value:{}}, {value:target}]) {
  seen = '';
  console.log(call(obj), seen);
}
console.log(target.f?.(1, 2), (target.f)?.(2, 3));
class Parent { m() { return this.x; } }
class Child extends Parent { x = 19; read() { return super.m?.(); } }
console.log(new Child().read());
