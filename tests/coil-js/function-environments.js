function check() {
  var arguments = undefined;
  return (function (unused) { return arguments.length; })();
}
console.log(check(1));
console.log((function arguments() { return [arguments.length, arguments[0]] })(12).join(':'));
console.log((function shadow() { var shadow; return typeof shadow; })());
console.log((function local(local = 42) { return local; })());
console.log((function f(a = () => f) { let f = 9; return a().name + f; })());
console.log((function demo(a = 1) { var arguments; return arguments[0]; })(46));
console.log((function demo(a = 1) { var arguments = 12; return arguments; })(20));
let log = [];
class Base {
  x = (log.push('field'), 42);
  constructor(a = (log.push('param'), this.x)) { log.push(a); }
}
new Base();
console.log(log.join(':'));
