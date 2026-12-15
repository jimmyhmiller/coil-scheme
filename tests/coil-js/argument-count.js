// A function that only reads arguments.length can receive the original
// count, even through argument padding, binding, apply and construction.
function argc(a, b) {
  a = 100;
  return [arguments.length, b, arguments.length === 0];
}
function strict(a) { "use strict"; return arguments.length; }
function last(a, a) { return [arguments.length, a]; }
function construct(x) { this.n = arguments.length; this.x = x; }
class C { constructor(x) { this.count = arguments.length; } }
class D extends C { constructor(x) { super(x); this.own = arguments.length; } }
function tail(...xs) { return strict(...xs); }
console.log(JSON.stringify([argc(), argc(1), argc(1,2,3,4,5,6,7,8,9), argc.bind(null,1)(2,3)]));
console.log(last(1, 4, 7).join(), strict(), strict(1,2), [3].map(strict)[0], tail(1,2,3,4));
console.log(JSON.stringify([new construct(), new construct(1,2), new C(), new D(1,2,3)]));
console.log(Reflect.apply(strict, null, [1,2,3,4,5]), Reflect.construct(construct, [1,2,3]).n);
function change(a) { arguments.length += 2; return [++arguments.length, a, arguments.length]; }
function alias(x) { arguments[0] = 3; x++; return [arguments.length, arguments[0], x]; }
function remove() { const before = arguments.length; delete (arguments.length); return [before, arguments.length]; }
function shadow(arguments) { return arguments.length; }
function escape() { return () => arguments.length; }
function capture(x = arguments.length) { return x; }
function changeRef() { arguments = [1,2,3,4]; return arguments.length; }
function writes() { [arguments.length] = [11]; return arguments.length; }
function call() { try { return arguments.length(); } catch (e) { return e.name; } }
console.log(JSON.stringify([change(7), alias(0), remove(1,2), shadow("long"), escape(1,2,3)(),
  capture(), capture(undefined, 3), changeRef(), writes(0), call(4)]));
