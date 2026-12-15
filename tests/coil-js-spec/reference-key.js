// ECMA-262 6.2.5.5 saves the converted [[ReferencedName]] on GetValue.
// An engine that converts again can write to a different property.
const sequence = [];
const mark = (name, value) => { sequence.push(name); return value; };
const record = { first: 10, second: 50 };
const key = {
  active: "first",
  [Symbol.toPrimitive](hint) { return mark("convert-" + hint, this.active); },
};
function change() { key.active = "second"; return mark("rhs", 3); }
function check(value, expected) {
  if (value !== expected) throw Error(value + " != " + expected);
}
function expect(result, a, b) {
  check(sequence.join(), result);
  check(record.first, a);
  check(record.second, b);
  sequence.length = 0;
  key.active = "first";
}
record[mark("key", key)] += change();
expect("key,convert-string,rhs", 13, 50);
record[mark("key", key)] = change();
expect("key,rhs,convert-string", 13, 3);
++record[key];
expect("convert-string", 14, 3);
record[key]--;
expect("convert-string", 13, 3);
record[key] &&= change();
expect("convert-string,rhs", 3, 3);
record[key] ??= change();
expect("convert-string", 3, 3);
try { null[mark("key", key)]++; } catch (e) { check(e instanceof TypeError, true); }
expect("key", 3, 3);
function* update() { record[yield key] *= yield "val"; }
const it = update();
check(it.next().value, key);
check(it.next(key).value, "val");
check(it.next(change()).done, true);
expect("convert-string,rhs", 9, 3);
const calls = [];
const old = { get x() { calls.push("read"); return 2; }, set x(n) { calls.push("old:" + n); } };
const newer = { set x(n) { calls.push("new:" + n); } };
const child = {
  __proto__: old,
  run(key) { super[key] += (Object.setPrototypeOf(child, newer), 6); },
};
child.run({ toString() { calls.push("key"); return "x"; } });
check(calls.join(), "key,read,old:8");
class Base {}
class Bad extends Base {
  constructor() { super[mark("bad", key)]; super(); }
}
let error;
try { new Bad(); } catch (e) { error = e; }
check(error instanceof ReferenceError, true);
check(sequence.length, 0);
console.log("pass");
