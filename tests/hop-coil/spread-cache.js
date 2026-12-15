"use strict";
const log = [];
const s = Symbol("extra");
function copy(src, change) {
  return {...src, value: change(src), after: src.value, ["value"]: src.value + 1};
}
function show(src, change = x => x.value) {
  const result = copy(src, change);
  console.log(result !== src, Object.getPrototypeOf(result) === Object.prototype,
    Reflect.ownKeys(result).map(String).join("/"), result.value, result.after,
    result.other, result[s], Object.getOwnPropertyDescriptor(result, "value").writable);
}
for (let i = 0; i < 5; i++) {
  const src = { value:i, other:20, after:30, [s]:i };
  show(src, obj => { obj.other = 40; obj.value++; return 9; });
}
const data = {value:1};
for (let i = 0; i < 16; i++) data["key" + i] = i;
for (let i = 0; i < 2; ++i) show(data);
for (const obj of [Object.freeze({value:8}), Object.create({value:4}), "ab", [1,2]]) show(obj);
const nested = {value:8, other:"saved"};
show(nested, obj => {
  show({other:1, value:42});
  delete obj.value;
});
const getter = {get value() { log.push("value"); delete this.other; return 1; }, other: 2};
show(getter);
show(new Proxy({value:2, other:4}, {
  ownKeys(t) { log.push("keys"); return Reflect.ownKeys(t); },
  get(t,k) { log.push(k); return t[k]; }
}));
console.log(log.join());
function full(src) { return {...src}; }
for (let i = 0; i < 3; i++) {
  const obj = {["__proto__"]:2, 1:3, a:"value"};
  const result = full(obj);
  console.log(result.__proto__, Object.keys(result).join(), Object.getPrototypeOf(result) === Object.prototype);
}
console.log(Object.keys(full(null)).length, Object.keys(full({})).length);
