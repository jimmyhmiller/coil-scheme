// A reference in a preceding statement can expose an entire set of
// hoisted functions. References in their bodies have no effect until then.
function run(action) {
  try {
    console.log(action());
  } catch (error) {
    console.log(error.name);
  }
}
function late() {
  function read(i) { return i ? again(i - 1) : answer; }
  function again(i) { return read(i); }
  const { answer } = { answer: 42 };
  return again(2);
}
function early() {
  function read(i) { return i ? again(i - 1) : answer; }
  function again(i) { return read(i); }
  const answer = again(2);
  return answer;
}
function captured() {
  const obj = { get value() { return read(); } };
  const x = obj.value;
  function read() { return x; }
  return x;
}
function defaults() {
  const { value = call() } = {};
  function call(fn = read) { return fn(); }
  function read() { return value; }
  return value;
}
function assignment() {
  run(write);
  let n;
  function write() { n = 2; }
  write();
  return n;
}
function branches() {
  switch (1) {
    case 0:
      const answer = 42;
    case 1:
      function read() { return answer; }
      return read();
  }
}
function alias(arg) {
  run(arguments[0]);
  const n = 42;
  function arg() { return n; }
  const result = arguments[0]();
  arguments[0] = result;
  return arg;
}
function duplicate(x, x) {
  function x() { return 42; }
  return [arguments[0], arguments[1](), x === arguments[1]];
}
function unmapped(x) {
  "use strict";
  function x() { return 42; }
  return [arguments[0], x()];
}
for (const fn of [late, early, captured, defaults, assignment, branches]) run(fn);
console.log(alias("original"), duplicate(1, 2), unmapped(1));
