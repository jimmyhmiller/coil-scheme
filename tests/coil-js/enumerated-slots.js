function projected(o, p, hook) {
  const keys = Object.keys(o);
  const log = [];
  for (let i = 0; i < keys.length; ++i) {
    let key = keys[i];
    hook(o, p, key, i);
    log.push(i, key, o[key], p[key], Object.hasOwn(o, key),
             Object.prototype.hasOwnProperty.call(p, keys[i]));
    if (i === 0) { key = keys[i + 1]; log.push(o[key], p[key]); }
  }
  return log.join("/");
}
function visit(o, p, hook) {
  const log = [];
  for (let key in o) {
    hook(o, p, key, 0);
    log.push(key, o[key], p[key], Object.hasOwn(o, key), Object.prototype.hasOwnProperty.call(p, key));
    key = "missing";
    log.push(o[key], Object.hasOwn(o, key));
  }
  return log.join("/");
}
function none() {}
function change(o, p, k) {
  if (k !== "a") return;
  delete o.b;
  o.d = 13;
  Object.defineProperty(p, "a", { get() { return "getter"; } });
  delete p.b;
}
for (const f of [projected, visit]) {
  console.log(f({ a: 1, b: 2 }, { a: 23, b: 42 }, none));
  console.log(f({ a: 1, b: 2 }, { a: 23, b: 42 }, change));
  console.log(f({ a: 1, 0: 2, b: 3 }, { a: 99, 0: 7, b: 9 }, none));
  console.log(f({ get a() { return 10; }, b: 2 }, { b: 99, a: 42 }, none));
  console.log(f({ __proto__: { inherited: 1 }, a: 3 }, { a: 34 }, none));
  const proxy = new Proxy({ a: 8 }, { get(t, k) { return 500 + t[k]; } });
  console.log(f(proxy, proxy, none));
  const hidden = { a: 1, b: 2 };
  Object.defineProperty(hidden, "a", { enumerable: false });
  console.log(f(hidden, hidden, none));
}
function once(x) {
  "use strict";
  const list = Object.keys(x);
  let i = 0;
  const k = list[i];
  i = 1;
  return Object.hasOwn(x, k);
}
console.log(once({ a: 1, b: 2 }));
function saved(x, k) {
  const names = Object.keys(x);
  const key = names[k];
  return x[key];
}
const a = { a: 99, b: 25 };
Object.defineProperty(Array.prototype, "outside", { get() { return "b"; }, configurable: true });
console.log(saved(a, "outside"), saved(a, 0));
delete Array.prototype.outside;
