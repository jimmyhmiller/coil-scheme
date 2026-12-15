"use strict";
function makeError() {
  return new TypeError("trace");
}
function invoke() {
  const marker = "🪐"; return makeError();
}
const err = invoke();
function assert(condition) {
  if (!condition) throw Error("incorrect JavaScript source location");
}
const trace = err.stack;
assert(trace.startsWith("TypeError: trace\n"));
assert(trace.includes("at makeError (") && trace.includes("error-stack.js:3:10)"));
assert(trace.includes("at invoke (") && trace.includes("error-stack.js:6:31)"));
assert(trace.includes("error-stack.js:8:13"));
assert(err.stack === trace && !Object.hasOwn(err, "stack"));
err.stack = "custom";
assert(err.stack === "custom");
delete err.stack;
assert(err.stack === trace);
let failed = false;
try { err.stack = null; } catch (e) { failed = e instanceof TypeError; }
assert(failed);
let invoked = false;
const other = Error();
Object.defineProperty(other, "message", { get() { invoked = true; } });
assert(typeof other.stack === "string" && !invoked);
console.log("pass");
