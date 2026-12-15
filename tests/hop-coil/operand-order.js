"use strict";
const values=[0n,-0n,-1n,0xffn,-0x1fffff000000001n,0x1fffff000000001n];
for (const x of values) {
    console.log(typeof x,String(x),String(x*-1n),Number(x),String(Object(x)+x));
}
const sym=Symbol("key");
console.log(sym.description,sym.toString(),Object(sym).valueOf()===sym);
try { console.log(Object(sym)+1n); } catch (e) { console.log(e.name); }
try { console.log(+1n); } catch (e) { console.log(e.name); }
let trace="";
function make(which,n) {
    trace+=which;
    return {valueOf(){ trace+=which; return n; }};
}
try { make("a",sym)*make("b",2); } catch (e) { console.log(trace,e.name); }
trace="";
try { make("a",sym)+make("b",2); } catch (e) { console.log(trace,e.name); }
function strictArgs() {
    "use strict";
    console.log(arguments.length,arguments[0]);
    try { console.log(arguments.callee); } catch(e) { console.log(e.name); }
}
strictArgs(25);
console.log(typeof noSuchVar);
try { console.log(noSuchVar+1); } catch(e) { console.log(e.name); }
try { noSuchVar=2; } catch(e) { console.log(e.name); }
console.log(typeof noSuchVar);
