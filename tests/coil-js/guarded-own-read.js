const own = Object.prototype.hasOwnProperty;
function check(o, k) {
  if (own.call(o, k)) return o[k];
  return "absent";
}
function ternary(o, k) { return Object.hasOwn(o, k) ? o[k] : "none"; }
function instance(o, k) { return o.hasOwnProperty(k) ? o[k] : "no"; }
function add(o, k, val) {
  if (own.call(o, k)) { o[k].push(val); }
  else o[k] = [val];
}
function invoke(o,k) { if (Object.hasOwn(o,k)) return o[k](); }
const obj = {a: false, b: undefined, c: null, d: 1, m() { return this.d; }};
for (const key of ["a","b","c","d","missing","toString","a","b","d"]) {
  console.log(key, check(obj,key), ternary(obj,key), instance(obj,key));
}
console.log(invoke(obj,"m"));
const lists = {};
for (let i=0; i<64; ++i) add(lists, "slot", i);
console.log(lists.slot.length, lists.slot[45]);
let effects = [];
Object.defineProperty(obj,"a",{get() { effects.push("getter"); return this.d++; }});
const proxy = new Proxy(obj, {
  getOwnPropertyDescriptor(t,k) { effects.push("own:"+k); return Reflect.getOwnPropertyDescriptor(t,k); },
  get(t,k) { effects.push("get:"+k); return Reflect.get(t,k); }
});
const key = { [Symbol.toPrimitive]() { effects.push("convert"); return effects.length % 2 ? "d" : "a"; } };
for (const read of [check,ternary,instance]) {
  for (const o of [obj,proxy]) {
    effects = [];
    console.log(read(o,"a"), read(o,key), effects.join(","));
  }
}
function shadow(o,k) {
  if (Object.hasOwn(o,k)) {
    return o[k];
    let k;
  }
}
try { shadow(obj,"d"); } catch (err) { console.log(err.name); }
function skipped(o,k) {
  if (Object.hasOwn(o,k)) { ++o[k]; return o[k]; }
}
console.log(skipped(obj,"d"));
function mapped(o,k) {
  const args = arguments;
  Object.defineProperty(o, "hasOwnProperty", {get() { args[0] = {x:99}; return own; }});
  return o.hasOwnProperty(k) ? o[k] : -1;
}
console.log(mapped({x:1},"x"));
const shadowed = {x:0,hasOwnProperty(k) { this[k] = 9; return "yes"; }};
console.log(instance(shadowed,"x"));
const original = Object.hasOwn;
Object.hasOwn = (o,k) => { o[k] *= 2; return {}; };
console.log(ternary(shadowed,"x"));
Object.hasOwn = original;
own.call = (o,k) => { o[k] += 1; return 0; };
console.log(check(shadowed,"x"),shadowed.x);
delete own.call;
const sym = Symbol();
console.log(ternary({[sym]:-1},sym), check("string",2), ternary([3,4],0));
for (const read of [check,ternary,instance]) {
  try { read(null, key); } catch (e) { console.log(e.name); }
}
