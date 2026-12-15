"use strict";
const a = /a/g;
const b = /b/;
const orig = RegExp.prototype.exec;
function test(r, s) { return r.test(s); }
function exec(r, s) { const match = r.exec(s); return match && match[0]; }
console.log(test(a,"ab"), test(a,"ab"), exec(a,"ab"), a.lastIndex);
let seen = "";
function custom(s) { seen += s; return this === a ? ["own"] : null; }
a.exec = custom;
console.log(test(a,"b"), exec(a,"b"), seen);
delete a.exec;
RegExp.prototype.exec = custom;
console.log(test(b,"b"), exec(b,"x"), test(a,"y"), seen);
RegExp.prototype.exec = orig;
console.log(test(b,"b"), exec(b,"b"));
Object.defineProperty(a, "exec", {
  get: function() { seen += "."; return custom; }, configurable: true
});
console.log(test(a,"a"), seen);
delete a.exec;
a.exec = function() { return 7; };
try { test(a,"a"); } catch(e) { console.log(e.name); }
a.exec = 0;
a.lastIndex = {valueOf:function() { seen += "!"; return 0; }};
console.log(test(a,"a"), a.lastIndex, seen);
Object.freeze(a);
try { test(a,"a"); } catch(e) { console.log(e.name); }
console.log(RegExp.prototype.test.call({exec:custom},"z"), seen);
const decimalDigits=/^-?[0-9]+$/;
for(const x of [0,-0,1,9,10,12345678,-7,-1234,9007199254740991,0.5,null,undefined,Infinity]) {
    console.log(test(decimalDigits,x),decimalDigits.exec(x)?.[0]);
}
