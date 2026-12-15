"use strict";
function word(code) {
  return code >= 65 && code <= 90 || code >= 97 && code <= 122 || code > 127;
}
function count(text) {
  const counters = { units: 0, words: 0, markers: 0, sum: 0 };
  let pos = 0;
  const end = text.length;
  while (pos < end) {
    const c = text.charCodeAt(pos);
    if (c === 47 && text.charCodeAt(pos + 1) === 42) {
      counters.markers++;
      pos += 2;
      while (pos < end && !(text.charCodeAt(pos) === 42 && text.charCodeAt(pos+1) === 47)) pos++;
      pos += 2;
    } else if (word(c)) {
      const at = pos;
      while (pos < end && word(text.charCodeAt(pos))) pos++;
      counters.units += pos - at;
      counters.words++;
    } else {
      counters.sum += c;
      pos++;
    }
  }
  return [pos, counters.units, counters.words, counters.markers, counters.sum].join();
}
function look(text) {
  let value = 0, sum = 0;
  for (let i=0; i < text.length; i++) {
    const x = text.charCodeAt(i+1);
    const y = text.charCodeAt(i-1);
    if (x !== y) value++;
    if (x >= 0) value += 2;
    if (x < 0) value += 4;
    if (0 <= x) value += 8;
    if (x === -1) value += 16;
    if (x) value += 32;
    if (x <= y) value += 64;
    if (x !== x) value += 128;
    sum += x;
  }
  return [value, sum].join();
}
const values = ["", "x", "\0\udfff", "xy\ud800ab/", "ab /*xyz*/😀", "xx /*z*", "   123 😀\0λa" ];
for (const input of values) {
  console.log(count(input), look(input));
  const sliced = ("..."+input+"!").slice(3, -1);
  console.log(count(sliced), look(sliced));
}
let calls = 0;
const method = Object.getOwnPropertyDescriptor(String.prototype, "charCodeAt");
try {
  Object.defineProperty(String.prototype, "charCodeAt", {
    get() { calls++; return method.value; }, configurable: true
  });
  console.log(count("ab*"), look("ab*"), calls);
  Object.defineProperty(String.prototype, "charCodeAt", { value() { return 48; }, configurable: true });
  console.log(count("xy*"), look("a"));
} finally { Object.defineProperty(String.prototype, "charCodeAt", method); }
console.log(count({length:3, charCodeAt(i) { return 1+i; }}));
function collect(dest, text) {
  for (let i = 0; i < text.length; i++) {
    if (text.charCodeAt(i) === 10) dest.push(i+1);
  }
  return dest;
}
const long = "hello\n🎈\n".repeat(200);
const positions = collect([0], long);
console.log(positions.length, positions[1], positions.at(-1));
const own = {calls: 0, push(i) { this.calls += i; }};
console.log(collect(own, "\n💚\n").calls);
const push = Array.prototype.push;
let appends = 0;
try {
  Array.prototype.push = function(value) { appends++; return push.call(this, -value); };
  console.log(collect([], "x\ny\n").join(), appends);
} finally { Array.prototype.push = push; }
for (const target of [Object.freeze([]), Object.seal([1])]) {
  try { collect(target, "x\n"); } catch (e) { console.log(e.name); }
}
