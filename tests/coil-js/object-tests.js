function check(a, b) {
  if (a && b && typeof a == "object" && "object" === typeof b) return true;
  return a !== a && b !== b;
}
function result(a) { return typeof a === "object" && a !== null; }
function value(a) { return a && typeof a === "object"; }
function same(a) { return [a === a, a == a, a !== a, a != a].join(); }
const proxy = new Proxy(function () {}, {});
const pair = Proxy.revocable({}, {});
pair.revoke();
for (const x of [1, 0, false, NaN, 1n, true, null, undefined, "", "x", Symbol(), [], {}, proxy, pair.proxy]) {
  console.log(check(x, x), result(x), value(x), same(x));
}
let calls = 0;
Object.defineProperty(globalThis, "changing", {
  get() { calls++; return calls % 2 === 1 ? null : {}; }
});
console.log(changing === changing, typeof changing === "object" && changing !== null, calls);
function unknown(a) {
  if (a && b && typeof a === "object" && typeof b === "object") return 1;
  let b = true;
  return 2;
}
try { console.log(unknown(1)); } catch (e) { console.log(e.name); }
console.log(unknown(0));
function mutate(a) { return !!(a && (a = 4) && typeof a === "object"); }
console.log(mutate({}), mutate(null));
