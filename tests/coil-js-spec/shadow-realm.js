"use strict";
function check(test) { if (!test) throw Error("realm invariant"); }
function rejects(action, kind) {
  try { action(); } catch (e) { if (e instanceof kind) return; throw e; }
  throw Error("expected exception");
}
globalThis.marker = 'outside';
const a = new ShadowRealm(), b = new ShadowRealm();
check(a.evaluate("globalThis.marker = 'left'; let local = 2; marker") === "left");
check(a.evaluate("typeof local") === "undefined");
check(b.evaluate("globalThis.marker = 'right'; var n = 6; marker") === "right");
check(b.evaluate("++n") === 7);
check(marker === "outside");
const f = a.evaluate("globalThis.f = function sum(x,y){'use strict'; return this + x + y;}; f");
check(f.length === 2 && f.name === "sum" && f !== a.evaluate("f"));
check(f.call(1,2,3) === 6);
check(Object.getPrototypeOf(f) === Function.prototype);
const nested = a.evaluate("const inner = new ShadowRealm(); s => inner.evaluate(s)");
check(nested("typeof marker") === "undefined");
check(a.evaluate("fn => fn(4)")(x => x + 3) === 7);
rejects(() => new f(), TypeError);
rejects(() => f({}), TypeError);
rejects(() => a.evaluate("throw new SyntaxError('guest')"), TypeError);
rejects(() => a.evaluate("new.target"), SyntaxError);
rejects(() => a.evaluate("({})"), TypeError);
rejects(() => a.evaluate("..."), SyntaxError);
const trap = a.evaluate("globalThis.p = Proxy.revocable(function(){},{}); p.proxy;");
a.evaluate("p.revoke()");
rejects(trap, TypeError);
const url = './fixtures/realm-state.mjs';
function rejected(e) { check(e instanceof TypeError); return true; }
function unexpected() { throw Error("unexpected fulfilment"); }
Promise.all([
  a.importValue(url,"advance"), a.importValue(url,"advance"),
  b.importValue(url,"advance"), a.importValue(url,"origin"), b.importValue(url,"origin"),
  a.importValue(url,"record").then(unexpected,rejected),
  a.importValue(url,"absent").then(unexpected,rejected)
]).then(([left, again, right, l, r, record, absent]) => {
  check(l === "left" && r === "right");
  check(left !== again && left() === 1 && again() === 2 && right() === 1);
  check(a.evaluate("initializations") === 1 && b.evaluate("initializations") === 1);
  check(typeof initializations === 'undefined' && record && absent);
  console.log('pass');
});
