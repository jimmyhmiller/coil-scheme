function check(value) { if (!value) throw Error("script binding assertion failed"); }
function expect(type, fn) {
  let error;
  try { fn(); } catch (e) { error = e; }
  check(error instanceof type);
}
const indirect = (0, eval);
let outside = 31;
const locked = 12;
class Named {}
{
  let outside = 77;
  check(indirect("outside") === 31);
  check(indirect("'use strict'; outside") === 31);
  check(Function("return outside")() === 31);
  check(eval("outside") === 77);
  check(indirect("outside += 5") === 36);
  check(indirect("typeof outside") === "number");
  check(indirect("delete outside") === false);
  check(outside === 77);
}
check(outside === 36 && !("outside" in globalThis));
expect(TypeError, () => indirect("locked = 3"));
expect(SyntaxError, () => indirect("var outside;"));
check(indirect("'use strict'; var outside = 7; outside") === 7);
check(indirect("Named") === Named);
check(Function("value", "outside = value; return outside")(5) === 5 && outside === 5);
expect(ReferenceError, () => indirect("typeof later"));
let later = 3;
check(indirect("later") === later);
function test(flag = eval("var fresh = 'parameter'"), peek = () => fresh) {
  eval("var fresh = 'body'");
  check(fresh === "body" && peek() === "parameter");
  check(eval("delete fresh; fresh") === "parameter");
  expect(ReferenceError, eval("var tmp = 1; delete tmp; () => tmp"));
}
test();
expect(SyntaxError, function (v = eval("var v")) {});
expect(SyntaxError, function (v = eval("var arguments")) {});
console.log("pass");
