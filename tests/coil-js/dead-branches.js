function testBranches() {
  function unreachable(n) {
    return n ? unreachable(n-1) : "erased-transitive-branch";
  }
  if (false) { var hoisted = unreachable(0); }
  while (0) { var other = unreachable(1); }
  const f = false && unreachable(2);
  const t = true || unreachable(3);
  const a = 0 ?? unreachable(4);
  const kept = (null ?? "kept");
  if (!true) unreachable(5);
  if (true) { console.log(f,t,a,kept,hoisted,other); }
  else unreachable(6);
  return !false ? "tail" : unreachable(7);
}
console.log(testBranches());
const o = { method() { "use strict"; return this === undefined; } };
console.log((true ? o.method : null)(), (false || o.method)(), (null ?? o.method)());
function outer() {
  const a = () => "kept";
  const b = () => a();
  const c = () => b();
  return c;
}
console.log(outer()());
function captured() {
  const fn = () => "nested";
  return () => fn;
}
console.log(captured()()());
function loop() {
  if (false) var a = () => 4;
  if (0) function b() { return 22; }
  return [typeof a, typeof b];
}
console.log(loop().join(","));
function* suspensions() {
  if (false) yield "unused suspension";
  yield false ? "dead" : "resumed";
}
console.log(suspensions().next().value);
