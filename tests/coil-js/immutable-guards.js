// A constant can be propagated only when its initializer dominates the
// read and resolving the name cannot observe another environment.
function test(action) {
  try { console.log(action()); }
  catch (error) { console.log(error.name); }
}
function early() {
  return check();
  const enabled = false;
  function check() { return enabled ? 'yes' : 'no'; }
}
function cases(i) {
  switch (i) {
    case 0: const flag = false;
    case 1: if (flag) return 1; return 2;
  }
}
function dynamic() {
  const flag = false;
  with ({get flag() {console.log('with');return true;}}) { if (flag) return 1; }
  return 2;
}
function lexical() {
  const flag = false;
  {
    const flag = true;
    if (flag) console.log('inner');
  }
  if (flag) throw 1;
  return 'outer';
}
function immediate() {
  const mode = '\u0068ot', hot = mode === 'hot', cold = !hot;
  const enabled = cold ? (console.log('inactive'), true) : false;
  if (enabled) throw 2;
  if (!cold || total) return 42;
  const total = 1;
}
function guarded() {
  const flag = true;
  if ((console.log('effect'), false)) return 0;
  const obj = { flag, f(){ return this === obj; } };
  return (flag ? obj.f : obj.f)();
}
function late() {
  if (value) return 0;
  const value = false;
}
function updated() {
  let value = false;
  value = true;
  if (value) return 1;
  return 2;
}
function escaped() {
  const x = "a";
  const y = "b";
  return (x !== y ? x : y) + (x === "a" ? "!" : "?");
}
test(early);
test(() => cases(0));
test(() => cases(1));
test(dynamic);
test(lexical);
test(immediate);
test(guarded);
test(late);
test(updated);
test(escaped);
