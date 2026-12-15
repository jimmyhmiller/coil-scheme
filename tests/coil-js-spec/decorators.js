function check(condition) { if (!condition) throw Error("decorator assertion failed"); }
function fails(fn) {
  let reason;
  try { fn(); } catch (e) { reason = e; }
  check(reason instanceof TypeError);
}
const events = [];
const key = Symbol("slot");
let privateAccess, addAfter, metadata;
function register(prefix) {
  events.push("expr:" + prefix);
  return (v, context) => {
    events.push("apply:" + prefix);
    if (context.kind === "field") {
      check(v === undefined && context.name === "x" && !context.private);
      context.addInitializer(function () { events.push(prefix + ":" + this.x); });
      return function (n) { return n * 10 + +prefix; };
    }
    check(context.kind === "method" && v.name === "[slot]");
    check(context.name === key && !context.static && !context.private);
    metadata = context.metadata;
    metadata.example = 7;
    (addAfter = context.addInitializer)(function () { events.push(prefix + ":ready"); });
    return function (...args) { return v.call(this, ...args) + 1; };
  };
}
const decorators = {
  wrap(v, context) {
    check(this === decorators && context.kind === "class" && context.name === "Example");
    check(context.metadata === metadata);
    context.addInitializer(function () { events.push("class:" + this.s); });
    return class extends v { read() { return this.x; } };
  },
  private(v, { kind, name, access, private: hidden }) {
    check(this === decorators && hidden && kind === "field" && name === "#p");
    privateAccess = access;
    return n => n + 1;
  }
};
function doubling({ get, set }, context) {
  check(context.kind === "accessor");
  return {
    init(n) { return n * 2; },
    get() { return get.call(this) + 1; },
    set(n) { set.call(this, n - 1); }
  };
}
function methodName() { events.push("computed"); return key; }

@decorators.wrap
class Example {
  @register("1")
  @register("2")
  x = 0;
  @register("m") [methodName()](a) { return this.x + a; }
  @decorators.private #p = 3;
  @doubling accessor y = 5;
  accessor #z = 6;
  get z() { return this.#z; }
  static s = 9;
}
check(Example[Symbol.metadata] === metadata && metadata.example === 7);
check(Example.s === 9);
const a = new Example();
check(a.read() === 12 && a[key](5) === 18);
check(a.y === 11 && a.z === 6 && !Object.hasOwn(a, "y"));
a.y = 14;
check(a.y === 14 && (new Example()).y === 11);
check(privateAccess.has(a) && !privateAccess.has({}) && privateAccess.get(a) === 4);
privateAccess.set(a, 17);
check(privateAccess.get(a) === 17);
fails(() => privateAccess.get({}));
fails(() => addAfter(() => {}));
fails(() => { @(() => 3) class Bad {} });
fails(() => { class Bad { @(() => null) accessor x; } });
check(events.join(",") === "expr:1,expr:2,expr:m,computed,apply:m,apply:2,apply:1,class:9,m:ready,2:12,1:12,m:ready,2:12,1:12");
function child(_, ctx) { check(Object.getPrototypeOf(ctx.metadata) === metadata); }
@child class Derived extends Example {}
console.log("pass");
