const trace = [];
class Item {
  owner;
  count = 0;
  constructor(box, value) {
    this.owner = box;
    box.count++;
    this.count += value;
    box.item = this;
    this.done = true;
    box.end ||= this;
  }
}
function make(box, value) { return new Item(box, value); }
const proto = {
  get count() { trace.push("read"); return this.value; },
  set count(n) { trace.push("write:" + n); this.value = n; },
  set item(v) { trace.push(v.count, v.done); this.saved = v; },
};
const box = { __proto__: proto, value: 2n };
const item = make(box, 9);
console.log(trace.join(), box.saved === item, box.end === item, box.value, item.done);
const other = make(box, 10);
console.log(trace.join(), box.saved === other, box.end === item, box.value, other.done);
try { make(Object.freeze({ count: 42 }), 4); } catch (e) { console.log(e.name); }
try { make(undefined, 123); } catch (e) { console.log(e.name); }
let calls = 0;
try { make({ get count() { ++calls; throw "fail"; } }, 99); }
catch (e) { console.log(e, calls); }
Object.defineProperty(Item.prototype, "done", {
  set(x) { trace.push("done:" + x); },
});
const third = make(box, 21);
console.log(trace.join(), third.done, third.owner === box);
class Child extends Item { label = "child"; }
const final = new Child(box, 12);
console.log(final.label, box.saved === final, box.value, trace.join());
class Counter { constructor(box) { this.x = box; --box.value; } }
function tick(b) { return new Counter(b); }
const state = { value: 9 };
Object.defineProperty(Counter.prototype, "x", {
  set(b) { b.value *= 3; },
});
console.log(tick(state).x, state.value);
let Dynamic = class { field; constructor(p) { p.count++; } };
function change() { Dynamic = class { other = true; }; return { count: 3 }; }
function create(p) { return new Dynamic(p); }
const changeable = { count: 4 };
console.log(create(changeable).other, changeable.count);
console.log(new Dynamic(change()).other, create(changeable).other, changeable.count);
class Hidden {
  ok = true;
  constructor(o) { o.value++; }
}
function sloppy() {
  const a = { get value() { return 4; }, set value(v) { console.log(v); } };
  Object.defineProperty(a, "value", { get: function observer() {
    console.log(observer.caller === null);
    return 5;
  } });
  return new Hidden(a);
}
console.log(sloppy().ok);
