"use strict";
function read(s, i) {
    return [s.charCodeAt(i), s.charAt(i), s.codePointAt(i)].join("|");
}
const s = "ab\ud83d\udc9a";
console.log(read(s, 2), read(s, 0));
const saved = Object.getOwnPropertyDescriptor(String.prototype, "charCodeAt");
let calls = 0;
const replacement = function(i) {
    calls++;
    return saved.value.call(this, i) + 1;
};
function replace() {
    Reflect.set(String.prototype, "charCodeAt", replacement);
    return 2;
}
function select(s) {
    return s.charCodeAt(replace());
}
console.log(select(s), calls, select(s), calls, read(s, 2), calls);
Object.defineProperty(String.prototype, "charCodeAt", {
    get() { calls += 10; return saved.value; }, configurable: true
});
console.log(read(s, 1), calls);
Object.defineProperty(String.prototype, "charCodeAt", saved);
console.log(read(s, 2), calls);
const boxed = Object(s);
boxed.charCodeAt = () => 99;
console.log(read(boxed, 2), calls);
