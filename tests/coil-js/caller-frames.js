function current() { return current.caller; }
function caller() { return current(); }
const strictCaller = function sealed() { "use strict"; return current(); };
console.log(caller() === caller, current() !== caller, strictCaller() === null);
function forward() { return current.call(null); }
function computed(key) { return computed[key]; }
function byName() { return computed("caller"); }
console.log(forward() === forward, byName() === byName, current.caller === null);
function argumentCaller() { return arguments.callee.caller; }
function middle() { return argumentCaller(); }
console.log(middle() === middle);
function bounce(n) { return n ? bounce(n-1) : bounce.caller; }
console.log(bounce(5) === bounce);
function unwind() { throw 25; }
function recover() {
  try { unwind(); } catch (e) {
    return e === 25 && unwind.caller === null && current() === recover;
  }
}
console.log(recover());
function make(id) {
  return function tagged(n) {
    if (n) return tagged(n - 1);
    return tagged.caller === tagged ? id : -1;
  };
}
console.log(make("outer")(1),make("other")(3));
function strict() { "use strict"; }
for (const fn of [strict, ()=>{}, ({method(){}}).method, caller.bind(null)]) {
  try { console.log(fn.caller); } catch (e) { console.log(e.name); }
}
Object.defineProperty(current,"caller",{value:"custom",configurable:true});
console.log(caller());
delete current.caller;
console.log(caller() === caller);
const dyn = Function('return arguments.callee.caller;');
function callDyn() { return dyn(); }
console.log(callDyn() === callDyn, dyn.toString().includes('return arguments.callee.caller;'));
