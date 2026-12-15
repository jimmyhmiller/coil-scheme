// GetPrototypeFromConstructor only needs GetFunctionRealm on fallback.
function Base() { this.ok = true; }
function probe(Ctor, result, wrap) {
  let hits = 0;
  const h = Proxy.revocable(function () {}, {
    get(target, name, receiver) {
      if (name !== "prototype") return Reflect.get(target, name, receiver);
      ++hits;
      h.revoke();
      return result;
    }
  });
  const target = wrap ? new Proxy(h.proxy, {}) : h.proxy;
  try {
    const obj = Reflect.construct(Ctor, [], target);
    console.log(hits, Object.getPrototypeOf(obj) === result);
  } catch (e) {
    console.log(hits, e instanceof TypeError);
  }
}
for (const ctor of [Base, Object, Error, RegExp, Function, class {}]) {
  probe(ctor, null, false);
  probe(ctor, {}, true);
  probe(ctor, 42, true);
}
const handle = Proxy.revocable(Base, {});
const bound = handle.proxy.bind(null);
handle.revoke();
try { Reflect.construct(Base, [], bound); }
catch (e) { console.log(e instanceof TypeError); }
Object.defineProperty(bound, "prototype", { value: {} });
console.log(Reflect.construct(Base, [], bound).ok);
console.log(Reflect.construct(Function, ["x", "return 2*x"])(7));
console.log(Reflect.apply(Function, null, ["y", "return 1+y"])(8));
