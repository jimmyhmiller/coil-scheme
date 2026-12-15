// A stack overflow must be catchable. Tagged root frames and the native
// call stack may grow at very different rates through builtins.
function check(f) {
  try { f(); console.log('missed overflow'); }
  catch (e) { console.log(e instanceof RangeError, e.message); }
}
function descend(n) {
  return 1 + descend(n + 1);
}
const receiver = {
  get value() { return this.value; }
};
check(function() { return descend(0); });
check(function() { return receiver.value; });
// Zero arguments, no allocation, no result live across the call.
check(function() {
  function overflowStack() { overflowStack(); }
  overflowStack();
});
check(function() {
  function even() { odd(); }
  function odd() { even(); }
  even();
});
console.log(1 + 2);
