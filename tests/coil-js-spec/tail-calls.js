"use strict";
function check(test) { if (!test) throw Error("tail call or argument order"); }
function caught(next) {
  try { return next(); } catch (value) { return value + 10; }
}
function throughFinally(next) {
  try { return next(); } finally { log.push("finally"); }
}
const log = [];
function thrower() { log.push("call"); throw 5; }
check(caught(thrower) === 15);
check(caught(() => throughFinally(thrower)) === 15);
check(log.join() === "call,call,finally");

const left = {
  tick(n, ignored) {
    if (n === 0) return this;
    return right.tick(n - 1);
  }
};
const right = {
  tick(n) {
    if (!n) return this;
    return left.tick(...[n - 1, 0]);
  }
};
check(left.tick(8001) === right);
const bounce = function again(n, ...values) {
  if (n === 0) return values.length + values[0];
  return again(n - 1, 3, 4);
};
check(bounce(5000) === 5);
function fromHandler(n) {
  if (n === 0) return 7;
  try { throw 0; } catch { return fromHandler(n - 1); }
}
check(fromHandler(1000) === 7);

function direct(list) {
  let x = 9;
  const value = eval(...list, log.push("arg"));
  return [value,x];
}
const inputs = { *[Symbol.iterator]() { log.push("iter"); yield "x += 3"; log.push("end"); } };
check(direct(inputs).join() === "12,12");
check(log.slice(-3).join() === "iter,end,arg");
function make(n) {
  if (!n) return new.target;
  return make(n - 1);
}
check(new make(0) === make && make(12) === undefined);
console.log("pass");
